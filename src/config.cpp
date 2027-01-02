/* doc----------------------------------------------------------------
:Project.   SFTPS: Savvy FTP Synchronizer
:Program.   config.cpp
:PrType.    function libyor.    Max Wildgrube
:Copyright.
:Language.  ANSI-C++
:Compiler.
:Created.   2003-04-14
:Changes:
: yyyy-mm-dd ### description
: ---------- --- -------------------------------------------------------------------------------------------
: 2016-05-06 #87.2 new debug config parameter FORCEUPLOAD
: 2015-10-31 #79.1 correction concurrency: name of shared memory was empty (memory not shared)
: 2015-08-27 #75.2 2nd configfile
: 2015-06-01 #69.1 error with ftp-testfile caused by new mutex name handling
: 2015-06-01 #69.2 new config parameter nonansi handling (UNICODE problem)
: 2015-05-28 #68.1 mutex name is the full path of the config file now
:-----------------------------------------------------------------------------------------------------------
*/
#define LINELEN 200     // max line length of configuration file

#include <afx.h>          //???
#include <stdio.h>
#include <memory.h>
#include <string.h>

#include "_versions.h"               // to force compiling
#include "config.h"
#include "parser.h"
#undef   printf   //  from log.h

TConfig          CConfig::s_params;
CStringContainer CConfig::s_exclude_list;
CStringContainer CConfig::s_include_list;
//CString          CConfig::s_path;                                                                           //#80
CString          CConfig::m_mutex;
//bool             CConfig::m_active;
//CString          CConfig::m_timestamp;
//HANDLE           CConfig::m_memhandle;
//char            *CConfig::m_memory;

//obsolete: extern bool parse_option_remove_parenthesis;
CStdioFile        *g_logfile;
TConfig_from_file  g_file_params;
bool               g_2nd_config_used = false;
bool               c_remove_last_slash = true;

void prompt         (void) {printf ("\ntype enter key to terminate..."); getchar ();}
void print_usage    ();
void print_help     ();
void print_morehelp ();
int  filelog        (const char *fmt);

/********************************************************************/
void normalize (char *p_dir, bool p_remove_last_slash)     // ... of directory pathes
{
  if ( p_dir == NULL ) return;
  static char curr_dir[] = ".";

  int lastpos = strlen( p_dir) - 1;
  if ( lastpos < 0 )
  {
    p_dir = curr_dir;
    return;
  }

  char *curs = p_dir;

  while ( *curs ) { if ( *curs == '\\' ) *curs = '/'; ++curs; }

  if (p_remove_last_slash)
  {
    if (lastpos > 0)
    {
      if (p_dir[lastpos] == '/')
      {
        p_dir[lastpos] = 0;
      }
    }
  }

}//end- normalize

/********************************************************************/
void handle_section (long p_section, TConfig &p_to, TConfig_from_file &p_from)
{                                     // transfer from-file settings to common setting
  static TAddress NULL_ADDRESS;

  switch ( p_section )
  {
  case 1: // settings
    p_to.settings  = p_from.settings;
    break;
  case 2: // source
    p_to.source    = p_from.address;
    p_from.address = NULL_ADDRESS;
    break;
  case 3: // target
    p_to.target    = p_from.address;
    p_from.address = NULL_ADDRESS;
    break;
  }//end-switch old_section
}//end- handle_section

