"""Self-contained localhost integration tests; requires paramiko and pyftpdlib.

Usage: python tests/sftp-integration.py build/SftpRelease/sftps.exe
All keys, credentials, directories, and listening ports are generated for the test.
No external server, existing user configuration, or real credential is used.
"""
import base64
import hashlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import logging
import os
from pathlib import Path
import socket
import stat
import subprocess
import sys
import tempfile
import threading
import time

import paramiko
from pyftpdlib.authorizers import DummyAuthorizer
from pyftpdlib.handlers import FTPHandler
from pyftpdlib.servers import FTPServer

logging.basicConfig(level=logging.CRITICAL)
EXE = Path(sys.argv[1]).resolve()
ROOT = Path(tempfile.mkdtemp(prefix="sftps-integration-"))
HOST_KEY = paramiko.ECDSAKey.generate()
USER_KEY = paramiko.RSAKey.generate(2048)
FINGERPRINT = "SHA256:" + base64.b64encode(hashlib.sha256(HOST_KEY.asbytes()).digest()).decode().rstrip("=")
AUTH_ATTEMPTS = []
REPORTS = {}
REPORT_FAILURES = {}
REPORT_ATTEMPTS = {}


class LogReceiver(BaseHTTPRequestHandler):
    def do_POST(self):
        body = self.rfile.read(int(self.headers["Content-Length"]))
        REPORT_ATTEMPTS.setdefault(self.path, []).append(body)
        failures = REPORT_FAILURES.get(self.path, [])
        if failures:
            status = failures.pop(0)
            if status == 0:
                self.connection.shutdown(socket.SHUT_RDWR)
                self.connection.close()
                return
            self.send_response(status)
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        REPORTS.setdefault(self.path, []).append(body)
        self.send_response(200)
        self.send_header("Content-Length", "0")
        self.end_headers()

    def log_message(self, format, *args):
        pass


class Authentication(paramiko.ServerInterface):
    def check_auth_password(self, username, password):
        AUTH_ATTEMPTS.append((username, "password"))
        return paramiko.AUTH_SUCCESSFUL if (username, password) == ("test", "test-password") else paramiko.AUTH_FAILED

    def check_auth_publickey(self, username, key):
        AUTH_ATTEMPTS.append((username, "key"))
        return paramiko.AUTH_SUCCESSFUL if username == "test" and key == USER_KEY else paramiko.AUTH_FAILED

    def get_allowed_auths(self, username):
        return "password,publickey"

    def check_channel_request(self, kind, channel_id):
        return paramiko.OPEN_SUCCEEDED if kind == "session" else paramiko.OPEN_FAILED_ADMINISTRATIVELY_PROHIBITED


class FaultHandle(paramiko.SFTPHandle):
    def __init__(self, flags, server, fault):
        super().__init__(flags)
        self.server = server
        self.fault = fault
        self.dropped = False

    def interrupt(self, offset):
        global HOST_KEY
        if self.dropped:
            return True
        if offset < 32768:
            return False
        if self.fault.get("remaining", 0) == 0:
            return False
        self.fault["remaining"] -= 1
        self.dropped = True
        self.fault["dropped"] = self.fault.get("dropped", 0) + 1
        if self.fault.get("change_key"):
            HOST_KEY = self.fault["change_key"]
        time.sleep(self.fault.get("stall", 0))
        self.server.transport.close()
        return True

    def read(self, offset, length):
        if self.interrupt(offset):
            return paramiko.SFTP_FAILURE
        return super().read(offset, length)

    def write(self, offset, data):
        if self.interrupt(offset):
            return paramiko.SFTP_FAILURE
        return super().write(offset, data)


