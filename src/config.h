
/* doc------------------------------------------------------------------
:Project.   SFTPS: Savvy FTP Synchronizer
:Program.   config.h
:PrType.    header file
:Title.     configuration
:Version.   1.2
:Author.    Max Wildgrube
:Copyright.
:Language.  ANSI-C++
:Compiler.
:Created.   2003-04-14
:Changes:
: yyyy-mm-dd ### description
: ---------- --- -------------------------------------------------------------------------------------------
: 2016-05-23 #88   checking target with testfile (external drive problem)
: 2016-05-06 #87.2 new debug config parameter FORCEUPLOAD
: 2015-08-27 #75.1 protocol of deletions on the technical level; cond. suppressing of deletions
: 2015-06-01 #69.2 new config parameter nonansi handling (UNICODE problem)
: 2015-05-22 #67 default loglevel=info now
:-----------------------------------------------------------------------------------------------------------
*/

#ifndef h_config
#define h_config

enum Log_Level
{  LL_silent = 1
 , LL_brief
 , LL_info
 , LL_verbose
 , LL_debug
 , LL_debug2
};

#define    TYPENAME                         "Savvy FTP Synchronizer Configuration File" // ID for registry
#define    TRY_COUNT                        6             // tries to create a target testfile                #88
#define    TRY_PAUSE                        3             // secs - pause betwenn two tries                   #88
#define    WAIT_TIMER                       INFINITE      // INFINITE | POLL_SINGLE_EVENT
#define    DEFAULT_MODE                     MODE_copy     // default for mod: MODE_sync | MODE_copy
#define    DEFAULT_LOGLEVEL                 LL_info       // default for loglevel                             //#67
#define    DEFAULT_NONANSI                  NONA_error    // default for non-ANSI message type                //#69.2
#define    PROGRESS_MODULO                  50            // for report a char for check directory            //#63
#define    PROGRESS_CHAR                    '.'           //
#define    COMMON_CONFIG                    "sftps.cfg"   // common for all if exists in the same dir as bin  //#75
const int  POLL_SINGLE_EVENT              = 2000;         // waiting time for single event in milliseconds    //#31
const int  XFER_TRIES_THRESHOLD           = 1000;         // abort program when reached
const int  RASTER_HUGEFILE_THRESHOLD      = 500000000;    // ca. 500MB    )                                   //#30.2
const int  RASTER_BIGFILE_THRESHOLD_LOCAL = 20000000;     // ca. 20MB      > used to decide the RASTER amount
const int  RASTER_BIGFILE_THRESHOLD_FTP   = 1000000;      // ca. 1MB      )
const int  RASTER_SMALL                   = 25;           // for size < RASTER_BIGFILE_THRESHOLD
const int  RASTER_BIG                     = 10;           // for size > RASTER_BIGFILE_THRESHOLD
const int  RASTER_HUGE                    = 5;            // for size > RASTER_HUGEFILE_THRESHOLD             //#30.2
const int  BIGFILE_THRESHOLD              = 100000;       // ca. 100 KB; >: no asynchron upload
const int  DEFAULT_FTP_PORT               = 21;           //? not used yet: fixed in ftplib
const int  DEFAULT_THREADS                = 5;            // default number of threads
const int  DEFAULT_THREADS_DIR            = 5;            // default number of threads for Check Dir
const int  MAX_THREADS                    = 20;           // maximal number of threads
const int  MAX_EXCLUDES_LEN               = 200;          // max. length of excludes list
const int  MAX_DIR_LEVEL                  = 30;           // max. deepness of directory hierarchy
const int  CALLBACKBYTES                  = 10000;        // to trigger progress info  // old: 100000         //#70.1
const int  IDLETIME                       = 1000;         // to trigger progress info -- not used
const int  MAX_PATH_LENGTH                = 500;          // buffer for g_current_target
const char TESTFILE []                    = "---testfile---";  // to check remote current time
const char DEFAULT_EXTENSION []           = ".ftps";      // used by register as default
const int  LOGMAXLINES                    = 1000;         // default for config.MAXLINES: limit for printf

