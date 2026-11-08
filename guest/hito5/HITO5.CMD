/* HITO5.CMD: runs the acceptance program of hito 5 on ArcaOS (Spec H5, R2;
   D-226). HITO5.EXE runs in the empty directory TRABAJO, which keeps
   HITO5.DAT. Leaves next to this file:
     SALIDA.TXT     handle 1 of the program, unchanged
     RESULTADO.TXT  «hito5: codigo=<n>» and the size of HITO5.DAT
     VERSION.TXT    the version the system reports
   Only the base installation of ArcaOS is needed. */
'@ECHO OFF'
parse source . . yo
dir = filespec('D', yo) || strip(filespec('P', yo), 'T', '\')
call directory dir
/* HITO5.DLL is next to the EXE. */
'SET BEGINLIBPATH=' || dir
'VER /R > VERSION.TXT 2>&1'
'IF NOT EXIST TRABAJO\NUL MD TRABAJO'
'IF EXIST TRABAJO\*.* DEL /N TRABAJO\*.*'
'IF EXIST SALIDA.TXT DEL SALIDA.TXT'
'IF EXIST RESULTADO.TXT DEL RESULTADO.TXT'
call directory dir || '\TRABAJO'
'..\HITO5.EXE > ..\SALIDA.TXT'
codigo = rc
tamano = stream('HITO5.DAT', 'c', 'query size')
call directory dir
call lineout 'RESULTADO.TXT', 'hito5: codigo=' || codigo
call lineout 'RESULTADO.TXT', 'hito5: dat=' || tamano
call stream 'RESULTADO.TXT', 'c', 'close'
say 'hito5: codigo=' || codigo || ' dat=' || tamano
exit 0
