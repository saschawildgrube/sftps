/* doc----------------------------------------------------------------
:Project.   SFTPS: Savvy FTP Synchronizer
:Program.   _versions.h
:PrType.    header file
:Title.     history
:Author.    Max Wildgrube
:Copyright.
:Language.  MS C++
:Compiler.  MS VC++ 6.0
:Created.   2003-05-24
*/
#define RELEASE           0
#define PROGRAM_VERSION   "4.1"
#define PROGRAM_NAME      "Savvy FTP Sync Version"
#define PROGRAM_COPYRIGHT "2003 - Max Wildgrube"
#define FTP_VERSION       3      // dir src/ftplib must be adapted

//#define PROGRAM_COPYRIGHT "var. B"

/*------------------------------------------------------------------------------------------------------------
:History.
: yyyy-mm-dd ### description
: ---------- --- -------------------------------------------------------------------------------------------
Version 3.0                               todo: message text in ftplib nach text.h <<<<<<<<<<<<<<<<<<<<<<<<<<<
: 2016-06-23 #90.1 most fast mode messages set to type debug
:            #90.2 Exclude-Verzeichnis falsch als Datei interpretiert und Fehler beim löschen
:            #90.3 FTP connection loss causes sftps to freeze
:            #90.4 Gewünschtes Verhalten: In der Headline wird in der Konsole die Zeit NICHT mit ausgegeben.
:            #90.5 Console Output: Connection error without the most relevant information: connect target ...
:            #90.6 Console Output: Log level anzeigen falls höher als "info"
:            #90.7 Console output: "terminated with 1 transfer errors" ==> with 1 error(s)
:            #90.8 ??? Console output: % counting
: 2016-06-23 #89   unconditionally stop for FTP access error
: 2016-06-14 #89.1 repeating checking target directory status
: 2016-06-14 #89.2 reactivate messages for successful connnections
: 2016-05-23 #88   repeating checking target with testfile (external drive problem)
: 2016-05-29 #88.1 suspend temporarily stayline algorithm
: 2016-05-02 #87.1 correction stayline algorithm
: 2016-05-06 #87.2 new debug config parameter FORCEUPLOAD
: 2016-05-06 #87.3 Konsolen Output von Quelle und Ziel verringern
: 2016-05-06 #87.4 FTP connection reset (after 5 tries) leads to abort
: 2016-04-06 #86.1 cancel program when host/FtpConnect breaks
: 2016-04-07 #86.2 deleting orphan _+new+_ file on target side.
: 2016-04-07 #86.3 suppress message "synchronization started"
: 2016-03-27 #85.1 stay on konsole line even on line overflow
: 2016-04-03 #85.2 Console Output mit fehlendem Linebreak
: 2016-04-04 #85.3 message "starting tansfer" replaced
: 2016-04-04 #85.4 stop when ftp errror
: 2016-04-04 #85.5 also delete a pending *_+new+_ file
: 2016-02-26 #84 catching Error: local root directory ... does not exists or is not accessible!
: 2016-01-03 #83.1 unnecessary deletions of non exisiting & excluded objects via fastcontainer
: 2015-12-14 #83.2 line break after success terminated message
: 2015-12-04 #82 remove excludes objects on target
: 2015-11-26 #82.1 no progress info for ftp-xfer
             #82.2 progress info on the same line
: 2015-11-12 #81 progress chars after 1 secs (instead of modulo counter)
: 2015-10-31 #80 correction concurrency: stop message with unassigned param
: 2015-10-31 #79.1 correction concurrency: name of shared memory was empty (memory not shared)
: 2015-10-14 #78 correction: leading C:/ (root) for exclude
                 suppressing more error messages
: 2015-10-11 #77 correction: leading / (root) for exclude
: 2015-10-01 #76.1 suppressing of cannot-check-directory-error messages for excluded directories
: 2015-10-01 #76.2 ignore excluded objects (suppress creation of directories)
: 2015-08-27 #75.1 protocol of deletions on the technical level; cond. suppressing of deletions
: 2015-08-27 #75.2 2nd configfile
: 2015-09-14 #75.3 FTP-xfer: catch errormessage for renaming temporary file (e.g. forbidden filename)
: 2015-09-16 #75.- back to ftplib 3.0.
: 2015-08-02 #74 some amendmends
: 2015-07-22 #73 "new" (2 years old) version of ftplib implemented
: 2015-07-06 #73 exclude / include problematic - merging source/target lists
                 until now I used a trick for to manage the includes: excluded directories which does NOT
                 contain included objects are declared with file_type NONE.
                 this trick is now obsolete: if I found an included object, I run thru the parents and
                 reset the exclude status. So a previous declared excluded dir may contains some excluded
                 objects with at least one implicit or explicit included object.
                 the exclude flag for dirs is also propagated in the fast container now.
: 2015-07-12 #73.1 resume logging message was printed directly on sysout
: 2015-07-05 #72 send to Sascha because of crashes of #71
: 2015-07-03 #72.1 logging: nl before output
: 2015-06-30 #71 corrections for #70
: 2015-06-30 #71.1 timestring on console
: 2015-06-30 #71.2 check memory in xfer callback
: 2015-06-01 #70 corrections for #69
: 2015-06-27 #70.1 success display (114kb file skips 25%)
: 2015-06-28 #70.2 correction instance conflict
: 2015-06-01 #69.2 new config parameter nonansi handling (UNICODE problem)
: 2015-05-28 #68.1 mutex name is the full path of the config file now
: 2015-05-28 #68.2 handling of ? in filename (comes from non-ANSI UNICODE char)
: 2015-05-16 #67 statusfile is ignored for local to local transmission
: 2015-05-22 #67 correction for excluded objects for fast-container (no chunk for files with file-type=none)
: 2015-05-22 #67 default loglevel=info now
: 2015-01-25 #66 some amendmends on messages
: 2014-12-31 #65 some adaptions message type vs loglevel
: 2014-12-14 #64 no directory activities for loglevel=info
: 2014-12-14 #63 some corrections to some messages
: 2014-12-13 #62 complete reconstrunction of logging via out-type/loglevel matrix
: 2014-12-08 #61 directory check progress count modulo 10
: 2014-12-07 #60 setting progress as default for loglevel, check dir only in logfile, progress-dot for console
: 2014-12-06 #59 setting default for loglevel (brief)
: 2014-12-03 #58 remove the old logfile parameters replaces silent, verbose, progress-info, trace
: Version 2.4
: 2014-11-15 #57 new handling of logfile parameters: logfile replaces silent, verbose, progress-info, trace
:                intermediate release: the old parameters becomes only invalid if logfile is specified
: 2014-11-02 #56 new handling of parallel run: second has priority
: Version 2.3
: 2014-10-31 #55.3 replace assert function with throw
: 2014-10-30 #55.2 host.cpp: handle wrong root dir in config via throw
: 2014-10-30 #55.1 config.h: remove unused config param "title" (produces error mess for param typo)
: 2014-10-21 #54 new config param debug. if set do the destructions.
: 2014-10-21 #53 reconstruction, creating source list 2 times
: 2014-10-05 #52 rename fast-container; only true "all-up-to-date" message; disable all destructors
: Version 2.2
: 2014-10-02 #51 findings: sdxf max levels = 50 for reading the container too
: 2014-10-02 #50 findings: sdxf max levels = 50; check for corrupted container file (=status file)
: 2014-09-13 #49 introducing fast mode
: 2014-09-13 #48 report: trying several times to reopen the logfile
: 2014-09-17 #47 report: specific error message for reopen logfile
: 2014-09-16 #46 error messages while reporting
: 2014-07-19 #45 report/getfilecontents: return error text if file-open failed
: 2014-07-16 #44 corr EConnect failed
: 2014-07-13 #43.1 local target drive not connected: abort
:            #43.2 reduce protocol after 1000 (config) lines
:            #43.3 assert => throw 1, enables web-reporting
: 2014-05-12 #42 new parameter logurl: logfile will be sent to the given url
:                directory.cpp: FL_STdir_changed is counted as action
:
: already valid? -- begin
: 2012-12-20 #40 error messages are amended with the error code
: 2011-03-05 #39 target dir "/" was not accepted
: 2010-06-20 #38 stop in time if source or target path not found
: 2010-05-24 #37 suppress 0% for progress_info=NO
: already valid? -- end
:
: 2010-02-22 #36 new function 'REGISTER' (for Windows): Register file extension of Config file.
: 2010-02-21 #35 CParser: '#' is accepted as comment only if it followed by newline or blank
: 2010-02-21 #34 CTreeList::check : FL_STdir_changed is not counted anymore as action
: 2010-02-21 #33 check work (for nr of actions) list after linearizing now (sftps.cpp)
:            #32 reporting FTP response text
:            #31 check_dir hangs
:            #30 findings Sascha 2009-05-13
:            #30.1 displayed size of transferred file in KB
:            #30.2 progression for huge files in 5% steps
:            #30.3 enable interrupt of filetransfer
: 2009-04-05 #29 size is __int64 now -- C
: 2009-03-17 #28 findings
:            #28.1 continue after file access error
:            #28.2 to be included file is not included if it stays in excluded folder
:            #28.3 excluded folder pattern does not match with a root folder
:            #28.4 refinement of ctrl-close interrupt
:            #28.5 do not create empty excluded dirs
: 2009-03-09 #27 version 2.2 -- include list
: 2006-04-23 #23 xfer start message
:            #23.1 keyword -config on command line can be omitted.
:            #23.2 new param mode=copy/sync
:            #23.3 corr parser: reset template list
: 2006-04-23 #22 correction testfile handling
: 2006-04-21 #21 replace Steganos with Savvy

------------------------------------------------------------------------------------------------------------*/
