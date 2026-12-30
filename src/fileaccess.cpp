/* doc----------------------------------------------------------------
:Project.   SFTPS: Savvy FTP Synchronizer
:Program.   fileaccess.cpp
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
: 2015-09-14 #75.3 FTP-xfer: catch errormessage for renaming temporary file (e.g. forbidden filename)
: 2015-08-27 #75.1 protocol of deletions on the technical level; cond. suppressing of deletions
: 2015-06-01 #69.2 new config parameter nonansi handling (UNICODE problem)
: 2015-05-28 #68.2 handling of ? in filename (comes from non-ANSI UNICODE char)
:-----------------------------------------------------------------------------------------------------------
*/

// Windows target version is set by the project.
#include "files.h"
#include "concurrency.h"
#include <afx.h>
#define printf LOG_printf

#ifdef TRACK_MEM  // to localize memory leaks
  #ifdef _DEBUG
    #define MYDEBUG_NEW   new( _NORMAL_BLOCK, __FILE__, __LINE__)
    #include "crtdbg.h"
    #define new MYDEBUG_NEW
  #endif
#endif // TRACK_MEM


ftplib_is_C extern bool g_interrupt;
extern CString g_try_routine;
extern CString g_current_target;
extern long    g_ERRORS_ACCESSDENIED;
extern long    g_ERRORS_FILEINUSE;
extern long    g_xfer_errors;
extern CConfig *cfg;

void   print_last_error (CString name);

/*************************************************************************/
/* builds a tree-list of  */
bool FileDir( DirCallbackProc p_callback, const char *p_dir, CTreeAnchor *p_list)
{
  g_try_routine = "fileaccess/FileDir";

  // use a file find object to enumerate files
  TConfig *cfg = CConfig::getConfig();
  CMyFileFind finder;  /* defined in files.h */                                                               //#29
  FileDesc    fd;      /* defined in ftplib.h */
  fd.param = p_list;

  // build a string with wildcards
  CString strWildcard = p_dir;
  strWildcard += "/*";

  bool itworks = finder.FindFile( strWildcard) == TRUE;

  if (! itworks)
  {
    //DD if ( cfg->settings.loglevel >= LL_debug ) print_last_error( strWildcard);

                               //EXP // trick: generate a fake-node, representing the failing directory ...                                    //#76.1
                               //EXP fd.isDir = true;
                               //EXP fd.size  = 0;
                               //EXP //fd.modifTime leaving uninitialized
                               //EXP strncpy (fd.filename, p_dir, LEN_FILENAME);
                               //EXP p_callback (&fd);
    return false;
  }


  if ( cfg->settings.loglevel >= LL_debug &&
       ((CString)p_dir).Find( NAME_ERROR_STR) > -1
     )
    return false;

  while ( itworks )
  {
    CConcurrency::compare_shared_memory();                                                                             //#70.2

    itworks = finder.FindNextFile() == TRUE;

    if ( finder.IsDots()   ) continue;     /* skip dirs . and ..   */
    if ( finder.MatchesMask( FILE_ATTRIBUTE_REPARSE_POINT) ) continue;  //#67

    //O if ( finder.IsSystem () ) continue;     /* skip system files    */                           //#42.1#54
             //O if ( finder.IsHidden () ) continue;     /* skip hidden files    */    Sascha don't like it   //#42.1

    bool    isDir    = finder.IsDirectory() ? true : false;
    CString filename = finder.GetFileName();
    CString filepath = finder.GetFilePath();

    fd.isDir = isDir;
    fd.size  = finder.GetLength();                                                                          //#29

    strncpy (fd.filename, filename, LEN_FILENAME);

    CTime time;
    try { finder.GetLastWriteTime( time); }
    catch (...)
    {
      time = 0;
      printf (MESS_ERROR_LAST_TIME, filepath);
    }

    if ( time > 0 )
    {
      fd.modifTime.year   = time.GetYear   () - 1900;
      fd.modifTime.month  = time.GetMonth  ();
      fd.modifTime.day    = time.GetDay    ();
      fd.modifTime.hour   = time.GetHour   ();
      fd.modifTime.minute = time.GetMinute ();
      fd.modifTime.second = time.GetSecond ();
    }

    p_callback( &fd);
  }//end-while

  return true;
}//end- FileDir