/********************************************************************/
CConfig::CConfig (char **p_argv)
{
  m_ok = true;

  try
  {
    //-- obsolete: parse_option_remove_parenthesis = false;

	  parser = new CParser (CONF_TEMPLATE);

    memset (&s_params, 0, sizeof s_params);   // preset all params to zero as default

    // setting defaults:
    s_params.source.port            = DEFAULT_FTP_PORT;
    s_params.target.port            = DEFAULT_FTP_PORT;
    s_params.settings.mode          = DEFAULT_MODE;
    s_params.settings.loglevel      = DEFAULT_LOGLEVEL;
    s_params.settings.logmode       = LOGMODE_replace;
    s_params.settings.logmax        = LOGMAXLINES;

    s_params.settings.retryattempts = 4;
    s_params.settings.logretryattempts = 4;
    s_params.settings.retrydelay = 5;
    s_params.settings.retrymaxdelay = 60;

    // parsing command line parameters
    int rc = parser->parse ((long *)&s_params, parser->parmjoin (p_argv), &m_string_container);

    switch ( rc )
    {
      case PRS_RC_ok    : break;
      case PRS_RC_empty : print_usage (); m_ok = false; return;
    }

    if ( s_params.settings.help )     { print_help     ();  m_ok = false; return; }
    if ( s_params.settings.morehelp ) { print_morehelp ();  m_ok = false; return; }

    if ( s_params.settings.regist )
    {
      CString ext = DEFAULT_EXTENSION;

      if ( s_params.settings.config )
      {
        printf ("IYou want to register the extension of your Configuration file \"%s\" to the Windows registry",
        s_params.settings.config);

        ext     = s_params.settings.config;
        int dot = ext.Find (".");
        if ( dot > -1 ) ext = ext.Mid (dot);
      }
      register_application ((LPCTSTR)ext);
      m_ok = false; return;  // false stops the main program
    }

    if ( s_params.settings.exclude )
    {
      printf (MESS_CLUDE_CONFIG_ONLY, "ex");
      m_ok = false;
      return;
    }
    if ( s_params.settings.include )
    {
      printf (MESS_CLUDE_CONFIG_ONLY, "in");
      m_ok = false;
      return;
    }

    memset( &g_file_params, 0, sizeof g_file_params);  // preset all params to zero as default
    // setting defaults:
    g_file_params.settings.logmode  = LOGMODE_replace;
    g_file_params.settings.mode     = s_params.settings.mode;
    g_file_params.settings.logmax   = s_params.settings.logmax;
    g_file_params.settings.loglevel = DEFAULT_LOGLEVEL;
    g_file_params.settings.nonansi  = DEFAULT_NONANSI;                                                        //#69.2
    g_file_params.settings.retryattempts = s_params.settings.retryattempts;
    g_file_params.settings.logretryattempts = s_params.settings.logretryattempts;
    g_file_params.settings.retrydelay = s_params.settings.retrydelay;
    g_file_params.settings.retrymaxdelay = s_params.settings.retrymaxdelay;
    g_file_params.address.port      = DEFAULT_FTP_PORT;

    if ( s_params.settings.config )
    {
      parse_config_file( s_params.settings.config, COMMON_CONFIG);  // returns m_mutex                        //#75.2

      if ( ! m_ok ) return;

      //O s_name.MakeLower();
      //O int ix = s_name.Find(".");
      //O s_name = s_name.Left(ix);

      // m_mutex was set inside parse_config_file (side-effect!)                                //#79.1
      m_mutex.Replace('\\', '~');                                                                             //#68.1
      m_mutex.Replace(':', '~');                                                                              //#68.1                                                                                                              //#69.1-end

      // parsing cmd line again to override s_params of config file:
      s_params.settings.exclude = NULL;
      s_params.settings.include = NULL;
      parser->parse ((long *)&s_params, parser->parmjoin (p_argv), &m_string_container);
    }//end-if config-file


    // initialize logfile:

    if ( s_params.settings.logfile )
    {
      g_logfile = new
        CStdioFile ( s_params.settings.logfile
                   , CFile::modeCreate
                   | ( s_params.settings.logmode == LOGMODE_extend ? CFile::modeNoTruncate : 0 )
                   | CFile::modeWrite  | CFile::typeText | CFile::shareDenyNone);

      g_logfile->SeekToEnd ();
    }

    LOG_printf( MESS_START, "L", PROGRAM_NAME, PROGRAM_VERSION, RELEASE, get_build_timestamp());
    LOG_printf( MESS_LOGFILE, s_params.settings.logfile);

    if ( s_params.settings.pause )  atexit (prompt);


    // checking some params and dependencies:

    if ( ! s_params.source.rootdir || ! s_params.target.rootdir )
    {
      printf (MESS_ERROR_NO_ROOT);
      if ( ! s_params.settings.config )
      {
        print_usage ();
      }
      m_ok = false;
    }

    long *retryValues[] =
    {
      &s_params.settings.retryattempts, &s_params.settings.logretryattempts,
      &s_params.settings.retrydelay, &s_params.settings.retrymaxdelay
    };
    const long retryLimits[] =
    {
      100, 100, 3600, 3600
    };
    for (int i = 0; i < 4; ++i)
    {
      if (*retryValues[i] < 1)
      {
        printf("ERetry settings must be positive (use attempts=1 to disable retries).");
        m_ok = false;
        *retryValues[i] = 1;
      }
      if (*retryValues[i] > retryLimits[i])
      {
        printf("ERetry settings exceed limits: 100 attempts, 3600 seconds.");
        m_ok = false;
        *retryValues[i] = 1;
      }
    }
    if (s_params.settings.retrymaxdelay < s_params.settings.retrydelay)
    {
      printf("Eretrymaxdelay must be at least retrydelay.");
      m_ok = false;
      s_params.settings.retrydelay = 1;
    }

    normalize (s_params.source.rootdir, c_remove_last_slash);
    normalize (s_params.target.rootdir, c_remove_last_slash);

    if ( s_params.source.ftpserver && s_params.target.ftpserver )
    {
      printf (MESS_ERROR_REMOTE_TO_REMOTE);
      m_ok = false;
    }

    if ( s_params.settings.threads == 0 )
    {
      s_params.settings.threads = DEFAULT_THREADS;
      s_params.threads_dir      = DEFAULT_THREADS_DIR;
    }
    else
    {
      s_params.threads_dir      = s_params.settings.threads;
    }

    if ( s_params.settings.threads > MAX_THREADS )
    {
      printf (MESS_ERROR_MAX_THREADS, MAX_THREADS);
      m_ok = false;
    }

  }//end-try

  catch (CParser *err)
  {
    printf (MESS_ERROR_PARSER, err->parserr());
    print_usage ();
    m_ok = false;
  }

  catch (CFileException *err)
  {
    printf (MESS_ERROR_CONFIG, static_cast<LPCTSTR>(err->m_strFileName));
    m_ok = false;
  }

  catch (...)
  {
    printf (MESS_ERROR_SEVERE);
    m_ok = false;
  }

#define printf LOG_printf  // loglevel should be defined now!

  if ( m_ok )                                                                                                   //#57
  {
    CString loglevels = LOGLEVELS;

    const char *PASSMASK  = "***********";
    printf (MESS_PARAMS);

    printf ("Cconfig=%s",               s_params.settings.config);
    if ( g_2nd_config_used )
      printf ("C2nd config=%s",         COMMON_CONFIG);
    printf ("Clogmode=%s",              s_params.settings.logmode == 1 ? "replace" : "extend");
    printf ("Clogfile=%s",              s_params.settings.logfile);

    if ( s_params.settings.logurl )
    {
      printf ("Clogurl=%s",             s_params.settings.logurl);
      printf ("Clogpostparam=%s",       s_params.settings.logpostparam);
    }
    if ( s_params.settings.statusfile )
    {
      printf ("Cstatusfile=%s",         s_params.settings.statusfile);
    }

    printf ("Cmaxlines=%d",             s_params.settings.logmax);
    printf ("Cloglevel=%s",             (LPCTSTR)loglevels.Mid( s_params.settings.loglevel * 10, 10));        //#65
    printf ("Cmode=%s",                 s_params.settings.mode == 1 ? "sync": "copy");
    printf ("Cnonansi=%s",              s_params.settings.nonansi == 2 ? "warning": "error");                 //#69.2
    printf ("Cdisable=%d (1:deletions)",s_params.settings.disable);                                           //#75.2
    printf ("Cthreads=%d",              s_params.settings.threads);
    printf ("Cretryattempts=%ld",       s_params.settings.retryattempts);
    printf ("Clogretryattempts=%ld",    s_params.settings.logretryattempts);
    printf ("Cretrydelay=%ld",          s_params.settings.retrydelay);
    printf ("Cretrymaxdelay=%ld",       s_params.settings.retrymaxdelay);
    printf ("Ccheckonly=%d",            s_params.settings.checkonly);
    printf ("Cpause=%d",                s_params.settings.pause);
    //printf ("C-exclude=%s",           s_params.settings.exclude);

    if ( s_params.source.ftpserver )
    {
      printf ("Csource_ftpserver=%s",   s_params.source.ftpserver);
      printf ("Csource_port=%d",        s_params.source.port);
      printf ("Csource_protocol=%s", s_params.source.protocol == 3 ? "ftp" : s_params.source.protocol == 1 ? "auto" : "sftp");
      printf ("Csource_sftpport=%ld", s_params.source.sftpport ? s_params.source.sftpport : 22);
      printf ("Csource_user=%s",        s_params.source.user);
      printf ("Csource_password=%s",    PASSMASK);               //s_params.source.password);
    }
    printf ("Csource_rootdir=%s",       s_params.source.rootdir);

    if ( s_params.target.ftpserver )
    {
      printf ("Ctarget_ftpserver=%s",   s_params.target.ftpserver);
      printf ("Ctarget_port=%d",        s_params.target.port);
      printf ("Ctarget_protocol=%s", s_params.target.protocol == 3 ? "ftp" : s_params.target.protocol == 1 ? "auto" : "sftp");
      printf ("Ctarget_sftpport=%ld", s_params.target.sftpport ? s_params.target.sftpport : 22);
      printf ("Ctarget_user=%s",        s_params.target.user);
      printf ("Ctarget_password=%s",    PASSMASK);               //s_params.target.password);
    }
    printf ("Ctarget_rootdir=%s",       s_params.target.rootdir);

    printf ("C");

    if ( ! s_exclude_list.isEmpty () )
    {
      printf ("C\nexclude list:");

      for (CStringNode *n = s_exclude_list.getFirst (); n; n = s_exclude_list.getNext ())
        printf ("C  \"%s\"", n->info);
    }//show exclude list

    if ( ! s_include_list.isEmpty () )
    {
      printf ("C\ninclude list:");

      for (CStringNode *n = s_include_list.getFirst (); n; n = s_include_list.getNext ())
        printf ("C  \"%s\"", n->info);
    }//show exclude list
    printf ("C");
  }//end-if verbose

  if ( s_params.source.ftpserver && s_params.source.rootdir [0] != '/' )
  {
    printf (MESS_ERROR_PATH, "source");
    m_ok = false;
  }

  if ( s_params.target.ftpserver && s_params.target.rootdir [0] != '/' )
  {
    printf (MESS_ERROR_PATH, "target");
    m_ok = false;
  }
}//end CConfig constructor