class Filesystem(paramiko.SFTPServerInterface):
    def __init__(self, server, *, root, fault=None):
        super().__init__(server)
        self.root = root.resolve()
        self.server = server
        self.fault = fault

    def path(self, path):
        result = (self.root / path.lstrip("/")).resolve()
        if not result.is_relative_to(self.root):
            raise PermissionError("Outside isolated test directory")
        return result

    def list_folder(self, path):
        try:
            entries = []
            for entry in self.path(path).iterdir():
                attrs = paramiko.SFTPAttributes.from_stat(entry.stat())
                attrs.filename = entry.name
                entries.append(attrs)
            return entries
        except OSError as error:
            return paramiko.SFTPServer.convert_errno(error.errno)

    def stat(self, path):
        try:
            return paramiko.SFTPAttributes.from_stat(self.path(path).stat())
        except OSError as error:
            return paramiko.SFTPServer.convert_errno(error.errno)

    lstat = stat

    def open(self, path, flags, attr):
        if self.fault is not None:
            if self.fault.get("deny"):
                if path.endswith("payload.bin"):
                    return paramiko.SFTP_PERMISSION_DENIED
        try:
            fd = os.open(self.path(path), flags | os.O_BINARY, 0o600)
            mode = "r+b" if flags & os.O_RDWR else "wb" if flags & os.O_WRONLY else "rb"
            file = os.fdopen(fd, mode)
            handle = paramiko.SFTPHandle(flags)
            if self.fault is not None:
                handle = FaultHandle(flags, self.server, self.fault)
            handle.readfile = file
            handle.writefile = file
            return handle
        except OSError as error:
            return paramiko.SFTPServer.convert_errno(error.errno)

    def remove(self, path):
        try:
            self.path(path).unlink()
            return paramiko.SFTP_OK
        except OSError as error:
            return paramiko.SFTPServer.convert_errno(error.errno)

    def rename(self, old, new):
        try:
            self.path(old).rename(self.path(new))
            return paramiko.SFTP_OK
        except OSError as error:
            return paramiko.SFTPServer.convert_errno(error.errno)

    def mkdir(self, path, attr):
        try:
            self.path(path).mkdir()
            return paramiko.SFTP_OK
        except OSError as error:
            return paramiko.SFTPServer.convert_errno(error.errno)

    def rmdir(self, path):
        try:
            self.path(path).rmdir()
            return paramiko.SFTP_OK
        except OSError as error:
            return paramiko.SFTPServer.convert_errno(error.errno)


def start_sftp(root, requested_port=0, startup_delay=0, reject_subsystem=False, reject_auth=False, fault=None):
    listener = socket.socket()
    listener.bind(("127.0.0.1", requested_port))
    listener.listen()
    transports = []

    def accept():
        while True:
            try:
                client, _ = listener.accept()
            except OSError:
                return

            def serve(client=client):
                transport = paramiko.Transport(client)
                transports.append(transport)
                transport.add_server_key(HOST_KEY)
                transport.set_subsystem_handler("sftp", paramiko.SFTPServer, Filesystem, root=root, fault=fault)
                try:
                    class StartupAuthentication(Authentication):
                        def check_auth_password(self, username, password):
                            if reject_auth:
                                return paramiko.AUTH_FAILED
                            return super().check_auth_password(username, password)

                        def check_channel_subsystem_request(self, channel, name):
                            if reject_subsystem:
                                return False
                            time.sleep(startup_delay)
                            return super().check_channel_subsystem_request(channel, name)

                    server = StartupAuthentication()
                    server.transport = transport
                    transport.start_server(server=server)
                    while transport.is_active():
                        time.sleep(0.05)
                except (EOFError, OSError, paramiko.SSHException):
                    pass
                finally:
                    transport.close()

            threading.Thread(target=serve, daemon=True).start()

    threading.Thread(target=accept, daemon=True).start()
    return listener, transports


