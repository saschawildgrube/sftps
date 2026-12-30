/* doc------------------------------------------------------------------------------------------------------
:Project.   SFTPS: Savvy FTP Synchronizer
:Program.   directory.cpp
:PrType.    library
:Title.     maintaining file lists
:Version.   1.2
:Author.    Max Wildgrube
:Copyright.
:Language.  MS-C++
:Compiler.
:Created.   2003-04-14

:Description.

  These functions are defined in this source file:
  Local functions:
     dirListCallback (FileDesc *fd)
     check_dir (TDirListParm *p_parm)
     set_info_type (CTreeAnchor* p_dir, File_Status p_status)
     split (CString p_str, char p_del, CString *p_left, CString *p_right)
     matches (CString p_str, CString p_pattern)
     isInPatternList (CTreeNode *p_node, List_Type p_listType)
     isInHardcodeList (CTreeNode *p_node)                        -- obsolete
     status (int p_st)
     TreeList_print (CTreeAnchor *p_list, int p_indent)

  Member functions of class CTreeList:
     CTreeList( CHost *p_host, char *p_name)
     ~CTreeList ()
     generate(Host_Type p_host_type)
     delete_dirlist (CTreeAnchor *p_list)
     merge (CTreeList& p_list)
     merge_list (CTreeAnchor* p_source, CTreeAnchor* p_target)
     excluded_dir_is_empty (CTreeAnchor *p_list)
     print (char *p_header)

  Member functions of class CFileEntry:
     pathof (bool p_rootonly)

  Member functions of class CLinearList are defined in balancing.cpp  -- why?       |

:Changes:
: yyyy-mm-dd ### description
: ---------- --- -------------------------------------------------------------------------------------------
: 2016-05-23 #89   unconditionally stop when FTP access error
: 2016-05-06 #87.2 new debug config parameter FORCEUPLOAD
: 2016-04-07 #86.2 deleting orphan _+new+_ file on target side.
: 2014-05-12 #42 directory.cpp: FL_STdir_changed is counted as action
: 2015-07-06 #73 exclude / include problematic - merging source/target lists
: 2009-03-17 #28 findings
:            #28.2 to be included file is not included if it stays in excluded folder
:            #28.3 excluded folder pattern does not match with a root folder
:            #28.5 do not create empty excluded dirs
:-----------------------------------------------------------------------------------------------------------
*/
#define Trace2 if (0)     // or 1 to switch on extended trace

#define trace2  Trace2 printf

#include "files.h"
#include "concurrency.h"
#include <iostream>
using namespace std;
#define printf LOG_printf


#ifdef TRACK_MEM  // to localize memory leaks
  #ifdef _DEBUG
    #define MYDEBUG_NEW   new( _NORMAL_BLOCK, __FILE__, __LINE__)
    #include "crtdbg.h"
    #define new MYDEBUG_NEW
  #endif
#endif // TRACK_MEM

//???void print_last_error (CString);
bool isInPatternList  (CTreeNode *, List_Type);
bool isInHardcodeList (CTreeNode *);
extern long g_ERRORS_CHECKDIR_INTR;
extern long g_xfer_errors;
extern bool g_errors_encountered;
extern bool g_interrupt;
extern CConfig *cfg;
extern CString g_try_routine;

char g_print_marker = ' ';
                                        /*************************************** obsolete                     //#55.3
                                        void assert (int p_cond, char *p_text)
                                        {
                                          if ( p_cond ) return;
                                          g_errors_encountered = true;
                                          printf (p_text);
                                          exit (1);
                                        }
                                        **********************************/

/*************************************************************************/
void dirListCallback (FileDesc *fd)                            //function
{
  g_try_routine = "directory/dirListCallback";
  if ( ! fd ) return;
  if ( g_interrupt )                                                                                          //#30.3
  {
    printf (MESS_XFER_ABORTED);
    throw 2;
  }
  CString filename = fd->filename;
  // if ( filename.Right( strlen(NEW_SUFFIX)) == NEW_SUFFIX ) return;      // if orphan: delete it            //#56#86.2

  CTreeNode *node = new CTreeNode;

  node->info.filetype    = fd->isDir ? FL_Tdir : FL_Tfile;
  node->info.status      = FL_STnone;
  node->info.excluded    = false;
  node->info.name        = fd->filename;
  node->info.size        = fd->size;                                                                          //#29
  node->info.changed     = fd->modifTime;

  node->info.parent      = NULL;
  node->info.childs      = NULL;
  node->info.dirlistparm = NULL;

  ((CTreeAnchor *)fd->param)->addTail (node);
  return;

  printf ( "T +++ DLCB: %s (%s) s=%I64d t=%04d-%02d-%02d %02d:%02d:%02d"
    , fd->filename
    , fd->isDir ? "dir" : "file"
    , fd->size
    , fd->modifTime.year + 1900
    , fd->modifTime.month
    , fd->modifTime.day
    , fd->modifTime.hour
    , fd->modifTime.minute
    , fd->modifTime.second
    );
} //end- dirListCallback

/*************************************************************************/

static bool first_excluded_showed = false;


