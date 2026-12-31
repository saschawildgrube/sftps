/* doc----------------------------------------------------------------
:Project.   SFTPS: Savvy FTP Synchronizer
:Program.   text.h
:PrType.    header file
:Title.     message texts
:Version.   2.4
:Author.    Max Wildgrube
:Copyright.
:Language.  MS C++
:Compiler.  MS VC++ 6.0
:Created.   2003-05-24

:Changes.
: yyyy-mm-dd ### description
: ---------- --- -------------------------------------------------------------------------------------------
: 2016-05-23 #89 unconditionally stop when FTP access error
: 2016-06-14 #89.2 reactivate messages for successful connnections
: 2016-05-23 #88 checking target with testfile (external drive problem)
: 2016-02-28 #85 new line after success message
: 2015-09-17 #75
: 2015-07-12 #73.1 resume logging message was printed directly on sysout
: 2015-05-16 #67 statusfile is ignored for local to local transmission
: 2015-05-22 #65 some adaptions message type vs loglevel
------------------------------------------------------------------------------------------------------------*/
#ifndef    h_text
#define    h_text

#define COMPILE_DATE    __DATE__
#define NEW_SUFFIX      "_+new+_"
/*
*  The first char in following messages will not printed, but serves as
*  a condition for printing:
*                -  unconditionally on console
*                H	verbose-only messages (hints)
*                I  informational messages
*                E	start/end & error-messages
*                C	config-parms
*                D	dir-actions
*                X	xfer-actions
*                F	failed xfer-actions
*                R	report messages (to send to ftp-server)
*                T  debug messages (trace)
*                K  console-only messages
*                *  dummy/inactive: to switch on/off in text_h
*                ~  on 2nd position: print on same line on console (ignored on logfile)
*/

#define MESS_START             "%s%s %s.%d, built %s, FTPLIB Version %d\n" // 1st param log code              //#75
#define MESS_LOGFILE           "KLogfile %s is used"
#define MESS_LOG_STOP          "Logging suspended due to maximum of %d lines exceeded\n"  //no type char!     //#73.1
#define MESS_LOG_RESUMED       "CLogging resumed..."                          // C goes only to logfile       //#73.1
#define MESS_BREAK             "IBreak event thrown"
#define MESS_2nd_INTR          "-Do you really force interruption without proper cleanup? \n" \
                               "you may wait about 1 min before you start again!\n"           \
                                  "Type in: Y or N:"
#define MESS_CONFIG            "IConfiguration file %s is used."   //only on console-no log file opened yet   //#75.2
#define MESS_FTP_RESPONSE      "I\nFTP responds: '%s'"
#define MESS_XFER_ABORTED      "F\nFile transfer interrupted!"
#define MESS_ABORTED           "E\nSFTPS aborted because of a severe error"
#define MESS_IGNORED           "EFile object %s was ignored"                    // not used
#define MESS_AFTER_TRIES       "I...after %d tries"

#define MESS_CHECK_DIR         "TCheck %d       %s"
#define MESS_CHECKONLY         "I\ncheckonly is set: show the actions to do only:\n"
#define MESS_CHECKONLY_EXCLUDED_FILES \
                               "I\nExcluded files (checkonly)..."
#define MESS_DO_JOB            "I\ndo the %s job...\n"
#define MESS_ELAPSED           "IElapsed time: %.2f seconds"
#define MESS_END_ACTION        "DEnd %s"
#define MESS_EMPTY_ROOT        "INo files found in %s"
#define MESS_CONNECT           "IConnect %s %s%s"    // source|target ftpserver rootdir                       //#87.3#89.2
#define MESS_TESTFILE          "H%s testfile is: %s"
#define MESS_PREACTION         "*%-8s   0%% %s"                                                               //#87.1
#define MESS_ACTION            "X~%-8s 100%% %s  (%I64d KB)"
#define MESS_DELETE            "XDelete        [%s] %s"
#define MESS_REMOVE            "XRemove        %s/"
#define MESS_CREATE            "XCreate        %s/"

#define MESS_WARN_UNICODE      "non-ANSI chars in filename cannot be handled by SFTPS"  // will be used for %s
#define MESS_WARN_INCNOTCONS   "IOne or more includes may not have been considered due to access restrictions on excluded directories"

// concurreny shared memory...
#define MESS_ERROR_MAPVIEW     "ECould not map view of file (%d).\n"
#define MESS_ERROR_FILEMAP     "ECould not create file mapping object (%d).\n"

