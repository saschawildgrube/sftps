/* doc----------------------------------------------------------------
:Project.   SFTPS: Savvy FTP Synchronizer
:Program.   balancing.cpp
:PrType.    library
:Title.     maintaining file lists
:Version.   1.2
:Author.    Max Wildgrube
:Copyright.
:Language.  ANSI-C++
:Compiler.
:Created.   2003-04-14

:Description.

  These functions are defined in this source file:
  Local functions:
    linearize_list        called by upload
    AsynUploader          used by startAsynchronUpload for start_thread_proc (defined in host.cpp)

  Member functions of class CLinearList:
    CLinearList           Constructor: do the linearize_list
    ~CLinearList          Destructor: release resources
    upload                the heart: works off the list
                          uses classes  CConnections (defined in host.cpp)
                          and  CUploader (defined in fileaccess.cpp)
    startAsynchronUpload
    show_actions
    print

:Changes:
: yyyy-mm-dd ### description
: ---------- --- -------------------------------------------------------------------------------------------
: 2016-05-06 #87.4 FTP connection reset (after 5 tries) leads to abort
: 2015-10-01 #76.2 ignore excluded objects (suppress creation of directories)
: 2015-08-02 #74 some amendmends
: 2015-05-28 #68.2 handling of ? in filename (comes from non-ANSI UNICODE char)
:-----------------------------------------------------------------------------------------------------------
*/

#include "files.h"
#include "config.h"
#include "concurrency.h"
#define printf LOG_printf

void print_last_error (CString);
char *status (int);

extern CString  g_try_routine;
extern bool     g_errors_encountered;
long            g_xfer_errors;
long            g_xfer_warnings;
extern bool     g_interrupt;
extern long     g_ERRORS_FILESIZE;
extern long     g_FILES_COPIED;
extern long     g_FILES_DELETED;
extern long     g_FILES_SKIPPED;
extern long     g_FOLDERS_CREATED;
extern long     g_FOLDERS_REMOVED;

extern CConfig *cfg;

/*************************************************************************/
void linearize_list (CLinearAnchor *p_out, CTreeAnchor *p_in)
{
  g_try_routine = "balancing/linearize_list";
                            //TConfig *confparms = CConfig::getConfig ();
  CConcurrency::compare_shared_memory();                                                                      //#56
  CTreeNode *node;

  for ( node = p_in->getFirst (); node; node = p_in->getNext () )
  {
    if ( node->info.status == FL_STnone && node->info.parent )
      node->info.status = node->info.parent->info.status;                                                     //#82
                //O if ( node->info.excluded ) continue;  // ignore excluded objects                          //#76.2
    if ( node->info.excluded )                                                                                //#82
    {
      if ( node->info.status != FL_STsource_only )
        node->info.status = FL_STtarget_remove;  // to provoke remove these objects
      else                                       // ignore other excluded objects
        continue;
    }

    CLinearNode *fnode = new CLinearNode;

    fnode->info.name      = node->info.name;
    fnode->info.parent    = node->info.parent;
    fnode->info.closed    = false;
    fnode->info.changed   = node->info.changed;
    fnode->info.excluded  = node->info.excluded;

    if (node->info.status != FL_STnone)
      fnode->info.status  = node->info.status;
    else
      fnode->info.status  = node->info.status = node->info.parent->info.status;

    if (node->info.childs)
    {
     /**************/
      linearize_list (p_out, node->info.childs);               // recursion
     /**************/
      fnode->info.filetype  = FL_Tdir;

      if (fnode->info.status == FL_STtarget_only)              // see note
        fnode->info.size  = - fnode->info.pathof ().GetLength () - 1000;             //#29
      else
        fnode->info.size  = + fnode->info.pathof ().GetLength () - 1000;             //#29
    }
    else  // type file
    {
      fnode->info.filetype  = FL_Tfile;

      switch ( fnode->info.status )
      {
      case FL_STtarget_only  :
      case FL_STtarget_newer :
      case FL_STtarget_remove :                                                                               //#82
        fnode->info.size  = -3000;          // see note
        break;
      default :
        fnode->info.size  = node->info.size;

      }//end-status
    }

    p_out->addTail (fnode);

  }// next node

  return;
}//end- linearize_list

