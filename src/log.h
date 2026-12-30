/* doc----------------------------------------------------------------
:Project.   SFTPS: Savvy FTP Synchronizer
:Program.   log.h
:PrType.    Header file
:Title.     logging printf output also into file
:Version.   1.2
:Author.    Max Wildgrube
:Copyright.
:Language.  ANSI-C++
:Compiler.
:Created.   2003-04-14

:Changes:
: yyyy-mm-dd ### description
: ---------- --- -------------------------------------------------------------------------------------------
: 2015-11-12 #81 progress chars after 1 secs (instead of modulo counter)
------------------------------------------------------------------*/

/*************************************************************************
** Function     : LOG_set_printf
** Descr.       : replacement for printf : works like printf until
**                LOG_set_printf is given with a procedure name: then
**                this procedure will be called with the edited string
** Parameters   : LOG_set_printf: TprintfProc *proc
**                whereas: typedef int TprintfProc (const char *);
**                this "proc" will be called when LOG_xprintf is called,
**                param char* contains the edited (sprintf'ed) line to
**                print.
** Return value : LOG_set_printf: none
**
** Hint: printf is redefined in config.h !
**
*  stdlog       : replacement for printf: output on stdout
*                 and also into a file. first char acts as an output Type:
**************************************************************************************************************
*
*  LOG-Matrix: (log-level x output-type) => output-target (L=logfile, S=console, P=dot on console, p=dot or %)

                   verbose-  start/end  error-    config-   dir-      xfer-    failed   report
                     only    inform-   messages   parms    actions   actions    xfer-   messages   Debug     consol-only
                   messages  ational                                           actions                          */
#define MESS_TYPE    "H         I         E         C         D         X         F         R         T         K";
        //            ___________________________________________________________________________________________
#define LOLE_silent  "                                                                      L                    "; //#64
#define LOLE_brief   "                    LS                            LS        LS        L                   S"; //#65
#define LOLE_info    "          LS        LS                  P         LS        LS        L                   S"; //#64
#define LOLE_verbose "LS        LS        LS        L         LP        LS        LS        L                   S";
#define LOLE_debug   "LS        LS        LS        L         LP        LS        LS        L         L         S";
#define LOLE_debug2  "LS        LS        LS        L         LP        LS        LS        L         L         S";
                   // -123456789-123456789-123456789-123456789-123456789-123456789-123456789-123456789-123456789-
                   // matrix elements (targets): L=on log file, S=on console, P=a dot on console
                   // outtype lower "p" is also used for progress dot on console
#define LOGLEVELS    "(not set) silent    brief     info      verbose   debug     debug2"

#define LOG_PROG_TIME 1      // time in secs between 2 progress chars (.)                                     //#81
#define TS_date_time  0      // 'date time' returned
#define TS_date       1      // 'date' returned: 'YYYY-MM-DD'
#define TS_time       2      // 'time' returned: 'HH:MM:SS'

typedef int  TPrintfProc (char *);        /*!!!typedefs*/
int  LOG_printf          (char const *fmt, ...);
void LOG_set_printf      (TPrintfProc *proc);
void LOG_suspend_printf  ();
void LOG_resume_printf   ();
int  LOG_protocol        (char *line);
void set_console_column  (int column);
