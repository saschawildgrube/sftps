#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <wincrypt.h>
#include <libssh2.h>
#include <libssh2_sftp.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <new>
#include "remote.h"

extern int LOG_printf(const char *, ...);
extern bool g_interrupt;
static int sshInitialization = -1;

// Poll input without a blocking line read: even an unfinished answer must expire.
static bool ReadTrustAnswer(char *answer, size_t capacity)
{
    HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    bool console = GetConsoleMode(input, &mode) != FALSE;
    DWORD type = GetFileType(input);
    ULONGLONG deadline = GetTickCount64() + 20000;
    size_t length = 0;

    while (GetTickCount64() < deadline)
    {
        if (g_interrupt)
        {
            return false;
        }
        char character = 0;
        DWORD count = 0;
        if (console)
        {
            if (WaitForSingleObject(input, 25) != WAIT_OBJECT_0)
            {
                continue;
            }
            INPUT_RECORD record = {};
            if (!ReadConsoleInputA(input, &record, 1, &count))
            {
                return false;
            }
            if (record.EventType != KEY_EVENT)
            {
                continue;
            }
            if (!record.Event.KeyEvent.bKeyDown)
            {
                continue;
            }
            character = record.Event.KeyEvent.uChar.AsciiChar;
            if (!character)
            {
                continue;
            }
            if (character == '\b')
            {
                if (length)
                {
                    --length;
                    fputs("\b \b", stdout);
                    fflush(stdout);
                }
                continue;
            }
            putchar(character);
            fflush(stdout);
        }
        else
        {
            if (type == FILE_TYPE_PIPE)
            {
                DWORD available = 0;
                if (!PeekNamedPipe(input, NULL, 0, NULL, &available, NULL))
                {
                    return false;
                }
                if (!available)
                {
                    Sleep(25);
                    continue;
                }
            }
            else if (type != FILE_TYPE_DISK)
            {
                return false;
            }
            if (!ReadFile(input, &character, 1, &count, NULL))
            {
                return false;
            }
            if (!count)
            {
                return false;
            }
        }

        if (GetTickCount64() >= deadline)
        {
            break;
        }
        if (!character)
        {
            return false;
        }
        if (character == '\r')
        {
            character = '\n';
        }
        if (character == '\n')
        {
            answer[length] = 0;
            return true;
        }
        if (length + 1 >= capacity)
        {
            return false;
        }
        answer[length++] = character;
    }
    LOG_printf("EHost key confirmation timed out after 20 seconds; connection cancelled.");
    return false;
}

struct RemoteSession
{
    netbuf *ftp = NULL;
    SOCKET socket = INVALID_SOCKET;
    LIBSSH2_SESSION *ssh = NULL;
    LIBSSH2_SFTP *sftp = NULL;
    RemoteCallback callback = NULL;
    void *callbackArg = NULL;
    long callbackBytes = 0;
    char response[512] = {};
    RemoteSettings settings = {};
    bool retryable = false;
    bool broken = false;

    ~RemoteSession()
    {
        if (broken)
        {
            if (socket != INVALID_SOCKET)
            {
                shutdown(socket, SD_BOTH);
            }
        }
        if (ftp)
        {
            FtpQuit(ftp);
        }
        if (sftp)
        {
            libssh2_sftp_shutdown(sftp);
        }
        if (ssh)
        {
            libssh2_session_disconnect(ssh, "SFTPS closing connection");
            libssh2_session_free(ssh);
        }
        if (socket != INVALID_SOCKET)
        {
            closesocket(socket);
        }
    }
};

struct SftpHandle
{
    LIBSSH2_SFTP_HANDLE *value;
    ~SftpHandle()
    {
        if (value)
        {
            libssh2_sftp_close_handle(value);
        }
    }
};

struct LocalFile
{
    FILE *value;
    ~LocalFile()
    {
        if (value)
        {
            fclose(value);
        }
    }
};

static int Failure(RemoteSession *session, const char *operation, bool log = true)
{
    char *message = NULL;
    int code = libssh2_session_last_error(session->ssh, &message, NULL, 0);
    session->retryable = false;
    switch (code)
    {
        case LIBSSH2_ERROR_SOCKET_SEND:
        case LIBSSH2_ERROR_SOCKET_RECV:
        case LIBSSH2_ERROR_SOCKET_DISCONNECT:
        case LIBSSH2_ERROR_SOCKET_TIMEOUT:
        case LIBSSH2_ERROR_TIMEOUT:
        case LIBSSH2_ERROR_BAD_SOCKET:
            session->retryable = true;
            session->broken = true;
            // Stop cleanup from waiting again on the same dead connection.
            shutdown(session->socket, SD_BOTH);
            break;
    }
    unsigned long status = 0;
    if (session->sftp)
    {
        status = libssh2_sftp_last_error(session->sftp);
    }
    snprintf(session->response, sizeof(session->response),
        "SFTP %s failed: SSH %d, SFTP status %lu, %.300s", operation,
        code, status, message ? message : "no additional detail");
    if (log)
    {
        LOG_printf("E%s", session->response);
    }
    return 0;
}

