/* doc----------------------------------------------------------------
*.Project:   Shared Tables
*.Program:   fast.h
*.PrType:    header file
*.Title:     Library for access to the fast container
*.Version:   1.1
*.Author:    Max Wildgrube
*.Copyright:
*.Language:  C++
*.Created:   2014-09-17
*
*.Changes:
*. ### module         yyyy-mm-dd description
*. --- -------------- ---------- ---------------------------------------------------------------------------
*-----------------------------------------------------------------------------------------------------------
*/

#include <afx.h>
#include <iostream>
#include <string.h>
#include "SDXtools.h"
#include "files.h"
using namespace std;


bool write_container( CTreeList &p_list, char *p_container);
//CTreeList *read_container( char *p_container);
