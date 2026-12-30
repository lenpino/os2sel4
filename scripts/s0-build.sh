#!/usr/bin/env bash
# Builds the S0 probes (Spec S0, R1; D-159) with the pinned Open Watcom of
# the container: the LX modules go to out/s0/ and, run from macOS, they are
# copied with S0.CMD to $S0_SHARED/S0/ (scripts/s0-env.sh).
# Usage: scripts/s0-build.sh
# The compilation runs in the container; the copy, on macOS.

set -euo pipefail
source "$(dirname "$0")/common.sh"
source "$(dirname "$0")/s0-env.sh"

OUT="$ROOT/out/s0"
S0="$ROOT/test/s0"

if ! in_container; then
    container_run scripts/s0-build.sh
    mkdir -p "$S0_SHARED/S0/OUT"
    shopt -s nullglob
    lx=("$OUT"/*.EXE "$OUT"/*.DLL)
    [ ${#lx[@]} -eq 0 ] || cp "${lx[@]}" "$S0_SHARED/S0/"
    # hello.exe is the printf variant of CRLF (S0, implementation decision 11).
    cp "$ROOT/test/fixtures/hello.exe" "$S0_SHARED/S0/HELLO.EXE"
    # HIJOS, cases entorno_path and entorno_hijo_path: each copy only in its subfolder.
    mkdir -p "$S0_SHARED/S0/SUB" "$S0_SHARED/S0/SUBN"
    cp "$OUT/sub/HIJOSP.EXE" "$S0_SHARED/S0/SUB/HIJOSP.EXE"
    cp "$OUT/sub/WDUMP.EXE" "$OUT/sub/EXE2BIN.EXE" "$OUT/sub/WTOUCH.EXE" "$S0_SHARED/S0/SUB/"   # LANZA (Spec H7, R5)
    cp "$OUT/subn/HIJOSN.EXE" "$S0_SHARED/S0/SUBN/HIJOSN.EXE"
    # ARCHIVOS, case 6: the diskette image and its instructions (Spec S12, R0).
    cp "$OUT/S12-LLENO.IMG" "$S0_SHARED/S0/S12-LLENO.IMG"
    sed 's/$/\r/' "$S0/archivos/S12-LEEME.TXT" > "$S0_SHARED/S0/S12-LEEME.TXT"
    # VIOKBD: its instructions and the folder for textmode.zip (Spec H6, R1; D-270).
    sed 's/$/\r/' "$S0/viokbd/VIOKBD-LEEME.TXT" > "$S0_SHARED/S0/VIOKBD-LEEME.TXT"
    mkdir -p "$S0_SHARED/S0/TEXTMODE"
    # CMD.EXE and REXX expect CR LF line ends.
    sed 's/$/\r/' "$S0/S0.CMD" > "$S0_SHARED/S0/S0.CMD"
    echo "s0: sondas copiadas a $S0_SHARED/S0/"
    exit 0
fi

OBJ="$OUT/obj"
WCC="wcc386 -q -bt=os2 -zl -s -ox -wx -we -i=$S0/lib"
WASM="wasm -q"

rm -rf "$OUT"
mkdir -p "$OBJ"

# Output library.
$WCC -fo="$OBJ/s0.o" "$S0/lib/s0.c"
$WASM -fo="$OBJ/cpu.o" "$S0/lib/cpu.asm"
$WASM -fo="$OBJ/inicio.o" "$S0/lib/inicio.asm"
LIB="file $OBJ/s0.o
file $OBJ/cpu.o"

# cc <source>: compiles a C file to out/s0/obj/<name>.o.
cc() { $WCC -fo="$OBJ/$(basename "${1%.c}").o" "$1"; }
# as <source> [wasm options]: assembles to out/s0/obj/<name>.o.
as() { local f=$1; shift; $WASM "$@" -fo="$OBJ/$(basename "${f%.asm}").o" "$f"; }

# link <name> <system> <directives...>: links out/s0/<name> with the imports
# of lib/doscalls.lnk (wlink keeps only the referenced ones).
link() {
    local name=$1 system=$2; shift 2
    {
        echo "system $system"
        echo "option quiet"
        echo "name $OUT/$name"
        printf '%s\n' "$@"
        echo "@$S0/lib/doscalls.lnk"
    } > "$OBJ/${name%.*}.lnk"
    wlink @"$OBJ/${name%.*}.lnk"
}

# exe_c <NAME.EXE> <objects...>: C probe on lib/inicio.asm.
exe_c() {
    local name=$1; shift
    local files=()
    for o in "$@"; do files+=("file $OBJ/$o"); done
    link "$name" os2v2 "file $OBJ/inicio.o" "${files[@]}" "$LIB"
}

# DLL options of the guest (scripts/guest.sh): internal relocations, so that
# the loader can place the DLL anywhere; no shared objects (D-148).
DLL_OPTS="option internalrelocs
option togglerelocs"

# dll <NAME.DLL> <entry|-> <directives...>: DLL with per-process
# initialization and termination when it has an entry routine (D-148).
dll() {
    local name=$1 entry=$2; shift 2
    if [ "$entry" = - ]; then
        link "$name" os2v2_dll "$DLL_OPTS" "$@"
    else
        link "$name" "os2v2_dll initinstance terminstance" "$DLL_OPTS" "option start=$entry" "$@"
    fi
}

# --- Group A -----------------------------------------------------------------

# ENTRADA: own entry in assembly, no lib/inicio.asm.
as "$S0/entrada/entrada.asm"
cc "$S0/entrada/informe.c"
link ENTRADA.EXE os2v2 "file $OBJ/entrada.o" "file $OBJ/informe.o" "$LIB"

# DLLENT: DLLENT.EXE -> DLLENTA, DLLENTB -> DLLENTL.
as "$S0/dllent/dllentl.asm" -i="$S0/dllent"
$WASM -i="$S0/dllent" -dDLL_A -fo="$OBJ/dllenta.o" "$S0/dllent/dllentx.asm"
$WASM -i="$S0/dllent" -dDLL_B -fo="$OBJ/dllentb.o" "$S0/dllent/dllentx.asm"
dll DLLENTL.DLL EntL "file $OBJ/dllentl.o" "export DllentAnotar.1" "export DllentOrden.2" \
    "export DllentPropia.3"
dll DLLENTA.DLL EntX "file $OBJ/dllenta.o" "import DllentAnotar DLLENTL.1" "import DllentOrden DLLENTL.2" \
    "import DllentPropia DLLENTL.3" "export DllentxLetra.1" "export DllentaOrden.2" "export DllentxPropia.3" \
    "export DllentaPropiaL.4"
dll DLLENTB.DLL EntX "file $OBJ/dllentb.o" "import DllentAnotar DLLENTL.1" "export DllentxLetra.1" \
    "export DllentxPropia.3"
cc "$S0/dllent/dllent.c"
$WCC -dDLLENT_PROPIA -fo="$OBJ/dllentp.o" "$S0/dllent/dllent.c"
for v in DLLENT:dllent DLLENTP:dllentp; do
    link "${v%%:*}.EXE" os2v2 "file $OBJ/inicio.o" "file $OBJ/${v#*:}.o" "$LIB" \
        "import DllentaLetra DLLENTA.1" "import DllentaOrden DLLENTA.2" "import DllentbLetra DLLENTB.1" \
        "import DllentaPropia DLLENTA.3" "import DllentbPropia DLLENTB.3" "import DllentlPropia DLLENTA.4"
done

# INITRET: DLLs whose entry routine returns 0, 1, 2 and 0xFFFFFFFF; IREXE0
# imports IRET0; IRCAD (returns 0) imports IRTERM (returns 1, termination
# that writes to handle 2).
for v in 0:0 1:1 2:2 M:0FFFFFFFFh; do
    $WASM -dVALOR="${v#*:}" -fo="$OBJ/iret${v%%:*}.o" "$S0/initret/iret.asm"
    dll "IRET${v%%:*}.DLL" IretEnt "file $OBJ/iret${v%%:*}.o" "export IretFun.1"
done
as "$S0/initret/irexe0.asm"
link IREXE0.EXE os2v2 "file $OBJ/irexe0.o" "import IretFun IRET0.1"
as "$S0/initret/irterm.asm"
dll IRTERM.DLL IrtermEnt "file $OBJ/irterm.o" "export IrtermFun.1"
as "$S0/initret/ircad.asm"
dll IRCAD.DLL IrcadEnt "file $OBJ/ircad.o" "import IrtermFun IRTERM.1" "export IrcadFun.1"
cc "$S0/initret/initret.c"
exe_c INITRET.EXE initret.o

# TIBHILO.
cc "$S0/tibhilo/tibhilo.c"
exe_c TIBHILO.EXE tibhilo.o

# IMPNOMBRE: three children import ImpnFuncion by name with another case.
as "$S0/impnombre/impn.asm"
dll IMPN.DLL - "file $OBJ/impn.o" "export ImpnFuncion.1 resident"
as "$S0/impnombre/impnhijo.asm"
link IMPNEXA.EXE os2v2 "file $OBJ/impnhijo.o" "import ImpnLlamada IMPN.ImpnFuncion"
link IMPNMAY.EXE os2v2 "file $OBJ/impnhijo.o" "import ImpnLlamada IMPN.IMPNFUNCION"
link IMPNMIN.EXE os2v2 "file $OBJ/impnhijo.o" "import ImpnLlamada IMPN.impnfuncion"
cc "$S0/impnombre/impnombre.c"
exe_c IMPNOMBRE.EXE impnombre.o

# --- Group B -----------------------------------------------------------------

cc "$S0/sysinfo/sysinfo.c"
exe_c SYSINFO.EXE sysinfo.o
# SYSINFQ: the variant Q31 without argument, for the startup list of the
# image s9p (Spec S9, R7), like DLLENTP; S0.CMD does not run it.
$WCC -dSYSINFO_Q31 -fo="$OBJ/sysinfq.o" "$S0/sysinfo/sysinfo.c"
exe_c SYSINFQ.EXE sysinfq.o
cc "$S0/codepage/codepage.c"
link CODEPAGE.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/codepage.o" "$LIB" "@$S0/lib/nls.lnk"
cc "$S0/htype/htype.c"
exe_c HTYPE.EXE htype.o

# --- Group C (and the R5 variants of group A, built above) ----------------------

$WCC -fo="$OBJ/xcpt.o" "$S0/lib/xcpt.c"
cc "$S0/punteros/punteros.c"
exe_c PUNTEROS.EXE punteros.o xcpt.o
cc "$S0/seek/seek.c"
exe_c SEEK.EXE seek.o
cc "$S0/crlf/crlf.c"
exe_c CRLF.EXE crlf.o

# --- Group D ------------------------------------------------------------------

cc "$S0/allocord/allocord.c"
exe_c ALLOCORD.EXE allocord.o
cc "$S0/nx/nx.c"
exe_c NX.EXE nx.o xcpt.o
# QUERYMEM (Spec S10, R6b; D-237) and its own DLL QMDLL; QUERYMP and QUERYMF,
# DosQueryMem with pcb and with pFlag NULL under the handler of lib/xcpt.c.
cc "$S0/querymem/qmdll.c"
dll QMDLL.DLL - "file $OBJ/qmdll.o" "export QmdllCodigo.1" "export QmdllDatos.2"
cc "$S0/querymem/querymem.c"
link QUERYMEM.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/querymem.o" "$LIB" \
    "import QmdllCodigo QMDLL.1" "import QmdllDatos QMDLL.2"
# Its objects as text: test-s10.sh compares the sizes that os2sel4 reports
# with the vsize of this same binary (scripts/querymem_tamanos.py).
if [ ! -x "$ROOT/out/tools/lxdump" ]; then
    mkdir -p "$ROOT/out/tools"
    gcc -std=c11 -O2 -Wall -Wextra -Werror -I"$ROOT/lib/lx" -o "$ROOT/out/tools/lxdump" \
        "$ROOT/tools/lxdump/lxdump.c" "$ROOT/lib/lx/lx.c"
fi
"$ROOT/out/tools/lxdump" "$OUT/QUERYMEM.EXE" > "$OUT/QUERYMEM.lxdump.txt"
$WCC -dQM_PCB -fo="$OBJ/querymp.o" "$S0/querymem/querymem.c"
exe_c QUERYMP.EXE querymp.o xcpt.o
$WCC -dQM_FLAG -fo="$OBJ/querymf.o" "$S0/querymem/querymem.c"
exe_c QUERYMF.EXE querymf.o xcpt.o
# QUERYMI: pcb or pFlag not NULL and invalid, one process per argument.
$WCC -dQM_INVALIDO -fo="$OBJ/querymi.o" "$S0/querymem/querymem.c"
exe_c QUERYMI.EXE querymi.o xcpt.o
cc "$S0/gdt/gdt.c"
exe_c GDT.EXE gdt.o xcpt.o
# LDT (Spec H6b, R0): LAR and LSL of the selectors of the process, and the
# calls to DOSCALLS 425 and 426 with their registers recorded (ldtasm.asm).
as "$S0/ldt/ldtasm.asm"
cc "$S0/ldt/ldt.c"
exe_c LDT.EXE ldt.o ldtasm.o xcpt.o
# LDTD (Spec H6b, R3): the dual variant, without the exception handler nor
# DOSCALLS 425 and 426; it runs in ArcaOS and in the image h6b.
$WASM -dLDT_DUAL -fo="$OBJ/ldtdasm.o" "$S0/ldt/ldtasm.asm"
$WCC -dLDT_DUAL -fo="$OBJ/ldtd.o" "$S0/ldt/ldt.c"
exe_c LDTD.EXE ldtd.o ldtdasm.o

# --- Group E ------------------------------------------------------------------

# EXEPACK: uncompressed; EXEPK1.EXE and EXEPK2.EXE are made on ArcaOS. EXEPAKG
# is the variant with 64 KB of varied data (EXEPKG1.EXE and EXEPKG2.EXE).
python3 "$S0/exepack/datos.py" "$OBJ/datos.asm"
as "$OBJ/datos.asm"
cc "$S0/exepack/exepack.c"
exe_c EXEPACK.EXE exepack.o datos.o
python3 "$S0/exepack/datos.py" --grande "$OBJ/datosg.asm"
as "$OBJ/datosg.asm"
$WCC -dEXEPACK_G -fo="$OBJ/exepakg.o" "$S0/exepack/exepack.c"
exe_c EXEPAKG.EXE exepakg.o datosg.o

# --- Group F ------------------------------------------------------------------

# EXECERR: children that fail at different points of DosExecPgm (D-202),
# built from the IMPNOMBRE child; EXERNOEX.EXE is not generated and
# EXERNLX.EXE is a text file.
link EXERDLL.EXE os2v2 "file $OBJ/impnhijo.o" "import ImpnLlamada EXERNODL.ImpnFuncion"
link EXERORD.EXE os2v2 "file $OBJ/impnhijo.o" "import ImpnLlamada IMPN.2"
link EXERNOM.EXE os2v2 "file $OBJ/impnhijo.o" "import ImpnLlamada IMPN.NoExiste"
printf 'EXECERR: este archivo no es un modulo LX.\r\n' > "$OUT/EXERNLX.EXE"
cc "$S0/execerr/execerr.c"
exe_c EXECERR.EXE execerr.o
# TIEMPO: QSV_MS_COUNT around DosSleep (Spec ST, R0; D-191).
cc "$S0/tiempo/tiempo.c"
exe_c TIEMPO.EXE tiempo.o
# TIEMPOS: DosSleep(0) and DosSleep(50), the guest of test-s6b (Spec ST, R5),
# like SYSINFQ; S0.CMD does not run it.
$WCC -dTIEMPO_S6B -fo="$OBJ/tiempos.o" "$S0/tiempo/tiempo.c"
exe_c TIEMPOS.EXE tiempos.o
# TLM: thread-local memory (Spec S10, R0; D-193, D-206); TLMP, its parent
# in another process (ArcaOS only).
cc "$S0/tlm/tlm.c"
exe_c TLM.EXE tlm.o
$WCC -dTLM_PADRE -fo="$OBJ/tlmp.o" "$S0/tlm/tlm.c"
exe_c TLMP.EXE tlmp.o
# TLML: the cases of TLM without threads nor DosQueryMem, for os2sel4 (Spec
# S10, R6); compared with the reference TLM-LOCAL, never run on ArcaOS.
$WCC -dTLM_LOCAL -fo="$OBJ/tlml.o" "$S0/tlm/tlm.c"
exe_c TLML.EXE tlml.o

# --- Group G ------------------------------------------------------------------

# HILOS: threads (Spec S10, R0; D-208 to D-210) and its variants, each a
# process of its own; HILOSP (ArcaOS only) runs three of them as children.
cc "$S0/hilos/hilos.c"
as "$S0/hilos/hilent.asm"
exe_c HILOS.EXE hilos.o hilent.o
for v in U:UNO R:RETORNO N:NPTID F:NPFN P:PADRE W:WPTID; do
    $WCC -dHILOS_${v#*:} -fo="$OBJ/hilos${v%%:*}.o" "$S0/hilos/hilos.c"
done
exe_c HILOSU.EXE hilosU.o
exe_c HILOSR.EXE hilosR.o
exe_c HILOSN.EXE hilosN.o xcpt.o
exe_c HILOSF.EXE hilosF.o
exe_c HILOSW.EXE hilosW.o xcpt.o
exe_c HILOSP.EXE hilosP.o

# --- Group H ------------------------------------------------------------------

# SEMMTX: the private mutex semaphore (Spec SM, R0; D-216 to D-219) and its
# variant UNO, thread 1 ending while it owns a mutex.
cc "$S0/semmtx/semmtx.c"
exe_c SEMMTX.EXE semmtx.o
$WCC -dSEMMTX_UNO -fo="$OBJ/semmtxu.o" "$S0/semmtx/semmtx.c"
exe_c SEMMTXU.EXE semmtxu.o
# SEMMTXP: the informative case with other priorities (own EXE: DosSetPriority
# is not in the os2sel4 map).
$WCC -dSEMMTX_PRIO -fo="$OBJ/semmtxp.o" "$S0/semmtx/semmtx.c"
exe_c SEMMTXP.EXE semmtxp.o
# SEMMTXN: null output pointers, a process per case under the handler (D-51, D-160).
$WCC -dSEMMTX_PNULO -fo="$OBJ/semmtxn.o" "$S0/semmtx/semmtx.c"
exe_c SEMMTXN.EXE semmtxn.o xcpt.o

# --- Group I ------------------------------------------------------------------

# DLLTERM: termination of the DLLs of a process (Spec S13, R0). DTEXE imports
# DTA (which imports DTC) and DTB; DTFEXE imports DTF (initialization returns
# 0; it imports DTA, so DTA initializes first) and DTA. Every DLL has the
# entry routine of dtent.asm and per-process termination (D-148).
as "$S0/dllterm/dtent.asm"
for v in A:DtaFun C:DtcFun B:DtbFun F:DtfFun; do
    l=${v%%:*}
    $WCC -i="$S0/dllterm" -dDT_LETRA=$(printf '%d' "'$l") -dDT_FUN="${v#*:}" \
        -fo="$OBJ/dtdll$l.o" "$S0/dllterm/dtdll.c"
done
dll DTC.DLL DtEnt "file $OBJ/dtent.o" "file $OBJ/dtdllC.o" "file $OBJ/cpu.o" "export DtcFun.1"
dll DTA.DLL DtEnt "file $OBJ/dtent.o" "file $OBJ/dtdllA.o" "file $OBJ/cpu.o" "import DtcFun DTC.1" \
    "export DtaFun.1"
dll DTB.DLL DtEnt "file $OBJ/dtent.o" "file $OBJ/dtdllB.o" "file $OBJ/cpu.o" "export DtbFun.1"
dll DTF.DLL DtEnt "file $OBJ/dtent.o" "file $OBJ/dtdllF.o" "file $OBJ/cpu.o" "import DtaFun DTA.1" \
    "export DtfFun.1"
$WCC -i="$S0/dllterm" -fo="$OBJ/dtexe.o" "$S0/dllterm/dtexe.c"
link DTEXE.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/dtexe.o" "$LIB" "import DtaFun DTA.1" "import DtbFun DTB.1"
$WCC -i="$S0/dllterm" -dDT_EXE_CADENA -fo="$OBJ/dtfexe.o" "$S0/dllterm/dtexe.c"
link DTFEXE.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/dtfexe.o" "$LIB" "import DtfFun DTF.1" "import DtaFun DTA.1"
$WCC -i="$S0/dllterm" -fo="$OBJ/dllterm.o" "$S0/dllterm/dllterm.c"
exe_c DLLTERM.EXE dllterm.o

# --- Group J ------------------------------------------------------------------

# ARCHIVOS: regular files on ArcaOS (Spec S12, R0; D-254). One EXE; the
# variant comes from the argument, and ABRIR and ESCRITOR are its children.
cc "$S0/archivos/archivos.c"
exe_c ARCHIVOS.EXE archivos.o
# Case 6 (LLENO): an empty FAT image of a 1.44 MB diskette, attached to the
# VM as drive A: (test/s0/archivos/S12-LEEME.TXT).
mformat -C -f 1440 -v S12LLENO -i "$OUT/S12-LLENO.IMG" ::

# --- Group K ------------------------------------------------------------------

# VIOKBD: the 16-bit VIO and KBD of ArcaOS (Spec H6, R1) through the own
# 16-bit transition of lib/thunk16.asm, without runtime. viokbd16.lnk binds
# the 16-bit imports of the USE16 segment to VIOCALLS and KBDCALLS.
as "$S0/lib/thunk16.asm"
as "$S0/viokbd/viokbd16.asm"
cc "$S0/viokbd/viokbd.c"
link VIOKBD.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/viokbd.o" "file $OBJ/viokbd16.o" "file $OBJ/thunk16.o" \
    "file $OBJ/xcpt.o" "$LIB" "@$S0/viokbd/viokbd16.lnk"
# VIOKBDD (Spec H6b, R7): the dual variant, without the exception handler
# nor DOSCALLS 354 and 355; the same binary as VIOKBDM and VIOKBD9, and argv0
# chooses the group (D-169), in ArcaOS and in the image h6bk.
$WCC -dVIOKBD_DUAL -fo="$OBJ/viokbdd.o" "$S0/viokbd/viokbd.c"
link VIOKBDD.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/viokbdd.o" "file $OBJ/viokbd16.o" "file $OBJ/thunk16.o" \
    "$LIB" "@$S0/viokbd/viokbd16.lnk"
cp "$OUT/VIOKBDD.EXE" "$OUT/VIOKBDM.EXE"
cp "$OUT/VIOKBDD.EXE" "$OUT/VIOKBD9.EXE"
# VIOKBDP (Spec H7b, R0; D-302): the dual case PUNTERO, the dual binary with
# the exception handler of lib/xcpt.c (DOSCALLS 354 and 355).
$WCC -dVIOKBD_DUAL -dVIOKBD_XCPT -fo="$OBJ/viokbdp.o" "$S0/viokbd/viokbd.c"
link VIOKBDP.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/viokbdp.o" "file $OBJ/viokbd16.o" "file $OBJ/thunk16.o" \
    "file $OBJ/xcpt.o" "$LIB" "@$S0/viokbd/viokbd16.lnk"

# VIOKBD32 (group K32; Spec H6, R8): the 32-bit API of 32TEXT on ArcaOS,
# linked against OS2CHAR2.LIB, the import library that scripts/guest.sh
# generates from the map (D-268); text32.h is the one of H6.EXE.
$WCC -i="$ROOT/guest/h6" -fo="$OBJ/viokbd32.o" "$S0/viokbd32/viokbd32.c"
link VIOKBD32.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/viokbd32.o" "file $OBJ/xcpt.o" "$LIB" \
    "library $ROOT/out/guest/OS2CHAR2.LIB"

# --- Group L ------------------------------------------------------------------

# Spec H7, R0: HIJOS (child processes; its harderror case runs EXERNOM.EXE
# of EXECERR), HERENCIA (inheritance, DosSetFHState, DosDupHandle), PIPES
# (anonymous pipes), ABREEXE (its own executable, P7) and EXCEPCIONES
# (evidence for H7b). Each one is its own child, chosen by its arguments.
for s in hijos herencia pipes abreexe lanza; do
    cc "$S0/$s/$s.c"
    exe_c "$(echo "$s" | tr '[:lower:]' '[:upper:]').EXE" "$s.o"
done
# HIJOS, cases entorno_path and entorno_hijo_path (Spec H7, R2): copies of
# HIJOS.EXE with names of their own, kept out of out/s0/ so that they never
# reach the current directory of the probe: sub/HIJOSP.EXE goes to
# $S0_SHARED/S0/SUB/ (in the PATH of the parent, S0.CMD) and to the bootfs of
# the image h7; subn/HIJOSN.EXE only to $S0_SHARED/S0/SUBN/.
mkdir -p "$OUT/sub" "$OUT/subn"
cp "$OUT/HIJOS.EXE" "$OUT/sub/HIJOSP.EXE"
cp "$OUT/HIJOS.EXE" "$OUT/subn/HIJOSN.EXE"
# LANZA (Spec H7, R5): the three programs of N4, unchanged, from $WATCOM/binp/
# of the container (as scripts/n4-paquete.sh), in sub/: in ArcaOS they are
# found only through the PATH of S0.CMD, never in the current directory.
for p in wdump exe2bin wtouch; do
    cp "$WATCOM/binp/$p.exe" "$OUT/sub/$(echo "$p" | tr '[:lower:]' '[:upper:]').EXE"
done
as "$S0/excepciones/xcasm.asm"
cc "$S0/excepciones/excepciones.c"
exe_c EXCEPCIONES.EXE excepciones.o xcasm.o
# SENALES (Spec H7b, R0; D-301): DosSetSignalExceptionFocus and
# DosAcknowledgeSignalException; SENALESP, the null pointer cases under the
# exception handler (ArcaOS only).
cc "$S0/senales/senales.c"
exe_c SENALES.EXE senales.o
$WCC -dSENALES_PUNTERO -fo="$OBJ/senalesp.o" "$S0/senales/senales.c"
exe_c SENALESP.EXE senalesp.o xcpt.o

# --- Test guests of the S10 image on this library (not S0 probes) ---------------

# XCLANZA and XCPRUEBA (Spec H7b, R1; test/h7b/README.md): the startup program
# of the image h7b, which runs the variants of EXCEPCIONES of R0, and the own
# tests of the exceptions of DOSCALLS. S0.CMD does not run them.
as "$ROOT/test/h7b/xcpasm.asm"
cc "$ROOT/test/h7b/xcprueba.c"
exe_c XCPRUEBA.EXE xcprueba.o xcpasm.o
# XCTERM and XCTERMD (Spec H7b, R3): fs:[0] of thread 1 restarted for the exit routines.
cc "$ROOT/test/h7b/xctermd.c"
dll XCTERMD.DLL DtEnt "file $OBJ/dtent.o" "file $OBJ/xctermd.o" "$LIB" "export XctermFun.1"
cc "$ROOT/test/h7b/xcterm.c"
link XCTERM.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/xcterm.o" "$LIB" "import XctermFun XCTERMD.1"
# ESINIT and ESINI (review of ES before R4): a DLL whose initialization returns with ES not writable.
as "$ROOT/test/h7b/esini.asm"
dll ESINI.DLL EsIni "file $OBJ/esini.o" "export EsiniFun.1"
as "$ROOT/test/h7b/esinit.asm"
$WCC -fo="$OBJ/esinitc.o" "$ROOT/test/h7b/esinit.c"
link ESINIT.EXE os2v2 "file $OBJ/esinit.o" "file $OBJ/esinitc.o" "$LIB" "import EsiniFun ESINI.1"
cc "$ROOT/test/h7b/xclanza.c"
exe_c XCLANZA.EXE xclanza.o

# HILOSB and HILOSBN (Spec S10, R7; test/s10/README.md, case 4): threads that
# stay alive; S0.CMD does not run them.
cc "$ROOT/test/s10/hilosb.c"
as "$ROOT/test/s10/hilosbe.asm"
exe_c HILOSB.EXE hilosb.o hilosbe.o
$WCC -dHILOSB_NPTID -fo="$OBJ/hilosbn.o" "$ROOT/test/s10/hilosb.c"
exe_c HILOSBN.EXE hilosbn.o
# HILOSBW (case 7; precision of D-209 of 2 November 2026): DosWaitThread with
# a freed page as ptid.
$WCC -dHILOSB_WPTID -fo="$OBJ/hilosbw.o" "$ROOT/test/s10/hilosb.c"
exe_c HILOSBW.EXE hilosbw.o
# REUSO (Spec S10, R9; test/s10/README.md, case 6): the end of a thread and
# the reuse of its slot.
cc "$ROOT/test/s10/reuso.c"
as "$ROOT/test/s10/reusoe.asm"
exe_c REUSO.EXE reuso.o reusoe.o
# ESPERAS (Spec S10, R8; test/s10w/README.md): 14 threads blocked in
# DosWaitThread, 16 times in the parallel image s10w.
cc "$ROOT/test/s10w/esperas.c"
exe_c ESPERAS.EXE esperas.o
# CARGALAT (Spec H7, R2; test/h7m/README.md): the latency of the load of a
# child in the loop of os2, in the image h7m.
cc "$ROOT/test/h7m/cargalat.c"
exe_c CARGALAT.EXE cargalat.o
# CARGAH10 (Spec H10, H10a; test/h10am/README.md): CARGALAT with H10AX.EXE as
# the child of every load, into out/s0/h10a/ with H10AX.EXE, for the image
# h10am; CARGALAT.EXE does not change.
mkdir -p "$OUT/h10a" "$OBJ/h10a"
$WCC -dCARGALAT_H10A -fo="$OBJ/cargah10.o" "$ROOT/test/h7m/cargalat.c"
exe_c h10a/CARGAH10.EXE cargah10.o
$WCC -fo="$OBJ/h10ax.o" "$ROOT/test/h10am/h10ax.c"
exe_c h10a/H10AX.EXE h10ax.o

# The S13 image (Spec S13, R3; test/s13/README.md): S13A imports S13C, S13F
# imports S13A and fails its initialization; the entry routine is the one of
# DLLTERM (dtent.o). S13UNO to S13XCP import S13A and S13B; S13CAD imports
# S13F and S13A.
$WCC -i="$ROOT/test/s13" -fo="$OBJ/s13sal.o" "$ROOT/test/s13/s13sal.c"
for l in A B C F; do
    $WCC -i="$ROOT/test/s13" -dS13_LETRA=$(printf '%d' "'$l") -fo="$OBJ/s13dll$l.o" "$ROOT/test/s13/s13dll.c"
done
dll S13C.DLL DtEnt "file $OBJ/dtent.o" "file $OBJ/s13dllC.o" "file $OBJ/s13sal.o" "$LIB" "export S13CFun.1"
dll S13A.DLL DtEnt "file $OBJ/dtent.o" "file $OBJ/s13dllA.o" "file $OBJ/s13sal.o" "$LIB" "import S13CFun S13C.1" \
    "export S13AFun.1" "export S13Poner.2"
dll S13B.DLL DtEnt "file $OBJ/dtent.o" "file $OBJ/s13dllB.o" "file $OBJ/s13sal.o" "$LIB" "export S13BFun.1"
dll S13F.DLL DtEnt "file $OBJ/dtent.o" "file $OBJ/s13dllF.o" "file $OBJ/s13sal.o" "$LIB" "import S13AFun S13A.1" "export S13FFun.1"
for c in UNO OTRO HIL1 MTX XCP; do
    $WCC -i="$ROOT/test/s13" -dS13_$c -fo="$OBJ/s13$c.o" "$ROOT/test/s13/s13exe.c"
    link S13$c.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/s13$c.o" "file $OBJ/s13sal.o" "$LIB" "import S13Poner S13A.2" \
        "import S13BFun S13B.1"
done
$WCC -i="$ROOT/test/s13" -dS13_CAD -fo="$OBJ/s13CAD.o" "$ROOT/test/s13/s13exe.c"
link S13CAD.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/s13CAD.o" "file $OBJ/s13sal.o" "$LIB" "import S13FFun S13F.1" \
    "import S13Poner S13A.2"

# SEMTEST (Spec SM, R4; test/sm/README.md): mutex semaphores in the SM image.
cc "$ROOT/test/sm/semtest.c"
exe_c SEMTEST.EXE semtest.o

# ABI16 (Spec H6b, R6; test/h6ba/README.md): the test of the segmented ABI
# on the real entries of VIOCALLS and KBDCALLS, with its report through the
# 32-bit VioWrtTTY of TEXT32. Its six fault variants are the same binary
# under other names: argv0 chooses the case (startup passes no arguments,
# D-147).
as "$ROOT/test/h6ba/abi16asm.asm"
$WCC -i="$ROOT/guest/h6" -i="$ROOT/test/h6ba" -fo="$OBJ/abi16.o" "$ROOT/test/h6ba/abi16.c"
link ABI16.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/abi16.o" "file $OBJ/abi16asm.o" "$LIB" \
    "@$ROOT/test/h6ba/abi16.lnk" "library $ROOT/out/guest/TEXT32.LIB"
for v in ABIFTTY ABIFSEL ABIFLEC ABIFSS ABIFGP ABIFPF; do
    cp "$OUT/ABI16.EXE" "$OUT/$v.EXE"
done

# SINKMED (Spec S11, R0; test/s11/README.md): measurement of DosWrite towards
# the sink server in the S11 image.
cc "$ROOT/test/s11/sinkmed.c"
as "$ROOT/test/s11/sinke.asm"
link SINKMED.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/sinkmed.o" "file $OBJ/sinke.o" "$LIB" "import SinkRead SINKAPI.1"

# SLEEPMED and VIOMED (Spec H6b, R6; D-279, 4; test/h6bm/README.md): the
# measurements of the h6bm image, on the batches and sinke.o of SINKMED.
$WCC -i="$ROOT/test/h6bm" -fo="$OBJ/sleepmed.o" "$ROOT/test/h6bm/sleepmed.c"
link SLEEPMED.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/sleepmed.o" "file $OBJ/sinke.o" "$LIB"
$WCC -i="$ROOT/guest/h6" -i="$ROOT/test/h6ba" -i="$ROOT/test/h6bm" -fo="$OBJ/viomed.o" "$ROOT/test/h6bm/viomed.c"
link VIOMED.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/viomed.o" "file $OBJ/abi16asm.o" "file $OBJ/sinke.o" "$LIB" \
    "@$ROOT/test/h6ba/abi16.lnk" "library $ROOT/out/guest/TEXT32.LIB"

# SKVIDA, SKFINO, SKFINU, SKTERM.DLL and SKVER (Spec S11, R4; D-223, D-251).
cc "$ROOT/test/s11/skvida.c"
link SKVIDA.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/skvida.o" "$LIB" "import SinkCero SINKAPI.2"
cc "$ROOT/test/s11/skver.c"
exe_c SKVER.EXE skver.o
cc "$ROOT/test/s11/skterm.c"
dll SKTERM.DLL DtEnt "file $OBJ/dtent.o" "file $OBJ/skterm.o" "$LIB" "export SkNada.1"
for c in OTRO UNO; do
    n=$(echo ${c:0:1} | tr '[:upper:]' '[:upper:]')
    $WCC -dSKFIN_$c -fo="$OBJ/skfin$n.o" "$ROOT/test/s11/skfin.c"
    link SKFIN$n.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/skfin$n.o" "$LIB" "import SkNada SKTERM.1"
done

# S12ARCH, S12FIN and S12VER (Spec S12, R5; test/s12/README.md): the sizes
# derive from files_space of idl/servers.toml (D-253, 3).
S12_LIMITE=$(python3 -c 'import sys, tomllib; print(tomllib.load(open(sys.argv[1], "rb"))["limits"]["files_space"])' \
    "$ROOT/idl/servers.toml")
for p in s12arch s12fin s12ver; do
    $WCC -dS12_LIMITE=${S12_LIMITE}u -fo="$OBJ/$p.o" "$ROOT/test/s12/$p.c"
done
link S12ARCH.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/s12arch.o" "file $OBJ/sinke.o" "$LIB"
exe_c S12FIN.EXE s12fin.o
exe_c S12VER.EXE s12ver.o

# H9BOS2 (Spec H9, «H9b», R1; test/h9b/README.md): the OS/2 client of the
# FAT16 PFS. Without lib/s0.c, so that it imports only DosOpen, DosRead,
# DosClose, DosWrite and the DosExit of lib/inicio.asm.
$WCC -i="$ROOT/test/h9b" -fo="$OBJ/h9bos2.o" "$ROOT/test/h9b/h9bos2.c"
$WCC -fo="$OBJ/h9bsha.o" "$ROOT/test/h9b/h9bsha.c"
link H9BOS2.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/h9bos2.o" "file $OBJ/h9bsha.o"

# H9COS2 (Spec H9, «H9c», R1; test/h9c/README.md): the OS/2 client of the
# writing on the FAT16 volume. Like H9BOS2, without lib/s0.c: it imports
# DosOpen, DosWrite, DosSetFilePtr, DosResetBuffer, DosRead, DosClose and the
# DosExit of lib/inicio.asm. It reuses the SHA-256 of test/h9b.
$WCC -i="$ROOT/test/h9b" -fo="$OBJ/h9cos2.o" "$ROOT/test/h9c/h9cos2.c"
link H9COS2.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/h9cos2.o" "file $OBJ/h9bsha.o"

# H9CR3 (Spec H9, «H9c», R3; test/h9c/README.md): the program of startup of
# the image h9c. It runs H9COS2.EXE as a child and the DosWrite cases of
# item 3. Like H9COS2, without lib/s0.c. H9CHOL: the slack probe of item 5,
# for ArcaOS only (it imports DosQueryFSInfo, which os2sel4 does not export).
$WCC -i="$ROOT/test/h9b" -fo="$OBJ/h9cr3.o" "$ROOT/test/h9c/h9cr3.c"
link H9CR3.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/h9cr3.o" "file $OBJ/h9bsha.o"
$WCC -i="$ROOT/test/h9b" -fo="$OBJ/h9chol.o" "$ROOT/test/h9c/h9chol.c"
link H9CHOL.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/h9chol.o" "file $OBJ/h9bsha.o"

# The probes of H10 R1 (Spec H10, R1, item 3; test/h10/README.md), for ArcaOS
# only, into out/s0/h10/: the library test/h10/h10.c over lib/s0.c, and the
# imports of test/h10/h10.lnk. H10DA.DLL is built twice, with ordinal 1
# returning 1 (g1/) and 2 (g2/). scripts/h10_r1.sh copies them for the session.
H10="$ROOT/test/h10"
mkdir -p "$OUT/h10/g1" "$OUT/h10/g2" "$OBJ/h10/g1" "$OBJ/h10/g2"
H10WCC="$WCC -i=$H10"
$H10WCC -fo="$OBJ/h10/h10.o" "$H10/h10.c"
for p in kid dir find lee sig exec dll pipe vol; do
    $H10WCC -fo="$OBJ/h10/h10$p.o" "$H10/h10$p.c"
    link "h10/H10$(echo "$p" | tr a-z A-Z).EXE" os2v2 "file $OBJ/inicio.o" "file $OBJ/h10/h10$p.o" \
        "file $OBJ/h10/h10.o" "$LIB" "@$H10/h10.lnk"
done
for i in 1 2; do
    $WCC -dH10DA_ID=$i -fo="$OBJ/h10/g$i/h10da.o" "$H10/h10da.c"
    dll "h10/g$i/H10DA.DLL" - "file $OBJ/h10/g$i/h10da.o" "export H10DaId.1"
done

# The guests of the h10a image (Spec H10, H10a; test/h10a/README.md), for
# os2sel4 only, into out/s0/h10a/: H10A.EXE (bootfs, the cases), and the
# programs of the FAT16 volume E: that scripts/h10a.py writes on the disk:
# H10AUNO.EXE with its DLL H10ADLL.DLL (found through LIBPATH), H10ADOS.EXE
# and H10ANOD.EXE, which imports a DLL that no volume has. New binaries only:
# no probe of S0 changes (D-293).
H10A="$ROOT/test/h10a"
mkdir -p "$OUT/h10a" "$OBJ/h10a"
for p in h10a h10auno h10ados h10anod; do
    $WCC -fo="$OBJ/h10a/$p.o" "$H10A/$p.c"
done
$WCC -fo="$OBJ/h10a/h10adll.o" "$H10A/h10adll.c"
dll h10a/H10ADLL.DLL - "file $OBJ/h10a/h10adll.o" "export H10ADllId.1"
link h10a/H10A.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/h10a/h10a.o" "$LIB"
link h10a/H10AUNO.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/h10a/h10auno.o" "$LIB" "import H10ADllId H10ADLL.1"
link h10a/H10ADOS.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/h10a/h10ados.o" "$LIB"
link h10a/H10ANOD.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/h10a/h10anod.o" "$LIB" "import H10AAusente H10AAUS.1"

# The guest of the contrast image h10b (Spec H10, H10b; test/h10b/README.md),
# for os2sel4 only, into out/s0/h10b/: H10B.EXE (bootfs), with the
# declarations and imports of the H10 R1 probes. The probes themselves are
# the binaries of out/s0/h10/, unchanged. A new binary only (D-293).
mkdir -p "$OUT/h10b" "$OBJ/h10b"
$WCC -i="$ROOT/test/h10" -fo="$OBJ/h10b/h10b.o" "$ROOT/test/h10b/h10b.c"
link h10b/H10B.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/h10b/h10b.o" "$LIB" "@$ROOT/test/h10/h10.lnk"
# H10BI.EXE, the guest of the integrated test (test/h10bi/README.md), with the
# helpers of test/h10/h10.c.
$WCC -i="$ROOT/test/h10" -fo="$OBJ/h10b/h10bi.o" "$ROOT/test/h10bi/h10bi.c"
link h10b/H10BI.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/h10b/h10bi.o" "file $OBJ/h10/h10.o" "$LIB" \
    "@$ROOT/test/h10/h10.lnk"

# The probes of the ArcaOS session before H10c (Spec H10, consolidated list;
# test/h10pc/README.md), for ArcaOS only, into out/s0/h10pc/: new binaries
# only. They link test/h10/h10.o, built above from the unchanged
# test/h10/h10.c, so no binary of out/s0/h10/ changes (D-293). The modules
# of h10m.c are built once per name and id, each in its own directory.
PC="$ROOT/test/h10pc"
PCO="$OBJ/h10pc"
mkdir -p "$OUT/h10pc" "$PCO"
PCWCC="$WCC -i=$ROOT/test/h10 -i=$PC"
$PCWCC -fo="$PCO/h10pc.o" "$PC/h10pc.c"
for p in lee2 pipe2 sig2 mod exe2 bus lib; do
    $PCWCC -fo="$PCO/h10$p.o" "$PC/h10$p.c"
    link "h10pc/H10$(echo "$p" | tr a-z A-Z).EXE" os2v2 "file $OBJ/inicio.o" "file $PCO/h10$p.o" \
        "file $PCO/h10pc.o" "file $OBJ/h10/h10.o" "$LIB" "@$ROOT/test/h10/h10.lnk" "@$PC/h10pc.lnk"
done
for m in MA:1 MB:1:MB1 MB:2:MB2 MC:1:MC1 MC:2:MC2 MD:1 ME:1 ME:2:ME2 MS:1; do
    IFS=: read -r mod id dir <<< "$m"
    dir=${dir:-$mod}
    mkdir -p "$OUT/h10pc/$dir" "$PCO/$dir"
    $WCC -dH10M_ID="$id" -fo="$PCO/$dir/h10m.o" "$PC/h10m.c"
    dll "h10pc/$dir/H10$mod.DLL" - "file $PCO/$dir/h10m.o" "export H10MId.1" "export H10MCount.2"
done
mkdir -p "$OUT/h10pc/MF" "$PCO/MF"
$WCC -fo="$PCO/h10mf.o" "$PC/h10mf.c"
dll h10pc/MF/H10MF.DLL - "file $PCO/h10mf.o" "export H10MFId.1" "import H10MZId H10MZ.1"
$WCC -fo="$PCO/h10x.o" "$PC/h10x.c"
for x in MI:H10MA.1 XD:H10MZ.1 XI:H10MA.99 XC:H10MF.1 XS:H10MS.1 XJ:H10MJ.1; do
    link "h10pc/H10${x%%:*}.EXE" os2v2 "file $OBJ/inicio.o" "file $PCO/h10x.o" "$LIB" "import H10Imp ${x#*:}"
done

# Second round of probes before H10c (test/h10pc2/README.md), for ArcaOS only,
# into out/s0/h10pc2/: new binaries only. They link the unchanged objects
# h10pc.o, h10x.o and h10.o built above, so no binary of out/s0/h10/ or
# out/s0/h10pc/ changes.
P2="$ROOT/test/h10pc2"
P2O="$OBJ/h10pc2"
mkdir -p "$OUT/h10pc2" "$P2O"
for p in sig3 exe3 lib2; do
    $PCWCC -i=$P2 -fo="$P2O/h10$p.o" "$P2/h10$p.c"
    link "h10pc2/H10$(echo "$p" | tr a-z A-Z).EXE" os2v2 "file $OBJ/inicio.o" "file $P2O/h10$p.o" \
        "file $PCO/h10pc.o" "file $OBJ/h10/h10.o" "$LIB" "@$ROOT/test/h10/h10.lnk" "@$PC/h10pc.lnk" \
        "@$P2/h10pc2.lnk"
done
for x in XK:H10MK.1 XT:H10MT.1 XV:H10MV.1 XW:H10MW.1; do
    link "h10pc2/H10${x%%:*}.EXE" os2v2 "file $OBJ/inicio.o" "file $PCO/h10x.o" "$LIB" "import H10Imp ${x#*:}"
done

# The ArcaOS probes of Spec SG, R1 (test/sg/README.md), into out/s0/sg/: new
# binaries only (D-293). They link the unchanged objects h10pc.o and h10.o.
SG="$ROOT/test/sg"
mkdir -p "$OUT/sg" "$OBJ/sg"
$PCWCC -i=$SG -fo="$OBJ/sg/sgr1.o" "$SG/sgr1.c"
link sg/SGR1.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/sg/sgr1.o" "file $PCO/h10pc.o" "file $OBJ/h10/h10.o" "$LIB" \
    "@$ROOT/test/h10/h10.lnk" "@$PC/h10pc.lnk" "@$SG/sg.lnk"
$PCWCC -i=$SG -fo="$OBJ/sg/sgr2.o" "$SG/sgr2.c"
link sg/SGR2.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/sg/sgr2.o" "file $PCO/h10pc.o" "file $OBJ/h10/h10.o" "$LIB" \
    "@$ROOT/test/h10/h10.lnk" "@$PC/h10pc.lnk" "@$SG/sg.lnk"
$PCWCC -i=$SG -fo="$OBJ/sg/sgr3.o" "$SG/sgr3.c"
link sg/SGR3.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/sg/sgr3.o" "file $PCO/h10pc.o" "file $OBJ/h10/h10.o" "$LIB" \
    "@$ROOT/test/h10/h10.lnk" "@$PC/h10pc.lnk" "@$SG/sg.lnk"

# The guest of the contrast image sg (test/sg/image/README.md), for os2sel4
# only: SG.EXE, with the cases of sgr1.c and sgr3.c. A new binary only (D-293).
$PCWCC -i=$SG -dSG_IMAGE -fo="$OBJ/sg/sgi.o" "$SG/image/sgi.c"
link sg/SG.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/sg/sgi.o" "file $PCO/h10pc.o" "file $OBJ/h10/h10.o" "$LIB" \
    "@$ROOT/test/h10/h10.lnk" "@$PC/h10pc.lnk" "@$SG/sg.lnk"

# The guest of the measurement image sgm (Spec SG, R5; test/sgm/README.md), for
# os2sel4 only. A new binary only (D-293).
$PCWCC -i=$SG -fo="$OBJ/sg/sgm.o" "$ROOT/test/sgm/sgm.c"
link sg/SGM.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/sg/sgm.o" "file $PCO/h10pc.o" "file $OBJ/h10/h10.o" "$LIB" \
    "@$ROOT/test/h10/h10.lnk" "@$PC/h10pc.lnk" "@$SG/sg.lnk"

# The guest of the line input image h10c (Spec H10, H10c; test/h10c/README.md),
# for os2sel4 only, into out/s0/h10c/: H10C.EXE, with the helpers of
# test/h10/h10.o and KbdCharIn of TEXT32.LIB. A new binary only (D-293).
mkdir -p "$OUT/h10c" "$OBJ/h10c"
$WCC -i="$ROOT/test/h10" -i="$ROOT/guest/h6" -fo="$OBJ/h10c/h10c.o" "$ROOT/test/h10c/h10c.c"
link h10c/H10C.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/h10c/h10c.o" "file $OBJ/h10/h10.o" "$LIB" \
    "@$ROOT/test/h10/h10.lnk" "library $ROOT/out/guest/TEXT32.LIB"

# The contrast image h10mx (maintenance after H10c, item 3; test/h10mx/README.md),
# for os2sel4 only, into out/s0/h10mx/: H10MX.EXE (bootfs), and H10EXE3M.EXE,
# the unchanged source test/h10pc2/h10exe3.c built for os2sel4. os2sel4 has
# no DosError and no DosLoadModule, which only its mode «a» calls: the macros
# give them the names of the substitutes of test/h10mx/sustituto.c, so the
# binary has no import of them. New binaries only (D-293).
MX="$ROOT/test/h10mx"
mkdir -p "$OUT/h10mx" "$OBJ/h10mx"
$WCC -i="$ROOT/test/h10" -fo="$OBJ/h10mx/h10mx.o" "$MX/h10mx.c"
link h10mx/H10MX.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/h10mx/h10mx.o" "$LIB" "@$ROOT/test/h10/h10.lnk"
MXWCC="$PCWCC -i=$P2 -dDosError=MxDosError -dDosLoadModule=MxDosLoadModule"
$MXWCC -fo="$OBJ/h10mx/h10exe3.o" "$P2/h10exe3.c"
$MXWCC -fo="$OBJ/h10mx/sustituto.o" "$MX/sustituto.c"
link h10mx/H10EXE3M.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/h10mx/h10exe3.o" "file $OBJ/h10mx/sustituto.o" \
    "file $PCO/h10pc.o" "file $OBJ/h10/h10.o" "$LIB" "@$ROOT/test/h10/h10.lnk" "@$PC/h10pc.lnk"

# The guest of the test image h10de (Spec H10, H10d, d2, part 2 e and f;
# test/h10de/README.md), for os2sel4 only, into out/s0/h10de/: H10DE.EXE,
# with the helpers of test/h10/h10.o, its x87 part fpu.asm and KbdCharIn of
# TEXT32.LIB. A new binary
# only (D-293).
mkdir -p "$OUT/h10de" "$OBJ/h10de"
$WCC -i="$ROOT/test/h10" -i="$ROOT/guest/h6" -fo="$OBJ/h10de/h10de.o" "$ROOT/test/h10de/h10de.c"
$WASM -fo="$OBJ/h10de/fpu.o" "$ROOT/test/h10de/fpu.asm"
link h10de/H10DE.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/h10de/h10de.o" "file $OBJ/h10de/fpu.o" \
    "file $OBJ/h10/h10.o" "$LIB" "@$ROOT/test/h10/h10.lnk" "library $ROOT/out/guest/TEXT32.LIB"

# The probe of R3 of Spec H10SH (section 7; test/h10/h10cb.c), for ArcaOS
# only, into out/s0/h10cb/: H10CB.EXE, DosOpen with an initial size in a full
# subdirectory without space. A new binary only (D-293).
mkdir -p "$OUT/h10cb" "$OBJ/h10cb"
$H10WCC -fo="$OBJ/h10cb/h10cb.o" "$H10/h10cb.c"
link h10cb/H10CB.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/h10cb/h10cb.o" "file $OBJ/h10/h10.o" "$LIB" \
    "@$H10/h10.lnk"

# The launcher of the contrast image h10ds (Spec H10, H10d, d3;
# test/h10ds/README.md), for os2sel4 only, into out/s0/h10ds/: H10DS.EXE,
# with the helpers of test/h10/h10.o. The probes that it starts are the
# binaries above, unchanged (D-293). A new binary only.
mkdir -p "$OUT/h10ds" "$OBJ/h10ds"
$WCC -i="$ROOT/test/h10" -fo="$OBJ/h10ds/h10ds.o" "$ROOT/test/h10ds/h10ds.c"
link h10ds/H10DS.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/h10ds/h10ds.o" "file $OBJ/h10/h10.o" "$LIB" \
    "@$ROOT/test/h10/h10.lnk"

# The launcher of the image h10t (Spec H10, H10e; test/h10t/README.md), for
# os2sel4 only, into out/s0/h10t/: H10T.EXE, with the declarations and
# imports of the H10 R1 probes. A new binary only (D-293).
mkdir -p "$OUT/h10t" "$OBJ/h10t"
$WCC -i="$ROOT/test/h10" -fo="$OBJ/h10t/h10t.o" "$ROOT/test/h10t/h10t.c"
link h10t/H10T.EXE os2v2 "file $OBJ/inicio.o" "file $OBJ/h10t/h10t.o" "$LIB" "@$ROOT/test/h10/h10.lnk"

# Template: built as a check of the library, not run by S0.CMD.
cc "$S0/plantilla/plantilla.c"
exe_c PLANTILL.EXE plantilla.o
mv "$OUT/PLANTILL.EXE" "$OBJ/"

echo "s0: LX en out/s0/"
