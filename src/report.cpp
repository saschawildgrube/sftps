/* doc----------------------------------------------------------------
*.Project:   Shared Tables
*.Program:   log_send.php
*.PrType:    program
*.Title:     Realize a popup for the info button
*.Version:   1.1
*.Author:    Max Wildgrube
*.Copyright:
*.Language:  PHP5
*.Created:   2014-05-03
*
*.Changes:
: yyyy-mm-dd ### description
: ---------- --- -------------------------------------------------------------------------------------------
: 2015-12-14 #83.2 line break after success terminated message
*-----------------------------------------------------------------------------------------------------------
*/

#include <afx.h>
#include <iostream>
#include <stdio.h>
#include <winsock2.h>
#include <string.h>
#include "report.h"
using namespace std;

#define debug(x)  // cout << "rep: " << x << endl;
#define perror(x) cout << x << ": error!"<< endl;
#define string CString

string boundary = "---------------------------41184676334---";
string NL       = "\r\n";
string DD       = "--";
char   *file_get_contents( char *);
string make_form_data( char* name, char* value);
string make_fileupload( char *logparam, char *logfile);

bool report(char* url, char *logfile, char *logparam, long protosize)
{
  char urlbuffer [2000];
  char pathbuffer[2000];
  char protocol  [10];
  char *p;
  char *path;
  int sControl;
  struct sockaddr_in sin;
  struct hostent *phe;
  WORD wVersionRequested;
  WSADATA wsadata;
  int err;

  strcpy( urlbuffer, url);

  p = strstr( urlbuffer, "://");
  if ( p == NULL )
    strcpy( protocol, "http");
  else
  { p[0] = 0;
    strcpy( protocol, urlbuffer);
    strcpy( urlbuffer, p + 3);
  }

  p = strchr( urlbuffer, '/');
  strcpy( pathbuffer, p);
  path = (char *)&pathbuffer;
  p[0] = 0;
  url  = (char *)&urlbuffer;


  string body = "";
  // body += make_form_data("TIME_START",  start);
  // body += make_form_data("TIME_END",    end);
  // body += make_form_data("ERROR_COUNT", errors);
  body += make_form_data(logparam, file_get_contents(logfile));

  //body += make_fileupload(logparam, logfile);

  string con_len; con_len.Format("%d", body.GetLength());

  string header = "";
  header  = string("POST ") + path + " HTTP/1.1" + NL;
  header += string("Host: ") + url + NL;
  header += "Connection: Close" + NL;
  header += "Content-Type: multipart/form-data; boundary=" + boundary + NL;
  header += "Content-Length: " + con_len + NL + NL;
  header += body + NL;

  wVersionRequested = MAKEWORD(1,1);
  if ((err = WSAStartup(wVersionRequested,&wsadata)) != 0)
  {
    perror("WSAStartup");
    return false;
  }

  // Den Port für den WWW-Dienst ermitteln.
  struct servent *pse;
    pse = getservbyname( protocol, "tcp");

  // Die  IP-Adresse des Zielrechners ermitteln.
  if ( (phe = gethostbyname( url)) == NULL )
  {
    perror("gethostbyname");
    return false;
  }

  sin.sin_port   = pse->s_port;
  sin.sin_family = AF_INET;
  memcpy((char *)&sin.sin_addr, phe->h_addr, phe->h_length);
  //printf("ipaddr=%d\n", phe->h_addr);

  // Einen TCP/IP-Socket erzeugen.
  sControl = socket( PF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (sControl == -1) { perror("socket"); return false; }

  if ( connect( sControl, (struct sockaddr *)&sin, sizeof(sin)) == -1 )
  {
      perror("connect");
      int ec = WSAGetLastError();
      cout << "socket error code: " << ec << endl;
      closesocket( sControl);
      return false;
  }
  debug("socket connected");
  debug("+++begin+++++++++++++++++++++++++++++++++++++++++++++++++++++++");
  debug((LPCTSTR)header);
  debug("+++end+++++++++++++++++++++++++++++++++++++++++++++++++++++++++");

  send( sControl, (LPCTSTR)header, header.GetLength(), 0);

  debug("socket_write--OK."   );

  char out[2100];
  //int len;
  //if ( protosize == 0 ) protosize = 16;
  //cout << "-------------server replies:" << endl;
  //while ( len = recv( sControl, out, protosize, 0) ) { out[len] = 0; cout << out; break; }
  //cout << endl << "-------------stop reply" << endl;

  protosize = 200;
  recv( sControl, out, protosize, 0);
  char *pos = strchr(out + 5, 0x0D);
  if ( pos ) pos[0] = 0;
  cout << endl << out << " -- ";                                                                              //#83.2
  closesocket( sControl);
  debug("Socket closed...");
  return true;
}
/////////////////////////////////////////////////////////////////////////////////////////////////////////////
string make_form_data(char* name, char* value)
{
  return DD + boundary + NL + "Content-Disposition: form-data; name=" + name + NL + NL + value + NL;
}
/////////////////////////////////////////////////////////////////////////////////////////////////////////////
string make_fileupload( char *logparam, char *logfile)
{
  string wrk = "";
  wrk += DD + boundary + NL +
         (string)"Content-Disposition: form-data; name='" + logparam + "'; filename='" + logfile + "'" + NL;
  wrk += "Content-Type: text/plain" + NL + NL;
  wrk += file_get_contents( logfile) + NL;
  wrk += DD + boundary + DD + NL + NL;
  return wrk;
}
/////////////////////////////////////////////////////////////////////////////////////////////////////////////
char *file_get_contents( char *source)
{
  #define CNT_LIMIT 20
  CFile file;
  CFileException ex;
  int cnt;

  for ( cnt = 0; cnt < CNT_LIMIT; ++cnt )
  {
    if( file.Open( source, CFile::modeRead, &ex) ) break;
    Sleep(1000); // 1 sec
  }

  if ( cnt == CNT_LIMIT )
  {
    char errtext[1024];
    char errtext2[1024];
    ex.GetErrorMessage(errtext, 1024);
    sprintf(errtext2, " -- after %d tries", cnt);
    strcat(errtext, errtext2);
    throw errtext;
  }
  if ( cnt > 0 ) cout << "It needs " << ++cnt << " tries to reopen the logfile.";

  int length = file.GetLength();
  if( length == 0 )
    throw "********* logfile seems to be empty! *********";

  char* buf = new char[length + 2];
  file.Read( buf, length);
  buf[length] = '\0';
  file.Close();
  return buf;
}