/*************************************************************************/
CTreeList::CTreeList( CHost *p_host, char *p_name)                              //function
{
  g_try_routine = "directory/CTreeList";
                          //TConfig *settings  = CConfig::getConfig ();
  m_name                     = p_name;
  m_dirqueue                 = new CDirQueueAnchor;
  m_dirqueue->init (true);                           // true = using critical section
  m_host                     = p_host;
  m_sourceHost               = NULL;
  m_targetHost               = NULL;
  m_list                     = NULL;
  CConnections::threads      = cfg->s_params.threads_dir;

  m_rootnode.info.name       = ( p_host != NULL ) ? p_host->m_address.rootdir : "";                           //#76
  m_rootnode.info.parent     = NULL;
  m_rootnode.info.status     = FL_STsame;
  m_rootnode.info.filetype   = FL_Troot;
  m_rootnode.info.excluded   = false;
  m_rootnode.info.childs     = m_list = new CTreeAnchor;
  m_rootnode.info.dirlistparm= NULL;

  m_TSlocal.year             = 0;
  m_TSlocal.month            = 0;
  m_TSlocal.day              = 0;
  m_TSlocal.hour             = 0;
  m_TSlocal.minute           = 0;
  m_TSlocal.second           = 0;

    Trace2 printf("T+++m_rootnode.info.childs = m_list = new CTreeAnchor");
}//end-constructor CTreeList

/*************************************************************************/
CTreeList::~CTreeList ()                                       //function
{
  //g_try_routine = "directory/~CTreeList";
                                      //TConfig *confparms = CConfig::getConfig ();
  printf ("T\n*** cleanup dirlist ");
  return; //##
  if ( ! cfg->s_params.settings.debug )  return;                   //#52#54

  delete_dirlist (m_list);
  g_try_routine = "directory/~CTreeList 2";

  delete m_dirqueue;

}//end-destructor CTreeList

