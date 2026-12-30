/* doc----------------------------------------------------------------
*.Project:   Shared Tables
*.Program:   fast.cpp
*.PrType:    program
*.Title:     Library for access to the fast container
*.Version:   1.1
*.Author:    Max Wildgrube
*.Copyright:
*.Language:  C++
*.Created:   2014-09-13
*
*.Changes:
*.yyyy-mm-dd ### description
*.---------- --- -------------------------------------------------------------------------------------------
: 2016-01-03 #83.1 unnecessary deletions of non exisiting & excluded objects via fastcontainer
  2015-05-23 #67 correction for excluded objects for fast-container (no chunk for files with file-type=none)
*-----------------------------------------------------------------------------------------------------------
*/

#include <afx.h>
#include <iostream>
#include <string.h>
#include "SDXtools.h"
#include "fast.h"
using namespace std;
#define printf LOG_printf

extern CString  g_try_routine;
short  line;
           //#define X SDXF::line = __LINE__; SDXF::program = __FILE__
           //DllImport short  SDXF::line;
           //DllImport char  *SDXF::program;
#define SDXBUFFERSIZE 1000000     // to do: derive it from container-size
#define SDXMAXLEVELS  50
                                                    //  (dir_node)         (1) -- refers to code below
enum  // Chunk IDs                                  //    │
{                                                   //    ├──(name)        (2)
  CID_base = 'X0'                                   //    ├──(timestamp)
, CID_dir_node     //X1 77                          //    ├──(excluded)
, CID_file_node    //X2 78(CID_name, CID_dir_list)  //    └──(dir_list)    (3)
, CID_dir_list     //X3 79(CID_name, CID_timestamp) //         │
, CID_name         //X4 80                          //         ├──(dir_node)
, CID_timestamp    //X5 81                          //         │   ...
, CID_excluded     //X6 82                          //         ├──(file_node)
, CID_size         //X7 83                          //         │   │
};                                                  //         │   ├──(name)
                                                    //         │   ├──(timestamp)
   // remember SDXF flags:                          //         │   ├──(size)
   // 20 = structured                               //         │   └──(excluded)
   // 60 = numeric (for size, excluded)             //         ├── ...
   // 80 = char    (for name)
   // A0 = float   (for date stamp)



//////////////////////////////////////////////////////////////////////////////////////////////////////////////
bool TreeList_create_chunk( CTreeAnchor *p_list, SDX_obj *p_sdx);   // helper for write_container (below)
//////////////////////////////////////////////////////////////////////////////////////////////////////////////
bool write_container( CTreeList &p_list, char *p_container)
{
  g_try_routine = "fast/write_container";
  #undef  CHK
  #define CHK  if ( sdx.rc > SDX_RC_ok ) {line = __LINE__; goto error;}
  int line;

  FILE *file = SDX_fileOpen(p_container, 'w');
  if ( file == NULL )
  {  printf("ECould not open outfile %s\n", p_container);
     return false;
  }

  SDX_TOptions *opt = SDX_getOptions();                                                                       //#50
  opt->maxLevel     = SDXMAXLEVELS;                                                                           //#50

  SDX_obj sdx;
  //X; SDXF sdx (SDXBUFFERSIZE);

  sdx.container  = NULL;
  sdx.bufferSize = SDXBUFFERSIZE;
  sdx.dataType   = SDX_OPT_NEW;
  SDX_init (&sdx); CHK

  sdx.chunkID  = (ChunkID)CID_dir_node;                                                       // (1)
  sdx.dataType = SDX_DT_structured;
  SDX_create (&sdx); CHK

  sdx.chunkID    = (ChunkID)CID_name;                                                         // (2)
  sdx.dataType   = SDX_DT_char;
  sdx.data       = (Byte *)(LPCTSTR)p_list.m_rootnode.info.name;
  sdx.dataLength = p_list.m_rootnode.info.name.GetLength();
  SDX_create (&sdx); CHK

  if (! TreeList_create_chunk( p_list.m_rootnode.info.childs, &sdx) ){line = __LINE__; goto error;}  // (3)
  SDX_leave (&sdx); CHK                                                                       // (1)

  sdx.dataType = SDX_OPT_OLD;
  SDX_init (&sdx); CHK
  if ( ! SDX_writeChunk (&sdx, file) ) {line = __LINE__; goto error;}
  SDX_fileClose(file);
  SDX_free (&sdx);
  return true;

error:
  printf("ESDXF error (%s) in write_container: rc=%hd, ec=%hd, at %d\n",
    sdx.function, sdx.rc, sdx.ec, line);
  return false;
}//end-function write_container