/********************************************************************/
CConfig::~CConfig ()
{
  delete parser;

  if ( g_logfile )
  {
    g_logfile->Close ();
    delete g_logfile;
    g_logfile = NULL;
  }
}

/********************************************************************/
TConfig *CConfig::getConfig ()
{
  return &s_params;
}

/********************************************************************/
CStringContainer *CConfig::getPatternList (List_Type p_listType)
{
  switch ( p_listType )
  {
  case LT_exclude : return &s_exclude_list;
  case LT_include : return &s_include_list;
  }
  return 0;
}

/********************************************************************/
void CConfig::parse_config_file(char *config_file, char *config_file2)                                        //#75.2
{              // param p_highest_section (default: 3) is also used as indicator for the 2nd config (value: 1)

    CStdioFile cfg (config_file, CFile::modeRead);
                                                                                                              //#69.1-begin
    if ( ! cfg ) return;
    printf (MESS_CONFIG, config_file);                                                                        //#75.2

    m_mutex = cfg.GetFilePath();                                                                              //#79.1

    g_2nd_config_used = false;
    CStdioFile cfg2;
    if ( config_file2 )
    {
      if ( cfg2.Open(config_file2, CFile::modeRead) )
      {
        printf (MESS_CONFIG, config_file2);
        g_2nd_config_used = true;
      }
    }

    CParser parser2( CONF_TEMPLATE_FILE);
    char line[ LINELEN];
    long old_section   = 0;
    long node_sections = 0;

    while ( cfg.ReadString( line, LINELEN) || (g_2nd_config_used && cfg2.ReadString( line, LINELEN)) )
    {                         // after reading main cfg file continue with 2nd if exists
      g_file_params.section          = 0;
      g_file_params.settings.exclude = NULL;
      g_file_params.settings.include = NULL;

      int rc = parser2.parse ((long *)&g_file_params, line, &m_string_container);

      if ( g_file_params.section != 0 )
      {

        /************************
        if ( g_file_params.section > p_highest_section )                                                      //#75.2
        {
          printf(MESS_ERROR_PARAM, line, COMMON_CONFIG);
          throw 2;
        }
        ***********************/

        handle_section (old_section, s_params, g_file_params);    // copy g_file_params to the related s_params.section
        old_section = g_file_params.section;
        if ( old_section > 1 ) ++ node_sections;                                                                             //#75.2

      }//end-if section

      if ( g_file_params.settings.exclude )
      {
        normalize( g_file_params.settings.exclude, ! c_remove_last_slash);

        // check if only one '*' in pattern
        char *next = strchr (g_file_params.settings.exclude, '*');
        if ( next && strchr (++next, '*'))
        {
          printf (MESS_ERROR_CLUDE, "ex", g_file_params.settings.exclude);
          m_ok = false;
          return;
        }

        //O char *cursor = g_file_params.settings.exclude;                                                    //#69
        //O while ( *cursor ) { *cursor = tolower (*cursor); ++cursor; }                                      //#69

        CStringNode *sn = new CStringNode( g_file_params.settings.exclude, false);
               // 2nd param prevents deleteing a "foreign" node info on destruction time:
               // This string belongs also to the global parser StringContainer

        s_exclude_list.addTail (sn);
      }//end-exclude list

      if ( g_file_params.settings.include )
      {
        normalize( g_file_params.settings.include, ! c_remove_last_slash);

        // check if only one '*' in pattern
        char *next = strchr (g_file_params.settings.include, '*');
        if ( next && strchr (++next, '*'))
        {
          printf (MESS_ERROR_CLUDE, g_file_params.settings.include, "in");
          m_ok = false;
          return;
        }

        //O char *cursor = g_file_params.settings.include;                                                    //#69
        //O while ( *cursor ) { *cursor = tolower (*cursor); ++cursor; }                                      //#69

        CStringNode *sn = new CStringNode (g_file_params.settings.include, false);
               // 2nd param prevents deleteing a "foreign" node info on destruction time:
               // This string belongs also to the global parser StringContainer

        s_include_list.addTail (sn);
        s_params.check_excluded_dirs = true;   // if false we can ignore an excluded dir totally

      }//end-include list
    }//end-while reading (both) config file(s)

    //O if ( p_highest_section > 1 )                                                                          //#75.2
    {
      handle_section (old_section, s_params, g_file_params);
      if ( g_file_params.section > 1 ) ++ node_sections;                                                                             //#75.2
    }

    cfg.Close();
    if ( g_2nd_config_used ) cfg2.Close();                                                                    //#79

    if ( node_sections > 2 )
    {
      printf("EConfig error: only one SOURCE or TARGET section allowed!");
      m_ok = false;
    }
}//end- parse_config_file