/*************************************************************************/
void check_dir (TDirListParm *p_parm)                              //function
{
  g_try_routine = "directory/check_dir";

  static bool s_warn_no_include_check = false;        // set if warning was submitted
  RemoteSession      *connHandler;                           // defined by ftplib
  CTreeAnchor *l_list;
                      //TConfig     *confparms = CConfig::getConfig ();
  CConcurrency::compare_shared_memory();        // checks if another job has started and then throws an exception                                                                       //#56

  connHandler = p_parm->host->m_connHandler
    ? CConnections::slot [p_parm->thread_index].connHandler
    : NULL;

                      //if (connHandler)                                                                      //#76
  // printf (MESS_CHECK_DIR, p_parm->thread_index, (LPCTSTR)p_parm->dirpath); // + p_parm->host->m_path_offset);

  l_list = p_parm->parent->info.childs;

  /* Build a child list of the elements of dirpath */
  bool success = true;

                      //experimental:
                      //char dirpathq[9999];
                      //sprintf(dirpathq, "\"%s\"", p_parm->dirpath);

  if (connHandler)
             /*************************/
    success = RemoteDir( dirListCallback, p_parm->dirpath, connHandler, l_list) ? true : false;   //defined in ftplib.cpp
             /*************************/
                     //exp: success = RemoteDir( dirListCallback, dirpathq, connHandler, l_list) ? true : false;
  else
             /*************************/
    success = FileDir( dirListCallback, p_parm->dirpath, l_list);     //defined in fileaccess.cpp
             /*************************/
  g_try_routine = "directory/check_dir after File/RemoteDir";
  printf("p");  // progress dot                                                                               //#81
                                          //DD CString test1 = p_parm->dirpath;
                                          //DD if ( test1.Find("S-1-5-18") > -1 )
                                          //DD   success=false, printf("E++++++++++special 2");
                      //bool excluded = isInPatternList (p_parm->parent, LT_exclude);         //#78
                      //if ( ! p_parm->parent->info.excluded ) p_parm->parent->info.excluded = true;                          //#78 ???

  if ( ! success && connHandler ) throw 4;             // unconditionally abort when FTP-access error         //#89

  if ( ! success )
  {
    bool excluded = false;
    CTreeNode *parent = p_parm->parent;
    while ( parent )
    {
      excluded = isInPatternList( parent, LT_exclude);
      if ( excluded ) break;
      parent = parent->info.parent;
    }

    if ( ! excluded )                                                                                         //#78
                       //O if ( ! isInPatternList (p_parm->parent, LT_exclude) ) //#78
                       //EXP  trick: l_list contains only a fake-node, representing the failing directory
                       //EXP CTreeNode *node   = l_list->getFirst();
                       //EXP node->info.parent = p_parm->parent;  // this is a prerequist for isInPatternList!
                       //EXP     if ( ! isInPatternList( node, LT_exclude) )                                                               //#76.1
    {
      InterlockedIncrement (&g_ERRORS_CHECKDIR_INTR);                                                         //#76.1
                       //EXP l_list->remCurrent();             // remove this fake node
      printf (MESS_ERROR_CHECK_DIR, p_parm->dirpath);
      InterlockedIncrement (&g_xfer_errors);
      g_errors_encountered = true;
      throw 1;                                                                                                //#85.4
    }
    else if ( ! s_warn_no_include_check )                                                                     //#76.1
    {
      printf (MESS_WARN_INCNOTCONS);
      s_warn_no_include_check = true;
    }
    CConnections::set_free (p_parm->thread_index);
    return;
  }//end-if directory scan not successful

  CConcurrency::compare_shared_memory();                                                                      //#56
  /**************/
  l_list->sort();              // by name
  /**************/
  g_try_routine = "directory/check_dir after l_list->sort";

  for ( CTreeNode *node = l_list->getFirst(); node; node = l_list->getNext() )
  {
    CConcurrency::compare_shared_memory();                                                                    //#56
    if ( g_interrupt ) break;
                                //D printf("L##### %s", node->info.name);                                     //###debug
    node->info.parent = p_parm->parent;  // this is a prerequist for isInPatternList!
    //???  if ( node->info.parent && node->info.parent->info.excluded )  node->info.excluded = true;          //#78#79


    if ( ! cfg->s_params.check_excluded_dirs )  // if no includes...                                          //#73
    {                                                       /***************/
      node->info.excluded = p_parm->parent->info.excluded || isInPatternList( node, LT_exclude);
                                                            /***************/
                     //O      l_list->remCurrent();
                     //O      continue;
    }
                     //O node->info.excluded = p_parm->parent->info.excluded;  //#2.1 pass excluded-flag on to child

                     //O if ( node->info.excluded )   // check if explictly included (maybe indirect - per parent - excluded) //#73
                     //O {
                     //O       /***************/
                     //O   if ( isInPatternList (node, LT_include) ) node->info.excluded = false; // reset exclusion
                     //O       /***************/
                     //O }                                  /***************/
                     //O else

                           //O if ( p_parm->check_excluded && isInPatternList (node, LT_exclude) )   // check_excluded is always true
                           //O {                                  /***************/
                           //O   node->info.excluded = true;
                           //O                       /*obs - no more:  check_excluded is set only for host=source */
                           //O   if ( cfg->s_params.settings.checkonly )
                           //O   {
                           //O     if ( ! first_excluded_showed )
                           //O     {
                           //O       first_excluded_showed = true;
                           //O       printf (MESS_CHECKONLY_EXCLUDED_FILES);
                           //O     }
                           //O     printf ( "IExcluded      %s", node->info.pathof ());
                           //O   }//end-checkonly

                           //O if ( cfg->s_params.check_excluded_dirs  )   // set if there are some includes  //#73
                           //O   node->info.excluded = true;
                           //O else
                           //O {
                           //O   node->info.filetype = FL_Tnone;   // will be ignored further on
                           //O   continue;                         // next node
                           //O }
                     //O }//end-if excluded

    /* A dir node will not processed in a recursively manner here. The check will be
    suspended via pushing it into the DirQueue. And also linked to the current
    node as a child. */

    if ( node->info.filetype == FL_Tdir && ! node->info.excluded )   //real excluded - no includes inside
    {
      node->info.childs = new CTreeAnchor;

      CDirQueueNode *qn = new CDirQueueNode;
      qn->info.name     = p_parm->dirpath + ("/" + node->info.name);
      qn->info.parent   = node;

      EnterCriticalSection (&CConnections::g_cs);
        /*****************************/
        p_parm->dirqueue->addTail (qn);
        /*****************************/
          Trace2 printf("T+++p_parm->dirqueue->addTail (qn)");
        ++CConnections::m_counter;
        // printf ("T---- added to queue %s, counter=%d", qn->info.name, CConnections::m_counter);
      LeaveCriticalSection (&CConnections::g_cs);

    }//end-if directory
  } // next node

  if (connHandler)
  {
    printf ("TDone  %d       %s ", p_parm->thread_index, (LPCTSTR)p_parm->dirpath + p_parm->host->m_path_offset);
    CConnections::set_free (p_parm->thread_index);
  }
  else                             // set_free contains --m_counter --- but why not set_free for local?
  {
    EnterCriticalSection (&CConnections::g_cs);
    --CConnections::m_counter;
    LeaveCriticalSection (&CConnections::g_cs);
  }
}//end- check_dir

