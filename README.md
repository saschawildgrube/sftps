# SFTPS 4.0.0

Self-contained Win32 console build of Savvy FTP Synchronizer, migrated from
Visual C++ 6. Version 4.0 defaults to native SSH/SFTP using libssh2 and Windows CNG.
It requires Windows 10 or later. No WinSCP installation or additional runtime
DLLs are needed. Everything under `../_legacy` remains an unchanged reference.

## SFTP by default, optional FTP fallback

Remote configurations default to `protocol=sftp`, with no FTP fallback.
Set `protocol=ftp` to enforce FTP, or explicitly set `protocol=auto` for:

1. Try SFTP on TCP port 22, verifying the server host key before authentication.
2. If the SFTP TCP endpoint is unavailable, authentication fails, or the SFTP subsystem
   fails to start (including timeout), try plain FTP with the existing
   credentials, retaining three FTP connection attempts.
3. Stop on SSH handshake or host-key failures.
   These failures never trigger a plaintext downgrade.
4. Once connected, worker connections use the selected protocol. Transfer
   failures do not switch protocols partway through synchronization.

FTP sends credentials and files unencrypted. Use `protocol=sftp` to prohibit
fallback, or `protocol=ftp` to retain FTP-only behavior. FTPS is not supported.
A reachable SSH endpoint with incompatible algorithms stops rather than
falling back; consult the logged handshake error.

Authentication rejection and explicit subsystem errors trigger immediate FTP
fallback in auto mode. A silent subsystem has a 5-second startup deadline.
Failed SSH connections are shut down before cleanup to avoid waiting for a
stalled server before opening FTP.

Existing configuration files need no new settings. `protocol`, `sftpport` and
`hostkey` are optional; the defaults are SFTP-only and SFTP port 22.
Run `sftps.exe -config=update.cfg` as before.

When no explicit `hostkey` or `knownhosts` setting is present:

- If `update.key` exists, validate the host, SFTP port and fingerprint
  against it before sending credentials. A mismatch or invalid/unreadable file
  stops without prompting, overwriting the file, or falling back to FTP.
- If it does not exist, display the endpoint and SHA256 fingerprint and ask
  for the exact response `Yes`. Compare it with an administrator or already
  trusted client. Enter `Yes` within 20 seconds. Timeout, `No`, lowercase `yes`,
  an empty answer or end-of-input cancels without authentication or FTP fallback.
- After `Yes`, atomically create `update.key` beside `update.cfg`, then
  continue connecting. Later runs and worker sessions reuse the saved trust.
  The file contains the endpoint and fingerprint, never passwords or private
  keys. Failure to save it cancels the connection. An existing file is never
  overwritten, even if another process creates it during the prompt.

This is interactive trust on first use: the user decides whether to trust the
first fingerprint. Unattended runs should first have an accepted `.key` file
or an explicitly configured trusted key. Keep the `.key` file with its config
when moving a job. Command-line-only use without a config file needs `hostkey`
or `knownhosts` because it has no configuration filename for saved trust.

An optional `hostkey="SHA256:..."` is always checked and takes precedence over
both saved trust and `knownhosts`. Alternatively, an explicitly configured
`knownhosts="C:/path/to/known_hosts"` uses OpenSSH verification and fails closed
on missing/unknown/changed keys. The implicit USERPROFILE known_hosts lookup
from the earlier build is replaced by the per-configuration `.key` file.

Use the SHA256 fingerprint of the **RSA or ECDSA key used by this build**;
an Ed25519 fingerprint from WinSCP is a different key and will not match.

| Remote setting | Meaning |
| --- | --- |
| `ftpserver` | Existing hostname; no `sftp://` or `ftp://` prefix |
| `protocol` | `sftp` (default), `auto` (allows FTP fallback), or `ftp` (FTP only) |
| `port` | FTP port, default 21; legacy `hostname:port` overrides this |
| `sftpport` | Separate SFTP port, default 22 |
| `user`, `password` | Existing login, also used for SFTP password authentication |
| `hostkey` | Quoted `SHA256:...` fingerprint, without trailing `=` padding |
| `knownhosts` | Optional OpenSSH host-key file |
| `privatekey` | Optional RSA/ECDSA private key file instead of password auth |
| `keypassphrase` | Optional private-key passphrase; never logged |
| `rootdir` | Absolute remote directory; SSH and FTP may expose different roots |

Password and RSA PEM key-file authentication (including encrypted PEM) have
been integration-tested. Interactive MFA, SSH agents and PuTTY `.ppk` files
are not supported. The Windows CNG backend supports RSA and ECDSA host keys,
not Ed25519. SSH negotiation uses SHA-2, ECDH/DH and AES-CTR algorithms supported
by this backend; obsolete algorithm negotiation is not enabled as a fallback.

