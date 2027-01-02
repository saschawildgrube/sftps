/* doc----------------------------------------------------------------
*.Project:   Shared Tables
*.Program:   log_send.php
*.PrType:    program
*.Title:     Realize a popup for the info button
*.Version:   1.1
*.Author:    Max Wildgrube
*.Copyright:
*.Language:  PHP5
*.Created:   2014-05-03
*
*.Changes:
: yyyy-mm-dd ### description
: ---------- --- -------------------------------------------------------------------------------------------
: 2015-12-14 #83.2 line break after success terminated message
*-----------------------------------------------------------------------------------------------------------
*/

#include <windows.h>
#include <winhttp.h>
#include <cstdio>
#include <cstring>
#include <cstdarg>
#include <new>
#include "report.h"

#pragma comment(lib, "winhttp.lib")

// The result log is already finalized. Keep delivery diagnostics separately so
// every retry can send the same completed result, even if an acknowledgement is lost.
struct ReportLog
{
    FILE *file = NULL;

    explicit ReportLog(const char *logfile)
    {
        char path[4096];
        int length = snprintf(path, sizeof(path), "%s.report.log", logfile);
        if (length > 0)
        {
            if (length < sizeof(path))
            {
                file = fopen(path, "ab");
            }
        }
    }

    ~ReportLog()
    {
        if (file)
        {
            fclose(file);
        }
    }

    void Print(const char *format, ...)
    {
        char line[1024];
        va_list args;
        va_start(args, format);
        vsnprintf(line, sizeof(line), format, args);
        va_end(args);
        printf("%s", line);
        if (file)
        {
            SYSTEMTIME now;
            GetLocalTime(&now);
            fprintf(file, "%04u-%02u-%02u %02u:%02u:%02u %s", now.wYear,
                now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond, line);
            fflush(file);
        }
    }
};

struct HttpHandle
{
    HINTERNET value;
    ~HttpHandle()
    {
        if (value)
        {
            WinHttpCloseHandle(value);
        }
    }
};

static bool RetryHttpError(DWORD error)
{
    switch (error)
    {
        case ERROR_WINHTTP_TIMEOUT:
        case ERROR_WINHTTP_NAME_NOT_RESOLVED:
        case ERROR_WINHTTP_CANNOT_CONNECT:
        case ERROR_WINHTTP_CONNECTION_ERROR:
        case ERROR_WINHTTP_RESEND_REQUEST:
        case ERROR_WINHTTP_INVALID_SERVER_RESPONSE:
            return true;
        default:
            return false;
    }
}

static bool RetryHttpStatus(DWORD status)
{
    switch (status)
    {
        case 408:
        case 429:
        case 500:
        case 502:
        case 503:
        case 504:
            return true;
        default:
            return false;
    }
}