/*************************************************************************/
void CTreeList::generate(Host_Type p_host_type)                              //function
{                        // parameter has no effect
  g_try_routine = "directory/generate";
  printf ("T\n*** generating filelist for %s", m_host->m_address.rootdir);


  if ( cfg->s_params.settings.forceupload && p_host_type == HT_target ) return;   // debug               //#87.2

        // if (m_host->m_connHandler)
        //  printf( MESS_CHECK_DIR, m_host->m_address.rootdir + m_host->m_path_offset);                       //#76        //#44

  TDirListParm dirlistparm;
  dirlistparm.dirpath        = m_host->m_address.rootdir;
  dirlistparm.host           = m_host;
  dirlistparm.parent         = &m_rootnode;
  dirlistparm.dirqueue       = m_dirqueue;
  dirlistparm.thread_index   = 0;
            //???  dirlistparm.check_excluded = (p_host_type == HT_source);
            //???  dirlistparm.check_excluded = (p_host_type == HT_target);
  dirlistparm.check_excluded = true;        //obsolete

  CConnections::m_counter = 1;

  /*********/
  check_dir( &dirlistparm);
  /*********/

  int  thread_ix      = 0;                                                                                    //#44
  long thread_counter = 0;
  int  progress_count = 0;                                                                                    //#61

  do
  {
    CConcurrency::compare_shared_memory();                                                                             //#56
    if ( g_interrupt ) break;

    while ( ! m_dirqueue->isEmpty ())
    {
      if ( g_interrupt ) break;

      if (m_host->m_connHandler)
      {
        printf ("T---- loop thru dir queue");

        thread_ix = CConnections::get_Connection (&m_host->m_address);  //wait for free slot
                           //O assert (thread_ix >= 0, ASSERT_CONNECT, );
        if ( thread_ix < 0)                                                                                   //#55.3
        {
          g_errors_encountered = true;
          printf(ASSERT_CONNECT, &m_host->m_address.ftpserver);
          throw 1;
        }

        if ( g_interrupt )
        {
          CConnections::set_free (thread_ix);
          break;
        }
      }//end-if remote

      CDirQueueNode *qn = m_dirqueue->remHead ();
        Trace2 printf("T+++CDirQueueNode *qn = m_dirqueue->remHead ()");
      CString newdir    = qn->info.name;

      if (m_host->m_connHandler)
      {
                                // printf( MESS_CHECK_DIR, (LPCTSTR)newdir + m_host->m_path_offset);          //#76                           //#44#61
                                /********************************* obsolete
                                if ( cfg->s_params.settings.loglevel >= LL_verbose )                                                  //#61
                                  printf( MESS_CHECK_DIR, (LPCTSTR)newdir + m_host->m_path_offset);                                   //#44
                                else if ( cfg->s_params.settings.loglevel >= LL_brief )
                                  if ( progress_count++ == PROGRESS_MODULO ) cout << PROGRESS_CHAR , progress_count = 0;              //#61
                                ******************************/

        TDirListParm *dirlistparm = new TDirListParm;
          Trace2 printf("T+++DirListParm *dirlistparm = new TDirListParm");

        dirlistparm->dirpath        = newdir;
        dirlistparm->host           = m_host;
        dirlistparm->parent         = qn->info.parent;
        dirlistparm->thread_index   = thread_ix;
        dirlistparm->dirqueue       = m_dirqueue;
        //??? dirlistparm->check_excluded = (p_host_type == HT_source);
        dirlistparm->check_excluded = true;           //???

        //??? dirlistparm->parent->info.dirlistparm = dirlistparm;        // for housekeeping (delete)

        printf ("T---- start thread #%d for %s/", thread_ix, (LPCTSTR)newdir + m_host->m_path_offset);
        CConnections::slot [thread_ix].dp = dirlistparm;

                     /*****************/                               /*********/
        CConnections::start_thread_proc (thread_ix, (type_start_routine)check_dir, dirlistparm);
                     /*****************/                               /*********/
      }
      else  // local
      {
        dirlistparm.dirpath      = newdir;
        dirlistparm.host         = m_host;
        dirlistparm.parent       = qn->info.parent;
        dirlistparm.thread_index = thread_ix;

                                // printf( MESS_CHECK_DIR, (LPCTSTR)newdir + m_host->m_path_offset);          //#76                           //#44#61
       /*********/
        check_dir (&dirlistparm);
       /*********/
      }//end-if remote or local

      delete qn;

    }//end-while dir queue is not empty

    printf ("D--- queue is empty");

    if ( g_interrupt ) break;

    if (m_host->m_connHandler)
      printf ("T---wait_for_a_free_event"),                          //#debug
      CConnections::wait_for_a_free_event ();

    thread_counter = CConnections::get_counter ();
    printf ("T---- thread counter = %d", thread_counter);

  } while ( thread_counter >  0 || ! m_dirqueue->isEmpty () );

  printf ("T==== end of dir list creation");


  if (m_host->m_connHandler)
  {
                 /************/
    CConnections::wait_for_all ();
                 /************/
    //??? CConnections::release_sessions ();
  }

  cout << endl;                                                                                               //#61
  if (m_list->isEmpty ())
    printf (MESS_EMPTY_ROOT, m_host->m_address.rootdir);

}//end-generate CTreeList


/*************************************************************************/
void CTreeList::delete_dirlist (CTreeAnchor *p_list)           //function
{
  g_try_routine = "directory/delete_dirlist";
  if (! p_list) return;
  g_try_routine = "directory/delete_dirlist 2";

  CTreeNode *node, *node1 = NULL;

  for (node = p_list->getFirst (); node; node = p_list->getNext ())
  {
    delete node1;

    /****
    Trace2
    {
      const char *str = (LPCTSTR) node->info.name;
      printf ("Tdel node %s", str);
    }
    ****/

    delete node->info.dirlistparm;
    delete_dirlist (node->info.childs);   // recursion
    node1 = node;
  }

  delete node1;
  delete p_list;

}//end- delete_dirlist

/*************************************************************************/
void set_info_type (CTreeAnchor* p_dir, File_Status p_status)    //function
{
  g_try_routine = "directory/set_info_type";
  if ( ! p_dir ) return;

  for ( CTreeNode *node = p_dir->getFirst (); node; node = p_dir->getNext () )
  {
    node->info.status = p_status;

    if ( node->info.childs ) set_info_type (node->info.childs, p_status);    // recursion
  }

}//end- set_info_type