Uploads, downloads, listings, modification times, directory creation/removal,
file deletion, temporary-file renaming, progress callbacks and worker sessions
all use the selected transport. Failed synchronizations now return a nonzero
process exit code, including legacy FTP listing failures. SFTP paths are converted between UTF-8 and the
legacy application's Windows ANSI code page. A remote name that cannot be
represented, or exceeds the legacy 256-byte filename limit, causes listing to
fail instead of silently substituting characters. Symlinks and special files
are skipped. FTP retains its existing filename handling.

When webservice reporting is configured (`logurl`, `logfile`, `logpostparam`),
successful and failed runs both send the completed result log. Connection,
authentication, host-key and trust-timeout failures include an error status and
the final statistics before upload; they retain a nonzero process exit code.

## Build

Install Visual Studio Build Tools with MSVC x86/x64, C++ MFC/ATL and a Windows
SDK, then run:

```powershell
.\build.cmd
.\build.cmd Debug
```

Outputs are `build/Release/sftps.exe` and `build/Debug/sftps.exe`. The project
selects the installed default toolset and SDK. It uses C++17, C17, MBCS strings,
static MFC, static C/C++ runtime and static libssh2. No package manager, CMake
or network download is needed for normal builds; libssh2 sources are vendored.
Only Win32 is supported because the legacy parser stores pointers in `long`.
Compiler debug information is embedded in objects to avoid compiler PDB locks.

For cloud-drive output locks, pass `/p:SftpsBuildRoot=C:/path/to/build` when
invoking MSBuild. This relocates both intermediate and final outputs for the
application and libssh2.

## Tests

```powershell
.\test.cmd
.\tests\connection-diagnostics.ps1
# Optional integration test dependencies, in a Python virtual environment:
python -m pip install paramiko pyftpdlib
python tests/sftp-integration.py build/Release/sftps.exe
```

Core tests cover lists, SDXF serialization (including a size greater than
4 GiB), and zlib round trips. Connection diagnostics test FTP refusal,
server rejection, an SSH greeting on the FTP port and closure without a
greeting, checking both console and log files.

The integration suite creates isolated localhost SFTP and FTP servers, fresh
keys, credentials and temporary directories. A local HTTP receiver on port 80
(which must be available) verifies that each successful and failed run uploads
its complete result log exactly once. It verifies SFTP-first upload,
download, nested directories, empty and multi-megabyte files, accented names,
overwrites/renames/deletions, known_hosts and pin verification, rejected keys
before authentication, authentication fallback and credentials rejected by both protocols, RSA private keys,
encrypted keys, FTP fallback and explicit protocol modes. First-use tests cover
unchanged configs, exact acceptance, refusal/EOF and 20-second timeout before authentication, saved-key
reuse, changed server keys, corrupt files and explicit hostkey precedence. It never uses an
existing user configuration or contacts a real server. Temporary logs are kept
for inspection. Python and its dependencies are test tools only, not runtime
requirements.

## Sources and licenses

| Directory | Source |
| --- | --- |
| `src` | `_legacy/SFTPS.2/src`, with Win32 modernization and transport adapter |
| `vendor/btools` | `_legacy/BTools` |
| `vendor/sdxf` | `_legacy/SDXF/export_sdxf/SDXF` |
| `vendor/zlib` | `_legacy/SDXF/export_sdxf/zlib` |
| `vendor/libssh2-1.11.1` | Official libssh2 1.11.1 release, BSD-3-Clause |

`source-origins.json` records the original legacy source hashes.
`third-party-sources.json` records the libssh2 release URL and archive hash.
Existing copyright/license notices are retained, and libssh2's license is
included with the executable package. Legacy SDXF/zlib components have not
been upgraded. The new adapter does not change the cryptographic library's
implementation.

## Validation

SFTP subsystem startup allows up to 5 seconds after authentication and logs
the pending initialization stage (channel, subsystem request, or SFTP version
reply). A startup failure or timeout triggers FTP fallback in auto mode. This makes server
startup delays distinguishable from host-key and authentication failures.
Local integration tests include a 2-second subsystem delay, a rejected
subsystem request, and a startup timeout, including actual FTP transfers after
fallback and SFTP-only behavior.

Release Win32 build and localhost SFTP/FTP integration tests pass with Visual
Studio Build Tools 2026. A pre-existing warning remains in the HTTP report
reader's conversion of file length to `int`. Corporate-network interoperability
still needs a run on the affected laptop with its verified server host key.

Debug builds have not been verified in this change.

