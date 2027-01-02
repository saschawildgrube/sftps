#pragma once

#ifndef _FTPLIB_NO_COMPAT
#define _FTPLIB_NO_COMPAT
#endif
#include "ftplib/ftplib.h"
#include "retry.h"

enum RemoteProtocol
{
    RemoteAuto = 1,
    RemoteSftp = 2,
    RemoteFtp = 3
};

struct RemoteSettings
{
    const char *host;
    const char *user;
    const char *password;
    long protocol;
    long ftpPort;
    long sftpPort;
    const char *hostKey;
    const char *knownHosts;
    const char *privateKey;
    const char *keyPassphrase;
    const char *configFile;
    RetryPolicy retry;
};

struct RemoteSession;
typedef int (*RemoteCallback)(RemoteSession *, __int64, void *);

void RemoteInit();
int RemoteConnect(const RemoteSettings &settings, RemoteSession **session);
long RemoteSelectedProtocol(RemoteSession *session);
void RemoteQuit(RemoteSession *session);
char *RemoteLastResponse(RemoteSession *session);
int RemoteOptions(int option, long value, RemoteSession *session);
int RemoteChdir(const char *path, RemoteSession *session);
int RemoteDir(DirCallbackProc callback, const char *path, RemoteSession *session, void *param);
int RemoteGet(const char *local, const char *remote, char mode, RemoteSession *session);
int RemotePut(const char *local, const char *remote, char mode, RemoteSession *session);
int RemoteMkdir(const char *path, RemoteSession *session);
int RemoteRmdir(const char *path, RemoteSession *session);
int RemoteDelete(const char *path, RemoteSession *session);
int RemoteRename(const char *source, const char *target, RemoteSession *session);
int RemoteModDate(const char *path, char *date, int capacity, RemoteSession *session);