static int LocalFailure(RemoteSession *session, const char *message)
{
    session->retryable = false;
    snprintf(session->response, sizeof(session->response), "SFTP: %s", message);
    LOG_printf("E%s", session->response);
    return 0;
}

// The legacy application uses the Windows ANSI code page; SFTP paths are UTF-8.
struct Utf8Path
{
    char value[4096] = {};
    bool valid = false;

    explicit Utf8Path(const char *path)
    {
        wchar_t wide[4096];
        if (MultiByteToWideChar(CP_ACP, MB_ERR_INVALID_CHARS, path, -1, wide, 4096) == 0)
        {
            return;
        }
        valid = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1,
            value, sizeof(value), NULL, NULL) != 0;
    }
};

static bool DecodeFilename(const char *utf8, char *name, int capacity)
{
    wchar_t wide[4096];
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, wide, 4096) == 0)
    {
        return false;
    }
    if (GetACP() == CP_UTF8)
    {
        return WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1,
            name, capacity, NULL, NULL) != 0;
    }
    BOOL replaced = FALSE;
    if (WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, wide, -1,
        name, capacity, NULL, &replaced) == 0)
    {
        return false;
    }
    return replaced == FALSE;
}

void RemoteInit()
{
    WSADATA data;
    int result = WSAStartup(MAKEWORD(2, 2), &data);
    if (result != 0)
    {
        LOG_printf("ENetwork initialization failed: Winsock %d", result);
        return;
    }
    sshInitialization = libssh2_init(0);
}

static SOCKET ConnectSocket(const char *host, int port)
{
    char service[16];
    snprintf(service, sizeof(service), "%d", port);
    addrinfo hints = {};
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_family = AF_UNSPEC;
    addrinfo *addresses = NULL;
    int error = getaddrinfo(host, service, &hints, &addresses);
    if (error != 0)
    {
        LOG_printf("ESFTP DNS lookup for %s failed: Winsock %d", host, error);
        return INVALID_SOCKET;
    }
    SOCKET connected = INVALID_SOCKET;
    for (addrinfo *address = addresses; address; address = address->ai_next)
    {
        SOCKET candidate = socket(address->ai_family, address->ai_socktype, address->ai_protocol);
        if (candidate == INVALID_SOCKET)
        {
            continue;
        }
        u_long nonblocking = 1;
        if (ioctlsocket(candidate, FIONBIO, &nonblocking) != 0)
        {
            closesocket(candidate);
            continue;
        }
        error = 0;
        if (connect(candidate, address->ai_addr, (int)address->ai_addrlen) != 0)
        {
            error = WSAGetLastError();
            if (error == WSAEWOULDBLOCK)
            {
                fd_set writable, failed;
                FD_ZERO(&writable);
                FD_ZERO(&failed);
                FD_SET(candidate, &writable);
                FD_SET(candidate, &failed);
                timeval timeout = {8, 0};
                int selected = select(0, NULL, &writable, &failed, &timeout);
                error = WSAETIMEDOUT;
                if (selected > 0)
                {
                    int length = sizeof(error);
                    if (getsockopt(candidate, SOL_SOCKET, SO_ERROR, (char *)&error, &length) != 0)
                    {
                        error = WSAGetLastError();
                    }
                }
                if (selected < 0)
                {
                    error = WSAGetLastError();
                }
            }
        }
        if (error == 0)
        {
            nonblocking = 0;
            if (ioctlsocket(candidate, FIONBIO, &nonblocking) == 0)
            {
                connected = candidate;
                break;
            }
            error = WSAGetLastError();
        }
        LOG_printf("ESFTP TCP connection to %s:%d failed: Winsock %d", host, port, error);
        closesocket(candidate);
    }
    freeaddrinfo(addresses);
    return connected;
}

