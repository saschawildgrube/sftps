/* doc----------------------------------------------------------------
:Project.   SFTPS: Savvy FTP Synchronizer
:Program.   host.cpp
:PrType.    library
:Title.     maintaining file lists
:Version.   1.2
:Author.    Max Wildgrube
:Copyright.
:Language.  ANSI-C++
:Compiler.
:Created.   2003-04-14
:Changes:
: yyyy-mm-dd ### description
: ---------- --- -------------------------------------------------------------------------------------------
: 2016-05-23 #89   unconditionally stop for FTP access error
: 2016-05-23 #88   checking target with testfile (external drive problem)
: 2016-05-06 #87.3 Konsolen Output von Quelle und Ziel verringern
: 2016-04-06 #86.1 abbruch bei host/FtpConnect
: 2016-02-26 #84 catching Error: local root directory ... does not exists or is not accessible!
: 2015-08-02 #74 some amendmends
:-----------------------------------------------------------------------------------------------------------
*/

#include "files.h"
#include <afx.h>
#include <process.h>
#define printf LOG_printf  // from log.h

// INVALID_FILE_ATTRIBUTES is provided by the Windows SDK.

#ifdef TRACK_MEM  // to localize memory leaks
  #ifdef _DEBUG
    #define MYDEBUG_NEW   new( _NORMAL_BLOCK, __FILE__, __LINE__)
    #include "crtdbg.h"
    #define new MYDEBUG_NEW
  #endif
#endif // TRACK_MEM

void print_last_error (CString);
extern bool    g_errors_encountered;
extern CString g_try_routine;
extern CString g_current_target;

TConnection CConnections::slot          [MAX_THREADS];
HANDLE      CConnections::is_free_event [MAX_THREADS];
HANDLE      CConnections::m_common;
long        CConnections::threads      = 1;
long        CConnections::threads_used = 1;
long        CConnections::m_counter    = 0;
CRITICAL_SECTION CConnections::g_cs;

/*************************************************************************/
void CConnections::init ()
{
  g_try_routine = "host/init";
  RemoteInit ();
  InitializeCriticalSection (&g_cs);
  m_common = CreateEvent (NULL,     FALSE,  FALSE,    NULL);
                       // security, manual, signaled, name

  for ( int ix = 0; ix < MAX_THREADS; ++ix )
  {
    slot [ix].connHandler = NULL;
    slot [ix].up          = NULL;
    slot [ix].dp          = NULL;
    slot [ix].thread      = NULL;
    is_free_event [ix]    = CreateEvent (NULL,     TRUE,   TRUE,     NULL);
                                      // security, manual, signaled, name
  }
} //end- Constructor CConnections

                                      /*******  obsolete
                                      void CConnections::lock (int p_index)
                                      {
                                        if ( p_index == 0 ) return;      // do not lock main thread

                                      }//end- lock

                                      void CConnections::unlock (int p_index)
                                      {
                                        if ( p_index == 0 ) return;     // do not lock main thread

                                        threads_used = max (threads_used, p_index);

                                        SetEvent (is_free_event [p_index]);
                                      }//end- unlock
                                      **********************************/

/*************************************************************************/
void CConnections::set_free (int p_index)
{
  g_try_routine = "host/set_free";
  EnterCriticalSection (&g_cs);
  --m_counter;                                                                                                //#42
  SetEvent (is_free_event [p_index]);
  SetEvent (m_common);
  LeaveCriticalSection (&g_cs);

}//end- set_free

/*************************************************************************/
void CConnections::wait_for_a_free_event ()
{
  g_try_routine = "host/wait_for_a_free_event";
  DWORD rc;
      /*******************/
  rc = WaitForSingleObject (m_common, POLL_SINGLE_EVENT);  //old: INFINITE           //#31
      /*******************/

  if ( rc == WAIT_TIMEOUT ) printf ("T--- time out while waiting for free event");
  printf ("T----- common event is free");
}//end- wait_for_a_free_event

/*************************************************************************/
long CConnections::get_counter ()                                                    //#31
{
  g_try_routine = "host/get_counter";
  long cnt;
  EnterCriticalSection (&g_cs);
  cnt = m_counter;
  LeaveCriticalSection (&g_cs);
  return cnt;
}//end- get_counter

