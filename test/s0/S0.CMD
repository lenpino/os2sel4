/* S0.CMD: runs the S0 probes on ArcaOS (Spec S0, R1; D-160, D-161).
   Usage: S0 [A|B|C|D|E|F|G|H|I|J|K|KM|KM9|K32|K32B|K32H8|KD|KP|L|<PROBE> ...]
   (no arguments: groups A to J; L runs only when named; K, KM, KM9, K32, K32B, K32H8, KD and KP draw on
   the screen and run only when named)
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
/* HIJOS, case vigente (Spec H7, R2): a variable that the probe changes in place in its own
   environment block; the image h7 of os2sel4 has the same one in startup_env. */
'SET HIJOSVAR=0'
/* HIJOS, case entorno_path (Spec H7, R2): SUB, where HIJOSP.EXE is, in the PATH of the parent
   only; SUBN, where HIJOSN.EXE is, is never added. */
call value 'PATH', dir || '\SUB;' || value('PATH', , 'OS2ENVIRONMENT'), 'OS2ENVIRONMENT'
'IF NOT EXIST OUT\NUL MD OUT'

/* Redirection: AMBOS = handles 1 and 2 to the file; SOLO1 = handle 1 to the
   file and 2 to the console; SOLO2 = handle 2 to the file and 1 to the
   console; BIN = handle 1 to OUT\<name>.BIN, unchanged, and the «fin» line
   alone in OUT\<name>.TXT (CRLF-HELLO, S0 implementation decision 11);
   COPIA = no program: copies \OS2\DLL\*.DLL and \OS2\*.DLL of the boot
   drive to DLLSCAN\ for scripts/s0-dllscan.py on the Mac (D-162; they are
   never versioned); ARCHIVO = no redirection: handle 1 stays on the screen
   and the probe receives OUT\<name>-<S0_SESION>.TXT as its first argument
   (VIOKBD, Spec H6, R1). A program that does not exist (EXEPK1.EXE and
   EXEPK2.EXE until they are made, README of EXEPACK) leaves the line
   «S0 <PROBE>.ausente programa="<name>"». PROPIO = no arguments and no
   redirection: the probe writes <PROGRAM>.TXT in this folder itself and
   ends it with its own «fin» line (the dual VIOKBD, Spec H6b, R7); the file
   is moved to OUT\<PROGRAM>-<S0_SESION>.TXT and no «fin errorlevel» is
   added. */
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
call agregar 'B', 'SYSINFO',   'Q31',    'SYSINFO.EXE Q31',    'AMBOS'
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
call agregar 'C', 'PUNTEROS',  'S20000000', 'PUNTEROS.EXE S20000000', 'AMBOS'
call agregar 'C', 'PUNTEROS',  'S7FFFF000', 'PUNTEROS.EXE S7FFFF000', 'AMBOS'
call agregar 'C', 'PUNTEROS',  'SBFFFF000', 'PUNTEROS.EXE SBFFFF000', 'AMBOS'
call agregar 'C', 'PUNTEROS',  'D1000',    'PUNTEROS.EXE D1000',    'AMBOS'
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
/* LDT (Spec H6b, R0): the selectors of the process, and DosFlatToSel and
   DosSelToFlat (DOSCALLS 425 and 426), without a documented signature, one
   process per call under the exception handler. */
call agregar 'D', 'LDT',       '',         'LDT.EXE',               'AMBOS'
call agregar 'D', 'LDT',       'F2S',      'LDT.EXE F2S',           'AMBOS'
call agregar 'D', 'LDT',       'F2SBORDE', 'LDT.EXE F2SBORDE',      'AMBOS'
call agregar 'D', 'LDT',       'F2SALTO',  'LDT.EXE F2SALTO',       'AMBOS'
call agregar 'D', 'LDT',       'S2F',      'LDT.EXE S2F',           'AMBOS'
call agregar 'D', 'LDT',       'S2FMAL',   'LDT.EXE S2FMAL',        'AMBOS'
/* LDT2 (D-275, 8): the points to confirm before completing H6b; it runs
   alone with «S0 LDT2» and leaves OUT\LDT2.TXT. */