// Note:
//   recognize the trick with the negative size. This forces the order
//   file/target-only_or_newer < dir/target-only < dir/others #1) < file/others #2)
//   this determines the order of actions: first remove target-only files, then
//   target-only dirs, then create dirs, then copy files (in real size order)
//
//   #1) ordered by name length - this is important: a longer one may contain the path
//       of a shorter,
//   #2) ordered by real size


/*************************************************************************/
CLinearList::CLinearList  (CTreeList &p_list)
{
  g_try_routine = "balancing/CLinearList";
  printf ("T\n*** linearize filelist");

  m_host       = p_list.m_host;
  m_targetHost = p_list.m_targetHost;

  m_list = new CLinearAnchor;

  linearize_list (m_list, p_list.m_list);

}//end-constructor CLinearList


/*************************************************************************/
CLinearList::~CLinearList()
{
  g_try_routine = "balancing/~CLinearList";
  TConfig   *confparms = CConfig::getConfig ();
  printf ("T\n*** delete linear filelist");

  if ( ! confparms->settings.debug )
    return;                   //#52#54
  // if ( ! cfg->s_params.settings.debug )  return;                   //#52#54

  if ( ! m_list ) return;

  //?Sleep (0);  // gives outstanding threads the chance to start

  CLinearNode *node, *node1 = NULL;

  for ( node = m_list->getFirst (); node; node = m_list->getNext () )
  {
    if (node1) delete node1;
    node1 = node;
  }
  if ( node1 ) delete node1;

  delete m_list;

}//end-destructor ~CLinearList

/*************************************************************************/
int CLinearList::check ()
{
  g_try_routine = "balancing/check";
  CLinearNode *node;
                    //TConfig   *confparms     = CConfig::getConfig ();
  int        actions = 0;

  for (node = m_list->getFirst (); node; node = m_list->getNext ())
  {
    //File_Status status = node->info.status;
    //DD printf("T~~%s %s", node->info.name, status (node->info.status));

    switch ( node->info.status )
    {
                     // obsolete?: ST will be ignored?!    case FL_STdir_changed  :  //#34
      case FL_STsource_only  :
      case FL_STsource_newer :
      case FL_STtarget_only  :
        ++actions;
    }//end-switch status
  }//next node

  if ( cfg->s_params.settings.loglevel >= LL_debug ) printf ("TActions:");

  return actions;
}//end- check
/*************************************************************************/

