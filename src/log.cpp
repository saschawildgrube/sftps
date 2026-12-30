/* doc----------------------------------------------------------------
:Project.   SFTPS: Savvy FTP Synchronizer
:Program.   log.cpp
:PrType.    function lib
:Title.     logging printf output into file
:Version.   1.2
:Author.    Max Wildgrube
:Copyright.
:Language.  ANSI-C++
:Compiler.
:Created.   2003-04-14

:Changes:
: yyyy-mm-dd ### description
: ---------- --- -------------------------------------------------------------------------------------------
: 2016-05-29 #88.1 suspend temporarily stayline algorithm
: 2016-05-02 #87.1 correction stayline algorithm
: 2016-03-27 #85.1 stay on konsole line even on line overflow
: 2015-11-12 #81 progress chars after 1 secs (instead of modulo counter)
: 2015-07-12 #73.1 resume logging message was printed directly on sysout
: 2015-07-03 #72.1 loggong: nl before output
:-----------------------------------------------------------------------------------------------------------
*/
/****************************************************************
* LOG_printf     : with option "user defined function" (1.1 replacement for printf)
*                 set by ...
*
* LOG_set_printf : set alternate function for printf
*
* stdlog         : replacement for printf: output on stdout
*                  and also into a file. first char acts as an output Type:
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
*                ~  on 2nd position: print on same line on console (ignored on logfile)

****************************************************************/

#include "log.h"
#include "config.h"
#include <iostream>
using namespace std;

#define NULL 0

static TPrintfProc  *g_myPrintf  = NULL;  //!!!MT   will be set to stdlog by LOG_set_printf
static bool          g_running   = false;
static long          g_linecount = 0;
extern CStdioFile   *g_logfile;

CString LOG_time_string (int p_type);
int     filelog (const char *fmt);
char   *prefix = "*";

class CStayline_info                                                                                          //#87.1-begin
{
  public:
  int m_current_line;
  int m_last_netto_length;

  CStayline_info() { m_current_line = -1; m_last_netto_length = 0; }  // constructor
  void set_console_start_postion();        // called only after a stayline message (with ~)
  void get_current_console_postion();      // called after all non-stayline messages
};

static CStayline_info *g_stayline_info;

/*-----------------------------------------------------------------*/
void CStayline_info::set_console_start_postion()  // called only after a stayline message (with ~)
{
  CONSOLE_SCREEN_BUFFER_INFO csbi;
  HANDLE han = GetStdHandle( STD_OUTPUT_HANDLE);
  if ( ! GetConsoleScreenBufferInfo( han, &csbi) ) return;

  COORD coord;
  coord.X = 0;
  coord.Y = m_current_line;
  SetConsoleCursorPosition( han, coord);

  printf("-%*s", m_last_netto_length, " ");
  SetConsoleCursorPosition( han, coord);
}

/*-----------------------------------------------------------------*/
void CStayline_info::get_current_console_postion() // called after all non-stayline messages
{
  CONSOLE_SCREEN_BUFFER_INFO csbi;
  HANDLE han = GetStdHandle( STD_OUTPUT_HANDLE);
  if ( ! GetConsoleScreenBufferInfo( han, &csbi) ) return;

  m_current_line = csbi.dwCursorPosition.Y + 1;
}

                          /*-----------------------------------------------------------------
                          void obs_set_console_column( int column)
                          {
                            CONSOLE_SCREEN_BUFFER_INFO csbi;
                            HANDLE han = GetStdHandle( STD_OUTPUT_HANDLE);
                            if ( ! GetConsoleScreenBufferInfo( han, &csbi) ) return;

                            COORD coord;
                            coord.X = column;
                            coord.Y = csbi.dwCursorPosition.Y;

                            if ( coord.Y == last_row + 1 ) --coord.Y;                                         //#85.1
                            current_line = coord.Y;                                                           //#85.1
                            SetConsoleCursorPosition( han, coord);
                          }
                          */
                                                                                                              //#87.1-end
/*-----------------------------------------------------------------*/
int chrpos(const char *haystack, const char needle)           // little helper
{                                                 // 0-based position of found char
   const char *p = strchr(haystack, needle);
   if (p) return p - haystack;
   return -1;
}

/*-----------------------------------------------------------------*/
int LOG_printf( char const *p_fmt, ...)     // (1.1 replacement for printf)
{
   va_list list;
   char    line [2000];

   if (p_fmt)
   {
     va_start( list, p_fmt );     /* Initialize variable arguments. */

     if (g_myPrintf)
     {
       vsprintf (line, p_fmt, list);
       return g_myPrintf (line);           // calling stdlog
     }
     else
       return vprintf  (p_fmt, list);
   }
   else
   {
     if (g_myPrintf)
       return g_myPrintf (NULL);           // close logfile
     else
       return 0;
   }
} /*end- LOG_printf */

/*-----------------------------------------------------------------*/
void close_file ()
{
  stdlog( NULL);
}

/*-----------------------------------------------------------------*/
void LOG_set_printf (TPrintfProc *p_proc)
{
  g_stayline_info = new CStayline_info;
  g_running       = true;
  g_myPrintf      = p_proc;    //!!!MT
  atexit (close_file);

} /*end- LOG_set_printf */

/*-----------------------------------------------------------------*/
void LOG_suspend_printf ()
{
  g_running  = false;
} /*end- LOG_suspend_printf */