call agregar 'D', 'LDT2',      '',         'LDT.EXE LDT2',          'AMBOS'
/* LDTD (Spec H6b, R3): the dual variant, compared with the image h6b. */
/* D-278 (2): a second process, OUT\LDTD-SEGUNDA.TXT; SLDT must not vary. */
call agregar 'D', 'LDTD',      '',         'LDTD.EXE',              'AMBOS'
call agregar 'D', 'LDTD',      'SEGUNDA',  'LDTD.EXE',              'AMBOS'
/* QUERYMEM (Spec S10, R6b; D-237) with its DLL QMDLL; pcb and pFlag NULL,
   one process each under the exception handler. */
call agregar 'D', 'QUERYMEM',  '',         'QUERYMEM.EXE',          'AMBOS'
call agregar 'D', 'QUERYMEM',  'PCB',      'QUERYMP.EXE',           'AMBOS'
call agregar 'D', 'QUERYMEM',  'FLAG',     'QUERYMF.EXE',           'AMBOS'
call agregar 'D', 'QUERYMEM',  'PCBRO',    'QUERYMI.EXE PCBRO',     'AMBOS'
call agregar 'D', 'QUERYMEM',  'PCBLIBRE', 'QUERYMI.EXE PCBLIBRE',  'AMBOS'
call agregar 'D', 'QUERYMEM',  'FLAGRO',   'QUERYMI.EXE FLAGRO',    'AMBOS'
call agregar 'D', 'QUERYMEM',  'FLAGLIBRE', 'QUERYMI.EXE FLAGLIBRE', 'AMBOS'
/* Group E. */
call agregar 'E', 'EXEPACK',   '',         'EXEPACK.EXE',           'AMBOS'
call agregar 'E', 'EXEPACK',   '1',        'EXEPK1.EXE',            'AMBOS'
call agregar 'E', 'EXEPACK',   '2',        'EXEPK2.EXE',            'AMBOS'
call agregar 'E', 'EXEPACK',   'G',        'EXEPAKG.EXE',           'AMBOS'
call agregar 'E', 'EXEPACK',   'G1',       'EXEPKG1.EXE',           'AMBOS'
call agregar 'E', 'EXEPACK',   'G2',       'EXEPKG2.EXE',           'AMBOS'
call agregar 'E', 'DLLSCAN',   '',         '',                      'COPIA'
/* Group F (chapter 6 amendments): EXECERR (D-202) and TIEMPO (D-191, D-215). */
call agregar 'F', 'EXECERR',   '',         'EXECERR.EXE',           'AMBOS'
call agregar 'F', 'TIEMPO',    '',         'TIEMPO.EXE',            'AMBOS'
/* TLM (Spec S10, R0; D-193, D-206); TLMP runs TLM.EXE as its child. */
call agregar 'F', 'TLM',       '',         'TLM.EXE',               'AMBOS'
call agregar 'F', 'TLM',       'PADRE',    'TLMP.EXE',              'AMBOS'
/* Group G (Spec S10, R0): HILOS (D-208 to D-210), one process per variant;
   HILOSP runs HILOSU, HILOSR and HILOSF as its children. */
call agregar 'G', 'HILOS',     '',         'HILOS.EXE',             'AMBOS'
call agregar 'G', 'HILOS',     'UNO',      'HILOSU.EXE',            'AMBOS'
call agregar 'G', 'HILOS',     'RETORNO',  'HILOSR.EXE',            'AMBOS'
call agregar 'G', 'HILOS',     'NPTID',    'HILOSN.EXE',            'AMBOS'
call agregar 'G', 'HILOS',     'NPFN',     'HILOSF.EXE',            'AMBOS'
call agregar 'G', 'HILOS',     'WPTID',    'HILOSW.EXE',            'AMBOS'
call agregar 'G', 'HILOS',     'PADRE',    'HILOSP.EXE',            'AMBOS'
/* Group H (Spec SM, R0): SEMMTX (D-216 to D-219) and its variants, one process each: UNO (thread 1
   ends while it owns a mutex), PRIO (other priorities, informative), and PNULOC and PNULOQ (a null
   output pointer in DosCreateMutexSem and in DosQueryMutexSem, D-51). */