void CLinearList::upload ()
{
  g_try_routine = "balancing/upload";
                   //TConfig *confparms  = CConfig::getConfig ();
  CString  source_dir = m_host      ->m_address.rootdir;
  CString  target_dir = m_targetHost->m_address.rootdir;

  CConnections::threads = cfg->s_params.settings.threads;

  CUploader    session (m_host, m_targetHost);
  CLinearNode *node;

  //? CConnections::occupy (0);    // set main thread free for use

  int thread_ix = CConnections::get_Connection (session.m_remote_address);
  if (thread_ix < 0)
  {
    g_errors_encountered = true;
    InterlockedIncrement(&g_xfer_errors);
    return;
  }
  printf ("T---- main thread #=%d", thread_ix);

  BOOL   success;
  bool   registered    = false;
  bool   abort_session = false;

  g_xfer_errors   = 0;
  g_xfer_warnings = 0;

  for (node = m_list->getFirst (); node; node = m_list->getNext ())
  {
    if ( g_interrupt ) throw 2;
    if ( g_xfer_errors > XFER_TRIES_THRESHOLD ) throw 1;

    if (node->info.closed) continue;

    node->info.closed = true;
    success           = true;
    CString filepath  = node->info.pathof ();

    CConcurrency::compare_shared_memory();                                                                    //#56

    switch (node->info.status)
    {
    case  FL_STtarget_only :
      if ( node->info.excluded )
      {
        printf (MESS_EXCLUDE, filepath);                                                                      //#61
        break;
      }
      //fall thru

    case  FL_STtarget_remove :                                                                                //#82
      switch (node->info.filetype)
      {
      case FL_Tfile :
        //CORR: if ( node->info.name.Right( strlen(NEW_SUFFIX)) == NEW_SUFFIX ) break;                        //#85.5

                  //MOVED:fileaccess printf (MESS_DELETE, "[T] " + target_dir + filepath);                    //#74
                         /**********/
        success = session.RemoveFile (target_dir + filepath);                        // system
                         /**********/

        if ( success )
          InterlockedIncrement (&g_FILES_DELETED);                                                            //#53
        else
        {
          g_errors_encountered = true;
          InterlockedIncrement (&g_xfer_errors);
          printf (MESS_ERROR_DEL_FILE, target_dir + filepath);
        }
        break;

      case FL_Tdir :
        printf (MESS_REMOVE, target_dir + filepath);                                                          //#74#61
                         /****************/
        success = session.RemoveDirectory (target_dir + filepath);                   // system
                         /****************/
        if ( success )
          InterlockedIncrement (&g_FOLDERS_REMOVED);                                                          //#53
        else
        {
          g_errors_encountered = true;
          InterlockedIncrement (&g_xfer_errors);
          printf (MESS_ERROR_REM_DIR, target_dir + filepath);
        }
        break;
      }//end-switch filetype

      break;

    case  FL_STsource_only  :
    case  FL_STsource_newer :
      switch ( node->info.filetype )
      {
      case FL_Tdir :
        printf (MESS_CREATE, target_dir + filepath);                                                          //#74#61
                        /*****************/
        success = session.CreateDirectory (target_dir + filepath);                   // system
                        /*****************/
        if ( success )
          InterlockedIncrement (&g_FOLDERS_CREATED);                                                          //#53
        else
        { //this may happen because dir already exists, but is an included dir inside an excluded             //#42-begin
          // abort_session = true;
          //InterlockedIncrement (&g_xfer_errors);
          //printf (MESS_ERROR_CREATE_DIR, target_dir + filepath);
        }                                                                                                     //#42-end
        break;

      case FL_Tfile :

        if ( CConcurrency::set_and_check_shared_memory( filepath) )  //todo: check for same modif timestamp   //#56#70.2
        {
          printf (MESS_SKIPPED, filepath);
          InterlockedIncrement (&g_FILES_SKIPPED);
          break; // skipping upload, but respond as ok
        }

        if ( (target_dir + filepath).GetLength() > LEN_FILENAME )                                             //#42.1
        {
          printf (MESS_ERROR_PATHLEN, filepath);
          InterlockedIncrement (&g_xfer_errors);
          InterlockedIncrement (&g_ERRORS_FILESIZE);
          break;
        }

        if ( node->info.excluded )
        {
          printf (MESS_EXCLUDE, filepath);                                                                    //#61
          break;
        }

           /**********************/
        if ( startAsynchronUpload (node, session.m_remote_address) ) continue;
           /**********************/

        //=======================================================================================
        // asynchron upload not possible (slots full or local or size > BIGFILE_THRESHOLD).
        // do the upload here (sequentially)...

        if ( ! registered )
        {
          // registration for the progress-display callback routine
          registered = true;
              //obs if ( cfg->s_params.settings.loglevel == LL_progress )                                     //#61
          session.registerCallback ();
        }

        session.m_callbackParm.size   = (int)(node->info.size);
        session.m_callbackParm.action = session.m_action;

        if ( session.m_direction == D_localcopy )
          session.m_callbackParm.percent_raster  =
            node->info.size < RASTER_HUGEFILE_THRESHOLD                                                       //#30.2
            ? ( node->info.size < RASTER_BIGFILE_THRESHOLD_LOCAL
            ? RASTER_SMALL : RASTER_BIG ) : RASTER_HUGE;
        else
          session.m_callbackParm.percent_raster  =
            node->info.size < RASTER_BIGFILE_THRESHOLD_FTP
            ? RASTER_SMALL : RASTER_BIG;

        session.m_callbackParm.last_percent = 0;

        strcpy (session.m_callbackParm.filename, filepath);
        printf (MESS_PREACTION, session.m_action, filepath);                                                  //#87.1

        CString errmess;
                        /**********/
        success = session.XferFile (source_dir + filepath, target_dir + filepath, errmess);   // system
                        /**********/
        CConcurrency::clear_shared_memory();   // reset path in shared memory...                              //#70.2

        if ( success && errmess.Compare("") == 0 )                   // ok
          {
            printf (MESS_ACTION,                                                                              //#31
              session.m_action, filepath, max (node->info.size / 1024, 1));                                   //#31
              InterlockedIncrement (&g_FILES_COPIED);                                                           //#53
          }
        else if ( success )                                          // warning
        {
          printf( MESS_ERROR_XFER, "IWarning", filepath, errmess);
          InterlockedIncrement (&g_xfer_warnings);
        }
        else                                                         // error
        {
          g_errors_encountered = true;
          InterlockedIncrement (&g_xfer_errors);
          if ( errmess.Mid(0, 3).Compare("226") == 0 ) errmess = "transfer failed";                           //#74
          printf( MESS_ERROR_XFER, "FError  ", filepath, errmess);
          if ( errmess.Mid(0, 11).Compare("150 Opening") == 0 )                                               //#87.4
          {
            errmess = "FTP connection failed";
            abort_session = true;
          }
        }//end-if error handling
      }//end-switch filetype
    }//end-switch status

    if ( abort_session )
    {
      printf (MESS_ABORTED);
      throw 2;
    }

  }// next node

  CConnections::set_free (0);    // set main thread free for wait_all
}//end- up  load