/*************************************************************************/
CUploader::CUploader( CHost *p_source, CHost *p_target)
{
  g_try_routine = "fileaccess/CUploader";
  m_host_source = p_source;
  m_host_target = p_target;

  if ( m_host_source->m_address.ftpserver )
  {
    m_action         = "Download";
    m_direction      = D_download;
    m_connHandler    = m_host_source->m_connHandler;
    m_remote_address = &m_host_source->m_address;
  }
  else if ( m_host_target->m_address.ftpserver )
  {
    m_action         = "Upload";
    m_direction      = D_upload;
    m_connHandler    = m_host_target->m_connHandler;
    m_remote_address = &m_host_target->m_address;
  }
  else
  {
    m_action         = "Copy";
    m_direction      = D_localcopy;
    m_connHandler    = NULL;
    m_remote_address = NULL;
  }

}//end-constructor CUploader

/*************************************************************************/
CUploader::~CUploader()
{
  g_try_routine = "fileaccess/~CUploader";
}//end-destructor ~CUploader

/********************************************************************************/
/*** callback routine for FTP  ***/

int fileCallback (RemoteSession *p_nControl, __int64 p_xferred, void *p_arg)                                         //#29
{
  g_try_routine = "fileaccess/fileCallback";
         //O TConfig *cfg     = CConfig::getConfig ();   /* || cfg->settings.silent > 3 */
         //obs if ( cfg->settings.loglevel != LL_progress  ) return 1;                                        //#57#58#61

  // checks if another job has started and then throws an exception...
  CConcurrency::check_while_xfer( ((TCallbackParm *)p_arg)->filename);                                        //#71.2

  long     percent = (long) (100 * p_xferred / ((TCallbackParm *)p_arg)->size);
  short    raster  = ((TCallbackParm *)p_arg)->percent_raster;

  percent = (percent / raster) * raster;           // ??? raster == 0 ?

  if ( percent > ((TCallbackParm *)p_arg)->last_percent  &&  percent != 100 )
  {
    ((TCallbackParm *)p_arg)->last_percent = (long) percent;

                          //O if ( cfg->settings.silent < 2 )
    //??? printf ( "p%-8s %3d%% %s"                   // outtype 'p': progress char or text, depending on loglevel
    printf ( "K~%-8s %3d%% %s"                                                                                 //#82.1
         , ((TCallbackParm *)p_arg)->action
         , percent
         , ((TCallbackParm *)p_arg)->filename
         );
  }

  return 1;
} //end- fileCallback


/*************************************************************************/
void CUploader::registerCallback ()
{
  g_try_routine = "fileaccess/registerCallback";
  if ( ! m_connHandler ) return;

  RemoteOptions (FTPLIB_CALLBACK,      (long)fileCallback,    m_connHandler);
  RemoteOptions (FTPLIB_CALLBACKBYTES, CALLBACKBYTES,         m_connHandler);     // depends from file size? (#70.1)
  //???  RemoteOptions (FTPLIB_IDLETIME,      IDLETIME,              m_connHandler);
  RemoteOptions (FTPLIB_CALLBACKARG,   (long)&m_callbackParm, m_connHandler);
}


/*************************************************************************/
/*** callback routine for local filesystem  ***/

DWORD CALLBACK CopyProgressRoutine (
  LARGE_INTEGER p_size,                 // file size   L_I: =  __int64  -- better to use: LONGLONG ? (no QuadPart)
  LARGE_INTEGER p_xferred,              // bytes transferred
  LARGE_INTEGER StreamSize,             // bytes in stream
  LARGE_INTEGER StreamBytesTransferred, // bytes transferred for stream
  DWORD         dwStreamNumber,         // current stream
  DWORD         dwCallbackReason,       // callback reason
  HANDLE        hSourceFile,            // handle to source file
  HANDLE        hDestinationFile,       // handle to destination file
  LPVOID        p_arg                   // from CopyFileEx
  )
{
  g_try_routine = "fileaccess/CopyProgressRoutine";

  if ( g_interrupt )                                                                                          //#30.3
  {
    printf (MESS_XFER_ABORTED);
    throw 3;
  }

  CConcurrency::check_while_xfer( ((TCallbackParm *)p_arg)->filename);                                        //#71.2

           // long  percent = 100 * p_xferred.LowPart / p_size.LowPart;
  long  percent = (long) (100 * p_xferred.QuadPart / p_size.QuadPart);
  short raster  = ((TCallbackParm *)p_arg)->percent_raster;
              //O TConfig *cfg = CConfig::getConfig ();

  percent = (percent / raster) * raster;

  if ( percent > ((TCallbackParm *)p_arg)->last_percent  &&  percent != 100 )                                 //#80
  {
    ((TCallbackParm *)p_arg)->last_percent = percent;

    // obs if ( cfg->settings.loglevel == LL_progress )                                                       //#58#61

    printf ( "K~%-8s %3d%% %s"                   // ~ : stay on line indicator                                //#61#82.2
         , ((TCallbackParm *)p_arg)->action
         , percent
         , ((TCallbackParm *)p_arg)->filename
         );
  }
  return 0;
}