//////////////////////////////////////////////////////////////////////////////////////////////////////////////
bool TreeList_create_chunk( CTreeAnchor *p_list, SDX_obj *p_sdx)   // helper for write_container (above)
{
  g_try_routine = "fast/TreeList_create_chunk";
  #undef  CHK
  #define CHK  if ( p_sdx->rc > SDX_RC_ok ) {line = __LINE__; goto error;}
  CTreeNode *n;

  p_sdx->chunkID  = (ChunkID)CID_dir_list;
  p_sdx->dataType = SDX_DT_structured;
  SDX_create (p_sdx); CHK

  for ( n = p_list->getFirst(); n; n = p_list->getNext() )
  {
    if ( n->info.excluded )  continue;                                                                        //#83.1
    //SNO  if ( n->info.excluded && n->info.status == FL_STnone ) continue;                                   //#56 ???

    char timestamp[20] = "";
    sprintf(timestamp, "%4d-%02d-%02d %02d:%02d",
      n->info.changed.year + 1900, n->info.changed.month, n->info.changed.day,
      n->info.changed.hour, n->info.changed.minute);

    switch (n->info.filetype)
    {
      case FL_Tdir:  p_sdx->chunkID = (ChunkID)CID_dir_node;  break;
      case FL_Tfile: p_sdx->chunkID = (ChunkID)CID_file_node; break;
      default: continue;  //SNO
    }
    p_sdx->dataType   = SDX_DT_structured;
    SDX_create (p_sdx); CHK

    p_sdx->chunkID    = (ChunkID)CID_name;
    p_sdx->dataType   = SDX_DT_char;
    p_sdx->data       = (unsigned char *)(LPCTSTR)n->info.name;
    p_sdx->dataLength = n->info.name.GetLength();
    SDX_create (p_sdx); CHK

    p_sdx->chunkID    = (ChunkID)CID_timestamp;
    p_sdx->dataType   = SDX_DT_char;
    p_sdx->data       = (unsigned char *)timestamp;
    p_sdx->dataLength = strlen((char *)p_sdx->data);
    SDX_create (p_sdx); CHK

    if ( n->info.filetype == FL_Tfile )
    {
      p_sdx->chunkID  = (ChunkID)CID_size;
      p_sdx->dataType = SDX_DT_float;
      p_sdx->fvalue   = double(n->info.size);
      SDX_create (p_sdx); CHK
    }

    if ( n->info.excluded )                                    //??? obs #83.1
    {
      p_sdx->chunkID  = (ChunkID)CID_excluded;
      p_sdx->dataType = SDX_DT_numeric;
      p_sdx->value    = 1;
      SDX_create (p_sdx); CHK
    }//end-if excluded

    if ( n->info.childs ) TreeList_create_chunk (n->info.childs, p_sdx);           // recursion
    SDX_leave (p_sdx); CHK   // closing dir or file node                                                    //#67

  }//end-for all nodes in list

  SDX_leave (p_sdx); CHK   // closing dir or file node
  return true;

error:
  printf("ESDXF error (%s) in TreeList_create_chunk: rc=%hd, ec=%hd, at %d\n",
    p_sdx->function, p_sdx->rc, p_sdx->ec, line);
  return false;
}//end-function TreeList_create_chunk

//////////////////////////////////////////////////////////////////////////////////////////////////////////////
bool TreeList_read_chunk( CTreeAnchor *, SDX_obj *, CTreeNode *);   // helper for read_container (below)
//////////////////////////////////////////////////////////////////////////////////////////////////////////////
                       ///CTreeList *read_container( char *p_container)
                        /***********************
                        CTreeList::CTreeList()  // obsolete AKA read_container
                        {
                          m_dirqueue                 = NULL;
                          m_host                     = NULL;
                          m_sourceHost               = NULL;
                          m_list                     = new CTreeAnchor;
                          m_rootnode.info.childs     = m_list;
                          m_rootnode.info.parent     = NULL;
                          m_rootnode.info.name       = ""; //?? rootname;
                          m_rootnode.info.status     = FL_STsame;
                          m_rootnode.info.filetype   = FL_Troot;
                          m_rootnode.info.excluded   = false;                                                                         //#2.1
                        }
                        ************************************/