static bool VerifySavedHost(RemoteSession *session, const RemoteSettings &settings,
    const char *host, int port, const char *fingerprint)
{
    if (!settings.configFile)
    {
        LocalFailure(session, "first-use trust requires a configuration file; otherwise set hostkey or knownhosts");
        return false;
    }
    char relative[MAX_PATH];
    size_t stemLength = strlen(settings.configFile);
    if (stemLength >= 4)
    {
        if (_stricmp(settings.configFile + stemLength - 4, ".cfg") == 0)
        {
            stemLength -= 4;
        }
    }
    if (stemLength + sizeof(".key") > sizeof(relative))
    {
        LocalFailure(session, "configuration key-file path is too long");
        return false;
    }
    snprintf(relative, sizeof(relative), "%.*s.key", (int)stemLength, settings.configFile);
    char path[MAX_PATH];
    DWORD fullLength = GetFullPathNameA(relative, sizeof(path), path, NULL);
    if (fullLength == 0)
    {
        LocalFailure(session, "cannot resolve configuration key-file path");
        return false;
    }
    if (fullLength >= sizeof(path))
    {
        LocalFailure(session, "configuration key-file path is too long");
        return false;
    }
    // Bind trust to the configured endpoint, not just to a fingerprint.
    char expected[512];
    int expectedLength = snprintf(expected, sizeof(expected),
        "SFTPS-HOSTKEY-1\n%s\n%d\n%s\n", host, port, fingerprint);
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file != INVALID_HANDLE_VALUE)
    {
        char saved[513];
        DWORD read = 0;
        BOOL success = ReadFile(file, saved, sizeof(saved), &read, NULL);
        CloseHandle(file);
        if (success)
        {
            if (read == (DWORD)expectedLength)
            {
                if (memcmp(saved, expected, read) == 0)
                {
                    LOG_printf("ISFTP host key verified against %s", path);
                    return true;
                }
            }
        }
        LocalFailure(session, "saved host key or endpoint does not match, or key file is invalid. No prompt, overwrite or FTP fallback.");
        LOG_printf("ECheck the server identity and key file: %s", path);
        return false;
    }
    if (GetLastError() != ERROR_FILE_NOT_FOUND)
    {
        LocalFailure(session, "cannot read configuration key file; no first-use prompt or FTP fallback");
        return false;
    }

    LOG_printf("KSFTP first connection to %s:%d", host, port);
    LOG_printf("KServer fingerprint: %s", fingerprint);
    LOG_printf("KCheck this fingerprint with your server administrator or an already trusted client.");
    LOG_printf("KType exactly Yes within 20 seconds to trust this server and save its key to %s; anything else cancels:", path);
    fflush(stdout);
    char answer[16] = {};
    if (!ReadTrustAnswer(answer, sizeof(answer)))
    {
        LocalFailure(session, "host key was not accepted (no input); connection cancelled");
        return false;
    }
    answer[strcspn(answer, "\r\n")] = 0;
    if (strcmp(answer, "Yes") != 0)
    {
        LocalFailure(session, "host key was not accepted; connection cancelled");
        return false;
    }
    // Publish a complete file atomically and never replace an existing trust record.
    char directory[MAX_PATH];
    strcpy(directory, path);
    char *separator = strrchr(directory, '\\');
    if (!separator)
    {
        LocalFailure(session, "cannot locate key-file directory");
        return false;
    }
    separator[1] = 0;
    char temporary[MAX_PATH];
    if (!GetTempFileNameA(directory, "sfk", 0, temporary))
    {
        LocalFailure(session, "cannot create key file beside configuration; connection cancelled");
        return false;
    }
    file = CreateFileA(temporary, GENERIC_WRITE, 0, NULL, TRUNCATE_EXISTING,
        FILE_ATTRIBUTE_NORMAL, NULL);
    bool saved = false;
    if (file != INVALID_HANDLE_VALUE)
    {
        DWORD written = 0;
        if (WriteFile(file, expected, expectedLength, &written, NULL))
        {
            if (written == (DWORD)expectedLength)
            {
                saved = FlushFileBuffers(file) != FALSE;
            }
        }
        CloseHandle(file);
    }
    if (saved)
    {
        saved = MoveFileExA(temporary, path, MOVEFILE_WRITE_THROUGH) != FALSE;
    }
    if (!saved)
    {
        DeleteFileA(temporary);
        LocalFailure(session, "cannot save accepted host key (or another process created it). Connection cancelled; rerun to validate the saved file.");
        return false;
    }
    LOG_printf("ISFTP host key accepted by user and saved to %s", path);
    return true;
}

