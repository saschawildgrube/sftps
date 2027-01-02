#ifndef REPORT_H_INCLUDED
#define REPORT_H_INCLUDED
#include <afxres.h>
#include "retry.h"
//using namespace std;

bool report(char* url, char *logfile, char *logpostparam, const RetryPolicy &policy);

#endif // REPORT_H_INCLUDED
