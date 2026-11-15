/* H6.CMD: runs the acceptance program of hito 6 on ArcaOS (Spec H6, R8;
   D-270). H6.EXE is linked against OS2CHAR2.LIB and runs over os2char2.dll
   of IBM, which must be next to this file. Run it from the only console
   session, in a window (D-270, 3). Leaves next to this file:
     RESULTADO.TXT  «h6: codigo=<n>», the exit code of H6.EXE (0 = every
                    case meets its contract; else the first case that
                    does not, guest/h6/README.md)
     INFORME.TXT    the report of H6.EXE: handle 2, one result per case
     VERSION.TXT    the version the system reports
   Only the base installation of ArcaOS is needed. */
'@ECHO OFF'
parse source . . yo
dir = filespec('D', yo) || strip(filespec('P', yo), 'T', '\')
call directory dir
/* os2char2.dll is next to the EXE. */
'SET BEGINLIBPATH=' || dir
'VER /R > VERSION.TXT 2>&1'
'CMD /C VER /R >> VERSION.TXT 2>&1'
'IF EXIST RESULTADO.TXT DEL RESULTADO.TXT'
'IF EXIST INFORME.TXT DEL INFORME.TXT'
/* H6.EXE draws on the screen and asks for four keys; handle 1 stays on the
   screen, because the program checks what DosWrite leaves there. Only the
   report, on handle 2, goes to a file. */
'H6.EXE 2>INFORME.TXT'
codigo = rc
call lineout 'RESULTADO.TXT', 'h6: codigo=' || codigo
call stream 'RESULTADO.TXT', 'c', 'close'
say 'h6: codigo=' || codigo
exit 0