#define MESS_ERROR_CATCH_INT   "Eerrorlevel %d thrown after target %s in routine %s"
#define MESS_ERROR_NOACC       "FError: %s (access denied)"                                                   //#75
#define MESS_ERROR_PARAM       "EError: Param '%s' not allowed in config file '%s'! "
#define MESS_ERROR_XFER        "%s       %s\n             ==> %s"
#define MESS_ERROR_REPORT      "\nError while reporting - %s"      // no flag
#define MESS_ERROR_EXCEPT      "EError: unexpected exception in %s"
#define MESS_ERROR_INTR        "Finterrupted file: %s"
#define MESS_ERROR_NOMUTEX     "EError: could not create test-Mutex '%s'"
#define MESS_ERROR_ACTION      "E\nError (%04d): %s -- %s"
//#define MESS_ERROR_ASSERT      "EError: %s"
#define MESS_ERROR_CD          "EError: cannot set remote directory '%s' to current"
#define MESS_ERROR_CONFIG      "\nError: on configuration: file %s could not be opened"
#define MESS_ERROR_CONNECT     "EError: connect failed"
#define MESS_ERROR_CREATE_DIR  "EError: cannot create directory '%s'"
#define MESS_ERROR_PATHLEN     "FError: target path too long '%s'"
#define MESS_ERROR_CHECK_DIR   "EError: cannot check directory '%s'"
#define MESS_ERROR_DEL_FILE    "FError: cannot delete file '%s'"
#define MESS_ERROR_CLUDE       "EError in %sclude pattern \"%s\":only one '*' is allowed!"
#define MESS_ERROR_FILE        "FError: on local file: %s"
#define MESS_ERROR_LOAD        "EError: could not load Directory Tree from %s.tree"
#define MESS_ERROR_LOCKED      "F\nError:        %s -- file locked, new file has suffix '" NEW_SUFFIX "'"
#define MESS_ERROR_LOGIN       "EError: login failed"
#define MESS_ERROR_MAX_THREADS "EError: number of additional threads limited to %d!"
#define MESS_ERROR_DIFF_TYPE   "EError: one of %s is file the other is directory!"
#define MESS_ERROR_NO_ROOT     "EError: source and target directory must be specified!"
#define MESS_ERROR_REMOTE_TESTFILE     \
                               "EError: could not create local target testfile after %d trials!"                              //#88
#define MESS_ERROR_ROOT_NOT_EXISTS     \
                               "EError: %s root directory %s does not exists or is not accessible!"
#define MESS_ERROR_NO_THREAD   "EError: could not create a new thread!"
#define MESS_ERROR_PARSER      "\nError: configuration error: %s"
#define MESS_ERROR_PATH        "\nError: configuration error '%s': root directory must begin with a '/'!"
#define MESS_ERROR_REMOTE_TO_REMOTE    \
                               "EError: remote-to-remote balancing not supported yet!"
#define MESS_ERROR_REM_DIR     "EError: cannot remove directory '%s'"
#define MESS_ERROR_SEVERE      "\nError: severe program error (configuration)"
#define MESS_ERROR_STORE       "EError: cannot store Directory Tree to %s.tree"
#define MESS_ERROR_FAT32       "probably reason: file too big for FAT32"
#define MESS_ERROR_LAST_TIME   "EError         %s ==> could not check last-write-time"
#define ASSERT_CONNECT         "EError: could not connect to server %s!"

#define MESS_CLUDE_CONFIG_ONLY "EError: %sclude specification only allowed in the config file"
#define MESS_CLUDED_FILES      "C\nIncluded and excluded files:"
#define MESS_INEXCLUDED        "C%s      %s (%s) --- pattern: %s "
#define MESS_EXCLUDE           "DExclude       %s"
#define MESS_LOG_START         "ICurrent date and time: %s"
#define MESS_MUTEX_NAME        "IMutex Name: %s\n"
#define MESS_MUTEX_NAME_THREADS        \
                               "IMutex Name: %s, Action Threads=%d, Check Dir Threads=%d, Mode=%s\n"
#define MESS_NO_REMOTE_TIME    "EWarning: could not check check remote time (no config file)"
#define MESS_PARAMS            "C\nParams given:"
#define MESS_PARAMS_EXCLUDES   "C\nExclude list:\n"
#define MESS_REDUCE_THREADS    "INumber of threads reduced to %d"

