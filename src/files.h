/* doc----------------------------------------------------------------
:Project.   SFTPS: Savvy FTP Synchronizer
:Program.   filelists.h
:PrType.    header file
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
:-----------------------------------------------------------------------------------------------------------
*/

#ifndef h_filebase
#define h_filebase

#define NAME_ERROR_STR  "~error~"
#define LEN_FILENAME  256
//#define ftplib_is_C   extern "C"
#define ftplib_is_C

#include <afx.h>
#include "lists.h"
#include "config.h"

#define _FTPLIB_NO_COMPAT  // no compatibility to V1 of ftplib

#include "remote.h"

void assert (int cond, char *text);
typedef void  (__cdecl *type_start_routine) (void *);         // used by _beginthread
//typedef unsigned (__stdcall *type_start_routine) (void *);      // used by _beginthreadex

#define LEN_ERRMESS 200

/****************************************************************/
enum File_Status
{                          // actions:
    FL_STnone              // ignore  (s.n.o)
  , FL_STsame              // ignore
  , FL_STtarget_newer      // ignore
  , FL_STdir_changed       // ignore
  , FL_STsource_only       // dir: create, file: copy
  , FL_STsource_newer      // delete, copy
  , FL_STtarget_only       // delete
  , FL_STtarget_remove     // delete
  , FL_STtarget_orphan     // ignore: used for FL_STtarget_only at mode=copy         //#23.2
};

enum File_Type
{
    FL_Tnone
  , FL_Tfile
  , FL_Tdir
  , FL_Troot
};


enum Host_Type
{
    HT_source
  , HT_target
};

struct  CHost;
struct  CDirQueueEntry;
struct  CUploader;
struct  CFileEntry;
struct  CTreeEntry;
struct  CLinearEntry;
                               // the types inside <...> are the types of the info member
typedef LI_List <CDirQueueEntry>  CDirQueueAnchor;
typedef LI_Node <CDirQueueEntry>  CDirQueueNode;

typedef LI_List <CTreeEntry>      CTreeAnchor;
typedef LI_Node <CTreeEntry>      CTreeNode;

typedef LI_List <CLinearEntry>    CLinearAnchor;
typedef LI_Node <CLinearEntry>    CLinearNode;


/**********************************************************************/
struct TDirListParm
{
  CString            dirpath;
  CTreeNode         *parent;
  CHost             *host;
  CDirQueueAnchor   *dirqueue;
  int                thread_index;
  bool               new_thread;
  bool               check_excluded;
};

//**********************************************************************
struct TUploadParm
{
  CString          targetdir, sourcedir, filepath;  // path of ...
  CLinearNode     *node;
  CUploader       *session;
  int              thread_index;
};

/****************************************************************/
typedef struct
{
  RemoteSession       *connHandler;                      // defined by ftplib
  TUploadParm  *up;
  TDirListParm *dp;
  //###HANDLE        mutex;
  HANDLE        thread;

} TConnection;

/****************************************************************/
struct CConnections
{
  static TConnection  slot          [MAX_THREADS];
  static HANDLE       is_free_event [MAX_THREADS];
  static long         threads;
  static long         threads_used;
  static long         m_counter;
  static HANDLE       m_common;
  static CRITICAL_SECTION g_cs;

  //++ static HANDLE      m_conn_mutex;

  static void  init           ();
  static void  quit           ();
                            //O static void  lock           (int index);
                            //O static void  unlock         (int index);
  static void  set_free       (int index);
                            //O static void  occupy         (int index);
  static int   get_Connection (TAddress *);
                            //O static int   wait_for_any   ();
  static void  wait_for_all   ();
  static long  get_counter    ();
  static void  start_thread_proc     (int index, type_start_routine proc, void *parm);
  static void  wait_for_a_free_event ();
                            //O static void  release_sessions      ();
};


/****************************************************************/
struct CHost
{
  bool m_ok = true;
  TAddress            m_address;
  RemoteSession             *m_connHandler; // defined by ftplib
  CTimeSpan           m_timediff;    // remote host: currtime local - remote
  CTime               m_localtime;
  int                 m_path_offset; // for Check-Display

  CHost (TAddress&, char*);                                                                                  //#87.3
  CHost (char*);
  ~CHost ();
};