/*************************************************************************/
unsigned __stdcall AsynUploader (TUploadParm *p_up)
//DWORD WINAPI AsynUploader (TUploadParm *p_up)
{
  g_try_routine = "balancing/AsynUploader";
                          //TConfig     *confparms = CConfig::getConfig ();
  CString     source = p_up->sourcedir + p_up->filepath;
  CString     target = p_up->targetdir + p_up->filepath;

  printf ("Txx start async. xfer %s (thread %d)", target, p_up->thread_index);

                          //O CConnections::lock (p_up->thread_index);
                          //O char errbuff [LEN_ERRMESS] = "";
  CString errmess;
  printf ( MESS_PREACTION, p_up->session->m_action, p_up->filepath);  //#87.1
                               /********/
  bool success = p_up->session->XferFile (source, target, errmess);
                               /********/
  CConcurrency::clear_shared_memory();   // reset path in shared memory...                                    //#70.2
  if ( success && errmess.Compare("") == 0 )                   // ok
  {
    InterlockedIncrement (&g_FILES_COPIED);
    printf ( MESS_ACTION
           , p_up->session->m_action
           , p_up->filepath
           , max (p_up->node->info.size / 1024, 1)
           );
  }
  else if ( success )                                          // warning
  {
    printf( MESS_ERROR_XFER, "IWarning", source, errmess);
    InterlockedIncrement (&g_xfer_warnings);
  }
  else                                                         // error
  {
    if ( errmess.Mid(0, 3).Compare("226") == 0 ) errmess = "transfer failed";                                 //#74
    printf( MESS_ERROR_XFER, "FError  ", source, errmess);
    g_errors_encountered    = true;
    p_up->node->info.closed = false;
    InterlockedIncrement (&g_xfer_errors);

    char *resp = RemoteLastResponse (CConnections::slot [p_up->thread_index].connHandler);
    if ( ! (resp [0] >= '1' && resp [0] <= '3') ) printf ("EFTP-Error: %s", resp);

    print_last_error (p_up->node->info.name);
  }//end-if error handling

  CConnections::set_free (p_up->thread_index);
  //??? CConnections::unlock (p_up->thread_index);
  CConcurrency::compare_shared_memory();
  return 0;

}//end- AsynUploader