// the syntax of the following templates is described in parse.h - there must be all in UPPER case:
static char *CONF_TEMPLATE_FILE = "X(;[SETTINGS] [SOURCE] [TARGET])"
   /* settings */ "KS(dummy) KX(LOGMODE;REPLACE EXTEND) KS(LOGFILE)"
                  "KS(LOGURL) KS(LOGPOSTPARAM) KN(MAXLINES)"
                  "KX(DISABLE; DELETIONS)"                                                                    //#75.1
                  "KN(THREADS) W(CHECKONLY) KS(EXCLUDE) KS(INCLUDE)"
                  "W(PAUSE) KX(MODE;SYNC COPY)"                                                               //#55.1#58
                  "W(dummy1) W(dummy2) W(dummy3) W(dummy4)"                                                   //#36
                  "KS(STATUSFILE) W(DEBUG) KX(LOGLEVEL;SILENT BRIEF INFO=INFORMATIONAL VERBOSE DEBUG DEBUG2)" //#46#54#57#61
                  "KX(NONANSI;ERROR WARNING)"                                                                 //#69.2
                  "W(FORCEUPLOAD)"                                                                            //#87.2
                  "KN(RETRYATTEMPTS) KN(LOGRETRYATTEMPTS) KN(RETRYDELAY) KN(RETRYMAXDELAY)"
   /* address  */ "KS(FTPSERVER) KN(PORT) KS(USER) KS(PASSWORD) KS(ROOTDIR) KX(PROTOCOL;AUTO SFTP FTP) KN(SFTPPORT) KS(HOSTKEY) KS(KNOWNHOSTS) KS(PRIVATEKEY) KS(KEYPASSPHRASE)"
                  ;
//----------------------------------------------------------------------------------------------
//  Attention: recognize the dummies in the 'settings' part. There must be the same number of
//  template entries XY(...) in the settings part of CONF_TEMPLATE_FILE and CONF_TEMPLATE
//  (somehow dirty, I know ;-(  )
//----------------------------------------------------------------------------------------------

static char *CONF_TEMPLATE =
     /* settings */ "S(CONFIG=-CONFIG) KX(LOGMODE=-LOGMODE;REPLACE EXTEND) KS(LOGFILE=-LOGFILE)"
                  "KS(LOGURL) KS(LOGPOSTPARAM) KN(MAXLINES)"
                  "KX(DISABLE; DELETIONS)"                                                                    //#75.1
                  "KN(THREADS=-THREADS) W(CHECKONLY=-CHECKONLY)"
                  "KS(EXCLUDE=-EXCLUDE) KS(INCLUDE=-INCLUDE)"
                  "W(PAUSE) KX(MODE=-MODE;SYNC COPY)"                                                         //#55.1
                  "W(HELP=-HELP=?) W(MORE=\?\?) W(REGISTER) W(UNREGISTER)"   // ??) is a trigraph for ]       //#36
                  "KS(STATUSFILE) W(DEBUG) KX(LOGLEVEL;SILENT BRIEF INFO=INFORMATIONAL VERBOSE DEBUG DEBUG2)" //#46#54#57
                  "W(dummy5)"                                                                                 //#69.2
                  "W(dummy6)"                                                                                 //#87.2
                  "KN(RETRYATTEMPTS) KN(LOGRETRYATTEMPTS) KN(RETRYDELAY) KN(RETRYMAXDELAY)"
     /* source */ "KS(-SOURCE_FTPSERVER=SOURCE_FTPSERVER)"
                  "KN(-SOURCE_PORT=SOURCE_PORT)"
                  "KS(-SOURCE_USER=SOURCE_USER) KS(-SOURCE_PASSWORD=SOURCE_PASSWORD)"
                  "KS(SOURCE=-SOURCE_ROOTDIR=SOURCE_ROOTDIR)"
                  "KX(SOURCE_PROTOCOL;AUTO SFTP FTP) KN(SOURCE_SFTPPORT) KS(SOURCE_HOSTKEY) KS(SOURCE_KNOWNHOSTS) KS(SOURCE_PRIVATEKEY) KS(SOURCE_KEYPASSPHRASE)"
     /* target */ "KS(FTPSERVER=-TARGET_FTPSERVER=TARGET_FTPSERVER)"
                  "KN(PORT=-TARGET_PORT=TARGET_PORT)"
                  "KS(USER=-TARGET_USER=TARGET_USER) KS(PASSW=-TARGET_PASSWORD=TARGET_PASSWORD)"
                  "KS(TARGET=-TARGET_ROOTDIR=TARGET_ROOTDIR)"
                  "KX(TARGET_PROTOCOL;AUTO SFTP FTP) KN(TARGET_SFTPPORT) KS(TARGET_HOSTKEY) KS(TARGET_KNOWNHOSTS) KS(TARGET_PRIVATEKEY) KS(TARGET_KEYPASSPHRASE)"
                  ;
                      // const char* doesn't work