/****************************************************************/
struct CDirQueueEntry
{
  CString         name;
  CTreeNode      *parent;
};

/****************************************************************/
struct CFileEntry  // Base class
{
  CString         name;
  File_Status     status;
  File_Type       filetype;  // dir or file
  bool            excluded;  // true: mark as excluded                               //#2.1
  __int64         size;                                                              //#29
  Timestamp       changed;         //H Timestamp is defined in ftplib.h
  CTreeNode      *parent;

  CString pathof (bool rootonly = false);
};

/****************************************************************/
struct CTreeEntry : CFileEntry
{
  CTreeAnchor  *childs;
  TDirListParm *dirlistparm;

  CTreeEntry()
  {
    childs      = NULL;
    dirlistparm = NULL;
  }

  bool operator < (CTreeEntry x) {return name < x.name;};
};

/****************************************************************/
struct CLinearEntry : CFileEntry
{
  File_Type filetype;  // dir or file
  bool      closed;    // init: false. a dir node will be closed                                                            //? what is this needed for ???

  bool operator < (CLinearEntry x) {return size < x.size;};
};

/****************************************************************/
class CTreeList                               // defined in directory.cpp
{
public:
  CHost            *m_host;
  CHost            *m_sourceHost;
  CHost            *m_targetHost;
  CDirQueueAnchor  *m_dirqueue;   // cache for dir names
  CTreeAnchor      *m_list;
  CTreeNode         m_rootnode;   // dummy node as initial parent
  Timestamp         m_TSlocal;
  CString           m_name;

                        //O CTreeList  ();
  CTreeList  (CHost *, char *name);
  ~CTreeList ();

  void generate       (Host_Type);               // generates treelist from local or remote file system
  bool generate       (char *);                  // generates treelist fro fast container
  void delete_dirlist (CTreeAnchor *);
  void merge          (CTreeList &);             // merges target to source and set stati
  int  check          ();                        // return number of actions (on level 0)
  void print          (char *header);
  bool excluded_dir_is_empty (CTreeAnchor *list = NULL);                                                      //#28.5
  bool check_cludes   (CTreeAnchor* , bool is_excluded);                                                      //#73

private:
  File_Status merge_list (CTreeAnchor* source, CTreeAnchor* target);
};


/****************************************************************/
typedef struct
{
  __int64   size;
  long      last_percent;
  short     percent_raster;
  char     *action;
  char      filename [LEN_FILENAME];

} TCallbackParm;

enum Tdirection  {D_localcopy, D_upload, D_download};
/*
   meaning:
     localcopy: no remote instance (FTP) involved
     upload:    target is remote
     download:  source is remote

/****************************************************************/
struct CUploader
{
  char           *m_action;
  CHost          *m_host_source, *m_host_target;
  Tdirection      m_direction;
  TAddress       *m_remote_address;
  RemoteSession         *m_connHandler;                      // defined by ftplib
  TCallbackParm   m_callbackParm;                     // work member

  CUploader  (CHost *source, CHost *target);
  ~CUploader ();

  void registerCallback ();
  friend int  fileCallback     (RemoteSession *, __int64 xfered, void *arg);                //#29

  bool XferFile         (LPCTSTR source, LPCTSTR target, CString &errmess);
  bool RemoveFile       (LPCTSTR path);
  bool CreateDirectory  (LPCTSTR path);
  bool RemoveDirectory  (LPCTSTR path);

};  //end-CUploader


/****************************************************************/
class CLinearList
{
public:
  CLinearAnchor  *m_list;
  CHost          *m_host;
  CHost          *m_sourceHost;
  CHost          *m_targetHost;

  CLinearList  (CTreeList &);
  ~CLinearList  ();

  void upload ();
  bool startAsynchronUpload (CLinearNode *, TAddress *p_address);
                                          // return true if a action could start
  void show_actions ();
  void print (char *header);
  int  check ();
};


/****************************************************************/
// Modern MFC provides the full 64-bit length directly.
using CMyFileFind = CFileFind;

/****************************************************************/
//    prototypes:

bool FileDir (DirCallbackProc callback, const char *dir, CTreeAnchor *list);


#endif
