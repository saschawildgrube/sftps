"""Local fault-injection tests; same dependencies and invocation as sftp-integration.py."""
import importlib.util
from pathlib import Path
import threading

spec = importlib.util.spec_from_file_location("integration", Path(__file__).with_name("sftp-integration.py"))
test = importlib.util.module_from_spec(spec)
spec.loader.exec_module(test)

SETTINGS = "retryattempts=4\nlogretryattempts=4\nretrydelay=1\nretrymaxdelay=2\nthreads=1"


def main():
    receiver = test.ThreadingHTTPServer(("127.0.0.1", 80), test.LogReceiver)
    threading.Thread(target=receiver.serve_forever, daemon=True).start()
    root = test.ROOT / "server"
    remote = root / "remote"
    remote.mkdir(parents=True)
    source = test.ROOT / "source"
    source.mkdir()
    payload = bytes(range(256)) * 4096
    (source / "payload.bin").write_bytes(payload)
    fault = {"remaining": 1}
    listener, transports = test.start_sftp(root, fault=fault)
    port = listener.getsockname()[1]

    def run(name, local=source, **kwargs):
        return test.config_run(name, local, port=port, protocol="sftp", settings=SETTINGS, **kwargs)

    try:
        output = run("retry-upload")
        assert "SFTP retry 2 of 4" in output
        assert fault["dropped"] == 1
        assert (remote / "payload.bin").read_bytes() == payload
        assert "*ERRORS=0" in (test.ROOT / "retry-upload.log").read_text()
        assert "falling back" not in output
        print("PASS: interrupted upload reconnects and restarts without corrupting bytes", flush=True)

        target = test.ROOT / "download"
        target.mkdir()
        fault.update(remaining=2, dropped=0)
        output = run("retry-download", target, download=True)
        assert "SFTP retry 3 of 4" in output
        assert fault["dropped"] == 2
        assert (target / "payload.bin").read_bytes() == payload
        assert "*FILES_COPIED=1" in (test.ROOT / "retry-download.log").read_text()
        print("PASS: repeated download interruptions recover and count the file once", flush=True)

        stalled = test.ROOT / "stalled-download"
        stalled.mkdir()
        fault.update(remaining=1, dropped=0, stall=17)
        output = run("retry-timeout", stalled, download=True)
        assert "SSH -9" in output
        assert (stalled / "payload.bin").read_bytes() == payload
        fault["stall"] = 0
        print("PASS: socket timeout (-9) recovers on a fresh verified session", flush=True)

        failed = test.ROOT / "failed-download"
        failed.mkdir()
        fault.update(remaining=20, dropped=0)
        output = run("retry-exhausted", failed, download=True, success=False)
        assert fault["dropped"] == 4
        assert "retry budget exhausted" in output
        assert not (failed / "payload.bin").exists()
        print("PASS: exhausted retries fail and never promote an incomplete file", flush=True)

        fault.update(remaining=0, deny=True)
        output = run("retry-permission", failed, download=True, success=False)
        assert "SFTP retry" not in output
        fault["deny"] = False
        print("PASS: permission errors do not retry", flush=True)

        sequence = test.ROOT / "sequence"
        sequence.mkdir()
        (sequence / "first.bin").write_bytes(payload)
        (sequence / "later.bin").write_bytes(payload + b"later file")
        (root / "sequence").mkdir()
        fault.update(remaining=1, dropped=0)
        test.config_run("retry-workers", sequence, port=port, protocol="auto",
                        remote_dir="/sequence", settings=SETTINGS + "\nthreads=3")
        assert test.files(sequence) == test.files(root / "sequence")
        assert "*FILES_COPIED=2" in (test.ROOT / "retry-workers.log").read_text()
        print("PASS: multiple worker files complete despite a transfer disconnect", flush=True)

        test.REPORT_FAILURES["/report-recover"] = [503, 429]
        output = run("report-recover")
        bodies = test.REPORT_ATTEMPTS["/report-recover"]
        assert len(bodies) == 3
        assert bodies[0] == bodies[1] == bodies[2]
        assert "Log upload retry 3 of 4" in output
        assert b"--\r\n" == bodies[0][-4:]
        print("PASS: HTTP 503/429 retries send an identical, complete multipart log", flush=True)

        test.REPORT_FAILURES["/report-disconnect"] = [0]
        run("report-disconnect")
        assert len(test.REPORT_ATTEMPTS["/report-disconnect"]) == 2
        print("PASS: lost HTTP connection retries", flush=True)

        test.REPORT_FAILURES["/report-exhausted"] = [503] * 8
        run("report-exhausted", success=False, report_success=False)
        assert len(test.REPORT_ATTEMPTS["/report-exhausted"]) == 4
        assert "*STATUS=OK" in (test.ROOT / "report-exhausted.log").read_text()
        test.REPORT_FAILURES["/report-permanent"] = [403] * 8
        run("report-permanent", success=False, report_success=False)
        assert len(test.REPORT_ATTEMPTS["/report-permanent"]) == 1
        assert "HTTP 403" in (test.ROOT / "report-permanent.log.report.log").read_text()
        print("PASS: exhausted HTTP retries and HTTP 403 produce a failing exit code; log retained", flush=True)

        # Test configured disable and bounds through the real legacy parser.
        fault.update(remaining=20, dropped=0)
        test.config_run("retry-disabled", failed, port=port, protocol="sftp", download=True,
                        success=False, settings="retryattempts=1\nretrydelay=1\nretrymaxdelay=1\nthreads=1")
        assert fault["dropped"] == 1
        fault.update(remaining=1, dropped=0, change_key=test.paramiko.ECDSAKey.generate())
        output = run("retry-changed-key", failed, download=True, success=False)
        assert "SFTP retry 2 of 4" in output
        assert "SFTP retry 3 of 4" not in output
        assert "falling back" not in output
        assert "server host key does not match hostkey" in output
        print("PASS: changed host key on reconnect stops without downgrade", flush=True)
        test.config_run("retry-invalid", source, port=port, protocol="sftp", success=False,
                        expected_status="NOTRUN", settings="retryattempts=101")
        print("PASS: attempts=1 disables retries; out-of-range configuration is rejected", flush=True)
    finally:
        listener.close()
        for transport in transports:
            transport.close()
        receiver.shutdown()
        receiver.server_close()
        print(f"Test data and logs: {test.ROOT}", flush=True)


if __name__ == "__main__":
    main()