#include "parser.h"
#include "log.h"
#include "text.h"
#include "_versions.h"


enum List_Type
{  LT_exclude = 1
 , LT_include
};

typedef struct
{
  char *ftpserver;         //  Source FTP server (if specified)
  long  port;              //  The port of the source (21 is default)
  char *user;              //  The username to login to source FTP server
  char *password;          //  The password of the source FTP server
  char *rootdir;           //  The source root folder

  long protocol;          // 0/2=SFTP only (default), 1=auto (SFTP first), 3=FTP only
  long sftpport;          // 0=22; separate from the legacy FTP port
  char *hostkey;          // verified SHA256:base64 fingerprint
  char *knownhosts;       // OpenSSH known_hosts file
  char *privatekey;       // optional private key file
  char *keypassphrase;    // optional private key passphrase (never logged)
} TAddress;

typedef struct
{
  char *config;            //  Uses the settings from specified file
  long  logmode;           //  open mode for logfile: 1=replace, 2=extend
  char *logfile;           //  Name of the log file
  char *logurl;            //  the complete URL to a webservice which archives logfiles
  char *logpostparam;      //  Name of the log file
  long  logmax;            //  maximum lines to printout on sysout
  long  disable;           //  for debugging: disable deletions: deletions of files will be generally suppressed
  long  threads;           //  Number of concurrent threads (0 def., 20 max.)
  long  checkonly;         //  simulate a run
  char *exclude;           //  Exclusions - file.txt, f*.txt, *.txt, f*, dir*/
  char *include;           //  Inclusions: exceptions from exclusions
  long  pause;             //  pause at end - for testing
  long  mode;              //  upload modus: sync or copy (=do not delete target-only objects)
                           //  removed: long  title;           //  title for the configuration file           //#54
  long  help;              //  explains the config file
  long  morehelp;          //  explains some specials of the config file
  long  regist;            //  register the configfile extension
  long  unregist;          //  unregister the configfile extension
  char *statusfile;        //  path of the container file for fast mode                                       //#47
  long  debug;             //  unspecific switch for debugging or testing new features
  long  loglevel;          //  1:SILENT, 2:BRIEF, 3:INFO 4:VERBOSE, 5:DEBUG, 6:DEBUG2                         //#57
  long  nonansi;           //  1:ERROR, 2:WARNING                                                             //#69.2
  long  forceupload;       //  force upload of files: simulate target is empty (empty traget treelist)        //#87.2
  long retryattempts;
  long logretryattempts;
  long retrydelay;
  long retrymaxdelay;
} TSettings;

typedef struct
{
  long       section;
  TSettings  settings;
  TAddress   address;

} TConfig_from_file;


typedef struct
{
  TSettings settings;
  TAddress  source;
  TAddress  target;
  long      threads_dir; // number of threads for directory check
  bool      check_excluded_dirs;                                                                              //#2.1

} TConfig;

struct CConfig
{
  static TConfig           s_params;
  static CStringContainer  s_exclude_list;
  static CStringContainer  s_include_list;
  //static CString           s_path;                                                                          //#80

  CStringContainer         m_string_container;
  bool                     m_ok;

  CConfig (char **argv);
  ~CConfig ();

  static CStringContainer *getPatternList( List_Type);
  static TConfig *getConfig();
  static bool     obsolete_checkMutex();                   // obsolete by 2.4
  static CString  m_mutex;                                 // used by concurrency
  void parse_config_file( char *config_file, char *config_file2 = NULL);   // internal                        //#75.2

protected:
  CParser *parser;
};//end-struct CConfig

class CMemBreak {};  // dummy class for shared memory exception handling

int stdlog                 (char *fmt);
int register_application   (const char *p_ext);
int unregister_application ();

enum Mode_Type
{
    MODE_sync    = 1
  , MODE_copy
  , NONA_error   = 1
  , NONA_warning = 2
};

enum Logmode
{
    LOGMODE_replace = 1
  , LOGMODE_extend
};

#endif // h_config