bool report(char *url, char *logfile, char *logparam, const RetryPolicy &policy)
{
    if (!url)
    {
        return false;
    }
    if (!logfile)
    {
        return false;
    }
    ReportLog log(logfile);
    log.Print("Starting result log upload.\n");
    if (!logparam)
    {
        log.Print("Log upload requires logpostparam.\n");
        return false;
    }
    if (strpbrk(logparam, "\r\n\""))
    {
        log.Print("Invalid logpostparam.\n");
        return false;
    }
    wchar_t wideUrl[4096];
    if (!MultiByteToWideChar(CP_ACP, 0, url, -1, wideUrl, 4096))
    {
        return false;
    }
    wchar_t host[256];
    wchar_t path[4096];
    URL_COMPONENTS parts = {};
    parts.dwStructSize = sizeof(parts);
    parts.lpszHostName = host;
    parts.dwHostNameLength = 256;
    parts.lpszUrlPath = path;
    parts.dwUrlPathLength = 4096;
    if (!WinHttpCrackUrl(wideUrl, 0, 0, &parts))
    {
        log.Print("Invalid log upload URL (WinHTTP %lu).\n", GetLastError());
        return false;
    }
    if (parts.nScheme != INTERNET_SCHEME_HTTP)
    {
        if (parts.nScheme != INTERNET_SCHEME_HTTPS)
        {
            return false;
        }
    }

    // Read the completed log once; every attempt sends exactly the same payload.
    HANDLE file = CreateFileA(logfile, GENERIC_READ, FILE_SHARE_READ, NULL,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE)
    {
        log.Print("Cannot read result log (Windows %lu).\n", GetLastError());
        return false;
    }
    LARGE_INTEGER size;
    if (!GetFileSizeEx(file, &size))
    {
        CloseHandle(file);
        return false;
    }
    if (size.QuadPart <= 0)
    {
        CloseHandle(file);
        return false;
    }
    if (size.QuadPart > 0x7ffff000)
    {
        CloseHandle(file);
        return false;
    }
    const char boundary[] = "---------------------------41184676334---";
    char prefix[4096];
    int prefixLength = snprintf(prefix, sizeof(prefix),
        "--%s\r\nContent-Disposition: form-data; name=\"%s\"\r\n\r\n", boundary, logparam);
    if (prefixLength < 0)
    {
        CloseHandle(file);
        return false;
    }
    if (prefixLength >= sizeof(prefix))
    {
        CloseHandle(file);
        return false;
    }
    char suffix[128];
    int suffixLength = snprintf(suffix, sizeof(suffix), "\r\n--%s--\r\n", boundary);
    DWORD length = (DWORD)size.QuadPart;
    DWORD bodyLength = prefixLength + length + suffixLength;
    char *body = new (std::nothrow) char[bodyLength];
    if (!body)
    {
        CloseHandle(file);
        return false;
    }
    memcpy(body, prefix, prefixLength);
    DWORD read = 0;
    bool loaded = ReadFile(file, body + prefixLength, length, &read, NULL) != FALSE;
    CloseHandle(file);
    if (read != length)
    {
        loaded = false;
    }
    if (!loaded)
    {
        delete[] body;
        return false;
    }
    memcpy(body + prefixLength + length, suffix, suffixLength);
    bool success = false;
    for (long attempt = 1; attempt <= policy.attempts; ++attempt)
    {
        if (attempt > 1)
        {
            long delay = RetryDelay(policy, attempt - 1);
            log.Print("Log upload retry %ld of %ld in %ld seconds.\n", attempt, policy.attempts, delay);
            if (!RetryWait(delay))
            {
                break;
            }
        }
        // One initial report is still useful after an interrupted synchronization.
        HttpHandle internet =
        {
            WinHttpOpen(L"SFTPS", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)
        };
        if (!internet.value)
        {
            break;
        }
        WinHttpSetTimeouts(internet.value, 15000, 15000, 15000, 15000);
        HttpHandle connection =
        {
            WinHttpConnect(internet.value, host, parts.nPort, 0)
        };
        if (!connection.value)
        {
            break;
        }
        HttpHandle request =
        {
            WinHttpOpenRequest(connection.value, L"POST", path[0] ? path : L"/", NULL,
                WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)
        };
        if (!request.value)
        {
            break;
        }
        // A redirect must not turn a report POST into a successful GET.
        DWORD redirects = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        WinHttpSetOption(request.value, WINHTTP_OPTION_REDIRECT_POLICY, &redirects, sizeof(redirects));
        const wchar_t headers[] =
            L"Content-Type: multipart/form-data; boundary=---------------------------41184676334---\r\n";
        bool sent = WinHttpSendRequest(request.value, headers, (DWORD)-1,
            body, bodyLength, bodyLength, 0) != FALSE;
        if (sent)
        {
            sent = WinHttpReceiveResponse(request.value, NULL) != FALSE;
        }
        if (!sent)
        {
            DWORD error = GetLastError();
            log.Print("Log upload attempt %ld failed: WinHTTP %lu.\n", attempt, error);
            if (!RetryHttpError(error))
            {
                break;
            }
            continue;
        }
        DWORD status = 0;
        DWORD statusSize = sizeof(status);
        if (!WinHttpQueryHeaders(request.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX))
        {
            log.Print("Cannot read log upload HTTP status (WinHTTP %lu).\n", GetLastError());
            break;
        }
        log.Print("Log upload attempt %ld: HTTP %lu.\n", attempt, status);
        if (status >= 200)
        {
            if (status < 300)
            {
                success = true;
                break;
            }
        }
        if (!RetryHttpStatus(status))
        {
            break;
        }
    }
    delete[] body;
    log.Print(success ? "Result log delivered.\n" : "Result log delivery failed; original logfile retained.\n");
    return success;
}