/*************************************************************************/
bool CLinearList::startAsynchronUpload (CLinearNode *p_node, TAddress *p_address)
{
  g_try_routine = "balancing/startAsynchronUpload";
  if ( ! p_address ) return false;  // local only

                               //TConfig *confparms = CConfig::getConfig ();

  if ( cfg->s_params.settings.threads == 1)    return false;
  if ( p_node->info.size > BIGFILE_THRESHOLD ) return false;

  int thread_ix = CConnections::get_Connection (p_address);
  if (thread_ix == -1) return false;     // all threads occupied

  TUploadParm *up;

  if ( CConnections::slot [thread_ix].up )
    up = CConnections::slot [thread_ix].up;
  else
  {
    up          = CConnections::slot [thread_ix].up = new TUploadParm;
    up->session = new CUploader (m_host, m_targetHost);
    up->session->m_connHandler = CConnections::slot [thread_ix].connHandler;

  }//end-if new or old upload param entry

  CString filepath    = p_node->info.pathof ();
  p_node->info.closed = true;

  up->node         = p_node;
  up->sourcedir    = m_host      ->m_address.rootdir;
  up->targetdir    = m_targetHost->m_address.rootdir;
  up->filepath     = filepath;
  up->thread_index = thread_ix;

               /******************/                             /*************/
  CConnections::start_thread_proc (thread_ix, (type_start_routine)AsynUploader, up);
               /******************/                             /*************/
  p_node->info.closed = true;

  return true;

}//end- CLinearList::startAsynchronUpload

/*************************************************************************/
void CLinearList::show_actions ()
{
  g_try_routine = "balancing/show_actions";
    CUploader    session (m_host, m_targetHost);
    CLinearNode *n;
    char        *action, size [100];

    for ( n = m_list->getFirst(); n; n = m_list->getNext() )
    {
      action = session.m_action;

      switch ( n->info.status )
      {
      case FL_STnone         :                         // ignore  (s.n.o)
      case FL_STsame         :                         // ignore
      case FL_STtarget_newer :                         // ignore
      case FL_STdir_changed  :                         // ignore
        continue;
      case FL_STsource_only  :                         // dir: create, file: copy
        if ( n->info.filetype == FL_Tdir ) action = "Create";
        break;
      case FL_STsource_newer : break;                  // copy
      case FL_STtarget_only  :
      case FL_STtarget_remove:
        action = n->info.filetype == FL_Tfile ? "Delete" : "Remove"; break;
                                                       // delete
      }

      sprintf (size, "(%lld)", n->info.size);
      char dirslash = n->info.filetype == FL_Tdir ? '/' : ' ';

      printf ( "I%-8s      %s%c %s", action, n->info.pathof (), dirslash, size);
    }//next node

    printf ("I");
}//end- show_actions of Linear List

/////////////////////////////////////////////////////////////////////////////////
//                Debug routines:

/*************************************************************************/
void CLinearList::print( char *title)
{
  g_try_routine = "balancing/print";
  char marker = title[0];
  CLinearNode *n;

  printf ("T--- %s", ++title);

  for ( n = m_list->getFirst(); n; n = m_list->getNext() )
  {
    // printf ("T%s %s tricky-size=%.0f", n->info.pathof(), status(n->info.status), n->info.size);
    printf ("T%cLL: %s %s", marker, n->info.pathof(), status(n->info.status));
  }
}//end- print Linear List
