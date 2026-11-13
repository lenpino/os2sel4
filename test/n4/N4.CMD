/* N4.CMD: runs the third-party programs of N4 on ArcaOS (Spec H5, R3 of H5b;
   D-236, D-258): WDUMP.EXE, EXE2BIN.EXE and WTOUCH.EXE of Open Watcom
   2026-10-01-Build, without arguments, as the startup list of os2sel4 runs
   them. Each one runs in the empty directory TRABAJO. Leaves next to this
   file:
     <PROG>1.TXT    handle 1 of the program, unchanged
     <PROG>2.TXT    handle 2 of the program, unchanged
     RESULTADO.TXT  «n4: <prog> codigo=<n>» per program and the files left
                    in TRABAJO
     VERSION.TXT    the version the system reports
   Only the base installation of ArcaOS is needed. */
'@ECHO OFF'
call RxFuncAdd 'SysFileTree', 'RexxUtil', 'SysFileTree'
call RxFuncAdd 'SysFileDelete', 'RexxUtil', 'SysFileDelete'
parse source . . yo
dir = filespec('D', yo) || strip(filespec('P', yo), 'T', '\')
call directory dir
/* The interactive shell may be 4OS2, which reports its own version: the
   second line asks CMD.EXE too. */
'VER /R > VERSION.TXT 2>&1'
'CMD /C VER /R >> VERSION.TXT 2>&1'
/* «IF NOT EXIST TRABAJO\NUL» does not tell a folder on the shared drive
   (HITO5.CMD): MD runs always and its error, when the folder exists, is
   ignored. The files of a previous run are deleted with RexxUtil: the
   switches of DEL differ between CMD.EXE and 4OS2. */
'MD TRABAJO >NUL 2>&1'
'IF EXIST RESULTADO.TXT DEL RESULTADO.TXT'
trabajo = dir || '\TRABAJO'
call SysFileTree trabajo || '\*', 'viejos', 'FO'
do i = 1 to viejos.0
    call SysFileDelete viejos.i
end
programas = 'WDUMP EXE2BIN WTOUCH'
do i = 1 to words(programas)
    p = word(programas, i)
    'IF EXIST' p || '1.TXT DEL' p || '1.TXT'
    'IF EXIST' p || '2.TXT DEL' p || '2.TXT'
    if translate(directory(trabajo)) \= translate(trabajo) then do
        say 'n4: no se pudo entrar en' trabajo
        exit 1
    end
    '..\' || p || '.EXE > ..\' || p || '1.TXT 2> ..\' || p || '2.TXT'
    codigo = rc
    call directory dir
    call lineout 'RESULTADO.TXT', 'n4:' translate(p, 'abcdefghijklmnopqrstuvwxyz', 'ABCDEFGHIJKLMNOPQRSTUVWXYZ') 'codigo=' || codigo
    say 'n4:' p 'codigo=' || codigo
end
/* The files the programs left in TRABAJO, if any. */
call SysFileTree trabajo || '\*', 'archivos', 'FO'
call lineout 'RESULTADO.TXT', 'n4: archivos en TRABAJO=' || archivos.0
do i = 1 to archivos.0
    call lineout 'RESULTADO.TXT', 'n4: archivo' filespec('N', archivos.i)
end
call stream 'RESULTADO.TXT', 'c', 'close'
exit 0