/*************************************************************************/
void CTreeList::merge (CTreeList& p_list)                      //function
{
  g_try_routine = "directory/merge";
  printf ("T\n*** merging dirlists");

  m_targetHost = p_list.m_host;

  //interprete the time differences local:remote as source:target :
  m_host->m_timediff = m_targetHost->m_timediff - m_host->m_timediff;

  merge_list( this->m_list, p_list.m_list);     // source, target - uses recursion
  check_cludes( this->m_list, false);           // merged list    - uses recursion
}//end- merge

/*************************************************************************/
bool CTreeList::check_cludes( CTreeAnchor* p_list, bool p_is_excluded)
{      /***
       es werden beide cludes pro node getestet.
       if p_node->info.filetype == FL_Tfile : test & set include,
         else if parent dir is excluded set exclude
         else test & set exclude
       if p_node->info.filetype == FL_Tdir :
        preset node with exclude if parent is excluded
        test & set include,


       include hat priorität for exclude
       wird bei irgendeinem node einer child-list include gemeldet,
       so wird dies mit return true zurückgemeldet.
       bei einem dir node kann diese direkt (via isInPatternList) oder indirekt (via check_in_excludes)
       geschehen.
       bei einem in_exclude_status IES_exclude, wird excluded den dir-nodes vererbt, es sei denn
       es wird als included erkannt.
       --- statt in_exclude_status einfuch nur bool: true wenn excluded ?
       durch die rückmeldung (is included) wird das hochmelden und damit zurücksetzen von excluded dirs
       (welche included objekte enthalten) gemanaget.
       durch die parametrisierung excluded wird das kontrollierte weitergeben des excluded status gemanagt.
       ***/

  g_try_routine = "directory/check_cludes";
  CTreeNode *node;
  bool some_included = false;

  for (node = p_list->getFirst(); node; node = p_list->getNext() )
  {
    bool is_included = isInPatternList( node, LT_include);

    if ( is_included )
    {
      node->info.excluded = false;
      some_included       = true;
    }
    else
    {
      node->info.excluded = p_is_excluded;
      if ( ! p_is_excluded ) node->info.excluded = isInPatternList( node, LT_exclude);
    }

    if ( node->info.childs && check_cludes( node->info.childs, node->info.excluded) )     // recursion
    {
      node->info.excluded = false;
      some_included       = true;
    }

  }//end-for all nodes in dirlist

  return some_included;
}//end-check_cludes

/*************************************************************************/
// in this procedure, if we speak of source or target is lower we mean that
// the name of the source (target) filename is alphabetically lower.