static bool VerifyHost(RemoteSession *session, const RemoteSettings &settings, const char *host, int port)
{
    const char *hash = libssh2_hostkey_hash(session->ssh, LIBSSH2_HOSTKEY_HASH_SHA256);
    if (!hash)
    {
        LocalFailure(session, "cannot calculate server host-key fingerprint");
        return false;
    }
    char encoded[64] = {};
    DWORD capacity = sizeof(encoded);
    if (!CryptBinaryToStringA((const BYTE *)hash, 32, CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, encoded, &capacity))
    {
        LocalFailure(session, "cannot encode server host-key fingerprint");
        return false;
    }
    encoded[strcspn(encoded, "=")] = 0;
    char fingerprint[80];
    snprintf(fingerprint, sizeof(fingerprint), "SHA256:%s", encoded);
    LOG_printf("ISFTP server host key: %s", fingerprint);
    if (settings.hostKey)
    {
        if (strcmp(settings.hostKey, fingerprint) == 0)
        {
            return true;
        }
        LocalFailure(session, "server host key does not match hostkey; FTP fallback is prohibited");
        return false;
    }

    const char *knownHosts = settings.knownHosts;
    if (!knownHosts)
    {
        return VerifySavedHost(session, settings, host, port, fingerprint);
    }
    LIBSSH2_KNOWNHOSTS *hosts = libssh2_knownhost_init(session->ssh);
    bool verified = false;
    if (hosts)
    {
        if (libssh2_knownhost_readfile(hosts, knownHosts, LIBSSH2_KNOWNHOST_FILE_OPENSSH) >= 0)
        {
            size_t keyLength = 0;
            int keyType = 0;
            const char *key = libssh2_session_hostkey(session->ssh, &keyLength, &keyType);
            int mask = LIBSSH2_KNOWNHOST_TYPE_PLAIN | LIBSSH2_KNOWNHOST_KEYENC_RAW;
            switch (keyType)
            {
                case LIBSSH2_HOSTKEY_TYPE_RSA: mask |= LIBSSH2_KNOWNHOST_KEY_SSHRSA; break;
                case LIBSSH2_HOSTKEY_TYPE_ECDSA_256: mask |= LIBSSH2_KNOWNHOST_KEY_ECDSA_256; break;
                case LIBSSH2_HOSTKEY_TYPE_ECDSA_384: mask |= LIBSSH2_KNOWNHOST_KEY_ECDSA_384; break;
                case LIBSSH2_HOSTKEY_TYPE_ECDSA_521: mask |= LIBSSH2_KNOWNHOST_KEY_ECDSA_521; break;
            }
            if (key)
            {
                verified = libssh2_knownhost_checkp(hosts, host, port, key, keyLength, mask, NULL) == LIBSSH2_KNOWNHOST_CHECK_MATCH;
            }
        }
        libssh2_knownhost_free(hosts);
    }
    if (!verified)
    {
        LocalFailure(session, "host key is unknown or changed. Verify its SHA256 fingerprint independently, then set hostkey=SHA256:... or knownhosts=<OpenSSH file>. No FTP fallback.");
    }
    return verified;
}

static bool StartSftp(RemoteSession *session)
{
    LOG_printf("ISFTP authentication succeeded; starting subsystem (5 second limit)");
    libssh2_session_set_blocking(session->ssh, 0);
    ULONGLONG started = GetTickCount64();
    char previous[256] = {};
    bool succeeded = false;
    while (!g_interrupt)
    {
        session->sftp = libssh2_sftp_init(session->ssh);
        if (session->sftp)
        {
            succeeded = true;
            break;
        }
        char *message = NULL;
        int code = libssh2_session_last_error(session->ssh, &message, NULL, 0);
        if (code != LIBSSH2_ERROR_EAGAIN)
        {
            Failure(session, "starting SFTP subsystem");
            break;
        }
        const char *stage = message ? message : "waiting for server";
        if (strcmp(previous, stage) != 0)
        {
            snprintf(previous, sizeof(previous), "%.255s", stage);
            LOG_printf("ISFTP startup: %s", previous);
        }
        if (GetTickCount64() - started >= 5000)
        {
            char detail[384];
            snprintf(detail, sizeof(detail), "subsystem startup timed out after 5 seconds: %s", previous);
            LocalFailure(session, detail);
            session->retryable = true;
            break;
        }
        int directions = libssh2_session_block_directions(session->ssh);
        fd_set readable, writable;
        FD_ZERO(&readable);
        FD_ZERO(&writable);
        if (directions & LIBSSH2_SESSION_BLOCK_INBOUND)
        {
            FD_SET(session->socket, &readable);
        }
        if (directions & LIBSSH2_SESSION_BLOCK_OUTBOUND)
        {
            FD_SET(session->socket, &writable);
        }
        if (!directions)
        {
            FD_SET(session->socket, &readable);
        }
        timeval interval = {1, 0};
        if (select(0, &readable, &writable, NULL, &interval) == SOCKET_ERROR)
        {
            char detail[128];
            snprintf(detail, sizeof(detail), "socket wait during subsystem startup failed: Winsock %d", WSAGetLastError());
            LocalFailure(session, detail);
            break;
        }
    }
    if (g_interrupt)
    {
        LocalFailure(session, "subsystem startup interrupted");
    }
    libssh2_session_set_blocking(session->ssh, 1);
    return succeeded;
}