bool CTreeList::generate( char *p_container)    //... from fast container                                                                  //#50
{
  g_try_routine = "fast/generate";
  printf ("T\n*** generating filelist from container %s", p_container);

  FILE *file = SDX_fileOpen(p_container, 'r');
  if ( file == NULL )
  {  printf("Ecould not open outfile %s\n", p_container);
     return false;                                                                                            //#50 etc.
  }

                        ///static CTreeList treelist;        // create only anchor node
  #undef  CHK
  #define CHK  if ( sdx.rc > SDX_RC_ok ) {line = __LINE__; goto error;}

  SDX_TOptions *opt = SDX_getOptions();                                                                       //#51
  opt->maxLevel     = SDXMAXLEVELS;                                                                           //#51

  SDX_obj sdx;
  sdx.container = NULL;
  if ( ! SDX_readChunk (&sdx, file) )
  {  printf("Ecould not read outfile %s\n", p_container);
     return false;
  }
  if ( sdx.chunkID != CID_dir_node )
  {
    printf("EStructure error in container: must start with directory node\n");
    return false;
  }

  SDX_enter(&sdx); CHK

  if ( sdx.chunkID != CID_name )
  {
    printf("EStructure error in container: name must come first\n");
    return false;
  }

  #define MAXNAMELEN 255
  char rootname[MAXNAMELEN];
  sdx.data      = (Byte *)rootname;
  sdx.maxLength = MAXNAMELEN;
  SDX_extract (&sdx); CHK
  m_rootnode.info.name        = rootname;
  m_rootnode.info.dirlistparm = NULL;                //??
  SDX_next(&sdx); CHK

  if ( sdx.chunkID != CID_dir_list )
  {
    printf("Estructure error in container: dirlist must come as second\n");
    return false;
  }
  if ( !
  /******************/
  TreeList_read_chunk( m_list, &sdx, &m_rootnode)  // reads recursively
  /******************/
  ) goto error;
  SDX_free (&sdx);
  return true;

error:
  printf("ESDXF error (%s) in read_container: rc=%hd, ec=%hd, at %d\n",
    sdx.function, sdx.rc, sdx.ec, line);
  throw 1;
}//end-function generate from fast container

//////////////////////////////////////////////////////////////////////////////////////////////////////////////
bool TreeList_read_chunk( CTreeAnchor *p_list, SDX_obj *p_sdx, CTreeNode *p_parent)   // helper for read_container (above)
{
  g_try_routine = "fast/TreeList_read_chunk";
  ///#define SDXTRACE printf("I###SDXF: f=%s, cid=%d, lev=%d, name=%s", p_sdx->function, p_sdx->chunkID, p_sdx->level, filename);
  #define SDXTRACE
  #undef  CHK
  #define CHK  SDXTRACE if ( p_sdx->rc > SDX_RC_warning ) {line = __LINE__; goto error;}

  bool      excluded = false;
  __int64   size;
  int       year, month, day, hour, minute;
  char      timestr[20];
  char      filename[MAXNAMELEN] = "";
  Timestamp modifTime = {};

  CTreeNode   *node;
  CTreeAnchor *childs;
  SDX_obj      child_sdx;

  SDX_enter(p_sdx); CHK     // enter into a dirlist

  while (p_sdx->rc == SDX_RC_ok)   // there are dir or file nodes...
  {
    ChunkID node_type = p_sdx->chunkID;

    SDX_enter(p_sdx); CHK
    excluded = false;
    size     = 0;
    childs   = NULL;

    while (p_sdx->rc == SDX_RC_ok)
    {
      switch (p_sdx->chunkID)
      {
      case CID_name:
        p_sdx->maxLength = MAXNAMELEN;
        p_sdx->data = (Byte *)filename;
        SDX_extract(p_sdx); CHK
        break;

      case CID_timestamp:
        p_sdx->maxLength = 20;
        p_sdx->data = (Byte *)timestr;
        SDX_extract(p_sdx); CHK
        sscanf (timestr, "%4d-%2d-%2d %2d:%2d",
          &year, &month, &day, &hour, &minute);
        modifTime.year = static_cast<unsigned char>(year - 1900);
        modifTime.month = static_cast<unsigned char>(month);
        modifTime.day = static_cast<unsigned char>(day);
        modifTime.hour = static_cast<unsigned char>(hour);
        modifTime.minute = static_cast<unsigned char>(minute);
        break;

      case CID_size:
        SDX_extract(p_sdx); CHK
        size = (__int64)p_sdx->fvalue;
        break;

      case CID_excluded:
        excluded = true;
        break;

      case CID_dir_list:
        child_sdx = *p_sdx;
        childs    = new CTreeAnchor;
        break;
      }//end-switch

      SDX_next(p_sdx); p_sdx->function="*next"; SDXTRACE
    }//end-while

    node                   = new CTreeNode;
    node->info.parent      = p_parent;
    node->info.status      = FL_STnone;
    node->info.dirlistparm = NULL;
    node->info.name        = filename;
    node->info.changed     = modifTime;
    node->info.size        = size;
    node->info.excluded    = excluded;
    node->info.filetype    = (node_type == CID_dir_node) ? FL_Tdir : FL_Tfile;
    node->info.childs      = childs;
    p_list->addTail (node);
                  /*******************/
    if ( childs )  TreeList_read_chunk( childs, &child_sdx, node);   // read recursively
                  /*******************/
    SDX_next(p_sdx); SDXTRACE
  }//end-while ok

  return true;

error:
  printf("ESDXF error (%s) in TreeList_read_chunk: "
    "rc=%hd,\nec=%hd, cid=%d, lev=%d, name=%s at %d",
    p_sdx->function, p_sdx->rc, p_sdx->ec, p_sdx->chunkID,
    p_sdx->level, filename, line);
  return false;
}//end-function TreeList_read_chunk


/*************************************************************************/