File_Status CTreeList::merge_list (CTreeAnchor* p_source, CTreeAnchor* p_target)    //function
{
  g_try_routine = "directory/merge_list";
  CConcurrency::compare_shared_memory();                                                                               //#56

  File_Status  highest_status = FL_STnone;
  File_Status  fileStatusTarget;                                                                              //#23.2

  if (! p_source || ! p_target) return highest_status ;

  switch ( cfg->s_params.settings.mode )                                                                         //#23.2
  {
    case MODE_sync:  fileStatusTarget = FL_STtarget_only;   break;
    case MODE_copy:  fileStatusTarget = FL_STtarget_orphan; break;
  }

  CTreeNode *node_source = NULL;
  CTreeNode *node_target = NULL;

  if ( p_source ) node_source = p_source->getFirst ();
  if ( p_target ) node_target = p_target->getFirst ();

  while (node_source || node_target)
  {
    // ignore excluded file objects:
    //???bool cont = false;

                     //O if ( node_source && node_source->info.filetype == FL_Tnone )   // excluded?          //#73
                     //O {
                     //O   node_source = p_source->getNext ();
                     //O   continue;                  //??? = true;
                     //O }
                     //O
                     //O if ( node_source && node_source->info.excluded && node_source->info.filetype == FL_Tfile ) //#28.2
                     //O {
                     //O           #if obsolete
                     //O                 // this node is flagged as excluded. But maybe the node name matches the include list?
                     //O                 if ( node_source->info.filetype == FL_Tdir || isInPatternList (node_source, LT_include) )
                     //O                 {
                     //O                   printf ( "IIncluded      %s", node_source->info.pathof ());
                     //O                   node_source->info.excluded = false;
                     //O                 }
                     //O                 else
                     //O           #endif
                     //O   {
                     //O     node_source = p_source->getNext ();
                     //O     continue;                  //??? = true;
                     //O   }
                     //O }

                            /******
                            if ( node_target && node_target->info.filetype == FL_Tnone )   // excluded?
                            {
                              node_target = p_target->getNext ();
                                cont = true;
                            }

                            if ( cont ) continue;
                            //end-ignore
                            ****/

    int cmp;  // strcmp source : target   < = >  ==>  <0 =0 >0

    if      ( ! node_source )                                     cmp = +2;   /* this > parm */
    else if ( ! node_target )                                     cmp = -2;   /* this < parm */
    else  // node_source && node_target exists:
    {
      if      ( node_source->info.name < node_target->info.name ) cmp = -1;
      else if ( node_source->info.name > node_target->info.name ) cmp = +1;
      else                                                        cmp =  0;
    }

    if      ( cmp < 0 )    // source < target   -- node_source exists        ********************
    {
      //  source is lower: set to source_only, get next source:

                  //O node_source->info.excluded = node_source->info.parent->info.excluded // pass excluded-flag on to child
                  //O                                /***************/
                  //O                              || isInPatternList (node_source, LT_exclude);
                  //O                                /***************/
                  //O
      //SNO:     if ( node_source->info.filetype != FL_Tnone )   // not excluded?
      {
        if ( node_source->info.status == FL_STnone )                 //??? ok?
          node_source->info.status = FL_STsource_only;

        if ( highest_status < node_source->info.status )
          highest_status = node_source->info.status;
      }

      node_source = p_source->getNext ();
    }

    else if ( cmp > 0 )    // source > target   -- node_target exists       ********************
    {
      //  target is lower: set to target_only, move to source, get next target:
                    //O node_target->info.excluded = node_target->info.parent->info.excluded // pass excluded-flag on to child
                    //O                                /***************/
                    //O                              || isInPatternList (node_target, LT_exclude);
                    //O                                /***************/

      node_target->info.status = fileStatusTarget;    // target_only (sync) orphan (copy)                     //#23.2
      node_target->info.excluded = false;

      p_target->remCurrent ();  // getNext reports the next node

      if (node_source)
        node_source->addBefore (node_target);
      else
        p_source->addTail (node_target);

      if ( node_target->info.childs )         // recursively set all childs to this type
        set_info_type (node_target->info.childs, fileStatusTarget);                                           //#23.2

      highest_status = FL_STtarget_only;
      node_target    = p_target->getNext ();
    }

    else                 // source == target                               ********************
    {
      /*  source & target matches: set to ...newer or same, get next ...
          to do: check if both of same file type (file, dir)!                        //!!!todo
      */
                         //O node_source->info.excluded = node_source->info.parent->info.excluded // pass excluded-flag on to child
                         //O                              || isInPatternList(node_source, LT_exclude);

                         //O if ( node_source->info.excluded && isInPatternList(node_source, LT_include) )
                         //O   node_source->info.excluded = false;

      #define ST node_source->info.changed
      #define TT node_target->info.changed

      CTime st;  // source time
      CTime tt;  // target time

      if ( ! node_source->info.childs )
      {
        st = CTime (ST.year + 1900, ST.month, ST.day, ST.hour, ST.minute, 0);
        tt = CTime (TT.year + 1900, TT.month, TT.day, TT.hour, TT.minute, 0);

        // correction of the time difference between local and remote site:
        tt += m_host->m_timediff;
      }

      if ( node_source->info.childs && node_target->info.childs )
      {
        node_source->info.status =
         /**********/
          merge_list (node_source->info.childs, node_target->info.childs);           /// recursion
         /**********/
      }

      else if ( node_source->info.filetype != node_target->info.filetype )                                    //#73
      {
        printf(MESS_ERROR_DIFF_TYPE, node_source->info.name);
      }

      else if ( node_source->info.filetype == FL_Tnone )            // SNO  //
      {
        node_source->info.status   = FL_STtarget_only;              // prepare for delete
        node_source->info.filetype = node_target->info.filetype;    // correction: real file type
      }

      else if ( node_source->info.size != node_target->info.size )  // source != target :
      {
        node_source->info.status = FL_STsource_newer; //force xfer  // size diff has priority!
      }

      else if ( st < tt )  // source < target :
      {
        node_source->info.status  = FL_STtarget_newer;
        node_source->info.changed = node_target->info.changed;      // info for persistence
      }

      else if ( st > tt )  // source > target :
      {
        node_source->info.status = FL_STsource_newer;
      }

      else                 // source == target :
      {
        node_source->info.status = FL_STsame;
      }


      if (highest_status < node_source->info.status)
        highest_status = node_source->info.status;

      node_source = p_source->getNext ();
      node_target = p_target->getNext ();

    } // end- cmp
  } //end-while some nodes

  if      ( highest_status > FL_STdir_changed )
    highest_status = FL_STdir_changed;

  else if ( highest_status == FL_STnone )  // dir is empty
    highest_status = FL_STsame;

  return highest_status;

} //end- merge_list


/*************************************************************************/
bool CTreeList::excluded_dir_is_empty (CTreeAnchor *p_list)    //function                                     //#28.5
{
  g_try_routine = "directory/excluded_dir_is_empty";
  CTreeNode *node;
  int        non_empty_count = 0;

  if ( p_list == NULL ) p_list = m_list;

  for ( node = p_list->getFirst (); node; node = p_list->getNext () )
  {
    if ( node->info.childs )
      if ( excluded_dir_is_empty (node->info.childs) && node->info.excluded )
        node->info.filetype = FL_Tnone;             //??? dirty trick - necessary?
      else
        non_empty_count ++;
      //end-if
    //end-if

    if ( ! node->info.excluded ) non_empty_count ++;
  }//next node

  return (non_empty_count == 0);
}//end- remove_empty_excluded_dirs