// 1 = connected, 0 = endpoint/auth/subsystem failure (auto may use FTP), -1 = stop.
static int ConnectSftp(RemoteSession *session, const RemoteSettings &settings, const char *host)
{
    if (sshInitialization != 0)
    {
        LocalFailure(session, "SSH library initialization failed");
        return -1;
    }
    int port = settings.sftpPort ? (int)settings.sftpPort : 22;
    LOG_printf("ITrying SFTP %s:%d", host, port);
    session->socket = ConnectSocket(host, port);
    if (session->socket == INVALID_SOCKET)
    {
        session->retryable = true;
        return 0;
    }
    session->ssh = libssh2_session_init();
    if (!session->ssh)
    {
        LocalFailure(session, "cannot allocate SSH session");
        return -1;
    }
    libssh2_session_set_blocking(session->ssh, 1);
    libssh2_session_set_timeout(session->ssh, 15000);
    // Restrict negotiation to established modern algorithms supported by WinCNG.
    libssh2_session_method_pref(session->ssh, LIBSSH2_METHOD_KEX,
        "ecdh-sha2-nistp256,ecdh-sha2-nistp384,ecdh-sha2-nistp521,diffie-hellman-group16-sha512,diffie-hellman-group14-sha256");
    libssh2_session_method_pref(session->ssh, LIBSSH2_METHOD_HOSTKEY,
        "ecdsa-sha2-nistp256,ecdsa-sha2-nistp384,ecdsa-sha2-nistp521,rsa-sha2-512,rsa-sha2-256");
    libssh2_session_method_pref(session->ssh, LIBSSH2_METHOD_CRYPT_CS, "aes256-ctr,aes192-ctr,aes128-ctr");
    libssh2_session_method_pref(session->ssh, LIBSSH2_METHOD_CRYPT_SC, "aes256-ctr,aes192-ctr,aes128-ctr");
    libssh2_session_method_pref(session->ssh, LIBSSH2_METHOD_MAC_CS, "hmac-sha2-256,hmac-sha2-512");
    libssh2_session_method_pref(session->ssh, LIBSSH2_METHOD_MAC_SC, "hmac-sha2-256,hmac-sha2-512");
    if (libssh2_session_handshake(session->ssh, session->socket) != 0)
    {
        Failure(session, "SSH handshake (no FTP downgrade)");
        return -1;
    }
    if (!VerifyHost(session, settings, host, port))
    {
        return -1;
    }
    const char *user = settings.user ? settings.user : "";
    int authenticated;
    if (settings.privateKey)
    {
        authenticated = libssh2_userauth_publickey_fromfile(session->ssh, user, NULL,
            settings.privateKey, settings.keyPassphrase);
    }
    else
    {
        authenticated = libssh2_userauth_password(session->ssh, user, settings.password ? settings.password : "");
    }
    if (authenticated != 0)
    {
        Failure(session, "authentication");
        return g_interrupt ? -1 : 0;
    }
    if (!StartSftp(session))
    {
        return g_interrupt ? -1 : 0;
    }
    LOG_printf("ISFTP connected to %s:%d (encrypted, host key verified)", host, port);
    return 1;
}

int RemoteConnect(const RemoteSettings &settings, RemoteSession **output)
{
    *output = NULL;
    if (!settings.host)
    {
        return 0;
    }
    char host[256];
    if (strlen(settings.host) >= sizeof(host))
    {
        LOG_printf("ERemote hostname is too long");
        return 0;
    }
    strcpy(host, settings.host);
    long ftpPort = settings.ftpPort ? settings.ftpPort : 21;
    char *colon = strchr(host, ':');
    if (colon)
    {
        char *end = NULL;
        ftpPort = strtol(colon + 1, &end, 10);
        if (*end != 0)
        {
            LOG_printf("EUse a hostname and numeric FTP port (host:port); URL schemes are not supported");
            return 0;
        }
        *colon = 0;
    }
    if (ftpPort < 1)
    {
        return 0;
    }
    if (ftpPort > 65535)
    {
        return 0;
    }
    if (settings.sftpPort < 0)
    {
        return 0;
    }
    if (settings.sftpPort > 65535)
    {
        return 0;
    }
    RemoteSession *session = new (std::nothrow) RemoteSession;
    if (!session)
    {
        return 0;
    }
    session->settings = settings;
    if (settings.protocol != RemoteFtp)
    {
        int result = ConnectSftp(session, settings, host);
        if (result == 1)
        {
            *output = session;
            return 1;
        }
        if (result < 0)
        {
            delete session;
            return 0;
        }
        if (settings.protocol != RemoteAuto)
        {
            delete session;
            return 0;
        }
        if (g_interrupt)
        {
            delete session;
            return 0;
        }
        LOG_printf("ESFTP connection, authentication or subsystem failed; falling back to plain FTP. FTP sends credentials and files unencrypted. Set protocol=sftp to disable fallback.");
        // Release the unsuccessful SSH session before opening an FTP session.
        // Do not wait for a stalled server to acknowledge SSH cleanup.
        if (session->socket != INVALID_SOCKET)
        {
            shutdown(session->socket, SD_BOTH);
        }
        delete session;
        session = new (std::nothrow) RemoteSession;
        if (!session)
        {
            return 0;
        }
    }
    char endpoint[280];
    snprintf(endpoint, sizeof(endpoint), "%s:%ld", host, ftpPort);
    for (int attempt = 1; attempt <= 3; ++attempt)
    {
        if (FtpConnect(endpoint, &session->ftp))
        {
            if (FtpLogin(settings.user, settings.password, session->ftp))
            {
                LOG_printf("IFTP connected to %s", endpoint);
                *output = session;
                return 1;
            }
            LOG_printf("EFTP login failed: %s", FtpLastResponse(session->ftp));
            break;
        }
        if (attempt < 3)
        {
            LOG_printf("IFTP connection attempt %d of 3 failed; retrying in 5 seconds.", attempt);
            Sleep(5000);
        }
    }
    delete session;
    return 0;
}