call agregar 'H', 'SEMMTX',    '',         'SEMMTX.EXE',            'AMBOS'
call agregar 'H', 'SEMMTX',    'UNO',      'SEMMTXU.EXE',           'AMBOS'
call agregar 'H', 'SEMMTX',    'PRIO',     'SEMMTXP.EXE',           'AMBOS'
call agregar 'H', 'SEMMTX',    'PNULOC',   'SEMMTXN.EXE CREATE',    'AMBOS'
call agregar 'H', 'SEMMTX',    'PNULOQ',   'SEMMTXN.EXE QUERY',     'AMBOS'

/* Group I (Spec S13, R0): DLLTERM runs each of its 16 cases in a child of its
   own (DTEXE.EXE or DTFEXE.EXE) and waits at most 30 s for each one. */
call agregar 'I', 'DLLTERM',   '',         'DLLTERM.EXE',           'AMBOS'
/* Variant of D-250 (7): case 14 counting every termination call per
   instance, and case 17, a division by zero not handled. */
call agregar 'I', 'DLLTERM',   'CADENA',   'DLLTERM.EXE 14 17',     'AMBOS'

/* Group J (Spec S12, R0): ARCHIVOS, one process per variant, on files of
   the folder S0ARCH of %TMP% (or C:\), which correr creates and empties.
   LLENO runs only if S0_LLENO names a small drive (SET S0_LLENO=A:); else
   correr records the case as a gap of the experiment. */
call agregar 'J', 'ARCHIVOS',  'BASICOS',   'ARCHIVOS.EXE BASICOS',   'AMBOS'
call agregar 'J', 'ARCHIVOS',  'COMPARTIR', 'ARCHIVOS.EXE COMPARTIR', 'AMBOS'
call agregar 'J', 'ARCHIVOS',  'HILOS',     'ARCHIVOS.EXE HILOS',     'AMBOS'
call agregar 'J', 'ARCHIVOS',  'PROCESOS',  'ARCHIVOS.EXE PROCESOS',  'AMBOS'
call agregar 'J', 'ARCHIVOS',  'LLENO',     'ARCHIVOS.EXE LLENO',     'AMBOS'
/* Variant for the facade of S12 R4: bits of DosOpen, names, case, repeated
   opens and, if S0_LLENO is set, cbFile larger than the free space. */
call agregar 'J', 'ARCHIVOS',  'FACHADA',   'ARCHIVOS.EXE FACHADA',   'AMBOS'

/* Group K (Spec H6, R1): VIOKBD, the 16-bit VIO and KBD; KM is its manual
   keyboard case and KM9 the nine characters left after it (review of the
   stop of R4). S0_SESION (PANTALLA or VENTANA) names the type of session;
   without it, correr records a gap. */
call agregar 'K',  'VIOKBD',    '',          'VIOKBD.EXE',             'ARCHIVO'
call agregar 'KM', 'VIOKBD',    'MANUAL',    'VIOKBD.EXE MANUAL',      'ARCHIVO'
call agregar 'KM9', 'VIOKBD',   'MANUAL9',   'VIOKBD.EXE MANUAL9',     'ARCHIVO'
/* Group K32 (Spec H6, R8): VIOKBD32, the 32-bit API of 32TEXT through
   os2char2.dll of IBM (D-270), which must be next to this file (the probe
   DLLs are found through BEGINLIBPATH). The first run has the keys pressed
   by hand; each of the other four tries an invalid pointer under the
   exception handler, in a process of its own. */
call agregar 'K32', 'VIOKBD32',  '',          'VIOKBD32.EXE',           'ARCHIVO'
call agregar 'K32', 'VIOKBD32',  'PNULO',     'VIOKBD32.EXE PNULO',     'ARCHIVO'
call agregar 'K32', 'VIOKBD32',  'P1000',     'VIOKBD32.EXE P1000',     'ARCHIVO'
call agregar 'K32', 'VIOKBD32',  'KNULO',     'VIOKBD32.EXE KNULO',     'ARCHIVO'
call agregar 'K32', 'VIOKBD32',  'ORDEN',     'VIOKBD32.EXE ORDEN',     'ARCHIVO'
/* Group K32B (Spec H6, R8; D-272): the second run. TECLAS2 asks for the
   other eight keys of decision 7; ESTADO is KbdGetStatus over four
   structures and two cb, in 32 bits (VIOKBD32) and in 16 bits (VIOKBD). */