/*************************************************************************/
int CTreeList::check ()
{
  g_try_routine = "directory/check";
  CTreeNode *node;
                                      //TConfig *cfg = CConfig::getConfig ();
  int      actions = 0;

  for (node = m_list->getFirst (); node; node = m_list->getNext ())
  {
    switch ( node->info.status )
    {
      case FL_STdir_changed  :                                                   //#34
      case FL_STsource_only  :
      case FL_STsource_newer :
      case FL_STtarget_only  :
        ++actions;
    }//end-switch status
  }//next node

  if ( cfg->s_params.settings.loglevel >= LL_debug ) print ("Actions:");  //#58

  return actions;
}//end- check


/*************************************************************************/
CString CFileEntry::pathof (bool p_rootonly)                   //function
{
  g_try_routine = "directory/pathof";
  if ( parent )                                                                  //#39
  {
    CString par = parent->info.pathof (p_rootonly);
    if ( par == ":" ) return name;
    return  par + "/" + name;
                                  ///old: return parent->info.pathof (p_rootonly) + "/" + name;
  }
  return  p_rootonly ? "" : name;
}//end- pathof

////////////// split, matches : helpers for isInPatternList /////////////////

/*************************************************************************/
bool split (CString p_str, char p_del, CString *p_left, CString *p_right)         //function
/* split splitted 1st param at the 1st occ of 2nd param, the parts are
   distributed to the 3rd and 4th param. If no 2nd param found, 1st param is
   copied to the 3rd and function returns 'false'
*/
{
  g_try_routine = "directory/split";
  int wpos = p_str.Find (p_del);

  if ( wpos == -1 )  // no delimiter found in 1st param
  {
    *p_left  = p_str;
    *p_right = "";
    return false;
  }

  *p_left  = p_str.Left (wpos);
  *p_right = p_str.Right (p_str.GetLength () - wpos - 1);
  return true;

}//end- split

/*************************************************************************/
bool matches (CString p_str, CString p_pattern)                //function
/* wildcard match with '*' as a single wildcard (may be absent)
*/
{
  g_try_routine = "directory/matches";
  CString left, right;

  if ( ! split (p_pattern, '*', &left, &right) )  return (p_str == p_pattern);
  if ( p_str.Left (left.GetLength ()) != left  )  return false;
  return (p_str.Right (right.GetLength ()) == right);

}//end- matches

/*************************************************************************/
bool isInPatternList (CTreeNode *p_node, List_Type p_listType)     //function
                                         /* could be: LT_include | LT_exclude  */
{
  /**********************************************************************************
    IMPORTANT!  requisit ist to set
    node->info.parent
    node->info.name
  ***********************************************************************************/

  g_try_routine = "directory/isInPatternList";
  CStringContainer *patlst = CConfig::getPatternList (p_listType);
  CString pattern, stripped;


  //DD if ( ! p_node )          printf("E dd p_node is empty");
  if ( ! p_node )          return false;
  if ( patlst->isEmpty() ) return false;

  CString fullPath     = p_node->info.pathof ();
  CString rootPath     = p_node->info.pathof (/*rootonly=*/ true);
  CString fileName     = p_node->info.name;
  bool    fileIsDir    = p_node->info.filetype == FL_Tdir;
  bool    fileIsInRoot = ( p_node->info.parent ) ? p_node->info.parent->info.filetype == FL_Troot : true;

  fullPath.MakeLower ();
  rootPath.MakeLower ();
  fileName.MakeLower ();
                             //*/DD/*/ printf("T----rp fp fn: %s  %s  %s", fullPath , rootPath , fileName);
  for ( CStringNode *n = patlst->getFirst (); n; n = patlst->getNext () )
  {
    pattern = n->info;
    pattern.MakeLower();
    stripped = pattern;

                     //DD if ( pattern.Find("s-1-5-18") > -1 && fileName.Find("s-1-5-18") > -1 ) printf("E dd special 1 fn=%s\n", (LPCTSTR)fileName);
    int  patternLength = strlen( n->info);
    bool patternIsDir  = (pattern[ patternLength - 1] == '/');
    bool patternIsRoot = (pattern[ 0] == '/' || pattern[ 1] == ':' );   // unix | windows style               //#76

    // test if same file type:
    if ( fileIsDir ^ patternIsDir ) continue;    /** ^ is bitwise exclusive OR */

    if ( pattern[0] == '/' ) stripped = stripped.Right( patternLength-1); // strip leading /  (unix style)    //#77
    if ( pattern[1] == ':' ) stripped = stripped.Right( patternLength-3); // strip leading X:\ (windows style)//#78
                        //O if ( patternIsRoot )   stripped = stripped.Right (--patternLength); // strip leading / //#77

    if ( patternIsDir      ) stripped = stripped.Left(stripped.GetLength()-1);  // strip trailing /

    bool isPathPattern = stripped.Find ('/') > -1;  // checking path-pattern (pattern contains '/')

    if ( ! isPathPattern )
    {
      if ( patternIsRoot && ! fileIsInRoot )  continue; // test if same is-in-root condition                  //#28.3
      if ( matches (fileName, stripped)    )  goto matched;
      continue;
    }

    // handling path pattern:

    CString left, right;
    bool splitted = split (stripped, '*', &left, &right);

    if ( splitted )
    {
      if ( rootPath.Right (right.GetLength ()) != right )  continue;

      // we pass here even if right is empty (pattern abc*)

      if ( patternIsRoot )
      {
        if ( rootPath.Left (left.GetLength () + 1) == '/' + left )
          goto matched;
        else
          continue;
      }
    }

    // we pass here if not splitted or pattern is not a root-pattern

    int lenpath = rootPath.GetLength ();
    int pos;

    if ( ! splitted ) // no wildcard
    {
      pos = rootPath.Find ('/' + left);
      if ( pos == -1 ) continue;

      if ( pos > 0 && patternIsRoot ) continue;

      if ( lenpath - pos - 1 == left.GetLength () )
        goto matched;
      else
        continue;
    }

    // *right pattern matches if right matches:
    if ( left.GetLength () == 0 ) goto matched;

    // a real left*right pattern..
    CString reversePath = rootPath;   reversePath.MakeReverse ();
    CString reverseLeft = left;       reverseLeft.MakeReverse ();

    pos = reversePath.Find (reverseLeft);
    if ( pos == -1 ) continue;

    // additional rule: the gap (representation of '*') must not contain a '/':
    int lengap  = pos - right.GetLength ();

    if ( lengap < 1 ) continue;
    CString placeholder = rootPath.Mid (lenpath - pos, lengap);

    if ( placeholder.Find ('/') == -1 )  goto matched;

  }// next pattern

  return false;  // no pattern in list matches

matched:
  static bool firstmess = true;
  TConfig *cfg = CConfig::getConfig ();

  if ( cfg->settings.loglevel >= LL_verbose )                                                                 //#58
  {
    if ( firstmess )
    {
      firstmess = false;
      printf (MESS_CLUDED_FILES);
    }

    printf (MESS_INEXCLUDED,
      p_listType == LT_exclude ? "Excluded" : "Included",
      fullPath, fileIsDir ? "dir " : "file", pattern);
  }
  return true;

}//end- isInPatternList