long RemoteSelectedProtocol(RemoteSession *session)
{
    return session->sftp ? RemoteSftp : RemoteFtp;
}

void RemoteQuit(RemoteSession *session)
{
    delete session;
}

char *RemoteLastResponse(RemoteSession *session)
{
    if (session->ftp)
    {
        return FtpLastResponse(session->ftp);
    }
    return session->response;
}

static int FtpProgress(netbuf *, __int64 transferred, void *argument)
{
    RemoteSession *session = (RemoteSession *)argument;
    if (session->callback)
    {
        return session->callback(session, transferred, session->callbackArg);
    }
    return 1;
}

int RemoteOptions(int option, long value, RemoteSession *session)
{
    switch (option)
    {
        case FTPLIB_CALLBACK: session->callback = (RemoteCallback)value; break;
        case FTPLIB_CALLBACKARG: session->callbackArg = (void *)value; break;
        case FTPLIB_CALLBACKBYTES: session->callbackBytes = value; break;
    }
    if (session->ftp)
    {
        if (option == FTPLIB_CALLBACK)
        {
            FtpOptions(FTPLIB_CALLBACKARG, (long)session, session->ftp);
            return FtpOptions(option, (long)FtpProgress, session->ftp);
        }
        if (option == FTPLIB_CALLBACKARG)
        {
            return FtpOptions(option, (long)session, session->ftp);
        }
        return FtpOptions(option, value, session->ftp);
    }
    return 1;
}

int RemoteChdir(const char *path, RemoteSession *session)
{
    if (session->ftp)
    {
        return FtpChdir(path, session->ftp);
    }
    // The synchronizer passes absolute remote paths; SFTP has no CWD command.
    Utf8Path encoded(path);
    if (!encoded.valid)
    {
        return LocalFailure(session, "root path cannot be encoded as UTF-8");
    }
    LIBSSH2_SFTP_ATTRIBUTES attributes = {};
    if (libssh2_sftp_stat(session->sftp, encoded.value, &attributes) != 0)
    {
        return Failure(session, "stat root directory");
    }
    if (!LIBSSH2_SFTP_S_ISDIR(attributes.permissions))
    {
        return LocalFailure(session, "remote root is not a directory");
    }
    return 1;
}

int RemoteDir(DirCallbackProc callback, const char *path, RemoteSession *session, void *param)
{
    if (session->ftp)
    {
        int result = FtpDir(callback, path, session->ftp, param);
        if (!result)
        {
            LOG_printf("EFTP directory listing failed: %s", FtpLastResponse(session->ftp));
        }
        return result;
    }
    Utf8Path encoded(path);
    if (!encoded.valid)
    {
        return LocalFailure(session, "directory path cannot be encoded as UTF-8");
    }
    SftpHandle directory = {libssh2_sftp_opendir(session->sftp, encoded.value)};
    if (!directory.value)
    {
        return Failure(session, "open directory");
    }
    for (;;)
    {
        char name[4096];
        LIBSSH2_SFTP_ATTRIBUTES attributes = {};
        int length = libssh2_sftp_readdir(directory.value, name, sizeof(name) - 1, &attributes);
        if (length < 0)
        {
            return Failure(session, "read directory");
        }
        if (length == 0)
        {
            return 1;
        }
        name[length] = 0;
        if (strcmp(name, ".") == 0)
        {
            continue;
        }
        if (strcmp(name, "..") == 0)
        {
            continue;
        }
        if (!(attributes.flags & LIBSSH2_SFTP_ATTR_PERMISSIONS))
        {
            return LocalFailure(session, "directory entry lacks file type metadata");
        }
        // Match local enumeration: do not traverse symlinks or special files.
        bool isDirectory = LIBSSH2_SFTP_S_ISDIR(attributes.permissions);
        if (!isDirectory)
        {
            if (!LIBSSH2_SFTP_S_ISREG(attributes.permissions))
            {
                continue;
            }
        }
        if (!(attributes.flags & LIBSSH2_SFTP_ATTR_ACMODTIME))
        {
            return LocalFailure(session, "directory entry lacks modification time");
        }
        if (!(attributes.flags & LIBSSH2_SFTP_ATTR_SIZE))
        {
            return LocalFailure(session, "directory entry lacks size");
        }
        FileDesc entry = {};
        entry.param = param;
        entry.isDir = isDirectory;
        entry.size = attributes.filesize;
        if (!DecodeFilename(name, entry.filename, sizeof(entry.filename)))
        {
            return LocalFailure(session, "remote filename cannot fit the Windows ANSI code page or legacy filename limit");
        }
        __time64_t timestamp = attributes.mtime;
        tm utc = {};
        if (_gmtime64_s(&utc, &timestamp) != 0)
        {
            return LocalFailure(session, "invalid remote timestamp");
        }
        entry.modifTime.year = (unsigned char)utc.tm_year;
        entry.modifTime.month = (unsigned char)(utc.tm_mon + 1);
        entry.modifTime.day = (unsigned char)utc.tm_mday;
        entry.modifTime.hour = (unsigned char)utc.tm_hour;
        entry.modifTime.minute = (unsigned char)utc.tm_min;
        entry.modifTime.second = (unsigned char)utc.tm_sec;
        callback(&entry);
        if (g_interrupt)
        {
            return LocalFailure(session, "directory listing interrupted");
        }
    }
}