call agregar 'K32B', 'VIOKBD32', 'TECLAS2',   'VIOKBD32.EXE TECLAS2',   'ARCHIVO'
call agregar 'K32B', 'VIOKBD32', 'ESTADO',    'VIOKBD32.EXE ESTADO',    'ARCHIVO'
call agregar 'K32B', 'VIOKBD',   'ESTADO',    'VIOKBD.EXE ESTADO',      'ARCHIVO'
/* Group K32H8 (Spec H8, R1, item 6; D-309, 2): the new keys of the closed
   list of H8, pressed by hand with KEYB US, in 32 bits. */
call agregar 'K32H8', 'VIOKBD32', 'TECLASH8', 'VIOKBD32.EXE TECLASH8',  'ARCHIVO'
/* Group KD (Spec H6b, R7): the dual variant of VIOKBD, one binary with three
   names, argv0 chooses the group (K, KM and KM9); and PUNTERO, a selector
   without descriptor under the exception handler (D-279, 2), ArcaOS only. */
call agregar 'KD', 'VIOKBDD',  '',          'VIOKBDD.EXE',            'PROPIO'
call agregar 'KD', 'VIOKBDM',  '',          'VIOKBDM.EXE',            'PROPIO'
call agregar 'KD', 'VIOKBD9',  '',          'VIOKBD9.EXE',            'PROPIO'
call agregar 'KD', 'VIOKBD',   'PUNTERO',   'VIOKBD.EXE PUNTERO',     'ARCHIVO'
/* VIOKBDP (Spec H7b, R0; D-302): the dual form of PUNTERO, with the exception handler; it runs only
   when named. */
call agregar 'KP', 'VIOKBDP',  '',          'VIOKBDP.EXE',            'PROPIO'

/* Group L (Spec H7, R0): child processes, handle inheritance, anonymous
   pipes and opening the own executable (H7), and exceptions (evidence for
   H7b). Every child that these probes run is silent or writes into the
   output of its parent. ABREEXE-LOCAL is the same EXE copied to
   <TMP>\S0ABRE (or C:\S0ABRE) and run by its full path from this folder.
   EXCEPCIONES runs one process per variant (D-160). */
call agregar 'L', 'HIJOS',       '',          'HIJOS.EXE',                   'AMBOS'
call agregar 'L', 'HERENCIA',    '',          'HERENCIA.EXE',                'AMBOS'
call agregar 'L', 'PIPES',       '',          'PIPES.EXE',                   'AMBOS'
/* LANZA (Spec H7, R5): WDUMP, EXE2BIN and WTOUCH of N4 as children whose handle 1 is a pipe;
   they are in SUB, so they are found through the PATH only. */
call agregar 'L', 'LANZA',       '',          'LANZA.EXE',                   'AMBOS'
call agregar 'L', 'ABREEXE',     '',          'ABREEXE.EXE',                 'AMBOS'
call agregar 'L', 'ABREEXE',     'LOCAL',     'ABREEXE.EXE',                 'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'CADENA',    'EXCEPCIONES.EXE CADENA',      'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'CONTINUAR', 'EXCEPCIONES.EXE CONTINUAR',   'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'NOCONT',    'EXCEPCIONES.EXE NOCONT',      'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'DESENROLLAR', 'EXCEPCIONES.EXE DESENROLLAR', 'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'UNWIND0',   'EXCEPCIONES.EXE UNWIND0',     'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'LEER0',     'EXCEPCIONES.EXE LEER0',       'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'RESERVADO', 'EXCEPCIONES.EXE RESERVADO',   'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'SOLOLECTURA', 'EXCEPCIONES.EXE SOLOLECTURA', 'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'SEL_LIBRE', 'EXCEPCIONES.EXE SEL_LIBRE',   'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'SEL_RESERVADO', 'EXCEPCIONES.EXE SEL_RESERVADO', 'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'SEL_GDT',   'EXCEPCIONES.EXE SEL_GDT',     'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'SEL_LIMITE', 'EXCEPCIONES.EXE SEL_LIMITE', 'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'SEL_SOLOLECTURA', 'EXCEPCIONES.EXE SEL_SOLOLECTURA', 'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'DIVISION',  'EXCEPCIONES.EXE DIVISION',    'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'PADRE',     'EXCEPCIONES.EXE PADRE',       'AMBOS'
/* Spec H7b, R0 (D-300 to D-302): one process per variant (D-160); PADRE also runs the traced
   children HIJO_BUSCAR, HIJO_DOSEXIT, HIJO_NOCONT and HIJO_DESORDEN. */