/*************************************************************************/
void CConnections::wait_for_all ()
{
  g_try_routine = "host/wait_for_all";
  printf ("T---- wait for all");
  //myMutex.check();
  //--SetEvent (is_free_event [0]);

 /**********************/
  WaitForMultipleObjects (threads, is_free_event, TRUE, INFINITE);
 /**********************/                         // wait for all
  printf ("T---- all threads done");

}//end- wait_for_all

                                            /****************************************  obsolete
                                            void CConnections::occupy (int p_index)
                                            {
                                              ResetEvent (is_free_event [p_index]);

                                            }//end- occupy

                                            int CConnections::wait_for_any ()
                                            {
                                              printf ("X---- wait for any");

                                              int ix = WaitForMultipleObjects (threads, is_free_event, FALSE, INFINITE);

                                              //ResetEvent (is_free_event [ix]);
                                              return ix;


                                            }//end- wait_for_any
                                            *********************************/

/*************************************************************************/
int CConnections::get_Connection (TAddress *p_address)
{
  g_try_routine = "host/get_Connection";
  //myMutex.check();

  int ix;

  if ( threads == 0 )      return -1;
  if ( p_address == NULL ) return  0;  // action: Copy

  ix = WaitForMultipleObjects (threads, is_free_event, FALSE, INFINITE);

  EnterCriticalSection (&g_cs);
  ResetEvent (is_free_event [ix]);
//???    ++m_counter;


  do /* cascading if, no loop */
  {
    RemoteSession *connHandler = slot [ix].connHandler;

    if ( connHandler ) break;                            // reuse connection

    if ( p_address->ftpserver )
    {
      RemoteSettings settings =
      {
        p_address->ftpserver, p_address->user, p_address->password,
        p_address->protocol, p_address->port, p_address->sftpport,
        p_address->hostkey, p_address->knownhosts,
        p_address->privatekey, p_address->keypassphrase,
        CConfig::getConfig()->settings.config
      };
      if (!RemoteConnect(settings, &connHandler))
      {
        printf(MESS_ERROR_CONNECT);
        SetEvent(is_free_event[ix]);
        LeaveCriticalSection(&g_cs);
        return -1;
      }
      // Once chosen, all worker connections use the same transport.
      p_address->protocol = RemoteSelectedProtocol(connHandler);
      slot [ix].connHandler = connHandler;
    }

    break;
  } while ( 0 );

  threads_used = max (threads_used, threads);

  LeaveCriticalSection (&g_cs);
  return ix;

} //end- get_Connection

/*************************************************************************/
void CConnections::start_thread_proc (int p_ix, type_start_routine p_proc, void *p_parm)
{
  g_try_routine = "host/start_thread_proc";
  EnterCriticalSection (&g_cs);
                        /*************/
  unsigned long thread = _beginthread ( p_proc, 0, p_parm);
                        /*************/

  if ( thread == -1 ) printf(MESS_ERROR_NO_THREAD), throw 2;                                                  //#55.3
  slot [p_ix].thread = (HANDLE)thread;

  LeaveCriticalSection (&g_cs);
}//end- start_thread_proc

                            /*********************************** obsolete
                            void CConnections::obs_release_sessions ()  // all but the first
                            {
                              for ( int ix = 1; ix < MAX_THREADS; ++ix )
                              {
                                if ( slot [ix].connHandler )  RemoteQuit (slot [ix].connHandler);
                                slot [ix].connHandler = NULL;
                              }//next ix

                              // printf ("I----FTP connections released");

                            } //end- release_sessions
                            **************************************/

/*************************************************************************/
void CConnections::quit ()
{
  g_try_routine = "host/quit";

  return;   // delete on already deletions


  for ( int ix = 0; ix < MAX_THREADS; ++ix )
  {
    if ( slot [ix].connHandler )  RemoteQuit (slot [ix].connHandler);

    slot [ix].connHandler = NULL;
    //??? if ( ix == 0 ) continue;
    if ( slot [ix].up )
    {
      delete slot [ix].up->session;
      delete slot [ix].up;
    }
    // slot [ix].dp will be deleted on cleanup of tree nodes

  }//next ix
} //end- quit