/*************************************************************************/
bool isInHardcodeList (CTreeNode *p_node)                      //function -- obsolete
{
  g_try_routine = "directory/isInHardcodeList";
  TConfig *cfg = CConfig::getConfig  ();
  CString fullPath = cfg->source.rootdir;
  bool    inList;

  fullPath += "\\";
  fullPath = p_node->info.pathof ();

  inList = ( fullPath == "C:/System Volume Information"
          || fullPath == "C:/RECYCLER"
          || fullPath == "C:/$RECYCLE.BIN"
           );

  if ( inList ) printf ("IIgnored:      %s", fullPath);
  return inList;
}//end- isInHardcodeList

/////////////////////////////////////////////////////////////////////////////////
//                Debug routines:

/*************************************************************************/
char *status( int p_st)                                        //function
{
  g_try_routine = "directory/status";
  switch (p_st)
  {
    case  FL_STnone           : return "";
    case  FL_STsource_only    : return "(source_only)";
    case  FL_STsource_newer   : return "(source_newer)";
    case  FL_STsame           : return "(same)";
    case  FL_STdir_changed    : return "(dir_changed)";
    case  FL_STtarget_only    : return "(target_only)";
    case  FL_STtarget_newer   : return "(target_newer)";
    case  FL_STtarget_remove  : return "(target_remove)";
    case  FL_STtarget_orphan  : return "(target_orphan)";
  }
  return "wrong status";

}//end-status

/*************************************************************************/
void TreeList_print (CTreeAnchor *p_list, int p_indent)        //function
{
  g_try_routine = "directory/TreeList_print";
  ++p_indent;
  CString indent = g_print_marker;

  //printf ("T      ### adr list entry: %x", this);
  for ( int ix = 1; ix < p_indent; ++ix ) indent += "|   ";

  CTreeNode *n;
  CString    ft;

  for ( n = p_list->getFirst(); n; n = p_list->getNext() )
  {
    switch ( n->info.filetype )
    {
      case FL_Tnone : ft = "none"; break;
      case FL_Tfile : ft = "file"; break;
      case FL_Tdir  : ft = "dir "; break;
      case FL_Troot : ft = "root"; break;
    }

    printf
      ( "T%s|-- %s%s %s ct=%4d-%02d-%02d %02d:%02d  ft=%s %s"
      //  i     n /  s     y   m    d    h    m        ft ex
      , indent
      , n->info.name
      , n->info.filetype == FL_Tdir ? "/" : " "
                  //, n->info.filetype ? status (n->info.status) : "(excluded)"                               //????
      , status( n->info.status)                                                                                        //#78
      , n->info.changed.year + 1900, n->info.changed.month, n->info.changed.day
      , n->info.changed.hour, n->info.changed.minute
      , ft
      , n->info.excluded ? "(excl)" : " "
      );

    if ( n->info.childs ) TreeList_print (n->info.childs, p_indent);           // recursion
  }

}//end- TreeList_print


/*************************************************************************/
void CTreeList::print (char *p_header)                         //function
{                                          // trick: 1st char of header is used as marker
  g_try_routine = "directory/print";
  g_print_marker = p_header[0];
  printf ("T\nstart of %s: %s", p_header, m_host->m_address.rootdir);
  TreeList_print (m_rootnode.info.childs, 0);
  printf ("Tend of list");

}//end- print

//end of source