/*--  ---------------------------------------------------------------*/
void LOG_resume_printf ()
{
  g_linecount = 0;
  if ( ! g_running )
  {
    g_running   = true;
    LOG_printf( MESS_LOG_RESUMED);                                                                            //#73.1
  }
} /*end- LOG_resume_printf */

/****************************************************************
**  LOG_time_string: returns  date &/ time
****************************************************************/
CString LOG_time_string (int p_type)
{
  static char str [30];    //!!!MT
  time_t     ltime;
  struct tm *tmtime;

  time( &ltime );
  tmtime = localtime (&ltime);

  switch (p_type)
  {
    case TS_date_time: strftime (str, 20, "%Y-%m-%d %H:%M:%S", tmtime); break;
    case TS_date     : strftime (str, 11, "%Y-%m-%d", tmtime);          break;
    case TS_time     : strftime (str,  9, "%H:%M:%S", tmtime);          break;
  }

  return str;
}/*end- LOG_time_string */

DWORD g_dwTime = GetTickCount();

/********************************************************************/
int stdlog (char *fmt)  // returns
#undef printf
{
  CString logmatrix[7];
  char *mess_type = MESS_TYPE;
  logmatrix[1]    = LOLE_silent  ;  //defined in log.h
  logmatrix[2]    = LOLE_brief   ;
  logmatrix[3]    = LOLE_info    ;
  logmatrix[4]    = LOLE_verbose ;
  logmatrix[5]    = LOLE_debug   ;
  logmatrix[6]    = LOLE_debug2  ;

  if (! fmt)
  {
    if ( g_logfile )
    {
      g_logfile->Flush ();
      g_logfile->Close ();
      delete g_logfile;
      g_logfile = NULL;
    }
    return 0;
  }

  TConfig *cfg = CConfig::getConfig ();
  bool last_mess = false;
  bool stay_line = false;

  char mt = *fmt;    // message type
  if ( mt == ' ' || mt == '*' ) return 0;
  ++fmt;

  if ( *fmt == '~' ) // special flag for "stay on the same line"
  {
    ++fmt;
    //W stay_line = true;                                                                                     //#88.1
  }
  else

                //O set_console_column(-1);           // reset last row                                       //#85.1

  if ( cfg->settings.loglevel <= 0 ) cfg->settings.loglevel = LL_info;                                        //#62
                                       //O static int  progress_count = 0;
  if ( mt == '-' ) { printf("%s\n", fmt); return 0; }  // unconditionally on console

  CString outtypes = "--";

  switch ( mt )
  {
    case 'L' :
    case 'P' :
      outtypes.SetAt(0, mt);
      break;
    case 'p' :   // lower case p  -- obsolete ???
      if ( GetTickCount() - g_dwTime > LOG_PROG_TIME * 1000 )   // in secs                                                                             //#81
        cout << PROGRESS_CHAR , g_dwTime = GetTickCount();
      return 1;
    default:
      int pos = chrpos(mess_type, mt);         // 0-based index
      if ( pos < 0 ) { printf("??? %s\n", fmt); return 0; };              //unexpected
      outtypes = logmatrix[cfg->settings.loglevel].Mid(pos, 2);
              // L:in logfile, S:on console, P:progess char on console
  }//end-switch

                     //O if ( outtypes.Find('P') > -1 && progress_count++ == PROGRESS_MODULO )                //#81-begin
                     //O   cout << PROGRESS_CHAR , progress_count = 0;

  if ( outtypes.Find('P') > -1 && GetTickCount() - g_dwTime > LOG_PROG_TIME * 1000 )   // in secs                                                                             //#81
    cout << PROGRESS_CHAR , g_dwTime = GetTickCount();                                                        //#81-end

  if ( outtypes.Find('S') > -1 )      // from logmatrix
  {
    if ( stay_line )                                                                                          //#82.2
    {
                   //O set_console_column(0);
      g_stayline_info->set_console_start_postion();        // called only after a stayline message (with ~)
      printf ("%s %s", static_cast<LPCTSTR>(LOG_time_string(TS_time)), fmt);
      g_stayline_info->m_last_netto_length = strlen(fmt);                                                     //#87.1
    }
    else
    {
      printf ("\n%s %s", static_cast<LPCTSTR>(LOG_time_string(TS_time)), fmt);                                                     //#71.1#72.1
      g_stayline_info->get_current_console_postion();      // called after all non-stayline messages
    }
  } //end-if outtype S

  if ( outtypes.Find('L') > -1 && g_logfile && g_running )                        // output in logfile
  {
    if ( cfg->settings.logmax > 0 && g_linecount > cfg->settings.logmax && g_running )
    {
      char buffi[200];
      last_mess = true;
      sprintf(buffi, MESS_LOG_STOP, cfg->settings.logmax);
      fmt = buffi;
    }

    ++ g_linecount;
    CString line, time_string;
    static CString newline;                                                                                   //#65

    if ( *fmt == '\n' ) ++fmt;
    if ( *fmt == '\n' ) ++fmt;

    time_string = ( mt == 'R' ) ? prefix : LOG_time_string( TS_time) + " ";   // prefix is "*"
    line = newline + time_string + fmt;                                                                       //#65
    newline = "\n";                                                                                           //#65
    g_logfile->WriteString (line);
    g_logfile->Flush ();
  }

  if ( last_mess ) g_running = false;
  return 1;
}