#undef printf
/********************************************************************/
void print_usage ()   // not redirected
{

  printf ("\nUsage (for upload):\n"
          "sftps config=<configfile>\n"
          "  loglevel=degree of logging: silent, brief, info, verbose; default: info\n"
          "  mode=sync | copy                          #  optional, default: copy\n"
          "  threads=<number of additional threads>    #  optional\n"
              //O "  progress_info on | off                    #  optional, default: on\n"                    //#58
              //O "  html                                      # optional\n"                                  //#58
              //O"  silent=0 | 1 | 2     # for: all (default) | no actions | only errors\n"                   //#58
          "  source_rootdir=<local source root directory>\n"
          "  target_ftpserver=<server name (URL)>\n"
          "  target_user=<ftp user id>  target_password=<password>\n"
          "  target_rootdir=<remote target root directory>\n"
          "  ? (or 'help'): explains the config file (no action)\n"
          "  ?? (or 'more'): explains some special parameters\n"
          " (for download alternate 'source' and 'target')\n"
          "         (c) %s\n"
          , PROGRAM_COPYRIGHT);
      // not documented: pause  //requests an user input on termination.
}

/********************************************************************/
void print_help ()   // not redirected
{
  printf ("\nThe config file has following entries:\n"
    "[settings] \n"
    " mode=           sync | copy : target objects which exist not (no more) on the source site\n"
    "                 will be removed  (mode=sync) or not (mode=copy: default)                 \n"            //#67
    " logfile=        Textfile, which contains the messages (new messages will be appended)    \n"
    " logmode=        replace | extend : logfile will be replaced (default) or extended        \n"
    " loglevel=       degree of logging: silent, brief, info, verbose; default: info           \n"
    //O " silent=         Message level: 0 - all, 1 - actions and errors, 2 - only errors        \n"
    " exclude=        pattern of an excluded file or directory                                 \n"
    " exclude=        maybe repeated as often as necessary                                     \n"
    " exclude=dir1/dir2/    directories ends with a '/' ('\\' and '/' are treated equally)     \n"
    " exclude=dir1/fil*e    exact one '*' as a joker is allowed                                \n"
    " include=        pattern of an included file or directory inside an (implicit or explict) \n"
    "                 excluded directory                                                       \n"
    " include=        maybe repeated as often as necessary                                     \n"
    //O " html            logfile will be casted as HTML                                           \n"
    //O " progress-info   the progressing of big files will be reported (not in logfile)           \n"
    //O " verbose         more messages                                                            \n"
    "                                                                \n"
    "Remote options (in [source] or [target]):\n"
    " protocol=       auto | sftp | ftp (default: sftp; auto allows FTP fallback)\n"
    " sftpport=       SSH/SFTP port (default 22); port= is FTP (default 21)\n"
    " hostkey=        verified SHA256:base64 host-key fingerprint (quote the value)\n"
    " knownhosts=     optional explicit OpenSSH known_hosts file\n"
    " privatekey=     optional RSA/ECDSA private key file; otherwise use password\n"
    " keypassphrase=  optional private-key passphrase\n"
    " Without hostkey/knownhosts: prompt for Yes within 20 seconds, then use <config basename>.key.\n"
    " Auto falls back to unencrypted FTP on endpoint, authentication or subsystem failure.\n"
    " Host-key and SSH handshake failures stop without FTP fallback.\n"
    "[source] \n"
    " ftpserver=      IP or URL of the FTP Server    (for Download)  \n"
    " user=           user ID for the FTP Server     (for Download)  \n"
    " password=       Password for the FTP Server    (for Download)  \n"
    " rootdir=        Source directory                               \n"
    "                                                                \n"
    "[target] \n"
    " ftpserver=      IP or URL of the FTP Server    (for Upload)    \n"
    " user=           user ID for the FTP Server     (for Upload)    \n"
    " password=       Password for the FTP Server    (for Upload))   \n"
    " rootdir=        Target directory                               \n"
    "                                                                \n"
    "(comments possible after # or // until end of line              \n"
    "(more help with SFTPS \?\?)                                     \n"
    );
}