static int Transfer(const char *local, const char *remote, bool upload, RemoteSession *session)
{
    Utf8Path encoded(remote);
    if (!encoded.valid)
    {
        return LocalFailure(session, "transfer path cannot be encoded as UTF-8");
    }
    LocalFile file = {fopen(local, upload ? "rb" : "wb")};
    if (!file.value)
    {
        return LocalFailure(session, "cannot open local transfer file");
    }
    unsigned long flags = upload ? LIBSSH2_FXF_WRITE | LIBSSH2_FXF_CREAT | LIBSSH2_FXF_TRUNC : LIBSSH2_FXF_READ;
    SftpHandle handle = {libssh2_sftp_open(session->sftp, encoded.value, flags, 0644)};
    if (!handle.value)
    {
        return Failure(session, "open remote transfer file");
    }
    char buffer[32768];
    __int64 transferred = 0;
    __int64 reported = 0;
    for (;;)
    {
        if (g_interrupt)
        {
            return LocalFailure(session, "transfer interrupted");
        }
        size_t count;
        if (upload)
        {
            count = fread(buffer, 1, sizeof(buffer), file.value);
            if (ferror(file.value))
            {
                return LocalFailure(session, "local read failed");
            }
            size_t sent = 0;
            while (sent < count)
            {
                ssize_t result = libssh2_sftp_write(handle.value, buffer + sent, count - sent);
                if (result <= 0)
                {
                    return Failure(session, "write file");
                }
                sent += result;
            }
        }
        else
        {
            ssize_t result = libssh2_sftp_read(handle.value, buffer, sizeof(buffer));
            if (result < 0)
            {
                return Failure(session, "read file");
            }
            count = result;
            if (fwrite(buffer, 1, count, file.value) != count)
            {
                return LocalFailure(session, "local write failed");
            }
        }
        if (count == 0)
        {
            break;
        }
        transferred += count;
        if (session->callback)
        {
            if (transferred - reported >= session->callbackBytes)
            {
                if (!session->callback(session, transferred, session->callbackArg))
                {
                    return LocalFailure(session, "transfer cancelled by callback");
                }
                reported = transferred;
            }
        }
    }
    int closed = libssh2_sftp_close_handle(handle.value);
    handle.value = NULL;
    if (closed != 0)
    {
        return Failure(session, "close remote file");
    }
    int localClosed = fclose(file.value);
    file.value = NULL;
    if (localClosed != 0)
    {
        return LocalFailure(session, "close local file failed");
    }
    return 1;
}

static bool ReconnectSftp(RemoteSession *session)
{
    RemoteSession replacement;
    replacement.settings = session->settings;
    char host[256];
    snprintf(host, sizeof(host), "%s", session->settings.host);
    char *colon = strchr(host, ':');
    if (colon)
    {
        *colon = 0;
    }
    // Reverify trust and authenticate every new session; never fall back to FTP.
    if (ConnectSftp(&replacement, session->settings, host) != 1)
    {
        session->retryable = replacement.retryable;
        snprintf(session->response, sizeof(session->response), "%s",
            replacement.response[0] ? replacement.response : "SFTP reconnect failed: endpoint unavailable");
        replacement.broken = true;
        return false;
    }
    // Keep the session address and callbacks stable for the worker using it.
    SOCKET oldSocket = session->socket;
    LIBSSH2_SESSION *oldSsh = session->ssh;
    LIBSSH2_SFTP *oldSftp = session->sftp;
    session->socket = replacement.socket;
    session->ssh = replacement.ssh;
    session->sftp = replacement.sftp;
    replacement.socket = oldSocket;
    replacement.ssh = oldSsh;
    replacement.sftp = oldSftp;
    replacement.broken = true;
    session->broken = false;
    session->retryable = false;
    session->response[0] = 0;
    return true;
}