/******************************************************************************/
bool CUploader::XferFile  (LPCTSTR p_source, LPCTSTR p_target, CString &p_errmess)
{                                                              // return false on error
  g_try_routine    = "fileaccess/XferFile";
  g_current_target = (char *)p_target;
  TConfig *cfg     = CConfig::getConfig();

  printf("Txfer %s", p_target);
  p_errmess = "";

  // check sourcename for '?'                                                                                 //#68.2

  CString source = p_source;
  int qm = source.Find('?');
  if ( qm > -1 )
  {
    p_source = (LPCTSTR) source;
    static char errbuff[500];
    p_errmess = MESS_WARN_UNICODE;
    return ( cfg->settings.nonansi == NONA_warning );                                                         //#69.2
  }
  //end-check

  printf("p");  // progress dot                                                                               //#81

  int ok;                                                                                                     //#75.3
  if ( m_connHandler )
  {
    CString newname = p_target;
    newname        += NEW_SUFFIX;

    switch ( m_direction )
    {
    case D_upload :
      if ( RemotePut( p_source, newname, FTPLIB_IMAGE, m_connHandler) == 0 )
      {
        p_errmess = RemoteLastResponse( m_connHandler);                                                          //#32
        return false;
      }

      RemoteDelete( p_target, m_connHandler);    // ignore error: old file may not exists
      ok = RemoteRename( newname, p_target, m_connHandler);                 //#75.3
      p_errmess = ( ok ) ? "" : RemoteLastResponse (m_connHandler);         //#32#75.3
      return ( ok == 1 );                                                //#75.3

    case D_download :
      if ( RemoteGet( newname, p_source, FTPLIB_IMAGE, m_connHandler) == 0 )
      {
        p_errmess = RemoteLastResponse( m_connHandler);                                                          //#32
        return false;
      }

      ::DeleteFile (p_target);                // ignore error: old file may not exists
      return (::MoveFile  (newname, p_target) == TRUE);
      break;
    }//end-switch direction
    return false;   //SNO

  }
  else
  {
    BOOL ok;

    if ( m_callbackParm.size > RASTER_BIGFILE_THRESHOLD_LOCAL )                                               //#61
             //obs && cfg->settings.loglevel == LL_progress )                                                 //#58
    {
      BOOL cancel = FALSE;

      ok = ::CopyFileEx( p_source, p_target,
               &CopyProgressRoutine, (void * )&m_callbackParm, &cancel, 0);
    }
    else
      ok = ::CopyFile( p_source, p_target, /*not overwrite=*/ FALSE);

    if (ok != TRUE)
    {
      DWORD errcode;
      LPVOID lpMsgBuf;
      errcode = GetLastError();                                                                               //#40
      static char errbuff[300];

      switch ( errcode )
      {
      case 0: break;
      	                   // amend code with specific error codes and adequate error texts  #40
      case 87:             // 2,5 GB FAT32
       sprintf( errbuff, "Error: %s (Error Code: %d)", MESS_ERROR_FAT32, errcode);   //errcode);
       p_errmess = errbuff;

      case 5:
        InterlockedIncrement(&g_ERRORS_ACCESSDENIED);
        // fall thru
      default:
        FormatMessage
         ( FORMAT_MESSAGE_ALLOCATE_BUFFER |
           FORMAT_MESSAGE_FROM_SYSTEM |
           FORMAT_MESSAGE_IGNORE_INSERTS,
           NULL,
           errcode,
           MAKELANGID (LANG_NEUTRAL, SUBLANG_DEFAULT), // Default language
           (LPTSTR) &lpMsgBuf,
           0,
           NULL
         );
        sprintf( errbuff, "Error: %s (Error Code: %d)", (LPTSTR)lpMsgBuf, errcode);   //errcode);
        p_errmess = errbuff;                                                                                   //#54
        p_errmess.Replace("\r\n", "");
        LocalFree( lpMsgBuf);
      }//end-switch
    }
    return (ok == TRUE);
  }

}//end- CUploader::XferFile


