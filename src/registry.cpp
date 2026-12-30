#define TYPENAME "Savvy FTP Synchronizer Configuration File"

//#include <stdio.h>
#include <afx.h>

bool regStore (HKEY p_Key, const char *p_Path, const char *p_Value, const char *p_Data)
{
  HKEY  hkey1 = NULL;
  long  rc;
  long  leng = strlen ((char *)p_Data);

  rc = RegCreateKey  (p_Key, p_Path, &hkey1);
  if ( rc != ERROR_SUCCESS ) return false;

  rc = RegSetValueEx (hkey1, p_Value, 0, REG_SZ, (const unsigned char *)p_Data, leng);
  if ( rc != ERROR_SUCCESS ) return false;

  rc = RegCloseKey   (hkey1);
  if ( rc != ERROR_SUCCESS ) return false;
  return true;
}

int register_application (const char *p_ext)
{
  const int PATH_LENGTH = 200;
  char      app_path [PATH_LENGTH];

  if ( ! GetModuleFileName (NULL, app_path, PATH_LENGTH) ) return 3;

  printf ("Application path is: %s\n", app_path);
  printf ("Extension is: %s\n", p_ext);

  bool      succ;
  CString   TypeName = TYPENAME;
  CString   app = app_path;

  succ = regStore (HKEY_CLASSES_ROOT, p_ext, "", (LPCSTR)TypeName);
  if ( ! succ ) return 1;

  succ = regStore (HKEY_CLASSES_ROOT, (LPCSTR)(TypeName + "\\shell\\open\\command"), "",
                                      (LPCSTR)(app + " \"%1\""));
  succ = regStore (HKEY_CLASSES_ROOT, (LPCSTR)(TypeName + "\\DefaultIcon"),          "",
                                      (LPCSTR)(app + ",0"));

        /**
        regSaveString HKEY_CLASSES_ROOT, TypeName & "\DefaultIcon", _
          "", App.Path & "\" & App.Title & ".exe,0"

        Key = "*\shell\" + strMenuText + "\command"
        Result = RegCreateKey(HKEY_CLASSES_ROOT, Key, phkResult)

        strTEXT = strAnwendung + " %1"
        Result = RegSetValue(HKEY_CLASSES_ROOT, Key, REG_SZ, strTEXT, Len(strTEXT))
        **/

  if ( ! succ ) return 2;
  return 0;
}





