/* doc----------------------------------------------------------------
:Project.   SFTPS: Savvy FTP Synchronizer
:Program.   sftps.cpp
:PrType.    main
:Title.     Savvy FTP Sync main module
:Version.   2
:Author.    Max Wildgrube
:Copyright.
:Language.  ANSI-C++
:Compiler.
:Created.   2003-04-14

:Hints.     debug (trace) prints with marker on 1st position: first letter of header. s0source, t=target,
              m=merged. upper case in phase B.

Test-Configs:
P:\VC++\SFTPS.2\testconfigs\mini.cfg
P:\VC++\SFTPS.2\testconfigs\test-XP-local.cfg  pause
P:\VC++\SFTPS.2\testconfigs\update-prod.cfg
------------------------------------------------------------------
Control Flow:
Scenario A: without statusfile (Standard):

1.  Initialization
1.1	  Interpret Command Line Parameters
1.2	  connect with the end points
2.	Generate File Lists
2.1.	Generate local File List (source)
2.2.	Generate remote File List (target)
        While generating sort the File Lists by name
3.	Balance the File Lists and set the Task Status
        Both File Lists are merged to the Task File List
4.	Linearize the Task File List
5.	Sort the File List by tricky size
6.	Do the Upload job

Scenario B: with statusfile:
1.  Initialization
1.1	  Interpret Command Line Parameters
1.2	  connect with the end points
2.	Generate File Lists
2.1.	Generate source File List (local)
2.2.	if statusfile exists, generate target list from statusfile (fast mode)
2.3.  if not generate target list from target address (remote) -  as in 2.2 Sc. A
3.	Balance the File Lists and set the Task Status
        Both File Lists are merged to the Task File List into the target list
4.	Linearize the Task File List
5.	Sort the File List by tricky size
6.	Do the Upload job
7.  If 2.2 was performed (fast mode)...
7.1   generate 2nd target list from target address (remote)
7.2   create statusfile out off the 2nd target list
7.3   generate 2nd source list from source address (local)
7.4   Repeat step 3 - 6 with the 2nd lists

:Changes:
: yyyy-mm-dd ### description
: ---------- --- -------------------------------------------------------------------------------------------
: 2016-05-23 #89   unconditionally stop when FTP access error
: 2016-05-06 #87.3 Konsolen Output von Quelle und Ziel verringern
: 2009-03-17 #28 findings
:            #28.4 refinement of ctrl-close interrupt
:            #28.5 do not create empty excluded dirs
-----------------------------------------------------------------------------------------------------------
*/
#define Trace   if ( 0 )  // dummy for editing
#define Trace1  if (cfg->s_params.settings.loglevel == LL_debug )
#define Trace2  if (cfg->s_params.settings.loglevel == LL_debug2 )

#include <string.h>
#include <stdio.h>
#include "log.h"
#include "config.h"
#include "concurrency.h"
#include "files.h"
#include "report.h"
#include "fast.h"
#include "text.h"
#include "_versions.h"               // to force compiling

#define printf LOG_printf  // from log.h
#define PROGRAM_RELEASE   RELEASE  //, SUBREL
#define SET_CONTROL_HANDLER    // enables ctrl-#

#ifdef TRACK_MEM  // to localize memory leaks
  #ifdef _DEBUG
    #define MYDEBUG_NEW   new( _NORMAL_BLOCK, __FILE__, __LINE__)
    #include "crtdbg.h"
    #define new MYDEBUG_NEW
  #endif // _DEBUG
#endif // TRACK_MEM

//ftplib_is_C  bool g_interrupt;
bool        g_interrupt = false;
extern long g_xfer_errors;          // defined in balancing.cpp
extern long g_xfer_warnings;        // defined in balancing.cpp
CString     g_current_target;
CString     g_try_routine = "somewhere";

CString g_TIME_START;
CString g_TIME_END;
CString g_STATUS;

long g_ERRORS_UNEXPECTED    = 0;
long g_ERRORS_ACCESSDENIED  = 0;
long g_ERRORS_FILEINUSE     = 0;
long g_ERRORS_FILESIZE      = 0;
long g_ERRORS_FILEPATH      = 0;
long g_ERRORS_CHECKDIR_INTR = 0;
long g_ERRORS_FILES_INTR    = 0;
long g_FILES_COPIED         = 0;
long g_FILES_DELETED        = 0;
long g_FOLDERS_CREATED      = 0;
long g_FOLDERS_REMOVED      = 0;
long g_FILES_SKIPPED        = 0;


BOOL WINAPI CtrlHandler (DWORD fdwCtrlType);
void reset_tree_file ();
bool g_errors_encountered = false;