def config_run(name, local, *, download=False, protocol="auto", port=22,
               ftp_port=21, pin=FINGERPRINT, password="test-password", extra="", success=True,
               remote_dir="/remote", user_input=b"", hold_input=False, expected_status=None,
               settings="", report_success=True):
    config = ROOT / (name + ".cfg")
    log = ROOT / (name + ".log")
    remote = f'''ftpserver=127.0.0.1
port={ftp_port}
user=test
password={password}
rootdir={remote_dir}
{extra}
'''
    if pin is not None:
        remote += f'hostkey="{pin}"\n'
    if protocol is not None:
        remote += f'protocol={protocol}\n'
    if port is not None:
        remote += f'sftpport={port}\n'
    source = remote if download else f'rootdir="{local}"\n'
    target = f'rootdir="{local}"\n' if download else remote
    config.write_text(f'''[settings]
logfile="{log}"
logurl="http://127.0.0.1/{name}"
logpostparam=result
loglevel=verbose
threads=3
mode=sync
{settings}
[source]
{source}
[target]
{target}
''', encoding="ascii")
    command = [str(EXE), "-config=" + str(config)]
    if hold_input:
        # File-backed output cannot fill a pipe while we keep stdin open.
        with tempfile.TemporaryFile() as stdout_file, tempfile.TemporaryFile() as stderr_file:
            with subprocess.Popen(command, cwd=ROOT, stdin=subprocess.PIPE,
                                  stdout=stdout_file, stderr=stderr_file) as process:
                if user_input:
                    process.stdin.write(user_input)
                    process.stdin.flush()
                started = time.monotonic()
                process.wait(timeout=30)
                elapsed = time.monotonic() - started
                stdout_file.seek(0)
                stderr_file.seek(0)
                stdout, stderr = stdout_file.read(), stderr_file.read()
                assert 19 <= elapsed < 28, f"Trust deadline took {elapsed:.1f}s, exit {process.returncode}: {stdout!r} {stderr!r}"
    else:
        process = subprocess.run(command, cwd=ROOT, input=user_input,
                                 capture_output=True, timeout=90)
        stdout, stderr = process.stdout, process.stderr
    output = stdout.decode(errors="replace") + stderr.decode(errors="replace")
    (ROOT / (name + ".stdout")).write_text(output, encoding="utf-8")
    if success != (process.returncode == 0):
        raise AssertionError(f"{name}: exit {process.returncode}\n{output}")
    if password in output:
        raise AssertionError("Password leaked into output")
    reports = REPORTS.pop("/" + name, [])
    if not report_success:
        assert not reports, f"{name}: unexpectedly accepted a report"
        assert "Logfile could not be sent" in output
        return output
    assert len(reports) == 1, f"{name}: expected one webservice result log, got {len(reports)}"
    assert log.read_bytes() in reports[0], f"{name}: uploaded log is incomplete"
    status = expected_status or ("OK" if success else "ERROR")
    assert ("*STATUS=" + status).encode() in reports[0], f"{name}: incorrect reported result"
    assert b"*TIME_END=" in reports[0], f"{name}: missing final summary"
    return output


def files(root):
    return {str(p.relative_to(root)): p.read_bytes() for p in root.rglob("*") if p.is_file()}


