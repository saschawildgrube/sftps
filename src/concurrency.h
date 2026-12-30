/* doc------------------------------------------------------------------------------------------------------
:.Project:   Shared Tables
:.Program:   concurrency.cpp
:.PrType:    program
:.Title:     Class for access to the shared memory (used for fast mode)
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

#ifndef    h_concurrency
#define    h_concurrency

#include <afx.h>
#include <iostream>
#include <string.h>
#include "config.h"
using namespace std;
#define printf LOG_printf
  //  content of shared memory
  //  0----+----1----+----2----+----3----+----4----+----5----+----6----+----7----+----8
  //  SFTPS:yyyy-mm-dd hh:mm:ss~FILE:fffff
  //        timestamp           fico path    ~ = 0x00
#define BUF_SIZE        400
#define START_FILECONST 25
#define START_PATH      31
#define TXT_MAGIC1      "SFTPS:"
#define LEN_MAGIC1       6
#define TXT_BLANK_FILE  "     "
#define LEN_BLANK_FILE   5
#define LEN_TIMESTAMP   19
#define LEN_PATH        (BUF_SIZE - LEN_MAGIC1 - LEN_TIMESTAMP)

struct shared_memory
{
  char sm_magic     [LEN_MAGIC1]   ;
  char sm_timestamp [LEN_TIMESTAMP];
  char sm_path      [LEN_PATH]     ;
};

struct CConcurrency
{
  static CString  m_timestamp;
  static HANDLE   m_memhandle;
  static CString  m_mutex;
  static CString  m_path;
  static bool     m_active;
  static CString  m_config;
  static struct   shared_memory *m_memory;

  static void     set_shared_memory( CConfig*, CString timestamp);
  static bool     compare_shared_memory();                    // check if a new instance was started
  static bool     set_and_check_shared_memory( CString path); // check current xfer and set filepath
  static void     deactivate_shared_memory();                 // not used
  static void     reactivate_shared_memory();                 // not used
  static void     clear_shared_memory();                      // check current xfer and clear filepath
  static void     check_while_xfer( CString path);            // check current xfer and clear filepath        #71.2
};

#endif  // h_concurrency
/*************************************************************************/
