/* doc----------------------------------------------------------------
:.Project:   Shared Tables
:.Program:   concurrency.cpp
:.PrType:    program
:.Title:     Class for access to the shared memory
:.Version:   1.1
:.Author:    Max Wildgrube
:.Copyright:
:.Language:  C++
:.Created:   2015-06-30
:
:
:.Changes:
:.yyyy-mm-dd ### description
:.---------- --- -------------------------------------------------------------------------------------------
: 2015-06-30 #71 check memory in xfer callback
:-----------------------------------------------------------------------------------------------------------
*/

#include <afx.h>
#include <iostream>
#include <string.h>
using namespace std;
#include "concurrency.h"

#define printf LOG_printf
#define MEMO   ((shared_memory *)m_memory)

CString  CConcurrency::m_timestamp;
HANDLE   CConcurrency::m_memhandle;
CString  CConcurrency::m_mutex;
CString  CConcurrency::m_path;
bool     CConcurrency::m_active;
struct   shared_memory *CConcurrency::m_memory;
//struct   shared_memory  CConcurrency::sm_struct;


/********************************************************************/
void CConcurrency::set_shared_memory( CConfig *p_cfg, CString p_timestamp)     // true if successful
{
  printf("T--------set_shared_memory");
  m_memhandle = NULL;
  m_memory    = NULL;

  m_active    = false;  // preset
  m_timestamp = p_timestamp;

  m_memhandle = CreateFileMapping(
                  INVALID_HANDLE_VALUE,    // use paging file
                  NULL,                    // default security
                  PAGE_READWRITE,          // read/write access
                  0,                       // maximum object size (high-order DWORD)
                  BUF_SIZE,                // maximum object size (low-order DWORD)
                  p_cfg->m_mutex);         // name of mapping object

  if (m_memhandle == NULL)
  {
    printf(MESS_ERROR_FILEMAP, GetLastError());
    return;
  }
  m_memory = (struct shared_memory *) MapViewOfFile
                    ( m_memhandle,   // handle to map object
                      FILE_MAP_ALL_ACCESS, // read/write permission
                      0,
                      0,
                      BUF_SIZE
                    );

  if (m_memory == NULL)
  {
    printf(MESS_ERROR_MAPVIEW, GetLastError());
    CloseHandle( m_memhandle);
    return;
  }
                //D  printf("Kshared memory address: %d, name:[%s]", m_memory, (LPCTSTR)p_cfg->m_mutex);
  memcpy( MEMO->sm_magic,     TXT_MAGIC1, LEN_MAGIC1);
  memcpy( MEMO->sm_timestamp, (LPCTSTR)p_timestamp, LEN_TIMESTAMP);
  memcpy( MEMO->sm_path,      TXT_BLANK_FILE, LEN_BLANK_FILE);

          //O memcpy( m_memory, &sm_struct, BUF_SIZE);
  m_active = true;
};

/********************************************************************/
void CConcurrency::check_while_xfer( CString p_path)           // check current xfer and clear filepath                     #71.2
    //  is there an instance with newer timestamp?
    //  no:  continue
    //  yes: does the newer instance tranferring the same (current) file?
    //       no:  continue current xfer - instance will be stopped after xfer
    //       yes: stop current xfer (throws break)
{
  if ( ! m_active ) return; // no check
               //memcpy (&sm_struct, m_memory, BUF_SIZE);
  if ( memcmp( ((shared_memory *)m_memory)->sm_magic, TXT_MAGIC1, LEN_MAGIC1) != 0 ) return; // no check -- memory contains unexpected content

  // time in shared memory <= starttime of own instance? (if so this is the current)
  if ( memcmp( ((shared_memory *)m_memory)->sm_timestamp, (LPCTSTR)m_timestamp, LEN_TIMESTAMP) <= 0 ) return;

  // same file?
  if ( strcmp( ((shared_memory *)m_memory)->sm_path, (LPCTSTR)p_path) != 0 ) return; // no

  CMemBreak breaker;     // defined in config.h
  throw breaker;
};

/********************************************************************/
bool CConcurrency::compare_shared_memory()  // break transferring if a newer instance was started
{
  //DD*/ printf("T--------compare_shared_memory");

  if ( ! m_active ) return false; // no check

            //obs: memcpy (&sm_struct, m_memory, BUF_SIZE);


  if ( memcmp( MEMO->sm_timestamp, (LPCTSTR)m_timestamp, LEN_TIMESTAMP) > 0 )   // time in shared memory > starttime of own instance?
	{
    //??? DeleteFile( s_params.settings.statusfile);
    //???printf( MESS_FAST_DEL_STATUS, s_params.settings.statusfile);
    CMemBreak breaker;       // defined in config.h
    throw breaker;
  }
  return true;
};
/********************************************************************/
void CConcurrency::clear_shared_memory()  // reset filepath in shared memory
{
  //D printf("T--------clear_shared_memory");
  strcpy( MEMO->sm_path, TXT_BLANK_FILE);
};
/********************************************************************/
bool CConcurrency::set_and_check_shared_memory( CString p_path) // check current xfer: returns TRUE if same file
{                                                    // true if string == timestamp or not set
                                                     // set new file name if not equal
  // at first check if a newer job has started:
  if ( ! compare_shared_memory() ) return false; // no check

  // is there an older job with just the same file transferring (before its break)...?
  if ( strcmp( MEMO->sm_path, (LPCTSTR)p_path) != 0 )
  {
    strcpy( MEMO->sm_path, (LPCTSTR)p_path);
              //O memcpy( m_memory, &sm_struct, BUF_SIZE);
    return false;
  }
  return true;  // ...yes: skip this transfer!
};

//obsolete?...
/********************************************************************/
void CConcurrency::deactivate_shared_memory() // true if string == timestamp or not set   //obsolete???
{
  //D printf("T--------deactivate_shared_memory");
  m_active = false;
};

/********************************************************************/
void CConcurrency::reactivate_shared_memory() // true if string == timestamp or not set   //obsolete???
{
  //D printf("T--------reactivate_shared_memory");
  m_active = true;
};
/*************************************************************************/