//*//test*/ DirCallbackProc dirListCallback;

/*************************************************************************/
CHost::CHost (char *rootdir)
{
  g_try_routine     = "host/CHost - rootdir";
  g_current_target  = rootdir;

  m_address.rootdir = rootdir;
  m_path_offset     = strlen (rootdir);
  m_connHandler     = NULL;
  m_timediff        = 0;
}

/*************************************************************************/
CHost::CHost (TAddress& p_address, char* p_type)                                                              //#87.3
{
  g_try_routine    = "host/CHost - address";
  g_current_target = p_address.rootdir;

  TConfig *cfg  = CConfig::getConfig ();
  m_address     = p_address;

  if (p_address.ftpserver)   // remote host:
  {
    int ix = CConnections::get_Connection (&m_address);
    if (ix < 0)
    {
      m_ok = false;
      g_errors_encountered = true;
      return;
    }
    CConnections::set_free (ix);

                        //O assert (ix == 0, ASSERT_CONNECT);
    if ( ix != 0 ) printf( ASSERT_CONNECT, m_address.ftpserver), g_errors_encountered = true, throw 2;                             //#55.3

    m_path_offset = strlen (m_address.rootdir);
    m_connHandler = CConnections::slot [ix].connHandler;

    if ( ! RemoteChdir(m_address.rootdir, m_connHandler) )                                                       //#56
    {
      printf( ASSERT_CONNECT, m_address.ftpserver );
      printf( MESS_ERROR_ROOT_NOT_EXISTS, "remote", m_address.rootdir);
      g_errors_encountered = true;
      throw 1;                                                                                                //#75
    }

    printf ( MESS_CONNECT
           , p_type                                                                                           //#87.3
           , m_address.ftpserver
           , m_address.rootdir
           );
    //myMutex.check();

               //O const int bufflen = 300;
    char buffer [MAX_PATH+1];                                                                                 //#69.1
    GetTempPath (MAX_PATH, buffer);

    TConfig *cfg = CConfig::getConfig ();
    CString testfile_local  = buffer + (TESTFILE + CConfig::m_mutex);                                         //#22
    CString testfile_remote = (CString)m_address.rootdir + "/" + (TESTFILE + CConfig::m_mutex);               //#22
    printf (MESS_TESTFILE, "local ", testfile_local);                                                         //#74
    printf (MESS_TESTFILE, "remote", testfile_remote);                                                        //#74

    CStdioFile tf ((LPCTSTR)testfile_local, CFile::modeCreate);                                               //#22
    tf.Close ();

    if ( cfg->settings.config                                                                                 //???
      && RemotePut (testfile_local, testfile_remote, FTPLIB_IMAGE, m_connHandler) )                              //#22
    {
      if ( ! RemoteModDate (testfile_remote, buffer, MAX_PATH, m_connHandler) ) throw 4;                         //#89
                                       // buffer: YYYYMMDDHHMMSS
         // hint: RemoteModDate (cmd MDTM) works only with 'plain files' (not with dirs) - shit
      m_localtime = CTime::GetCurrentTime();
      RemoteDelete  (testfile_remote, m_connHandler);                                                            //#22
      DeleteFile (testfile_local);                                                                            //#22

      int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;
      sscanf(buffer, "%4d%2d%2d%2d%2d%2d",
        &year, &month, &day, &hour, &minute, &second);

      CTime remotetime(year, month, day, hour, minute, 0);
      m_timediff  = m_localtime - remotetime;

      if ( cfg->settings.loglevel >= LL_verbose )                         //#58
      {
        printf (MESS_TIME_SITE, "remote",  remotetime.Format("%Y-%m-%d %H:%M"));
        printf (MESS_TIME_SITE, "local ", m_localtime.Format("%Y-%m-%d %H:%M"));
        printf (MESS_TIME_DIFF,  m_timediff.Format  ("%D, %H:%M:%S"));
      }
    }
    else
    {
      char *ftpmess = RemoteLastResponse (m_connHandler);                                                        //#32
      printf (MESS_FTP_RESPONSE, ftpmess);                                                                    //#32
      if ( ! cfg->settings.checkonly ) printf (MESS_NO_REMOTE_TIME);
      printf(MESS_ERROR_CONNECT);                                                                             //#55.2
      throw 2;                                                                                                //#55.2
    }

  }
  else  // local host:
  {
    m_localtime   = CTime::GetCurrentTime();
    m_connHandler = NULL;
    m_timediff    = 0;
    m_path_offset = 0;

                                    /*********** old code: 1-time-check
                                    // check if directory exists (if drive connected)...                                                      //#43.1
                                    DWORD attr = GetFileAttributes(m_address.rootdir);
                                    if ( attr == INVALID_FILE_ATTRIBUTES )                                                                    //#55.2
                                    {
                                      printf( MESS_ERROR_ROOT_NOT_EXISTS, "local", m_address.rootdir);
                                      printf("Erootdir=%s, attribute=%d", m_address.rootdir, attr);                                           //#79
                                      g_errors_encountered = true;
                                      throw 1;                                                                                                //#84
                                    }
                                    ***********************/

    ///loop over n trials...                                                                                  //#89.1-begin
    int try_count = 0;

    while ( try_count < TRY_COUNT )
    {
      DWORD attr = GetFileAttributes(m_address.rootdir);
      if ( attr == INVALID_FILE_ATTRIBUTES )                                                                  //#55.2
      {
        ++try_count;
        Sleep( TRY_PAUSE * 1000);
      }
      else
      {
        break;
      }

      if ( try_count == TRY_COUNT )                 // failed  !!! gehört hinter die schleife
      {
        printf( MESS_ERROR_ROOT_NOT_EXISTS, "local", m_address.rootdir);
        printf("Erootdir=%s, attribute=%d", m_address.rootdir, attr);                                         //#79
        g_errors_encountered = true;
        throw 1;
      }//end-if tries failed
    }//end-while try-loop                                                                                                              //#88-end

    static char charbuffer[300];

    if ( try_count == 0 )
      strcpy( charbuffer, "/");
    else
      sprintf( charbuffer, "/ after %d trials", try_count);

    printf(MESS_CONNECT, p_type, m_address.rootdir, charbuffer);
    ///end-trying                                                                                             //#89.1-end


    // 2nd check if directory exists (if drive connected)...                                                  //#88-begin
    static BOOLEAN first_time = true;     // this part should be passed only one
    if ( ! first_time ) return;
    first_time = false;

    char buffer [MAX_PATH+1];
    GetTempPath (MAX_PATH, buffer);

    TConfig *cfg = CConfig::getConfig ();
    CString testfile_target = (CString)m_address.rootdir + "/" + (TESTFILE + CConfig::m_mutex);
    printf (MESS_TESTFILE, "target", testfile_target);

    ///loop over n trials...
    try_count = 0;

    while ( try_count < TRY_COUNT )
    {
      DeleteFile( testfile_target);

      try
      {
        CStdioFile tf((LPCTSTR)testfile_target, CFile::modeCreate);
        tf.Close();
        DeleteFile( testfile_target);
        break;
      }
      catch (...)
      {
        ++try_count;
        Sleep( TRY_PAUSE * 1000);
      }

      if ( try_count == TRY_COUNT )                 // failed
      {
        printf( MESS_ERROR_REMOTE_TESTFILE, try_count);
        g_errors_encountered = true;
        throw 1;
      }//end-if tries failed
    }//end-while try-loop                                                                                                              //#88-end
                         //static char charbuffer[300];
                                    /******************
                                    if ( try_count == 0 )
                                      strcpy( charbuffer, "# ");
                                    else
                                      sprintf( charbuffer, " after %d trials", try_count);

                                    printf(MESS_CONNECT, p_type, m_address.rootdir, charbuffer);
                                    *******************/
  }//end-local host
}//end constructor CHost

/*************************************************************************/
CHost::~CHost ()
{
  //g_try_routine = "host/~CHost";
  printf ("T------- Host Destructor");
             // TConfig   *cfg = CConfig::getConfig ();
             //O if ( ! cfg->settings.debug )
  return; //-- variable not set                                    //#52#54#75

  if ( m_connHandler )  CConnections::quit (), m_connHandler = NULL;                                                                //#52

}//end destructor ~CHost


//end of source