void print_morehelp ()   // not redirected
{
  printf ("\nThere are some special entries in the [settings] section:                         \n"
    " checkonly       Only reporting of the actions which would be done.                       \n"
    " pause           Requires a prompt when finished (useful for interactive call)            \n"
    " threads=        Number of parallel processed actions (threads, default: 5)               \n"
    " nonansi=        warning | error : Reports the problem with non-ANSI chars in filenames as... \n"
    " forceupload=    simualtes that target is completely empty - for debugging purposes       \n"            //#87.2
    " regist          Registers the configfile extension into the Windows Registration         \n"
    " unregist        Deregister the configfile extension from the Windows Registration        \n"
    " retryattempts=  SFTP file attempts including first (default 4; 1 disables retries)\n"
    " logretryattempts= Log delivery attempts including first (default 4)\n"
    " retrydelay=     Initial retry delay in seconds (default 5)\n"
    " retrymaxdelay=  Maximum retry delay in seconds (default 60)\n"
    " logurl=         The complete URL to a webservice which archives logfiles                 \n"            //#42
    " logpostparam=   Together with logurl: used by the web application                        \n"            //#42
    " maxlines=       Output to logfile will be suspended after maxlines lines.                \n"
    "                 It will be continued for the termination messages                        \n"
    " statusfile=     Path of the container file for fast mode                                 \n"            //#47
    );
}

//end-source