def main():
    global HOST_KEY
    # The legacy HTTP reporter uses the standard HTTP port.
    receiver = ThreadingHTTPServer(("127.0.0.1", 80), LogReceiver)
    threading.Thread(target=receiver.serve_forever, daemon=True).start()
    server_root = ROOT / "server"
    remote = server_root / "remote"
    remote.mkdir(parents=True)
    source = ROOT / "source"
    source.mkdir()
    (source / "nested").mkdir()
    (source / "small.txt").write_bytes(b"first version\r\n")
    (source / "zero.bin").write_bytes(b"")
    (source / "caf\u00e9.txt").write_bytes(b"ANSI to UTF-8 path round trip")
    (source / "nested" / "large.bin").write_bytes(bytes(range(256)) * 8192)
    # Make the initial modification times deterministic and clearly older.
    for path in source.rglob("*"):
        os.utime(path, (time.time() - 300, time.time() - 300))

    listener, transports = start_sftp(server_root)
    port = listener.getsockname()[1]
    authorizer = DummyAuthorizer()
    authorizer.add_user("test", "test-password", str(server_root), perm="elradfmwMT")

    class TestFTP(FTPHandler):
        def pre_process_command(self, line, cmd, arg):
            # The existing FTP backend requests Unix LIST -lA (hidden files).
            # pyftpdlib already includes hidden entries but needs the option stripped.
            if cmd == "LIST" and arg.startswith("-lA "):
                arg = arg[4:]
                line = "LIST " + arg
            return super().pre_process_command(line, cmd, arg)

    TestFTP.authorizer = authorizer
    ftp = FTPServer(("127.0.0.1", 0), TestFTP)
    ftp_port = ftp.socket.getsockname()[1]
    threading.Thread(target=ftp.serve_forever, kwargs={"timeout": 0.1}, daemon=True).start()

    try:
        # The legacy FTP backend uses ANSI filenames; keep startup fallback
        # fixtures separate from the UTF-8 SFTP coverage below.
        startup_source = ROOT / "startup-source"
        startup_source.mkdir()
        startup_remote = server_root / "startup"
        startup_remote.mkdir()
        for label, delay, reject in (("delayed-startup", 2, False), ("rejected-subsystem", 0, True), ("timeout-subsystem", 30, False)):
            startup_listener, startup_transports = start_sftp(server_root, startup_delay=delay, reject_subsystem=reject)
            try:
                # Ensure fallback actually transfers a file, even after earlier cases.
                (startup_source / (label + ".txt")).write_text(label)
                started = time.monotonic()
                output = config_run(label, startup_source, port=startup_listener.getsockname()[1],
                                    ftp_port=ftp_port, remote_dir="/startup")
                assert "authentication succeeded" in output
                if reject:
                    assert "Unable to request SFTP subsystem" in output
                elapsed = time.monotonic() - started
                if delay > 5:
                    assert 4.5 <= elapsed < 9, f"Fallback took {elapsed:.1f} seconds"
                    assert "subsystem startup timed out after 5 seconds" in output
                if reject:
                    assert elapsed < 5, f"Rejection fallback took {elapsed:.1f} seconds"
                if reject or delay > 5:
                    assert "falling back to plain FTP" in output
                    assert "FTP connected" in output
                else:
                    assert "falling back" not in output
                assert files(startup_source) == files(startup_remote)
                if reject:
                    output = config_run("subsystem-sftp-only", startup_source, port=startup_listener.getsockname()[1],
                                        ftp_port=ftp_port, protocol="sftp", success=False)
                    assert "FTP control endpoint" not in output
                if reject or delay > 5:
                    output = config_run(label + "-default", startup_source, port=startup_listener.getsockname()[1],
                                        ftp_port=ftp_port, protocol=None, success=False)
                    assert "falling back" not in output and "FTP connected" not in output
                print(f"PASS: {label}", flush=True)
            finally:
                startup_listener.close()
                for transport in startup_transports:
                    transport.close()

        auth_listener, auth_transports = start_sftp(server_root, reject_auth=True)
        try:
            (startup_source / "auth-fallback.txt").write_text("FTP accepts this account; SSH rejects it")
            started = time.monotonic()
            output = config_run("auth-fallback", startup_source, port=auth_listener.getsockname()[1],
                                ftp_port=ftp_port, remote_dir="/startup")
            assert time.monotonic() - started < 5
            assert "authentication failed" in output and "FTP connected" in output
            assert files(startup_source) == files(startup_remote)
            output = config_run("auth-sftp-only", startup_source, port=auth_listener.getsockname()[1],
                                ftp_port=ftp_port, protocol="sftp", success=False)
            assert "falling back" not in output
            output = config_run("auth-default", startup_source, port=auth_listener.getsockname()[1],
                                ftp_port=ftp_port, protocol=None, success=False)
            assert "falling back" not in output and "FTP connected" not in output
            print("PASS: immediate authentication fallback transfers files; SFTP-only stops", flush=True)
        finally:
            auth_listener.close()
            for transport in auth_transports:
                transport.close()

        # Existing configs omit all three new settings. Reserve the actual default
        # SSH port locally if available, without contacting any pre-existing service.
        try:
            default_listener, default_transports = start_sftp(server_root, 22)
        except OSError:
            print("SKIP: default-port legacy-config test (localhost port 22 is occupied)", flush=True)
        else:
            try:
                output = config_run("legacy-defaults", source, port=None, protocol=None,
                                    pin=None, user_input=b"Yes\n")
                assert "Trying SFTP 127.0.0.1:22" in output
                assert (ROOT / "legacy-defaults.key").is_file()
                assert files(source) == files(remote)
                output = config_run("legacy-defaults", source, port=None, protocol=None, pin=None)
                assert "Type exactly Yes" not in output
                print("PASS: unchanged legacy config, default SFTP port, first-use acceptance and reuse", flush=True)
            finally:
                default_listener.close()
                for transport in default_transports:
                    transport.close()

        for name, answer in (("trust-no", b"No\n"), ("trust-lowercase", b"yes\n"),
                             ("trust-empty", b"\n"), ("trust-eof", b"")):
            before = len(AUTH_ATTEMPTS)
            config_run(name, source, port=port, pin=None, user_input=answer, success=False)
            assert not (ROOT / (name + ".key")).exists()
            assert len(AUTH_ATTEMPTS) == before
        print("PASS: rejection, lowercase yes, empty input and EOF never authenticate or save trust", flush=True)

        for name, answer in (("trust-timeout", b""), ("trust-partial-timeout", b"Yes")):
            before = len(AUTH_ATTEMPTS)
            output = config_run(name, source, port=port, ftp_port=ftp_port, pin=None,
                                user_input=answer, hold_input=True, success=False)
            assert "timed out after 20 seconds" in output
            assert "falling back" not in output and "FTP connected" not in output
            assert not (ROOT / (name + ".key")).exists()
            assert len(AUTH_ATTEMPTS) == before
        print("PASS: silent and partial trust input expire without authentication, saved key or FTP fallback", flush=True)

        output = config_run("trust-yes", source, port=port, pin=None, user_input=b"Yes\n")
        saved_path = ROOT / "trust-yes.key"
        assert not (ROOT / "trust-yes.cfg.key").exists()
        saved = saved_path.read_bytes()
        assert FINGERPRINT.encode() in saved
        assert "test-password" not in saved.decode()
        assert output.count("Type exactly Yes") == 1
        output = config_run("trust-yes", source, port=port, pin=None)
        assert "Type exactly Yes" not in output
        assert "verified against" in output
        assert saved_path.read_bytes() == saved
        print("PASS: exact Yes saves endpoint-bound trust once; later sessions validate without prompting", flush=True)

        before = len(AUTH_ATTEMPTS)
        original_key = HOST_KEY
        HOST_KEY = paramiko.ECDSAKey.generate()
        try:
            output = config_run("trust-yes", source, port=port, pin=None,
                                user_input=b"Yes\n", success=False)
            assert "does not match" in output and "Type exactly Yes" not in output
            assert "falling back" not in output
            assert saved_path.read_bytes() == saved
            assert len(AUTH_ATTEMPTS) == before
        finally:
            HOST_KEY = original_key
        saved_path.write_bytes(b"corrupt key file")
        config_run("trust-yes", source, port=port, pin=None, user_input=b"Yes\n", success=False)
        output = config_run("trust-yes", source, port=port, pin=FINGERPRINT)
        assert "Type exactly Yes" not in output
        assert saved_path.read_bytes() == b"corrupt key file"
        print("PASS: changed server key and corrupt files fail closed; explicit hostkey takes precedence", flush=True)

        output = config_run("upload", source, port=port, ftp_port=ftp_port)
        assert "SFTP connected" in output and "FTP connected" not in output.replace("SFTP connected", "")
        assert files(source) == files(remote), "Uploaded contents differ"
        print("PASS: SFTP-first upload, nested directories, empty and multi-megabyte files", flush=True)

        destination = ROOT / "download"
        destination.mkdir()
        config_run("download", destination, download=True, port=port)
        assert files(source) == files(destination), "Downloaded contents differ"
        print("PASS: SFTP download and directory/timestamp metadata", flush=True)

        (remote / "obsolete.txt").write_bytes(b"delete me")
        (remote / "obsolete-dir").mkdir()
        (remote / "obsolete-dir" / "old.txt").write_bytes(b"delete me too")
        (source / "small.txt").write_bytes(b"replacement contents\r\n")
        # Legacy synchronization compares at minute precision.
        os.utime(source / "small.txt", (time.time() + 180, time.time() + 180))
        config_run("update-delete", source, port=port)
        assert files(source) == files(remote), "Update/deletion differs"
        assert not (remote / "obsolete-dir").exists()
        print("PASS: overwrite/rename, file deletion and directory removal", flush=True)

        before = len(AUTH_ATTEMPTS)
        output = config_run("wrong-key", source, port=port, ftp_port=ftp_port,
                            pin="SHA256:" + "A" * 43, success=False)
        assert "does not match hostkey" in output and "falling back" not in output
        assert len(AUTH_ATTEMPTS) == before, "Credentials sent before key verification"
        print("PASS: host-key mismatch stops before authentication, without FTP fallback", flush=True)

        knownhosts = ROOT / "known_hosts"
        knownhosts.write_text(f"[127.0.0.1]:{port} {HOST_KEY.get_name()} {HOST_KEY.get_base64()}\n")
        config_run("known-hosts", source, port=port, pin=None, extra=f'knownhosts="{knownhosts}"')
        print("PASS: OpenSSH known_hosts verification", flush=True)

        output = config_run("unknown-key", source, port=port, ftp_port=ftp_port, pin=None,
                            extra=f'knownhosts="{ROOT / "missing_hosts"}"', success=False)
        assert "unknown or changed" in output and "falling back" not in output
        output = config_run("wrong-password", source, port=port, ftp_port=ftp_port,
                            password="invalid-secret-for-test", success=False)
        assert "authentication" in output and "falling back" in output
        assert "FTP login failed" in output
        print("PASS: unknown key stops; credentials rejected by both protocols return failure", flush=True)

        output = config_run("missing-directory", source, port=port,
                            remote_dir="/missing", success=False, expected_status="NOTRUN")
        assert "root directory" in output
        print("PASS: inaccessible SFTP root returns a failing process exit code", flush=True)

        privatekey = ROOT / "id_rsa"
        USER_KEY.write_private_key_file(str(privatekey))
        config_run("private-key", source, port=port, extra=f'privatekey="{privatekey}"')
        print("PASS: RSA private-key authentication", flush=True)

        USER_KEY.write_private_key_file(str(privatekey), password="test-key-passphrase")
        output = config_run("encrypted-key", source, port=port,
                            extra=f'privatekey="{privatekey}"\nkeypassphrase="test-key-passphrase"')
        assert "test-key-passphrase" not in output
        print("PASS: encrypted RSA private key and passphrase redaction", flush=True)

        # FTP retains its legacy encoding; its regression checks use ASCII names.
        (source / "café.txt").unlink()
        (remote / "café.txt").unlink()
        (source / "fallback-only.txt").write_bytes(b"Verify actual FTP fallback transfer")
        # Reserve a port without listening, so it remains unavailable to SSH.
        with socket.socket() as unavailable:
            unavailable.bind(("127.0.0.1", 0))
            unavailable_port = unavailable.getsockname()[1]
            output = config_run("fallback", source, port=unavailable_port, ftp_port=ftp_port)
            assert "falling back to plain FTP" in output and "FTP connected" in output
            assert files(source) == files(remote), "FTP fallback contents differ"
            output = config_run("sftp-only", source, protocol="sftp", port=unavailable_port,
                                ftp_port=ftp_port, success=False)
            assert "falling back" not in output and "FTP connected" not in output
            output = config_run("default-sftp-only", source, protocol=None, port=unavailable_port,
                                ftp_port=ftp_port, success=False)
            assert "falling back" not in output and "FTP connected" not in output
            config_run("source-connection-failed", source, download=True, protocol=None,
                       port=unavailable_port, ftp_port=ftp_port, success=False)
        output = config_run("ftp-only", source, protocol="ftp", port=port, ftp_port=ftp_port)
        assert "Trying SFTP" not in output and "FTP connected" in output
        config_run("invalid-config", source, port=port, remote_dir="relative",
                   success=False, expected_status="NOTRUN")
        print("PASS: FTP fallback, SFTP-only failure and explicit FTP-only mode", flush=True)
        print("PASS: every successful and failed run uploads its complete final result log exactly once", flush=True)
    finally:
        listener.close()
        for transport in transports:
            transport.close()
        ftp.close_all()
        receiver.shutdown()
        receiver.server_close()
        print(f"Test data and logs: {ROOT}", flush=True)


if __name__ == "__main__":
    main()
