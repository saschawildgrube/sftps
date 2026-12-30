/* doc----------------------------------------------------------------
:Project.   common tools
:
:Program.   lists
:PrType.    header file
:Title.     tools for list processing
:Version.   1.2
:Author.    Max Wildgrube
:Copyright.
:Language.  ANSI-C
:Compiler.
:Created.   1998-10-17, 2003-04-14
------------------------------------------------------------------------*/

#ifndef lists_h
#define lists_h

//#define _CRTDBG_MAP_ALLOC
#include <stdlib.h>
#include <afx.h>


  /* returns true if 1st node is less than 2nd */
template <class T> using LI_DoProc = bool (const T&);              /*!!!typedefs*/


/********************************************************************************************/
struct LI_BNode   // Basic Node
{
  LI_BNode *next, *prev;

  LI_BNode () {next = NULL; prev = NULL;}
  bool remove     ();
  bool addBefore  (LI_BNode *);
  bool addBehind  (LI_BNode *);
};


/********************************************************************************************/
struct LI_BList   // Basic List
{
  LI_BNode          head;
  LI_BNode          tail;
  LI_BNode         *current;
  CRITICAL_SECTION *m_cs;

  LI_BList   ();
  ~LI_BList  ();

  bool      isEmpty    ();
  void      init       (bool use_critical_section = false);
  bool      addTail    (LI_BNode *);
  bool      addHead    (LI_BNode *);
  bool      setCurrent (LI_BNode *);
  bool      append     (LI_BList &);

  LI_BNode *getFirst   ();
  LI_BNode *getLast    ();
  LI_BNode *getNext    ();
  LI_BNode *getPrev    ();
  LI_BNode *remCurrent (); /* and points to prev */
  LI_BNode *remHead    ();
  LI_BNode *remTail    ();
};

/********************************************************************************************/
template <class T> struct LI_Node : LI_BNode
{
  T    info;
  bool m_del_info;

  LI_Node () : LI_BNode(), m_del_info(true)
  {
  }
  LI_Node (const T& n, bool del = true) : info (n), m_del_info (del) {}

  bool addBefore  (LI_Node <T> *x) {return LI_BNode::addBefore (x);}
  bool addBehind  (LI_Node <T> *x) {return LI_BNode::addBehind (x);}

  LI_Node <T> *Next () {return  next->next ? (LI_Node <T> *)next : NULL;}
  LI_Node <T> *Prev () {return  prev->prev ? (LI_Node <T> *)prev : NULL;}

  bool operator < (LI_Node <T> x) {return this->info < x.info;};

};

/********************************************************************************************/
template <class T> struct LI_List : LI_BList
{
  bool sort ();

  LI_Node <T> *First () {return (LI_Node <T> *) head.next;}
  LI_Node <T> *Last  () {return (LI_Node <T> *) tail.prev;}

  bool addHeadInfo (T& obj) {return LI_BList::addHead (new LI_Node <T> (obj));}
  bool addTailInfo (T& obj) {return LI_BList::addTail (new LI_Node <T> (obj));}
  //todo:  bool append      (LI_List &);
  bool setCurrent  (LI_BNode *);

  LI_Node <T> *remCurrent () {return (LI_Node <T> *) LI_BList::remCurrent ();} /* and points to prev */
  LI_Node <T> *remHead    () {return (LI_Node <T> *) LI_BList::remHead    ();}
  LI_Node <T> *remTail    () {return (LI_Node <T> *) LI_BList::remTail    ();}
  /*
      LI_rem... returns the adress of the RemoveD Node
      if list is empty LI_rem... returns NULL
      remCurrent may be used inside a getNext loop
  */

  LI_Node <T> *getFirst () {return (LI_Node <T> *)LI_BList::getFirst ();}
  LI_Node <T> *getLast  () {return (LI_Node <T> *)LI_BList::getLast  ();}
  LI_Node <T> *getNext  () {return (LI_Node <T> *)LI_BList::getNext  ();}
  LI_Node <T> *getPrev  () {return (LI_Node <T> *)LI_BList::getPrev  ();}

  T *getFirstInfo ();
  T *getLastInfo  ();
  T *getNextInfo  ();
  T *getPrevInfo  ();
  /*
      all LI_get... function return NULL if end of list was reached
  */

  T *doForward  (LI_DoProc<T> *);
  T *doBackward (LI_DoProc<T> *);
  /* both do...ward functions returns NULL if all nodes results false
     by the DoProc function.
     They results the pointer of the first node which results true by
     the DoProc function.
     This side effects are useful for searching.
  */

};



/****************************************************************/
template <class T> T *LI_List <T>::getFirstInfo ()
{
  LI_Node <T> *lnk = (LI_Node <T> *) LI_BList::getFirst ();
  return lnk ? & lnk->info : NULL;
}

/****************************************************************/
template <class T> T *LI_List <T>::getNextInfo ()
{
  LI_Node <T> *lnk = (LI_Node <T> *) LI_BList::getNext ();
  return lnk ? & lnk->info : NULL;
}

/****************************************************************/
template <class T> T *LI_List <T>::doForward  (LI_DoProc<T> *p_proc)
{
  LI_Node <T> *node = static_cast<LI_Node<T> *>(head.next);

  while (node->next)
  {
    if (p_proc(node->info))
    {
      return &node->info;
    }
    node = static_cast<LI_Node<T> *>(node->next);
  }

  return NULL;
}
/*end- LI_doForward */