call agregar 'L', 'EXCEPCIONES', 'BUSCAR',    'EXCEPCIONES.EXE BUSCAR',      'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'DOSEXIT',   'EXCEPCIONES.EXE DOSEXIT',     'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'DIRECTO',   'EXCEPCIONES.EXE DIRECTO',     'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'DIRECTO_USR', 'EXCEPCIONES.EXE DIRECTO_USR', 'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'PILA',      'EXCEPCIONES.EXE PILA',        'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'ANIDADA',   'EXCEPCIONES.EXE ANIDADA',     'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'QUITAR_MEDIO', 'EXCEPCIONES.EXE QUITAR_MEDIO', 'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'DESORDEN',  'EXCEPCIONES.EXE DESORDEN',    'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'ILEGAL',    'EXCEPCIONES.EXE ILEGAL',      'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'PRIVILEGIADA', 'EXCEPCIONES.EXE PRIVILEGIADA', 'AMBOS'
/* Spec H7b, R3 (D-303, 5): INT 3; the exit of threads, DosExitList and the return of the entry, each
   one in children of the variant; and an unwind to a record that is not in the chain. */
call agregar 'L', 'EXCEPCIONES', 'INT3',      'EXCEPCIONES.EXE INT3',        'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'DOSEXIT_HILO', 'EXCEPCIONES.EXE DOSEXIT_HILO', 'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'LISTA',     'EXCEPCIONES.EXE LISTA',       'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'RETORNO',   'EXCEPCIONES.EXE RETORNO',     'AMBOS'
call agregar 'L', 'EXCEPCIONES', 'DESENR_AUSENTE', 'EXCEPCIONES.EXE DESENR_AUSENTE', 'AMBOS'
/* SENALES (Spec H7b, R0; D-301): one process for the sequence; SENALESP, one per null pointer. */
call agregar 'L', 'SENALES',     '',          'SENALES.EXE',                 'AMBOS'
call agregar 'L', 'SENALES',     'PNULO1',    'SENALESP.EXE PNULO1',         'AMBOS'
call agregar 'L', 'SENALES',     'PNULO0',    'SENALESP.EXE PNULO0',         'AMBOS'

