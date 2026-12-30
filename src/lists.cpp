/* doc----------------------------------------------------------------
:Project.   common tools
:Program.   lists.cpp
:PrType.    function lib
:Title.     tools for list processing
:Version.   1.0
:Author.    Max Wildgrube
:Copyright.
:Language.  ANSI-C
:Compiler.
:Created.   1998-10-17

:Description.
This implementation uses the Windows CriticalSection tools.
CriticalSection is used for checking directories which is done
with multithreading.
----------------------------------------------------------------------*/

#include "lists.h"

/*********************************x*******************************/
LI_BList::LI_BList ()
{
  init ();
}

/*********************************x*******************************/
LI_BList::~LI_BList ()
{                                                            return;                                          //#52
  if ( m_cs )   DeleteCriticalSection (m_cs);
  delete m_cs;
}

/*********************************x*******************************/
void LI_BList::init (bool use_critical_section)
{
  head.next = &tail;
  tail.prev = &head;
  head.prev = NULL;
  tail.next = NULL;
  current   = NULL;

  if ( use_critical_section )
  {
    m_cs = new CRITICAL_SECTION;
    InitializeCriticalSection (m_cs);
  }
  else
    m_cs = 0;

}
/*end- LI_init */

/****************************************************************/
bool  LI_BList ::isEmpty ()
{
  if ( m_cs )  EnterCriticalSection (m_cs);
  bool is_empty = head.next->next == NULL;
  if ( m_cs )  LeaveCriticalSection (m_cs);

  return is_empty;
}
/*end- LI_init */

/****************************************************************/
LI_BNode *LI_BList::getFirst ()
{
  if ( m_cs )  EnterCriticalSection (m_cs);

  if  ( head.next && head.next->next )
    current = head.next;
  else
    current = NULL;

  if ( m_cs )  LeaveCriticalSection (m_cs);
  return current;
}
/*end- LI_getFirst */

/****************************************************************/
LI_BNode *LI_BList::getLast  ()
{
  if ( m_cs )  EnterCriticalSection (m_cs);

  if  ( tail.prev && tail.prev->prev )
    current = tail.prev;
  else
    current = NULL;

  if ( m_cs )  LeaveCriticalSection (m_cs);
  return current;
}
/*end- LI_getLast */

/****************************************************************/
LI_BNode *LI_BList::getNext ()
{
  if (! current) return NULL;

  if ( m_cs )  EnterCriticalSection (m_cs);

  current = current->next;

  if (! current->next) current = NULL;

  if ( m_cs )  LeaveCriticalSection (m_cs);
  return current;

}
/*end- LI_getNext */

/****************************************************************/
LI_BNode *LI_BList::getPrev ()
{
  if (! current) return NULL;

  if ( m_cs )  EnterCriticalSection (m_cs);

  current = current->prev;

  if (! current->prev) current = NULL;

  if ( m_cs )  LeaveCriticalSection (m_cs);
  return current;
}
/*end- LI_getPrev */


/****************************************************************/
bool LI_BList::addHead (LI_BNode *p_node)
{
  if (! p_node) return false;
  if ( m_cs )  EnterCriticalSection (m_cs);

  p_node->next       = head.next;
  p_node->prev       = &head;
  p_node->next->prev = p_node;
  head.next          = p_node;

  if ( m_cs )  LeaveCriticalSection (m_cs);
  return true;
}
/*end- LI_addHead  */

/****************************************************************/
bool LI_BList::addTail (LI_BNode *p_node)
{
  if (! p_node) return false;
  if ( m_cs )  EnterCriticalSection (m_cs);

  p_node->prev       = tail.prev;
  p_node->next       = &tail;
  p_node->prev->next = p_node;
  tail.prev          = p_node;

  if ( m_cs )  LeaveCriticalSection (m_cs);
  return true;

}
/*end- LI_addTail  */

/****************************************************************/
bool LI_BNode::addBefore  (LI_BNode *p_new)
{
  if (! p_new)          return false;
  if (! next || ! prev) return false;

  prev->next   = p_new;
  p_new->prev  = prev;
  p_new->next  = this;
  prev         = p_new;

  return true;

}
/*end- LI_addBefore  */

/****************************************************************/
bool LI_BNode::addBehind  (LI_BNode *p_new)
{
  if (! p_new)          return false;
  if (! next || ! prev) return false;

  next ->prev = p_new;
  p_new->next = next;
  p_new->prev = this;
  next        = p_new;

  return true;

}
/*end- LI_addBehind  */

/****************************************************************/
bool LI_BList::setCurrent (LI_BNode *p_node)
{
  current = p_node;
  return true;
}
/*end- LI_setCurrent  */

/****************************************************************/
bool LI_BNode::remove  ()
{
  if (! next || ! prev) return false;

  prev->next = next;
  next->prev = prev;
  next       = NULL;
  prev       = NULL;

  return true;

}
/*end- LI_remove */

/****************************************************************/
LI_BNode *LI_BList::remCurrent ()
{
  LI_BNode *node;

  if (isEmpty ()) return NULL;
  if ( m_cs )  EnterCriticalSection (m_cs);

  node = current;
  if (! node || ! node->next) return NULL;

  current = current->prev;

  if ( ! node->remove () ) node = NULL;

  if ( m_cs )  LeaveCriticalSection (m_cs);
  return node;

}
/*end- LI_remCurrent */

/****************************************************************/
LI_BNode *LI_BList::remHead ()
{
  LI_BNode *node;

  if (isEmpty ()) return NULL;
  if ( m_cs )  EnterCriticalSection (m_cs);

  node = head.next;
  node->remove ();

  if ( m_cs )  LeaveCriticalSection (m_cs);
  return node;
}
/*end- LI_remHead */

/****************************************************************/
LI_BNode *LI_BList::remTail ()
{

  if (isEmpty ()) return NULL;
  if ( m_cs )  EnterCriticalSection (m_cs);

  LI_BNode *node = tail.prev;
  node->remove ();

  if ( m_cs )  LeaveCriticalSection (m_cs);
  return node;
}
/*end- LI_remTail */

/****************************************************************/
bool LI_BList::append (LI_BList& p_list)
{
  if (p_list.isEmpty ()) return false;
  if ( m_cs )  EnterCriticalSection (m_cs);

  p_list.tail.prev->next = tail.prev->next;
  tail.prev->next        = p_list.head.next;
  p_list.head.next->prev = tail.prev;
  tail.prev              = p_list.tail.prev;

  p_list.init ();

  if ( m_cs )  LeaveCriticalSection (m_cs);
  return true;
}
/*end- LI_append */




/******************************************************************/
CStringContainer::~CStringContainer ()
{
  CStringNode *node;

  while (node = remHead ())
  {
    if ( node->m_del_info ) delete [] node->info;
    delete node;
  }
}//end- ~CStringContainer


/*** end of source ****/