/****************************************************************/
template <class T> T *LI_List <T>::doBackward (LI_DoProc<T> *p_proc)
{
  LI_Node<T> *node;

  node = static_cast<LI_Node<T> *>(tail.prev);

  while (node->prev)
  {
    if (p_proc(node->info))
    {
      return &node->info;
    }
    node = static_cast<LI_Node<T> *>(node->prev);
  }

   return NULL;
}
/*end- LI_doBackward */

typedef LI_Node <char *> CStringNode;

/********************************************************************************************/
class CStringContainer : public LI_List <char *>
{
public:
  ~CStringContainer ();
};


/****************************************************************/
/**                              SORT                          **/
/****************************************************************/


#define LESS(p1,p2)  !p2 ? false : !p1 ? true : *p1 < *p2

/****************************************************************/
template <class T> bool LI_List<T>::sort ()

/* new version 94-09-18 by max: simplified string sort */
/* adapted from OBERON-2 source on 98-10-18            */
{
  LI_Node <T> *node, *node0, *node1;
  LI_List <T>  listA [2];

  int  ix, ndx;
  bool isLowerN0toN1, isLowerN0toL, isLowerN1toL;  /* boolean */

  if (isEmpty ()) return false;

  listA [0].init ();
  listA [1].init ();

  while (true)
  {
    /* 1. splitting */

    ix = 0;
    node0 = remHead ();
    node  = remHead ();
    listA [0].addTail (node0);

    while (node != NULL)
    {
      if (LESS (node, node0)) ix = 1 - ix;
      listA [ix].addTail (node);
      node0 = node;
      node  = remHead ();

    } /*END-WHILE node */

    /* p_list is empty now! */

    if (listA [1].isEmpty () )
    {
      /* ok: put on listA [0] to list: */
      append (listA [0]);
      return true;
      /* ===== sorted ! ===========================>> */
    } /*END- if*/

    /* 2. merging */
    /*##############################################################
    one of N0 or N1 must be appended after p_list (=L). Which one? I
    compare each of N0, N1 and p_list with each other. (3 compares).
    the actual test are stored in the bools
    isLower...N0toN1, ...N0toL and ...N1toL

    there are 6 possible combinations:
    (action A --> B means: A ist appended to B)

    combination    action    N0 < N1   N0 < L  N1 < L  ndx  newRel
    ------------------------------------------------------------------
    L < N1 < N0   N1 --> L   F =  0    F = 0   F = 0   0    N0 > L
    L < N0 < N1   N0 --> L   T =  1    F = 0   F = 0   1    N1 > L
    N0 < L < N1   N1 --> L   T =  1    T = 2   F = 0   3    N0 < L
    N1 < L < N0   N0 --> L   F =  0    F = 0   T = 4   4    N1 < L
    N1 < N0 < L   N1 --> L   F =  0    T = 2   T = 4   6    N0 > L
    N0 < N1 < L   N0 --> L   T =  1    T = 2   T = 4   7    N1 > L

    ndx = 1*(N0<N1) + 2*(N0<L) + 4*(N1<L)  with true=1 and FALSE=0
    ################################################################
    */

    node0 = listA [0].remHead ();
    node1 = listA [1].remHead ();

    isLowerN0toN1 = LESS (node0, node1);
    isLowerN0toL  = false;                 /* empty node is lower */
    isLowerN1toL  = false;                 /* than everything     */

    while ( (node0 != NULL) && (node1 != NULL))
    {
      if ( isLowerN0toN1 )  ndx  = 1; else ndx = 0;
      if ( isLowerN0toL  )  ndx += 2;
      if ( isLowerN1toL  )  ndx += 4;

      switch (ndx)
      {
        case 0 :
        case 6 :
          node         = node1;
          node1        = listA [1].remHead ();
          isLowerN0toL = false;
          isLowerN1toL = LESS (node1, node);
          break;

        case 1 :
        case 7 :
          node         = node0;
          node0        = listA [0].remHead ();
          isLowerN0toL = LESS (node0, node);
          isLowerN1toL = false;
          break;

        case 3 :
          node         = node1;
          node1        = listA [1].remHead ();
          isLowerN0toL = true;
          isLowerN1toL = LESS (node1, node);
          break;

        case 4 :
          node         = node0;
          node0        = listA [0].remHead ();
          isLowerN0toL = LESS (node0, node);
          isLowerN1toL = true;
          break;

      }/*END-switch*/ ;

      isLowerN0toN1 = LESS (node0, node1);
      addTail (node);

    }/*END-WHILE*/

    /* one of the both remaining Strings has to be put on List:  */

    if ( node0 != NULL && node1 == NULL )
    {
      addTail (node0);
      append  (listA [0]);
    }
    else if ( node0 == NULL && node1 != NULL )
    {
      addTail (node1);
      append  (listA [1]);

    } /*END-if (*/

    /***
    * if ( sorted ) EXIT END;  unresolved problem:
    * can I recognize that sort is done in the merging phase ?
    ***/

  } /*END-LOOP*/

  return true;

} /*END- LI_sort*/

#endif /*def lists_h */