/* Hint: the redirected printf needs a message type char in the very first position:
 *       I = Information, E = Error (red color in -html mode), W = warning, T = Trace
 *       S = output to stdout only (not in logfile)
 *       L = output to logfile only (not in stdout)
 *       n = 0, 1 : output is supressed for silent level n
 *       Redirection is activ after construction of CConfig object.
 *       new line is automatically done after end of line
 */

/*******************************************************************************************/
const char *get_build_timestamp()
{
  static char timestamp[17];
  const char *months = "JanFebMarAprMayJunJulAugSepOctNovDec";
  int month = 1;

  while (month < 12)
  {
    if (strncmp(__DATE__, months + (month - 1) * 3, 3) == 0)
    {
      break;
    }
    ++month;
  }

  sprintf_s(timestamp, "%.4s-%02d-%02d %.5s",
    __DATE__ + 7, month, atoi(__DATE__ + 4), __TIME__);
  return timestamp;
}

int main (int argc, char **argv)
{
  DWORD    dwTime = GetTickCount();
  CTime    time   = CTime::GetCurrentTime();
  CConfig *cfg = NULL;
  bool     uptodate_1 = false;

  #define printf LOG_printf      // from config.h from log.h                                                  #65
  LOG_set_printf (stdlog);         // redirection of all printf (except those in ftplib)                      #65
  g_TIME_START = time.Format("%Y-%m-%d %H:%M:%S");

  //###
  try
  {
    printf (MESS_START, "K", PROGRAM_NAME, PROGRAM_VERSION, PROGRAM_RELEASE, get_build_timestamp());

    #ifdef SET_CONTROL_HANDLER
        SetConsoleCtrlHandler
          ( CtrlHandler   // handler function
          , TRUE                             // add to list
          );
    #endif //  SET_CONTROL_HANDLER

    CConnections::init();       // no messages

    //	1.1	Interpret Command Line Parameters

    cfg = new CConfig( argv);

    if (!cfg->m_ok)
    {
      if (!CConfig::s_params.settings.logurl)
      {
        delete cfg;
        return 1;
      }
    }

    // Every configured run reaches the common result log and webservice upload.
    do
    {
    if (!cfg->m_ok)
    {
      g_errors_encountered = true;
      g_STATUS = "NOTRUN";
      break;
    }

    CTime time   = CTime::GetCurrentTime();
    g_TIME_START = time.Format("%Y-%m-%d %H:%M:%S");
    printf( MESS_LOG_START, g_TIME_START);

                  //O if ( ! cfg->checkMutex () ) throw 1;                                                    //#56
    CConcurrency::set_shared_memory(cfg, g_TIME_START);                                                       //#56

    // check for fast mode
    char *fc   = cfg->s_params.settings.statusfile;
    FILE *fastmode = NULL;                  // a dummy file handle as boolean
    if ( fc )
    {
      if ( ! cfg->s_params.source.ftpserver && ! cfg->s_params.target.ftpserver )                             //#67
      {
         printf( MESS_NOFAST_LOCAL);
         fc = NULL;
      }
      else
      {
        fastmode = fopen( fc, "r");   // statusfile exists?
        if ( fastmode ) fclose( fastmode);
        else printf( MESS_FAST_NOFILE, fc);
      }
    }

    if ( fastmode ) printf(MESS_FAST_START_1);

    //	1.2	connect with the end points

    CHost source_host (cfg->s_params.source, "source");                                                       //#87.3
    if (!source_host.m_ok)
    {
      printf("EConnection failed; synchronization stopped.");
      g_errors_encountered = true;
      break;
    }
    g_try_routine = "main after 1.2.1";

    CHost target_host (cfg->s_params.target, "target");                                                       //#87.3
    if (!target_host.m_ok)
    {
      printf("EConnection failed; synchronization stopped.");
      g_errors_encountered = true;
      break;
    }
    g_try_routine = "main after 1.2.2";

    printf("K");   // newline
              //O printf("Xsource rootdir: %s", cfg->s_params.source.rootdir);                                //#87.3
    CString targetserver = ( cfg->s_params.target.ftpserver ) ? cfg->s_params.target.ftpserver : "local";
              //O printf("Xtarget rootdir: [%s] %s", targetserver, cfg->s_params.target.rootdir);             //#87.3

    //	2.	Generate File Lists
    //	    While generating sort the File Lists by name

    //=========================================== section A ===============================================
    g_try_routine = "main before 2.1";
    //  2.1.	Generate source File List (local)
    CConcurrency::compare_shared_memory();                                                                             //#56
    printf (MESS_GEN_FLIST, "source");
    CTreeList source_list(&source_host, "source list");
    source_list.generate( HT_source);            // parameter has no effect
    g_try_routine = "main after source_list.generate";

    //following routine marks empty excluded folders as filetype 'none':
    //??? source_list.excluded_dir_is_empty ();                                                                     //#28.5
    Trace2 source_list.print ("source dir list");

    printf (MESS_GEN_FLIST, "target");
    CTreeList target_list(&target_host, "1st target list");

    if ( fastmode )
    {                                            // yes
      // 2.2.	if statusfile exists, generate target list from it (fast mode)
      g_try_routine = "main before 2.2";
      printf(MESS_FAST_ACTIVE);

      if ( ! target_list.generate( fc) )   // generate from fast-container
      {
        printf(MESS_FAST_OFF);
        target_list.generate( HT_target);        // parameter has no effect
        fastmode = NULL;
      }
    }
    else
    {                                             // no
      // 2.3.  if not then generate target list from target address (remote)
      target_list.generate( HT_target);
    }

    Trace2 target_list.print("target dir list");
    if ( g_interrupt ) throw 2;

    //	3.  Balance the File Lists and set the Task Status
    //	    Both File Lists are merged to the Task File List

                //O target_list.merge( source_list );                        // action list = target list
    g_try_routine = "main before 3";
    source_list.merge (target_list);                        // action list = source list
    Trace2 source_list.print ("merged dir list");

    //	4.	Linearize the File List
    //      update none-status: inherit status from parent dir

    g_try_routine = "main before 4";
    source_list.m_rootnode.info.name = "";                  // pathof() returns the relative pathes now
    target_list.m_rootnode.info.name = "";

                  //O CLinearList file_list (target_list);
    CLinearList file_list (source_list);
    Trace2 file_list.print ("1+++Linearized list");
                            //O int actions = file_list.check ();                     // something to do ?                              //#33
                            //O      printf ("\n nr actions: %d\n", actions); //mess. not meaningful: not all actions are counted

    //	5.	Sort the File List by size
    g_try_routine = "main before 5";
    CConcurrency::compare_shared_memory();                                                                             //#70.2
    file_list.m_list->sort ();

    Trace file_list.print ("T\n1objects sorted by size:\n\n");

    //	6.	Do the Upload job
    g_try_routine = "main before 6";
    // printf (MESS_START_XFER);                                                                              //#86.3

    if ( cfg->s_params.settings.checkonly )
    {
      file_list.show_actions ();
    }
    else
    {
      //file_list.show_actions ();                          //test-only
      CConcurrency::compare_shared_memory();     //moved from file_list.upload                                         //#70.2

     /****************/
      file_list.upload ();
     /****************/

      CConcurrency::compare_shared_memory();
      CConnections::wait_for_all ();

    }//end-if checkonly or not

    //end-section A
    //========================================================================================================

    //  7.  If 2.2 was performed (fast mode), generate target list from target address (remote)

               // why??? cfg->deactivate_shared_memory();                                                     //#70.2                     //#56

    if ( fc )     // section B
    {
     g_try_routine = "main before 7";

     CConcurrency::compare_shared_memory();                                                                  //#70.2
     printf(MESS_FAST_START_2);
                     //O CHost source_host (cfg->s_params.source);
      // 7.1   generate 2nd target list from real addresses
      CHost target_host (cfg->s_params.target, "target");                                                    //#87.3
    if (!target_host.m_ok)
    {
      printf("EConnection failed; synchronization stopped.");
      g_errors_encountered = true;
      break;
    }
      printf (MESS_GEN_FLIST, "2nd (the real) target");

      CConcurrency::compare_shared_memory();                                                                 //#70.2
      CTreeList target_list2(&target_host, "2nd target list");
      target_list2.generate(HT_target);
      Trace2 target_list2.print ("Target dir list 2");

      // 7.2   generate 2nd source list from source address (local)
      printf (MESS_GEN_FLIST, "2nd (repeated) source");
      CTreeList source_list2(&source_host, "2nd source list");

      CConcurrency::compare_shared_memory();                                                                           //#70.2
      source_list2.generate( HT_source);
      Trace2 source_list2.print("Source dir list 2");

      // 7.3   merge the 2nd source and target lists
      CConcurrency::compare_shared_memory();                                                                           //#70.2
      source_list2.merge (target_list2);                        // action list = source list
      Trace2 source_list2.print("Merged dir list 2");

      // 7.4   create statusfile out off the 2nd merged list
      printf ("ICreate statusfile");
      if ( ! write_container( source_list2, fc) )
        printf (MESS_FAST_FAILED);

      printf ("Tstatusfile created");

      if ( fastmode )
      {
        printf(MESS_FAST_REPEAT);
                     ///O cfg->reactivate_shared_memory();                                                    //#56#70.2

        // 7.4   Repeat step 3 - 6 with the 2nd lists
        //	7.4-3.  Balance the File Lists and set the Task Status
        //	        Both File Lists are merged to the Task File List

        //	7.4-4.	Linearize the File List
        //      update none-status: inherit status from parent dir

        source_list2.m_rootnode.info.name = "";                  // pathof() returns the relative pathes now
        target_list2.m_rootnode.info.name = "";

        CConcurrency::compare_shared_memory();                                                                         //#70.2
        CLinearList file_list( source_list2);
          Trace2 file_list.print("2+++ 2nd Linearized list");

        //O int actions = file_list.check();                     // something to do ?     //#33
        //D  printf ("\n nr actions: %d\n", actions); //mess. not meaningful: not all actions are counted

        //	7.4-5.	Sort the File List by size
        CConcurrency::compare_shared_memory();                                                                         //#70.2
        file_list.m_list->sort();

        Trace2 file_list.print("2sorted file list by size");

        //	7.4-6.	Do the Upload job
        // printf (MESS_START_XFER);                                                                          //#86.3

        if ( ! cfg->s_params.settings.checkonly )
        {
          CConcurrency::compare_shared_memory();     //moved from file_list.upload                                     //#70.2

         /****************/
          file_list.upload ();
         /****************/
          CConnections::wait_for_all ();
        }//end-if checkonly or not
        printf( MESS_FAST_END);
      }//end-if fast mode
    }//end-statusfile -- section B

    g_try_routine = "main before end-try";
    }
    while (false);
  }//end-try
                       //###try{}
  ///////////// Error handling //////////////////////////////////////////////

  catch (CFileException* pEx)
  {
    printf ("EError on file %s, cause: %d", pEx->m_strFileName, pEx->m_cause);
    g_errors_encountered = true;
  }

  catch (int errlev)
  {
    g_STATUS = "ERROR";
    if ( g_xfer_errors == 0 ) g_xfer_errors = 1; // just to avoid *ERRORS=0
    printf( MESS_ERROR_CATCH_INT, errlev, g_current_target, g_try_routine);
    switch ( errlev )
    {
      case 1: g_STATUS = "NOTRUN", ++errlev;              break;
      case 2: g_errors_encountered = true;                break;
      case 3: ++g_ERRORS_FILES_INTR;
              printf( MESS_ERROR_INTR, g_current_target); break;

      case 4: printf( MESS_TERM_FTPERROR);                break;                                              //#89
    }
  }

  catch (LPCTSTR p_target)
  {
    printf( MESS_ERROR_INTR, p_target);
    ++g_ERRORS_FILES_INTR;
  }
  catch (CMemBreak)    // defined in config.h
  {
    printf( MESS_JOB_RESTARTED, cfg->s_params.settings.config);                                               //#80
    g_STATUS = "BREAK";
    g_errors_encountered = true;
  }
  catch (...)
  {
    printf( MESS_ERROR_EXCEPT, g_try_routine);
    g_STATUS = "NOTRUN";
    g_errors_encountered = true;
    ++g_ERRORS_UNEXPECTED;
  }

  /////////////  Terminating handling   ////////////////////////////////////////////

  try                                                                                                         //#46
  {
    LOG_resume_printf();   // eventually log is suspending due to maxlines
    if (g_errors_encountered)
    {
      if (g_xfer_errors == 0)
      {
        g_xfer_errors = 1;
      }
    }
    if (g_STATUS.IsEmpty())
    {
      g_STATUS = g_xfer_errors > 0 ? "ERROR" : "OK";
    }

    if ( strcmp(g_STATUS, "OK") == 0 && g_FILES_SKIPPED + g_FILES_COPIED + g_FILES_DELETED +
                                        g_FOLDERS_CREATED + g_FOLDERS_REMOVED == 0 )
      printf (MESS_UP_TO_DATE);

    printf (MESS_ELAPSED, (GetTickCount () - dwTime) / 1000.0);
    printf (MESS_THREADS_USED, CConnections::threads_used);

    if ( g_errors_encountered )
      printf (MESS_TERM_ERRORS,  PROGRAM_NAME, PROGRAM_VERSION, PROGRAM_RELEASE);
    else if ( g_xfer_errors > 0 )
      printf (MESS_TERM_XFER_ERRORS, PROGRAM_NAME, PROGRAM_VERSION, PROGRAM_RELEASE, g_xfer_errors);
    else
      printf (MESS_TERM_SUCCESS, PROGRAM_NAME, PROGRAM_VERSION, PROGRAM_RELEASE);

    //??? printf (MESS_TERM_LINE);                                                                            //#76
    //??? printf ("L\n\n");  // 3 lines in logfile after termination

    // standardized statistic lines without timestamps...  (log type "R")
    time = CTime::GetCurrentTime();
    g_TIME_END = time.Format("%Y-%m-%d %H:%M:%S");

    printf(MESS_REPORT_TIME_START          ,  g_TIME_START          );
    printf(MESS_REPORT_TIME_END            ,  g_TIME_END            );
    printf(MESS_REPORT_xfer_errors         ,  g_xfer_errors         );
    printf(MESS_REPORT_xfer_warnings       ,  g_xfer_warnings       );
    printf(MESS_REPORT_STATUS              ,  g_STATUS              );
    printf(MESS_REPORT_ERRORS_UNEXPECTED   ,  g_ERRORS_UNEXPECTED   );
    printf(MESS_REPORT_ERRORS_FILES_INTR   ,  g_ERRORS_FILES_INTR   );
    printf(MESS_REPORT_ERRORS_CHECKDIR_INTR,  g_ERRORS_CHECKDIR_INTR);
    printf(MESS_REPORT_ERRORS_ACCESSDENIED ,  g_ERRORS_ACCESSDENIED );
    printf(MESS_REPORT_ERRORS_FILEINUSE    ,  g_ERRORS_FILEINUSE    );
             //  printf(MESS_REPORT_ERRORS_FILESIZE     ,  g_ERRORS_FILESIZE   );                // todo
             //  printf(MESS_REPORT_ERRORS_FILEPATH     ,  g_ERRORS_FILEPATH   );                // todo
    printf(MESS_REPORT_FILES_COPIED        ,  g_FILES_COPIED       );
    printf(MESS_REPORT_FILES_DELETED       ,  g_FILES_DELETED      );
    printf(MESS_REPORT_FILES_SKIPPED       ,  g_FILES_SKIPPED      );
    printf(MESS_REPORT_FOLDERS_CREATED     ,  g_FOLDERS_CREATED    );
    printf(MESS_REPORT_FOLDERS_REMOVED     ,  g_FOLDERS_REMOVED    );
    //?  printf(MESS_REPORT_END_LOG);                                                                         //#76

    //O CConcurrency::compare_shared_memory();                                                                //#70.2

    printf (NULL); // close log file
    #undef printf

    if (CConfig::s_params.settings.logurl)
    {
      if (CConfig::s_params.settings.logfile)
      {
        RetryPolicy policy =
        {
          CConfig::s_params.settings.logretryattempts,
          CConfig::s_params.settings.retrydelay,
          CConfig::s_params.settings.retrymaxdelay
        };
        if (report(CConfig::s_params.settings.logurl,
                   CConfig::s_params.settings.logfile,
                   CConfig::s_params.settings.logpostparam, policy))
        {
          printf(MESS_REPORT_OK);
        }
        else
        {
          printf(MESS_REPORT_ERROR);
          g_errors_encountered = true;
        }
      }
    }
    delete cfg;
    if (g_errors_encountered)
    {
      return 1;
    }
    return g_xfer_errors > 0 ? 1 : 0;
  }//end-try
  catch (char *errmess)                                                                                       //#46
  {
    printf( MESS_ERROR_REPORT, errmess);
    return 1;
  }

  }//end-main


/*******************************************************************************************/
BOOL WINAPI CtrlHandler (DWORD fdwCtrlType)        // scheint falsch zu sein !           ???
{
  static bool first_try = true;
  char   *reason;

  if ( first_try  )
    first_try = false;
  else
  {
    printf (MESS_2nd_INTR);
    char answ = getchar ();
    if ( toupper (answ) == 'N' ) return FALSE;
  }

  switch (fdwCtrlType)                                                               //#28.4
  {
    case CTRL_C_EVENT:        reason = "Ctrl-C";         break;
    case CTRL_CLOSE_EVENT:    reason = "Ctrl-Close";     break;
    case CTRL_BREAK_EVENT:    reason = "Ctrl-Break";     break;
    case CTRL_LOGOFF_EVENT:   reason = "Ctrl-Logoff";    break;
    case CTRL_SHUTDOWN_EVENT: reason = "Ctrl-Shutdown";  break;
    default:                  reason = "Ctrl-Other";        // return FALSE;
  }

  //---CConnections::quit (true);                           // true: emergency

  printf (MESS_TERM_ABORT, reason);

  g_interrupt = true;
  SetEvent (CConnections::m_common);

  return TRUE;
}//end- CtrlHandler