/*************************************************************************/
bool CUploader::RemoveFile (LPCTSTR p_name)
{
              //O return ( m_direction == D_upload )
              //O   ? (RemoteDelete (p_name, m_connHandler) == 1)   // upload: delete remote
              //O   : (::DeleteFile (p_name) == TRUE);           // download: delete local
  g_try_routine = "fileaccess/RemoveFile";

  TConfig *cfg     = CConfig::getConfig ();
  if ( cfg->settings.disable == 1  )                                                                         //#75.1
  {
    printf (MESS_DELETE, "D", p_name);                 // D: disabled                                         //#75.1
    return true;  // counted as deleted - no error
  }

  int rc;
  switch ( m_direction )
  {
    case D_upload:
      printf (MESS_DELETE, "R", p_name);               // R: remote                                           //#75.1
      rc = RemoteDelete (p_name, m_connHandler);   // upload: delete remote
      break;
    case D_download:
    case D_localcopy:
      printf (MESS_DELETE, "L", p_name);               // L: local                                            //#75.1
      rc = ::DeleteFile (p_name);
      break;
    default:   //SNO
      rc = 0;
  }

  return ( rc == 1 );

}//end- CUploader::DeleteFile

/*************************************************************************/
bool CUploader::CreateDirectory (LPCTSTR p_name)
{
  g_try_routine = "fileaccess/CreateDirectory";
  return ( m_direction == D_upload )
    ? (RemoteMkdir (p_name, m_connHandler) == 1)
    : (::CreateDirectory (p_name, NULL) == TRUE);

}//end- CUploader::CreateDirectory

/*************************************************************************/
bool CUploader::RemoveDirectory (LPCTSTR p_name)
{
  g_try_routine = "fileaccess/RemoveDirectory";
  return m_direction == D_upload
    ? (RemoteRmdir (p_name, m_connHandler)  == 1)    // upload: remove remote
    : (::RemoveDirectory (p_name) == TRUE);       // download: remove local

}//end- CUploader::RemoveDirectory


/*************************************************************************/
void print_last_error (CString p_name)
{
  g_try_routine = "fileaccess/print_last_error";
    	DWORD dwErrorCode = 0, err = ::GetLastError ();

                          /**
                    	    if  (err == ERROR_INTERNET_EXTENDED_ERROR)
                    	    {
                    		    TCHAR szError[512] = {0};
                    		    DWORD dwSize = sizeof (szError) / sizeof  (TCHAR);
                    		    InternetGetLastResponseInfo (&dwErrorCode, szError, &dwSize);
                            printf ("Eftperror: %s\n", szError);
                          }
                          else
                          ***/

      if ( err == 0 ) return;                                                                                 //#75
      InterlockedIncrement (&g_xfer_errors);                                                                  //#75

      switch ( err )
      {
      case 5:
        InterlockedIncrement (&g_ERRORS_ACCESSDENIED);
        printf (MESS_ERROR_NOACC, p_name);                                                                    //#75#42n
        return;       // probably a system object

      case 183:
        InterlockedIncrement (&g_ERRORS_FILEINUSE);
        printf (MESS_ERROR_LOCKED, p_name);
        break;

      default:
        LPVOID lpMsgBuf;
        FormatMessage
          (
            FORMAT_MESSAGE_ALLOCATE_BUFFER |
            FORMAT_MESSAGE_FROM_SYSTEM |
            FORMAT_MESSAGE_IGNORE_INSERTS,
            NULL,
            err,
            MAKELANGID(LANG_NEUTRAL, SUBLANG_SYS_DEFAULT),
            (LPTSTR) &lpMsgBuf,
            0,
            NULL
          );

        printf ("E\nerror (%04d): %s -- %s", err, p_name, lpMsgBuf);
        LocalFree( lpMsgBuf );
      }

}//end- print_last_error


//end of source