static int TransferWithRetry(const char *local, const char *remote, bool upload, RemoteSession *session)
{
    const RetryPolicy &policy = session->settings.retry;
    for (long attempt = 1; attempt <= policy.attempts; ++attempt)
    {
        if (g_interrupt)
        {
            return LocalFailure(session, "transfer interrupted");
        }
        if (attempt > 1)
        {
            long delay = RetryDelay(policy, attempt - 1);
            LOG_printf("ISFTP retry %ld of %ld for %s in %ld seconds (restart from byte zero)",
                attempt, policy.attempts, remote, delay);
            if (!RetryWait(delay))
            {
                return LocalFailure(session, "transfer interrupted during retry delay");
            }
        }
        bool connected = true;
        if (session->broken)
        {
            // A permanent reconnect failure (e.g. changed host key) remains terminal.
            if (!session->retryable)
            {
                return 0;
            }
            connected = ReconnectSftp(session);
        }
        if (connected)
        {
            if (Transfer(local, remote, upload, session))
            {
                return 1;
            }
        }
        if (!session->retryable)
        {
            return 0;
        }
    }
    LOG_printf("ESFTP retry budget exhausted for %s: %s", remote, session->response);
    return 0;
}

int RemoteGet(const char *local, const char *remote, char mode, RemoteSession *session)
{
    if (session->ftp)
    {
        return FtpGet(local, remote, mode, session->ftp);
    }
    return TransferWithRetry(local, remote, false, session);
}

int RemotePut(const char *local, const char *remote, char mode, RemoteSession *session)
{
    if (session->ftp)
    {
        return FtpPut(local, remote, mode, session->ftp);
    }
    return TransferWithRetry(local, remote, true, session);
}

int RemoteMkdir(const char *path, RemoteSession *session)
{
    if (session->ftp)
    {
        return FtpMkdir(path, session->ftp);
    }
    Utf8Path encoded(path);
    if (!encoded.valid)
    {
        return LocalFailure(session, "directory path cannot be encoded as UTF-8");
    }
    return libssh2_sftp_mkdir(session->sftp, encoded.value, 0755) == 0 ? 1 : Failure(session, "mkdir");
}

int RemoteRmdir(const char *path, RemoteSession *session)
{
    if (session->ftp)
    {
        return FtpRmdir(path, session->ftp);
    }
    Utf8Path encoded(path);
    if (!encoded.valid)
    {
        return LocalFailure(session, "directory path cannot be encoded as UTF-8");
    }
    return libssh2_sftp_rmdir(session->sftp, encoded.value) == 0 ? 1 : Failure(session, "rmdir");
}

int RemoteDelete(const char *path, RemoteSession *session)
{
    if (session->ftp)
    {
        return FtpDelete(path, session->ftp);
    }
    Utf8Path encoded(path);
    if (!encoded.valid)
    {
        return LocalFailure(session, "file path cannot be encoded as UTF-8");
    }
    if (libssh2_sftp_unlink(session->sftp, encoded.value) == 0)
    {
        return 1;
    }
    // Upload replacement deliberately removes a destination that may not exist.
    return Failure(session, "delete", libssh2_sftp_last_error(session->sftp) != LIBSSH2_FX_NO_SUCH_FILE);
}

int RemoteRename(const char *source, const char *target, RemoteSession *session)
{
    if (session->ftp)
    {
        return FtpRename(source, target, session->ftp);
    }
    Utf8Path from(source);
    Utf8Path to(target);
    if (!from.valid)
    {
        return LocalFailure(session, "rename source cannot be encoded as UTF-8");
    }
    if (!to.valid)
    {
        return LocalFailure(session, "rename target cannot be encoded as UTF-8");
    }
    return libssh2_sftp_rename(session->sftp, from.value, to.value) == 0 ? 1 : Failure(session, "rename");
}

int RemoteModDate(const char *path, char *date, int capacity, RemoteSession *session)
{
    if (session->ftp)
    {
        return FtpModDate(path, date, capacity, session->ftp);
    }
    Utf8Path encoded(path);
    if (!encoded.valid)
    {
        return LocalFailure(session, "file path cannot be encoded as UTF-8");
    }
    LIBSSH2_SFTP_ATTRIBUTES attributes = {};
    if (libssh2_sftp_stat(session->sftp, encoded.value, &attributes) != 0)
    {
        return Failure(session, "stat modification time");
    }
    if (!(attributes.flags & LIBSSH2_SFTP_ATTR_ACMODTIME))
    {
        return LocalFailure(session, "server did not return modification time");
    }
    __time64_t timestamp = attributes.mtime;
    tm utc = {};
    if (_gmtime64_s(&utc, &timestamp) != 0)
    {
        return LocalFailure(session, "invalid remote modification time");
    }
    return strftime(date, capacity, "%Y%m%d%H%M%S", &utc) != 0;
}