//RegCreateKeyEx
/********************************* HOW TO ********************************************************************
   HKEY hTestKey;
   long succ;

   succ = ( RegOpenKeyEx( HKEY_CURRENT_USER,
                          TEXT("SOFTWARE\\Microsoft"),
                          0,
                          KEY_READ,
                          &hTestKey)
            == ERROR_SUCCESS)
                        ;

   RegCloseKey(hTestKey);

   if (succ) printf ("Registry succsessful opened\n");
   else printf ("could not open Registry\n");


Sie tragen für die Extension "XYZ" in
HKey_Local_Machine\Software\Classes\.xyz\
unter "default" irgendeinen Namen ein, z.B. "xyz_auto_file".
Unter diesem Namen tragen Sie jetzt in
HKey_Local_Machine\Software\Classes\xyz_auto_file\DefaultIcon\
unter "default" den Progammpfad ein und unter HKey_Local_Machine\Software\Classes\xyz_auto_file\Shell\Open\Command
machen Sie den Eintrag
Progammpfad.exe "%1"

Hallo

Du willst wahrscheinlich, das ein gewisser Dateityp mit automatisch mit deinem Programm geladen wird.
Ich habe dasselbe mal in VB gefunden und es hat dort auch einwandfrei funktioniert.
Du musst es dir halt selbst nach C++ portieren:

Option Explicit
' Benötigte API-Deklarationen
Private Declare Function CharLower Lib "user32" _
  Alias "CharLowerA" ( _
  ByVal lpsz As String) As String
Private Declare Function RegOpenKey Lib "advapi32.dll" _
  Alias "RegOpenKeyA" ( _
  ByVal hKey As Long, _
  ByVal lpSubKey As String, _
  phkResult As Long) As Long
Private Declare Function RegQueryValueEx Lib "advapi32.dll" _
  Alias "RegQueryValueExA" ( _
  ByVal hKey As Long, _
  ByVal lpValueName As String, _
  ByVal lpReserved As Long, _
  lpType As Long, _
  lpData As Any, _
  lpcbData As Long) As Long
Private Declare Function RegSetValueEx Lib "advapi32.dll" _
  Alias "RegSetValueExA" ( _
  ByVal hKey As Long, _
  ByVal lpValueName As String, _
  ByVal Reserved As Long, _
  ByVal dwType As Long, _
  lpData As Any, _
  ByVal cbData As Long) As Long
Private Declare Function RegCloseKey Lib "advapi32.dll" ( _
  ByVal hKey As Long) As Long
  Private Declare Function RegCreateKey Lib "advapi32.dll" _
  Alias "RegCreateKeyA" ( _
  ByVal hKey As Long, _
  ByVal lpSubKey As String, _
  phkResult As Long) As Long
Private Declare Function RegDeleteValue Lib "advapi32.dll" _
  Alias "RegDeleteValueA" ( _
  ByVal hKey As Long, _
  ByVal lpValueName As String) As Long
Private Declare Function RegOpenKeyEx Lib "advapi32.dll" _
  Alias "RegOpenKeyExA" ( _
  ByVal hKey As Long, _
  ByVal lpSubKey As String, _
  ByVal ulOptions As Long, _
  ByVal samDesired As Long, _
  phkResult As Long) As Long
Private Declare Function RegEnumKey Lib "advapi32.dll" _
  Alias "RegEnumKeyA" ( _
  ByVal hKey As Long, _
  ByVal dwIndex As Long, _
  ByVal lpName As String, _
  ByVal cbName As Long) As Long
  Const KEY_ENUMERATE_SUB_KEYS = &H8
  Const ERROR_SUCCESS = 0&
  Const HKEY_CLASSES_ROOT = &H80000000
  Const REG_SZ = 1

Private Sub regSaveString(hKey As Long, sPath As String, sValue As String, _
  iData As String)
  Dim vRet As Variant
  RegCreateKey hKey, sPath, vRet
  RegSetValueEx vRet, sValue, 0, REG_SZ, ByVal iData, Len(iData)
  RegCloseKey vRet
End Sub

Public Sub RegisterFileType(ByVal FileType As String)
  Dim TypeName As String
  If FileType = "" Then
  MsgBox "Dateiendung benötigt.", vbCritical
  Exit Sub
  End If
  FileType = CharLower(FileType)
  If Left(FileType, 1) <> "." Then
  TypeName = FileType
  FileType = "." & FileType
  Else
  TypeName = Right(FileType, Len(FileType) - 1)
  End If
  TypeName = TypeName & "file"

  regSaveString HKEY_CLASSES_ROOT, FileType, "", TypeName

  regSaveString HKEY_CLASSES_ROOT, TypeName & "\shell\open\command", _
    "", App.Path & "\" & App.Title & ".exe %1"

  regSaveString HKEY_CLASSES_ROOT, TypeName & "\DefaultIcon", _
    "", App.Path & "\" & App.Title & ".exe,0"
End Sub




Private Declare Function RegCreateKey Lib "advapi32.dll" _
  Alias "RegCreateKeyA" (ByVal hKey As Long, _
  ByVal lpSubKey As String, phkResult As Long) As Long

Private Declare Function RegSetValue Lib "advapi32.dll" _
  Alias "RegSetValueA" (ByVal hKey As Long, _
  ByVal lpSubKey As String, ByVal dwType As Long, _
  ByVal lpData As String, ByVal cbData As Long) As Long

'strMenuText:  Text, welcher im Kontextmenü erscheinen soll

'strAnwendung: Pfad + EXE-Dateiname der Anwendung


Public Sub ProgrammRegistrierung(ByVal strMenuText As String, _
  ByVal strAnwendung As String)

  Const HKEY_CLASSES_ROOT = &H80000000
  Const REG_SZ = 1

  Dim Key As String
  Dim Result As Long
  Dim phkResult As Long
  Dim strTEXT As String

  Key = "*\shell\" + strMenuText + "\command"
  Result = RegCreateKey(HKEY_CLASSES_ROOT, Key, phkResult)

  strTEXT = strAnwendung + " %1"
  Result = RegSetValue(HKEY_CLASSES_ROOT, Key, REG_SZ, strTEXT, Len(strTEXT))
End Sub





My.Computer.Registry.ClassesRoot.CreateSubKey(".Hallo").SetValue("", "Hallo", Microsoft.Win32.RegistryValueKind.String)
My.Computer.Registry.ClassesRoot.CreateSubKey("Hallo\shell\open\command").SetValue("", Application.ExecutablePath & " ""%1"" ", Microsoft.Win32.RegistryValueKind.String)
*/