if pedidos = '' then pedidos = 'A B C D E F G H I J'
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
    say 'S0:' nombre
    if t.k.redir = 'COPIA' then do
        call copiar_dll archivo, t.k.sonda
        return
    end
    if t.k.redir = 'ARCHIVO' then do
        sesion = translate(strip(value('S0_SESION', , 'OS2ENVIRONMENT')))
        if sesion = '' then do
            'IF EXIST' archivo 'DEL' archivo
            call lineout archivo, 'S0' t.k.sonda || '.sesion hueco=1'
            call lineout archivo, 'S0' t.k.sonda || '.fin errorlevel=0'
            call lineout archivo
            return
        end
        archivo = 'OUT\' || nombre || '-' || sesion || '.TXT'
        t.k.comando = word(t.k.comando, 1) archivo subword(t.k.comando, 2)
    end
    if t.k.redir = 'PROPIO' then do
        sesion = translate(strip(value('S0_SESION', , 'OS2ENVIRONMENT')))
        if sesion = '' then sesion = 'SIN-SESION'
        destino = 'OUT\' || nombre || '-' || sesion || '.TXT'
        propio = nombre || '.TXT'
        'IF EXIST' propio 'DEL' propio
        'IF EXIST' destino 'DEL' destino
        if stream(t.k.comando, 'C', 'QUERY EXISTS') = '' then do
            call lineout destino, 'S0' t.k.sonda || '.ausente programa="' || t.k.comando || '"'
            call lineout destino
            return
        end
        t.k.comando
        if stream(propio, 'C', 'QUERY EXISTS') = '' then do
            call lineout destino, 'S0' t.k.sonda || '.sin_salida errorlevel=' || rc
            call lineout destino
            return
        end
        'MOVE' propio destino '>NUL'
        return
    end
    if t.k.sonda = 'ABREEXE' & t.k.variante = 'LOCAL' then do
        tmp = value('TMP', , 'OS2ENVIRONMENT')
        if tmp = '' then tmp = 'C:'
        local = strip(tmp, 'T', '\') || '\S0ABRE'
        'MD' local '>NUL 2>&1'
        'COPY ABREEXE.EXE' local || '\ >NUL 2>&1'
        t.k.comando = local || '\ABREEXE.EXE'
    end
    programa = word(t.k.comando, 1)
    if t.k.sonda = 'ARCHIVOS' then do
        call preparar_archivos
        if t.k.variante = 'LLENO' then do
            unidad = strip(value('S0_LLENO', , 'OS2ENVIRONMENT'))
            if unidad = '' then do
                'IF EXIST' archivo 'DEL' archivo
                call lineout archivo, 'S0 ARCHIVOS.lleno hueco=1'
                call lineout archivo, 'S0 ARCHIVOS.lleno sin_unidad=1'
                call lineout archivo, 'S0 ARCHIVOS.fin errorlevel=0'
                call lineout archivo
                return
            end
            t.k.comando = t.k.comando unidad
        end
        if t.k.variante = 'FACHADA' then
            t.k.comando = t.k.comando strip(value('S0_LLENO', , 'OS2ENVIRONMENT'))
    end
    if stream(programa, 'C', 'QUERY EXISTS') = '' then do
        'IF EXIST' archivo 'DEL' archivo
        call lineout archivo, 'S0' t.k.sonda || '.ausente programa="' || programa || '"'
        call lineout archivo
        return
    end
    select
        when t.k.redir = 'AMBOS' then r = '>' || archivo '2>&1'
        when t.k.redir = 'SOLO1' then r = '>' || archivo
        when t.k.redir = 'SOLO2' then r = '2>' || archivo
        when t.k.redir = 'BIN' then do
            r = '>OUT\' || nombre || '.BIN'
            'IF EXIST' archivo 'DEL' archivo
        end
        when t.k.redir = 'ARCHIVO' then r = ''
    end
    t.k.comando r
    codigo = rc
    call lineout archivo, 'S0' t.k.sonda || '.fin errorlevel=' || codigo
    call lineout archivo
    return

/* Working folder of ARCHIVOS: <TMP>\S0ARCH (or C:\S0ARCH), created if it
   is missing and emptied of the *.TMP files of an earlier run (S0,
   implementation decision 10: never on Y:). As in copiar_dll, MD runs
   always and its error, when the folder exists, is ignored: in the first
   run of 10 November 2026 «IF NOT EXIST <folder>\NUL» did not create it. */
preparar_archivos:
    tmp = value('TMP', , 'OS2ENVIRONMENT')
    if tmp = '' then tmp = 'C:'
    trabajo = strip(tmp, 'T', '\') || '\S0ARCH'
    'MD' trabajo '>NUL 2>&1'
    'IF EXIST' trabajo || '\*.TMP DEL' trabajo || '\*.TMP >NUL 2>&1'
    return

copiar_dll:
    parse arg archivo, sonda
    unidad = filespec('D', value('COMSPEC', , 'OS2ENVIRONMENT'))
    /* «IF NOT EXIST DLLSCAN\NUL» does not tell a folder on the shared drive,
       and COPY to a missing folder joins every DLL into one file named
       DLLSCAN: such a file is removed, MD runs always (its error, when the
       folder exists, is ignored) and the target ends in «\». */
    if stream('DLLSCAN', 'C', 'QUERY EXISTS') \= '' then
        'DEL DLLSCAN'
    'MD DLLSCAN >NUL 2>&1'
    'COPY' unidad || '\OS2\DLL\*.DLL DLLSCAN\ >NUL 2>&1'
    c1 = rc
    'COPY' unidad || '\OS2\*.DLL DLLSCAN\ >NUL 2>&1'
    c2 = rc
    'IF EXIST' archivo 'DEL' archivo
    call lineout archivo, 'S0' sonda || '.copia unidad="' || unidad || '" rc_dll=' || c1 || ' rc_os2=' || c2
    call lineout archivo, 'S0' sonda || '.fin errorlevel=' || max(c1, c2)
    call lineout archivo
    return