#define MESS_TERM_FTPERROR     "EError: SFTPS aborted due to FTP-error\n"                                     //#89
#define MESS_TERM_ABORT        "\nError: SFTPS aborted by %s\n"
#define MESS_TERM_ERRORS       "E%s %s.%d terminated with errors\n"
#define MESS_TERM_XFER_ERRORS  "E%s %s.%d terminated with %d transfer errors\n"
#define MESS_TERM_LINE         "I\n============================================================="
#define MESS_TERM_SUCCESS      "I%s %s.%d terminated successfully\n"                                        //#85

#define MESS_THREADS_USED      "CThreads used: %d"
#define MESS_TIME_DIFF         "Cdifference is %s"
#define MESS_TIME_SITE         "C%s time is %s"
#define MESS_TREE_EMPTY        "IDirectory Tree file %s.tree is empty"
#define MESS_TREE_LOADED       "IDirectory Tree loaded from %s.tree"
#define MESS_TREE_STORED       "IDirectory Tree stored to %s.tree"
#define MESS_UP_TO_DATE        "I\n \n***********************************"     \
                               "\nAll files are up-to-date."                  \
                               "\n***********************************"
#define MESS_GEN_FLIST         "T\n--- Generate %s file list..."
#define MESS_START_XFER        "IStarting synchronization...\n"                                               //#85.3

// messages for fast mode:                                                                //
#define MESS_FAST_ACTIVE       "TFast mode is active"
#define MESS_FAST_OFF          "TFast mode is switched off!"
#define MESS_FAST_START_1      "TFast mode: start of 1st pass"
#define MESS_FAST_START_2      "TFast mode: start of 2nd pass"
#define MESS_FAST_END          "TFast mode: end of 2nd pass"
#define MESS_FAST_REPEAT       "IFast mode: repeating the job without the statusfile"
#define MESS_FAST_FAILED       "ICould not create statusfile!"
#define MESS_FAST_NOFILE       "Tstatusfile %s doesn't exists yet. Will be created on the 2nd step."
#define MESS_FAST_DEL_STATUS   "Tstatusfile %s deleted."
#define MESS_NOFAST_LOCAL      "Istatusfile is ignored for local to local transmission."                      //#67
#define MESS_JOB_RESTARTED     "IAnother SFTPS instance with config file: %s has been started. This one stops now."
#define MESS_SKIPPED           "ITransfer of %s skipped because another SFTPS instance is just transferring it."

// messages outside logfile:
#define MESS_REPORT_OK                    "Logfile sent to webservice\n"
#define MESS_REPORT_ERROR                 "Logfile could not be sent to webservice\n"
#define MESS_REPORT_TIME_START            "RTIME_START=%s"
#define MESS_REPORT_TIME_END              "RTIME_END=%s"
#define MESS_REPORT_xfer_errors           "RERRORS=%d"
#define MESS_REPORT_xfer_warnings         "RWARNINGS=%d"
#define MESS_REPORT_STATUS                "RSTATUS=%s"
#define MESS_REPORT_ERRORS_UNEXPECTED     "RERRORS_UNEXPECTED=%d"
#define MESS_REPORT_ERRORS_FILES_INTR     "RERRORS_FILES_INTR=%d"
#define MESS_REPORT_ERRORS_CHECKDIR_INTR  "RERRORS_CHECKDIR_INTR=%d"
#define MESS_REPORT_ERRORS_ACCESSDENIED   "RERRORS_ACCESSDENIED=%d"
#define MESS_REPORT_ERRORS_FILEINUSE      "RERRORS_FILEINUSE=%d"
#define MESS_REPORT_ERRORS_FILESIZE       "NERRORS_FILESIZE=%d"
#define MESS_REPORT_ERRORS_FILEPATH       "NERRORS_FILEPATH=%d"
#define MESS_REPORT_FILES_COPIED          "RFILES_COPIED=%d"
#define MESS_REPORT_FILES_DELETED         "RFILES_DELETED=%d"
#define MESS_REPORT_FILES_SKIPPED         "RFILES_SKIPPED=%d"
#define MESS_REPORT_FOLDERS_CREATED       "RFOLDERS_CREATED=%d"
#define MESS_REPORT_FOLDERS_REMOVED       "RFOLDERS_REMOVED=%d"
#define MESS_REPORT_END_LOG               "Iend-log"


#endif // h_text

