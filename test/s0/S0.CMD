/* S0.CMD: runs the S0 probes on ArcaOS (Spec S0, R1; D-160, D-161).
   Usage: S0 [A|B|C|D|E|<PROBE> ...]   (no arguments: every group)
   Every probe and variant runs as a process of its own and leaves its
   output in OUT\<PROBE>[-<VARIANT>].TXT, followed by the line
   «S0 <PROBE>.fin errorlevel=<n>». Only the base installation of ArcaOS
   is needed (REXX: CMD.EXE has no ERRORLEVEL variable). The date is added
   by scripts/s0-collect.sh on the Mac. */
'@ECHO OFF'
parse upper arg pedidos
parse source . . yo
dir = filespec('D', yo) || strip(filespec('P', yo), 'T', '\')
call directory dir
/* The probe DLLs are next to the EXEs. */
'SET BEGINLIBPATH=' || dir
'IF NOT EXIST OUT\NUL MD OUT'

/* Redirection: AMBOS = handles 1 and 2 to the file; SOLO1 = handle 1 to the
   file and 2 to the console; SOLO2 = handle 2 to the file and 1 to the
   console; BIN = handle 1 to OUT\<name>.BIN, unchanged, and the «fin» line
   alone in OUT\<name>.TXT (CRLF-HELLO, S0 implementation decision 11). */
n = 0
/*            group probe  variant  program and arguments  redirection */
call agregar 'A', 'ENTRADA',   '',       'ENTRADA.EXE',        'AMBOS'
call agregar 'A', 'DLLENT',    '',       'DLLENT.EXE',         'AMBOS'
call agregar 'A', 'INITRET',   'CARGA',  'INITRET.EXE CARGA',  'AMBOS'
call agregar 'A', 'INITRET',   'EXEC',   'INITRET.EXE EXEC',   'AMBOS'
call agregar 'A', 'INITRET',   'CADENA', 'INITRET.EXE CADENA', 'AMBOS'
call agregar 'A', 'TIBHILO',   '',       'TIBHILO.EXE',        'AMBOS'
call agregar 'A', 'IMPNOMBRE', '',       'IMPNOMBRE.EXE',      'AMBOS'
call agregar 'B', 'SYSINFO',   '',       'SYSINFO.EXE',        'AMBOS'
call agregar 'B', 'CODEPAGE',  '',       'CODEPAGE.EXE',       'AMBOS'
call agregar 'B', 'HTYPE',     'OUT',    'HTYPE.EXE 1',        'SOLO1'
call agregar 'B', 'HTYPE',     'ERR',    'HTYPE.EXE 2',        'SOLO2'
/* Group C: one process per case of PUNTEROS (D-160). */
call agregar 'C', 'PUNTEROS',  'WNULO0',   'PUNTEROS.EXE WNULO0',   'AMBOS'
call agregar 'C', 'PUNTEROS',  'WNULO5',   'PUNTEROS.EXE WNULO5',   'AMBOS'
call agregar 'C', 'PUNTEROS',  'W1000',    'PUNTEROS.EXE W1000',    'AMBOS'
call agregar 'C', 'PUNTEROS',  'WALTO',    'PUNTEROS.EXE WALTO',    'AMBOS'
call agregar 'C', 'PUNTEROS',  'WPCBNULO', 'PUNTEROS.EXE WPCBNULO', 'AMBOS'
call agregar 'C', 'PUNTEROS',  'SNULO',    'PUNTEROS.EXE SNULO',    'AMBOS'
call agregar 'C', 'PUNTEROS',  'S1000',    'PUNTEROS.EXE S1000',    'AMBOS'
call agregar 'C', 'PUNTEROS',  'SALTO',    'PUNTEROS.EXE SALTO',    'AMBOS'
call agregar 'C', 'SEEK',      '',         'SEEK.EXE',              'AMBOS'
call agregar 'C', 'CRLF',      '',         'CRLF.EXE',              'AMBOS'
call agregar 'C', 'CRLF',      'HELLO',    'HELLO.EXE',             'BIN'
/* Variants of group A and B from the first delivery (Spec S0, R5). */
call agregar 'C', 'DLLENT',    'PROPIA',   'DLLENT.EXE PROPIA',     'AMBOS'
call agregar 'C', 'TIBHILO',   'VIVO',     'TIBHILO.EXE VIVO',      'AMBOS'
call agregar 'C', 'CODEPAGE',  'DBCS64',   'CODEPAGE.EXE DBCS64',   'AMBOS'
/* Group D: one process per case of NX and for the read of GDT (D-160). */
call agregar 'D', 'ALLOCORD',  '',         'ALLOCORD.EXE',          'AMBOS'
call agregar 'D', 'NX',        'DATOS',    'NX.EXE DATOS',          'AMBOS'
call agregar 'D', 'NX',        'PILA',     'NX.EXE PILA',           'AMBOS'
call agregar 'D', 'NX',        'EXEC',     'NX.EXE EXEC',           'AMBOS'
call agregar 'D', 'GDT',       '',         'GDT.EXE',               'AMBOS'
call agregar 'D', 'GDT',       'LECTURA',  'GDT.EXE LECTURA',       'AMBOS'

if pedidos = '' then pedidos = 'A B C D E'
corridas = 0
do i = 1 to n
    if wordpos(t.i.grupo, pedidos) = 0 & wordpos(t.i.sonda, pedidos) = 0 then
        iterate
    call correr i
    corridas = corridas + 1
end
say 'S0:' corridas 'salidas en' dir || '\OUT'
exit 0

agregar:
    n = n + 1
    parse arg t.n.grupo, t.n.sonda, t.n.variante, t.n.comando, t.n.redir
    return

correr:
    parse arg k
    nombre = t.k.sonda
    if t.k.variante \= '' then
        nombre = nombre || '-' || t.k.variante
    archivo = 'OUT\' || nombre || '.TXT'
    select
        when t.k.redir = 'AMBOS' then r = '>' || archivo '2>&1'
        when t.k.redir = 'SOLO1' then r = '>' || archivo
        when t.k.redir = 'SOLO2' then r = '2>' || archivo
        when t.k.redir = 'BIN' then do
            r = '>OUT\' || nombre || '.BIN'
            'IF EXIST' archivo 'DEL' archivo
        end
    end
    say 'S0:' nombre
    t.k.comando r
    codigo = rc
    call lineout archivo, 'S0' t.k.sonda || '.fin errorlevel=' || codigo
    call lineout archivo
    return
