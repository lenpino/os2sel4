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
/* The interactive shell may be 4OS2, which reports its own version: the
   second line asks CMD.EXE too. */
'VER /R > VERSION.TXT 2>&1'
'CMD /C VER /R >> VERSION.TXT 2>&1'
/* «IF NOT EXIST TRABAJO\NUL» does not tell a folder on the shared drive
   (S0.CMD, copiar_dll): MD runs always and its error, when the folder
   exists, is ignored. HITO5.DAT is the only file the program leaves. */
'MD TRABAJO >NUL 2>&1'
'IF EXIST TRABAJO\HITO5.DAT DEL TRABAJO\HITO5.DAT'
'IF EXIST SALIDA.TXT DEL SALIDA.TXT'
'IF EXIST RESULTADO.TXT DEL RESULTADO.TXT'
trabajo = dir || '\TRABAJO'
if translate(directory(trabajo)) \= translate(trabajo) then do
    say 'hito5: no se pudo entrar en' trabajo
    exit 1
end
'..\HITO5.EXE > ..\SALIDA.TXT'
codigo = rc
tamano = stream('HITO5.DAT', 'c', 'query size')
call directory dir
call lineout 'RESULTADO.TXT', 'hito5: codigo=' || codigo
call lineout 'RESULTADO.TXT', 'hito5: dat=' || tamano
call stream 'RESULTADO.TXT', 'c', 'close'
say 'hito5: codigo=' || codigo || ' dat=' || tamano
exit 0
