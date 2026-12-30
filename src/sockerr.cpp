/* doc----------------------------------------------------------------
:Project.   SFTPS: Savvy FTP Synchronizer
:Program.   sockerr.c
:PrType.    function
:Title.     socket error as text
:Version.   1.2
:Author.    Max Wildgrube
:Copyright. 
:Language.  ANSI-C
:Compiler. 
:Created.   2003-06-28 
------------------------------------------------------------------*/ 

#define BASEERR 10000

char *errtab [] = 
{
  "EWOULDBLOCK"                      //       WSABASEERR+35
, "EINPROGRESS"                      //       WSABASEERR+36
, "EALREADY"                         //       WSABASEERR+37
, "ENOTSOCK"                         //       WSABASEERR+38
, "EDESTADDRREQ"                     //       WSABASEERR+39
, "EMSGSIZE"                         //       WSABASEERR+40
, "EPROTOTYPE"                       //       WSABASEERR+41
, "ENOPROTOOPT"                      //       WSABASEERR+42
, "EPROTONOSUPPORT"                  //       WSABASEERR+43
, "ESOCKTNOSUPPORT"                  //       WSABASEERR+44
, "EOPNOTSUPP"                       //       WSABASEERR+45
, "EPFNOSUPPORT"                     //       WSABASEERR+46
, "EAFNOSUPPORT"                     //       WSABASEERR+47
, "EADDRINUSE"                       //       WSABASEERR+48
, "EADDRNOTAVAIL"                    //       WSABASEERR+49
, "ENETDOWN"                         //       WSABASEERR+50
, "ENETUNREACH"                      //       WSABASEERR+51
, "ENETRESET"                        //       WSABASEERR+52
, "ECONNABORTED"                     //       WSABASEERR+53
, "ECONNRESET"                       //       WSABASEERR+54
, "ENOBUFS"                          //       WSABASEERR+55
, "EISCONN"                          //       WSABASEERR+56
, "ENOTCONN"                         //       WSABASEERR+57
, "ESHUTDOWN"                        //       WSABASEERR+58
, "ETOOMANYREFS"                     //       WSABASEERR+59
, "ETIMEDOUT"                        //       WSABASEERR+60
, "ECONNREFUSED"                     //       WSABASEERR+61
, "ELOOP"                            //       WSABASEERR+62
, "ENAMETOOLONG"                     //       WSABASEERR+63
, "EHOSTDOWN"                        //       WSABASEERR+64
, "EHOSTUNREACH"                     //       WSABASEERR+65
, "ENOTEMPTY"                        //       WSABASEERR+66
, "EPROCLIM"                         //       WSABASEERR+67
, "EUSERS"                           //       WSABASEERR+68
, "EDQUOT"                           //       WSABASEERR+69
, "ESTALE"                           //       WSABASEERR+70
, "EREMOTE"                          //       WSABASEERR+71
};

char *sockerr (long p_errnum)
{
  p_errnum -= BASEERR;

  if ( p_errnum < 0 ) return  "-UNKNOWN-";

  switch ( p_errnum )
  {
  case   4:  return "EINTR";
  case   9:  return "EBADF";
  case  13:  return "EACCES";
  case  14:  return "EFAULT";
  case  22:  return "EINVAL";
  case  24:  return "EMFILE";
  case  91:  return "SYSNOTREADY";
  case  92:  return "VERNOTSUPPORTED";
  case  93:  return "NOTINITIALISED";
  case 101:  return "EDISCON";
  }

  if ( p_errnum < 35 || p_errnum > 71 ) return  "-UNKNOWN-";

  return errtab [p_errnum - 35]; 
} 
