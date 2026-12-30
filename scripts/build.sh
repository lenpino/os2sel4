#!/usr/bin/env bash
# Builds seL4 and the root task for a configuration (Spec S1, R3). It runs
# stubgen first (Spec S2, R8).
# Usage: scripts/build.sh [--limpio] A|B [s3|s5|s7|s8|s9|st|s10n|s11n|s12n|h6s] | B s4|s6b|s9p|s10|s10p|s10a|s10w|sm|s13|s11|s12|h5|n4|h6|h6b|h6ba|h6bm|h6bk|h7|h7m|h7b | A|B i8 [carga|reposo] | A|B ahci|h8|h8v|h8t|h9|h9a|h9bn|h9cn|h9cm|h9cms|lbm|h10bn|sgn|h10cn|h10dn | B lbo|h8i|h9b|h9c|h10a|h10am|h10amd|h10b|h10bi|h10c|h10mx|h10dc|h10de|h10ds|h10t|h10|sg|sgm
#   no image    S1 smoke test; generated code in out/gen/; images in out/<config>/
#   s3          S3 root task with the echo servers of test/s3/ (Spec S3, R9);
#               generated code in out/gen-s3/; images in out/<config>-s3/
#   s7          real console with the processes of test/s7/ (Spec S7, R6);
#               generated code in out/gen-s7/; images in out/<config>-s7/
#   s5          real memory and console with the personality of test/s5/ (Spec
#               S5, R6); generated code in out/gen-s5/; images in
#               out/<config>-s5/
#   s9p         the OS/2 server of production in parallel mode (Spec S9,
#               R7): SYSINFQ.EXE and 16 HELLO.EXE at once; B only;
#               generated code in out/gen-s9p/; images in out/B-s9p/
#   s9          native image of Spec S9 (R5): proc with the native parent
#               s9test, its children and the test server s9srv; generated
#               code in out/gen-s9/; images in out/<config>-s9/
#   st          native image of Spec ST (R4): the time server with its native
#               client sttest, its child stespera and the test server stsrv;
#               generated code in out/gen-st/; images in out/<config>-st/
#   i8 [carga|reposo]  native image of the bounded diagnosis of I-8 (step 2;
#               test/i8/README.md): time with i8espera and i8gira; the mode
#               «reposo» ends i8gira at once; generated code in out/gen-i8/;
#               images in out/<config>-i8/. Not in scripts/ci.sh
#   s8          real memory, objects and console with the personality and the
#               native process of test/s8/ (Spec S8, R8); generated code in
#               out/gen-s8/; images in out/<config>-s8/
#   s4          also the VT-x monitor with the personality of test/s4/ (Spec
#               S4, R6); B only; generated code in out/gen-s4/; images in
#               out/B-s4/
#   s6b         the OS/2 server of production with hello.exe and the test
#               guests of test/s6b/ (Spec S6b, R8); B only; generated code in
#               out/gen-s6b/; images in out/B-s6b/
#   s10         the OS/2 server of production with the test guests of
#               test/s10/ (Spec S10); B only; generated code in out/gen-s10/;
#               images in out/B-s10/
#   s10p        the monitor with the test personality s10ptest (Spec S10,
#               R2: guest paging, D-204); B only; generated code in
#               out/gen-s10p/; images in out/B-s10p/
#   s10a        the test personality s10atest with small budgets (Spec S10,
#               R4: exhaustion, D-211); B only; generated code in
#               out/gen-s10a/; images in out/B-s10a/
#   s10w        the OS/2 server of production in parallel mode with 16
#               ESPERAS.EXE (Spec S10, R8: DosWaitThread, D-209); B only;
#               generated code in out/gen-s10w/; images in out/B-s10w/
#   sm          the OS/2 server of production with SEMTEST.EXE (Spec SM, R4:
#               mutex semaphores, deadlines and the alarm); B only; generated
#               code in out/gen-sm/; images in out/B-sm/
#   s13         the OS/2 server of production with the programs and DLLs of
#               the termination of DLLs (Spec S13, R3; test/s13/); B only;
#               generated code in out/gen-s13/; images in out/B-s13/
#   s11         the OS/2 server of production with the test server sink and
#               the measurement guest SINKMED.EXE (Spec S11, R0; test/s11/); B
#               only; generated code in out/gen-s11/; images in out/B-s11/
#   s12         the OS/2 server of production with the files server (Spec
#               S12, R2; test/s12/); B only; generated code in out/gen-s12/;
#               images in out/B-s12/
#   h5          the OS/2 server of production with the files server and three
#               runs of HITO5.EXE (Spec H5, H5b R1; test/h5/); B only; generated
#               code in out/gen-h5/; images in out/B-h5/
#   h6          the OS/2 server of production with H6.EXE and TEXT32.DLL, and
#               COM1 as a socket for the keys (Spec H6, R8; test/h6/); B only;
#               generated code in out/gen-h6/; images in out/B-h6/
#   h6b         the OS/2 server of production with the dual LDT probe
#               LDTD.EXE and the monitor with OS2_LDT_MEDIDA (Spec H6b, R3;
#               test/h6b/); B only; generated code in out/gen-h6b/; images in
#               out/B-h6b/
#   h6ba        the test of the segmented ABI: ABI16.EXE and its fault
#               variants, with the console logging the text requests (Spec
#               H6b, R6; test/h6ba/); B only; generated code in out/gen-h6ba/;
#               images in out/B-h6ba/
#   h6bm        the measurements SLEEPMED.EXE and VIOMED.EXE (Spec H6b, R6;
#               D-279, 4; test/h6bm/); B only; generated code in out/gen-h6bm/;
#               images in out/B-h6bm/
#   h6bk        the dual VIOKBD, with files and COM1 as a socket for the keys
#               (Spec H6b, R7; test/h6bk/); B only; generated code in
#               out/gen-h6bk/; images in out/B-h6bk/
#   h7          the dual probe ABREEXE with the files server, its volumes and
#               its holds (Spec H7, R1; test/h7/); B only; generated code in
#               out/gen-h7/; images in out/B-h7/
#   h7b         the exceptions of DOSCALLS (Spec H7b, R1; test/h7b/): the
#               dual EXCEPCIONES of R0 and the own XCPRUEBA, run by XCLANZA;
#               B only; generated code in out/gen-h7b/; images in out/B-h7b/
#   h7m         the h7 servers with OS2_MEDIDAS and CARGALAT: the latency of
#               the load of a child in the loop (Spec H7, R2; test/h7m/); B
#               only; generated code in out/gen-h7m/; images in out/B-h7m/
#   n4          the OS/2 server of production with the files server and the
#               three third-party programs of N4 (Spec H5, H5b R3; test/n4/); B
#               only; generated code in out/gen-n4/; images in out/B-n4/
#   s11n        native image of Spec S11: the sink server, the personality s11ntest
#               and its native processes (Spec S11, R4; test/s11n/); generated
#               code in out/gen-s11n/; images in out/<config>-s11n/
#   h6s         text session image of Spec H6 (R5): the personality h6stest
#               and its native process h6snat over the text service of
#               console (test/h6s/); generated code in out/gen-h6s/; images
#               in out/<config>-h6s/
#   s12n        native image of Spec S12: the files server, the personality
#               s12ntest and its native processes (Spec S12, R5; test/s12n/);
#               generated code in out/gen-s12n/; images in out/<config>-s12n/
#   h8          the probe of Spec H8, R1 as the root task, with no servers:
#               VGA text, video mode, ACPI and IRQ 1 of the i8042 on COM2
#               (test/h8/); generated code in out/gen/; images in
#               out/<config>-h8/
#   h9          the probe of Spec H9, R1 as the root task, with no servers:
#               ATA PIO on the primary channel, IRQ 14 and latency per
#               sector on COM2 (test/h9/); generated code in out/gen/;
#               images in out/<config>-h9/. It needs a disk image
#               (scripts/test-h9.sh)
#   ahci        the probe of Spec SB (section 4) as the root task, with no
#               servers: finds and prepares an AHCI controller (test/ahci/);
#               generated code in out/gen/; images in out/<config>-ahci/. It
#               needs a disk on AHCI (scripts/test-ahci.sh). Not in
#               scripts/ci.sh
#   h9a         image of Spec H9, «H9a», R3: the production servers with
#               files over the ATA PIO backend, the integrated test of
#               test/h9a/h9a.c and the minimal personality h9aper; generated
#               code in out/gen-h9a/; images in out/<config>-h9a/. It needs
#               a disk image (scripts/test-h9a.sh)
#   h9b         OS/2 image of Spec H9, «H9b», R3 (B only): the production
#               servers with the volume disk in files (servers/files/disco.c)
#               and H9BOS2.EXE; generated code in out/gen-h9b/; images in
#               out/B-h9b/. It needs a disk image (scripts/test-h9b.sh)
#   h9bn        native image of Spec H9, «H9b», R3: the production servers
#               with the volume disk in files, the personality h9bnper and
#               the native client h9bnc (test/h9bn/); generated code in
#               out/gen-h9bn/; images in out/<config>-h9bn/. It needs a disk
#               image (scripts/test-h9bn.sh)
#   h9c         OS/2 image of Spec H9, «H9c», R3 (B only): as h9b, with
#               H9CR3.EXE, which runs H9COS2.EXE and the DosWrite cases, and
#               the injected device failure of servers/files/disco.c;
#               generated code in out/gen-h9c/; images in out/B-h9c/. It
#               needs a disk image (scripts/test-h9c.sh)
#   h9cn        native image of Spec H9, «H9c», R3: as h9bn, with the
#               personality h9cnper and the native client h9cnc (test/h9cn/);
#               generated code in out/gen-h9cn/; images in
#               out/<config>-h9cn/. It needs a disk image (scripts/test-h9cn.sh)
#   h9cm        measurement image of Spec SC, section 6 (A and B): the servers
#               of h9cn with OS2_FILES_MEDIDA and the native client h9cmc
#               (test/h9cm/); generated code in out/gen-h9cm/; images in
#               out/<config>-h9cm/. It needs a disk image (scripts/test-h9cm.sh)
#   h10bn       native image of Spec H10, H10b (A and B): as h9cn, with the
#               native client h10bnc of subdirectories and enumeration
#               (test/h10bn/); generated code in out/gen-h10bn/; images in
#               out/<config>-h10bn/. It needs a disk image (scripts/test-h10bn.sh)
#   sgn         native image of Spec SG (A and B): as h10bn, with the native
#               client sgnc of file management (test/sgn/); generated code in
#               out/gen-sgn/; images in out/<config>-sgn/. It needs a disk
#               image (scripts/test-sgn.sh)
#   sg          OS/2 image of Spec SG (B only): the servers of h10b and the
#               guest SG.EXE, which runs the probes of SG R1
#               (test/sg/image/); generated code in out/gen-sg/; images in
#               out/B-sg/. It needs a disk image (scripts/test-sg.sh)
#   h10a        OS/2 image of Spec H10, H10a (B only): the servers of h9b,
#               LIBPATH E:\ then D:\, the injected read failure of
#               servers/files/disco.c and the guest H10A.EXE (test/h10a/);
#               generated code in out/gen-h10a/; images in out/B-h10a/. It
#               needs a disk image (scripts/test-h10a.sh)
#   sgm         measurement image of Spec SG, R5 (B only): the servers of sg
#               with the guest SGM.EXE (test/sgm/); generated code in
#               out/gen-sgm/; images in out/B-sgm/ (scripts/test-sgm.sh)
#   h10am       measurement image of Spec H10, H10a (B only): the servers of
#               h10a without the injected failure, OS2_MEDIDAS in os2 and the
#               monitor, and CARGALAT.EXE, whose children come from E:
#               (test/h10am/); images in out/B-h10am/ (scripts/test-h10am.sh)
#   h10amd      as h10am, with the children in the bootfs (test/h10amd/);
#               images in out/B-h10amd/ (scripts/test-h10am.sh B N h10amd)
#   h10b        contrast image of Spec H10, H10b (B only): the servers of
#               h10a without the injected failure, the volume disk as C: and
#               E:, LIBPATH «.» then D:\, and the guest H10B.EXE (test/h10b/);
#               generated code in out/gen-h10b/; images in out/B-h10b/. It
#               needs a disk image (scripts/test-h10b.sh)
#   h10bi       image of the integrated test of Spec H10, H10b (B only): the
#               servers of h10b with the letters of D-288 and the guest
#               H10BI.EXE (test/h10bi/); generated code in out/gen-h10bi/;
#               images in out/B-h10bi/. It needs the disk prepared in ArcaOS
#               (scripts/test-h10bi.sh)
#   h10c        line input image of Spec H10, H10c (B only): the production
#               servers with console on COM1 and the PS/2 keyboard, and the
#               guest H10C.EXE, with H10LEE.EXE of R1 and H10SH.EXE in the
#               bootfs (test/h10c/); generated code in out/gen-h10c/; images
#               in out/B-h10c/ (scripts/test-h10c.sh)
#   h10cn       native line input image of Spec H10, H10c (A and B): the core
#               servers with console on COM1 and the PS/2 keyboard, and the
#               native reader h10cnc (test/h10cn/); generated code in
#               out/gen-h10cn/; images in out/<config>-h10cn/
#               (scripts/test-h10cn.sh)
#   h10dn       native image of Spec H10, H10d, d2, part 1c (A and B): the
#               servers of h10cn and the test personality h10dnper, which
#               calls text.break_take, interrupt.raise and interrupt.clear
#               on the native client h10dnc (test/h10dn/); generated code in
#               out/gen-h10dn/; images in out/<config>-h10dn/
#               (scripts/test-h10dn.sh)
#   h10de       test image of Spec H10, H10d, d2, part 2 e and f (B only): the
#               servers of h10c with the stop points P1 to P9 of the test
#               build and the guest H10DE.EXE (test/h10de/); generated code
#               in out/gen-h10de/; images in out/B-h10de/ (scripts/test-h10de.sh)
#   h10ds       contrast image of Spec H10, H10d, d3 (B only): the servers of
#               h10de and the launcher H10DS.EXE, which starts H10SIG2.EXE,
#               H10SIG3.EXE and H10SH.EXE with the bytes that ran in ArcaOS
#               (test/h10ds/); generated code in out/gen-h10ds/; images in
#               out/B-h10ds/ (scripts/test-h10ds.sh)
#   h10t        image of Spec H10, H10e (B only): the servers of h10b and the
#               launcher H10T.EXE, which runs the sessions S1, S2 and S3 of
#               H10SH.EXE from the disk (test/h10t/); generated code in
#               out/gen-h10t/; images in out/B-h10t/. It needs a disk image
#               (scripts/test-h10t.sh)
#   h10         image of Spec H10, H10e (B only): the console of H10, with
#               H10SH.EXE from the startup list, VGA and PS/2, and the disk as
#               E: (test/h10/imagen/); generated code in out/gen-h10/; images
#               in out/B-h10/. It needs a disk image (scripts/test-h10.sh)
#   h10mx       contrast image of the maintenance after H10c, item 3 (B
#               only): the servers of h10b with the injected read failure of
#               h10a, and the guest H10MX.EXE (test/h10mx/); generated code
#               in out/gen-h10mx/; images in out/B-h10mx/. It needs a disk
#               image (scripts/test-h10mx.sh)
#   h10dc       image of the gate of H10d (Spec H10, H10d, section 4; B
#               only): the servers of s10p, the monitor built with
#               OS2_PRUEBA_COMPUERTA and the test personality h10dctest
#               (test/h10dc/); generated code in out/gen-h10dc/; images in
#               out/B-h10dc/ (scripts/test-h10dc.sh)
#   h8v         VGA text image of Spec H8, R3: the production servers with
#               the VGA text backend in console (device_memory), the
#               personality h8vtest and its native process h8vnat (test/h8v/);
#               generated code in out/gen-h8v/; images in out/<config>-h8v/
#   h8t         PS/2 keyboard image of Spec H8, R4: as h8v, with the i8042
#               backend of console on the IRQ 1, the personality h8ttest and
#               its native process h8tnat (test/h8t/); generated code in
#               out/gen-h8t/; images in out/<config>-h8t/
#   h8i         interactive image of Spec H8, R5 (B only): the servers of
#               production with console on VGA and the PS/2 keyboard and
#               without COM1, and ECO.EXE (test/h8i/); generated code in
#               out/gen-h8i/; images in out/B-h8i/
#   s10n        native image of Spec S10: the test personality s10ntest and
#               its native processes (test/s10n/); generated code in
#               out/gen-s10n/; images in out/<config>-s10n/
# Incremental build (D-245): the build directory out/build-<config><suffix>/
# is kept between runs and CMake and ninja decide what to recompile; stubgen
# rewrites only the generated files whose content changed.
#   --limpio    deletes the build directory and the generated code and builds
#               from scratch: the baseline of each spec and the closing run
#               use it (ci.sh --limpio)
# Runs in the container; from macOS it re-runs itself there automatically.
# B also includes os2sel4.iso.

set -euo pipefail
source "$(dirname "$0")/common.sh"
container_exec "$0" "$@"

LIMPIO=0
if [ "${1:-}" = --limpio ]; then
    LIMPIO=1
    shift
fi

CONFIG=${1:-}
check_config "$CONFIG"
IMAGE=${2:-s1}
case "$IMAGE" in
    s1) SUFFIX=""; GEN="$ROOT/out/gen" ;;
    s3) SUFFIX="-s3"; GEN="$ROOT/out/gen-s3" ;;
    s7) SUFFIX="-s7"; GEN="$ROOT/out/gen-s7" ;;
    s5) SUFFIX="-s5"; GEN="$ROOT/out/gen-s5" ;;
    s8) SUFFIX="-s8"; GEN="$ROOT/out/gen-s8" ;;
    s9) SUFFIX="-s9"; GEN="$ROOT/out/gen-s9" ;;
    st) SUFFIX="-st"; GEN="$ROOT/out/gen-st" ;;
    i8) SUFFIX="-i8"; GEN="$ROOT/out/gen-i8"; I8_MODO=${3:-carga}
        case "$I8_MODO" in carga|reposo) ;; *) die "modo de i8: carga o reposo, no «${I8_MODO}»" ;; esac ;;
    s4) SUFFIX="-s4"; GEN="$ROOT/out/gen-s4"
        [ "$CONFIG" = B ] || die "la imagen s4 solo existe en B (el monitor necesita VT-x)" ;;
    s6b) SUFFIX="-s6b"; GEN="$ROOT/out/gen-s6b"
        [ "$CONFIG" = B ] || die "la imagen s6b solo existe en B (el monitor necesita VT-x)" ;;
    s9p) SUFFIX="-s9p"; GEN="$ROOT/out/gen-s9p"
        [ "$CONFIG" = B ] || die "la imagen s9p solo existe en B (el monitor necesita VT-x)" ;;
    s10) SUFFIX="-s10"; GEN="$ROOT/out/gen-s10"
        [ "$CONFIG" = B ] || die "la imagen s10 solo existe en B (el monitor necesita VT-x)" ;;
    s10n) SUFFIX="-s10n"; GEN="$ROOT/out/gen-s10n" ;;
    s10p) SUFFIX="-s10p"; GEN="$ROOT/out/gen-s10p"
        [ "$CONFIG" = B ] || die "la imagen s10p solo existe en B (el monitor necesita VT-x)" ;;
    s10a) SUFFIX="-s10a"; GEN="$ROOT/out/gen-s10a"
        [ "$CONFIG" = B ] || die "la imagen s10a solo existe en B (los espacios de invitado necesitan VT-x)" ;;
    s10w) SUFFIX="-s10w"; GEN="$ROOT/out/gen-s10w"
        [ "$CONFIG" = B ] || die "la imagen s10w solo existe en B (el monitor necesita VT-x)" ;;
    sm) SUFFIX="-sm"; GEN="$ROOT/out/gen-sm"
        [ "$CONFIG" = B ] || die "la imagen sm solo existe en B (el monitor necesita VT-x)" ;;
    s13) SUFFIX="-s13"; GEN="$ROOT/out/gen-s13"
        [ "$CONFIG" = B ] || die "la imagen s13 solo existe en B (el monitor necesita VT-x)" ;;
    s11) SUFFIX="-s11"; GEN="$ROOT/out/gen-s11"
        [ "$CONFIG" = B ] || die "la imagen s11 solo existe en B (el monitor necesita VT-x)" ;;
    s11n) SUFFIX="-s11n"; GEN="$ROOT/out/gen-s11n" ;;
    s12n) SUFFIX="-s12n"; GEN="$ROOT/out/gen-s12n" ;;
    h6s) SUFFIX="-h6s"; GEN="$ROOT/out/gen-h6s" ;;
    h8) SUFFIX="-h8"; GEN="$ROOT/out/gen" ;;
    h9) SUFFIX="-h9"; GEN="$ROOT/out/gen" ;;
    ahci) SUFFIX="-ahci"; GEN="$ROOT/out/gen" ;;
    h9a) SUFFIX="-h9a"; GEN="$ROOT/out/gen-h9a" ;;
    h9b) SUFFIX="-h9b"; GEN="$ROOT/out/gen-h9b"
        [ "$CONFIG" = B ] || die "la imagen h9b solo existe en B (el monitor necesita VT-x)" ;;
    h9bn) SUFFIX="-h9bn"; GEN="$ROOT/out/gen-h9bn" ;;
    h10a) SUFFIX="-h10a"; GEN="$ROOT/out/gen-h10a"
        [ "$CONFIG" = B ] || die "la imagen h10a solo existe en B (el monitor necesita VT-x)" ;;
    h10am) SUFFIX="-h10am"; GEN="$ROOT/out/gen-h10am"
        [ "$CONFIG" = B ] || die "la imagen h10am solo existe en B (el monitor necesita VT-x)" ;;
    h10amd) SUFFIX="-h10amd"; GEN="$ROOT/out/gen-h10amd"
        [ "$CONFIG" = B ] || die "la imagen h10amd solo existe en B (el monitor necesita VT-x)" ;;
    h10b) SUFFIX="-h10b"; GEN="$ROOT/out/gen-h10b"
        [ "$CONFIG" = B ] || die "la imagen h10b solo existe en B (el monitor necesita VT-x)" ;;
    h10bi) SUFFIX="-h10bi"; GEN="$ROOT/out/gen-h10bi"
        [ "$CONFIG" = B ] || die "la imagen h10bi solo existe en B (el monitor necesita VT-x)" ;;
    h9c) SUFFIX="-h9c"; GEN="$ROOT/out/gen-h9c"
        [ "$CONFIG" = B ] || die "la imagen h9c solo existe en B (el monitor necesita VT-x)" ;;
    h9cn) SUFFIX="-h9cn"; GEN="$ROOT/out/gen-h9cn" ;;
    h9cm) SUFFIX="-h9cm"; GEN="$ROOT/out/gen-h9cm" ;;
    h10bn) SUFFIX="-h10bn"; GEN="$ROOT/out/gen-h10bn" ;;
    h10c) SUFFIX="-h10c"; GEN="$ROOT/out/gen-h10c"
        [ "$CONFIG" = B ] || die "la imagen h10c solo existe en B (el monitor necesita VT-x)" ;;
    h10cn) SUFFIX="-h10cn"; GEN="$ROOT/out/gen-h10cn" ;;
    h10dn) SUFFIX="-h10dn"; GEN="$ROOT/out/gen-h10dn" ;;
    h10de) SUFFIX="-h10de"; GEN="$ROOT/out/gen-h10de"
        [ "$CONFIG" = B ] || die "la imagen h10de solo existe en B (el monitor necesita VT-x)" ;;
    h10ds) SUFFIX="-h10ds"; GEN="$ROOT/out/gen-h10ds"
        [ "$CONFIG" = B ] || die "la imagen h10ds solo existe en B (el monitor necesita VT-x)" ;;
    h10) SUFFIX="-h10"; GEN="$ROOT/out/gen-h10"
        [ "$CONFIG" = B ] || die "la imagen h10 solo existe en B (el monitor necesita VT-x)" ;;
    h10t) SUFFIX="-h10t"; GEN="$ROOT/out/gen-h10t"
        [ "$CONFIG" = B ] || die "la imagen h10t solo existe en B (el monitor necesita VT-x)" ;;
    h10mx) SUFFIX="-h10mx"; GEN="$ROOT/out/gen-h10mx"
        [ "$CONFIG" = B ] || die "la imagen h10mx solo existe en B (el monitor necesita VT-x)" ;;
    h10dc) SUFFIX="-h10dc"; GEN="$ROOT/out/gen-h10dc"
        [ "$CONFIG" = B ] || die "la imagen h10dc solo existe en B (el monitor necesita VT-x)" ;;
    h8v) SUFFIX="-h8v"; GEN="$ROOT/out/gen-h8v" ;;
    h8t) SUFFIX="-h8t"; GEN="$ROOT/out/gen-h8t" ;;
    h8i) SUFFIX="-h8i"; GEN="$ROOT/out/gen-h8i"
        [ "$CONFIG" = B ] || die "la imagen h8i solo existe en B (el monitor necesita VT-x)" ;;
    s12) SUFFIX="-s12"; GEN="$ROOT/out/gen-s12"
        [ "$CONFIG" = B ] || die "la imagen s12 solo existe en B (el monitor necesita VT-x)" ;;
    h5) SUFFIX="-h5"; GEN="$ROOT/out/gen-h5"
        [ "$CONFIG" = B ] || die "la imagen h5 solo existe en B (el monitor necesita VT-x)" ;;
    h6) SUFFIX="-h6"; GEN="$ROOT/out/gen-h6"
        [ "$CONFIG" = B ] || die "la imagen h6 solo existe en B (el monitor necesita VT-x)" ;;
    h6b) SUFFIX="-h6b"; GEN="$ROOT/out/gen-h6b"
        [ "$CONFIG" = B ] || die "la imagen h6b solo existe en B (el monitor necesita VT-x)" ;;
    h6ba) SUFFIX="-h6ba"; GEN="$ROOT/out/gen-h6ba"
        [ "$CONFIG" = B ] || die "la imagen h6ba solo existe en B (el monitor necesita VT-x)" ;;
    h6bm) SUFFIX="-h6bm"; GEN="$ROOT/out/gen-h6bm"
        [ "$CONFIG" = B ] || die "la imagen h6bm solo existe en B (el monitor necesita VT-x)" ;;
    h6bk) SUFFIX="-h6bk"; GEN="$ROOT/out/gen-h6bk"
        [ "$CONFIG" = B ] || die "la imagen h6bk solo existe en B (el monitor necesita VT-x)" ;;
    h7) SUFFIX="-h7"; GEN="$ROOT/out/gen-h7"
        [ "$CONFIG" = B ] || die "la imagen h7 solo existe en B (el monitor necesita VT-x)" ;;
    h7m) SUFFIX="-h7m"; GEN="$ROOT/out/gen-h7m"
        [ "$CONFIG" = B ] || die "la imagen h7m solo existe en B (el monitor necesita VT-x)" ;;
    h7b) SUFFIX="-h7b"; GEN="$ROOT/out/gen-h7b"
        [ "$CONFIG" = B ] || die "la imagen h7b solo existe en B (el monitor necesita VT-x)" ;;
    sg) SUFFIX="-sg"; GEN="$ROOT/out/gen-sg"
        [ "$CONFIG" = B ] || die "la imagen sg solo existe en B (el monitor necesita VT-x)" ;;
    sgm) SUFFIX="-sgm"; GEN="$ROOT/out/gen-sgm"
        [ "$CONFIG" = B ] || die "la imagen sgm solo existe en B (el monitor necesita VT-x)" ;;
    sgn) SUFFIX="-sgn"; GEN="$ROOT/out/gen-sgn" ;;
    lbm) SUFFIX="-lbm"; GEN="$ROOT/out/gen-lbm" ;;
    h9cms) SUFFIX="-h9cms"; GEN="$ROOT/out/gen-h9cms" ;;
    lbo) SUFFIX="-lbo"; GEN="$ROOT/out/gen-lbo"
        [ "$CONFIG" = B ] || die "la imagen lbo solo existe en B (el monitor necesita VT-x)" ;;
    n4) SUFFIX="-n4"; GEN="$ROOT/out/gen-n4"
        [ "$CONFIG" = B ] || die "la imagen n4 solo existe en B (el monitor necesita VT-x)" ;;
    *) die "imagen desconocida «${IMAGE}» (use s3, s4, s5, s6b, s7, s8, s9, s9p, st, s10, s10n, s10p, s10a, s10w, sm, s13, s11, s11n, s12, s12n, h5, n4, h6s, h6, h6b, h6ba, h6bm, h6bk, h7, h7m, h7b, h8, h8v, h8t, h8i, h9, h9a, h9b, h9bn, h9c, h9cn, h9cm, h10a, h10am, h10amd, h10b, h10bi, h10bn, h10c, h10cn, h10mx, h10dc, h10dn, h10de, h10ds, h10t, h10, sg, sgm, sgn, lbm, lbo, h9cms, i8 u omítala)" ;;
esac

BUILD_DIR="$ROOT/out/build-$CONFIG$SUFFIX"
OUT_DIR="$ROOT/out/$CONFIG$SUFFIX"

# The images are always rebuilt from the build directory; only --limpio
# starts it and the generated code from scratch (D-245).
if [ "$LIMPIO" = 1 ]; then
    rm -rf "$BUILD_DIR" "$GEN" "$ROOT/out/gen"
fi
rm -rf "$OUT_DIR"
mkdir -p "$BUILD_DIR" "$OUT_DIR"

# The stamp of this build for scripts/preflight.py: the fingerprint of the
# inputs of the generated code (I-13) and the digest of every source, taken
# before stubgen and written only if the whole build passes. It stops here if a
# source changed with a date from before the last build: ninja would skip it.
HUELLA=$(python3 -I "$ROOT/scripts/preflight.py" --huella "$BUILD_DIR")
rm -f "$BUILD_DIR/huella.txt"

# Code generated from idl/ and api/ (S2, R8), before building. The S3 image
# adds the IDL of the echo services and uses test/s3/servers.toml (S3, R9).
"$ROOT/scripts/stubgen.sh"
if [ "$IMAGE" = s3 ]; then
    python3 "$ROOT/tools/stubgen/stubgen.py" --idl "$ROOT/idl" --idl "$ROOT/test/s3/idl" --api "$ROOT/api" \
        --servers "$ROOT/test/s3/servers.toml" --out "$GEN"
elif [ "$IMAGE" = s7 ]; then
    # The S7 image uses the S3 memory and OS/2 echoes (S7, R5).
    python3 "$ROOT/tools/stubgen/stubgen.py" --idl "$ROOT/idl" --idl "$ROOT/test/s3/idl" --api "$ROOT/api" \
        --servers "$ROOT/test/s7/servers.toml" --out "$GEN"
elif [ "$IMAGE" = s5 ]; then
    # The S5 image uses the production IDL with test/s5/servers.toml (S5, R6).
    python3 "$ROOT/tools/stubgen/stubgen.py" --idl "$ROOT/idl" --api "$ROOT/api" \
        --servers "$ROOT/test/s5/servers.toml" --out "$GEN"
elif [ "$IMAGE" = s9 ]; then
    # The S9 image adds the test service s9ctl (Spec S9, R5).
    python3 "$ROOT/tools/stubgen/stubgen.py" --idl "$ROOT/idl" --idl "$ROOT/test/s9/idl" --api "$ROOT/api" \
        --servers "$ROOT/test/s9/servers.toml" --out "$GEN"
elif [ "$IMAGE" = st ]; then
    # The ST image adds the test service stctl (Spec ST, R4).
    python3 "$ROOT/tools/stubgen/stubgen.py" --idl "$ROOT/idl" --idl "$ROOT/test/st/idl" --api "$ROOT/api" \
        --servers "$ROOT/test/st/servers.toml" --out "$GEN"
elif [ "$IMAGE" = i8 ]; then
    # The image i8 (bounded diagnosis of I-8, step 2) uses the production IDL
    # with test/i8/servers.toml.
    python3 "$ROOT/tools/stubgen/stubgen.py" --idl "$ROOT/idl" --api "$ROOT/api" \
        --servers "$ROOT/test/i8/servers.toml" --out "$GEN"
elif [ "$IMAGE" = s8 ]; then
    # The S8 image uses the production IDL with test/s8/servers.toml (S8, R8).
    python3 "$ROOT/tools/stubgen/stubgen.py" --idl "$ROOT/idl" --api "$ROOT/api" \
        --servers "$ROOT/test/s8/servers.toml" --out "$GEN"
elif [ "$IMAGE" = s4 ]; then
    # The S4 image uses the production IDL with test/s4/servers.toml (S4, R6).
    python3 "$ROOT/tools/stubgen/stubgen.py" --idl "$ROOT/idl" --api "$ROOT/api" \
        --servers "$ROOT/test/s4/servers.toml" --out "$GEN"
elif [ "$IMAGE" = s6b ]; then
    # The S6b image uses the production IDL with test/s6b/servers.toml (S6b, R8).
    python3 "$ROOT/tools/stubgen/stubgen.py" --idl "$ROOT/idl" --api "$ROOT/api" \
        --servers "$ROOT/test/s6b/servers.toml" --out "$GEN"
elif [ "$IMAGE" = s10 ] || [ "$IMAGE" = s10n ] || [ "$IMAGE" = s10p ] || [ "$IMAGE" = s10a ] || [ "$IMAGE" = s10w ] || [ "$IMAGE" = sm ] || [ "$IMAGE" = s13 ] || [ "$IMAGE" = s12 ] || [ "$IMAGE" = s12n ] || [ "$IMAGE" = h5 ] || [ "$IMAGE" = n4 ] || [ "$IMAGE" = h6s ] || [ "$IMAGE" = h8v ] || [ "$IMAGE" = h8t ] || [ "$IMAGE" = h8i ] || [ "$IMAGE" = h6 ] || [ "$IMAGE" = h6b ] || [ "$IMAGE" = h6ba ] || [ "$IMAGE" = h6bm ] || [ "$IMAGE" = h6bk ] || [ "$IMAGE" = h7 ] || [ "$IMAGE" = h7m ] || [ "$IMAGE" = h7b ] || [ "$IMAGE" = h9a ] || [ "$IMAGE" = h9b ] || [ "$IMAGE" = h9bn ] || [ "$IMAGE" = h9c ] || [ "$IMAGE" = h9cn ] || [ "$IMAGE" = h9cm ] || [ "$IMAGE" = h10a ] || [ "$IMAGE" = h10am ] || [ "$IMAGE" = h10amd ] || [ "$IMAGE" = h10b ] || [ "$IMAGE" = h10bi ] || [ "$IMAGE" = h10bn ] || [ "$IMAGE" = h10c ] || [ "$IMAGE" = h10cn ] || [ "$IMAGE" = h10mx ] || [ "$IMAGE" = h10dc ] || [ "$IMAGE" = h10dn ] || [ "$IMAGE" = h10de ] || [ "$IMAGE" = h10ds ] || [ "$IMAGE" = h10t ] || [ "$IMAGE" = sgm ] || [ "$IMAGE" = sgn ] || [ "$IMAGE" = lbm ] || [ "$IMAGE" = lbo ]; then
    # The S10, SM, S13, S12, h5, n4, h6s, h6, h6b, h6ba, h6bm, h6bk, h7, h7m, h7b, h9a, h9b, h9bn, h9c, h9cn, h9cm, h10a, h10am, h10amd, h10b, h10bi, h10bn, h10c, h10cn, h10mx, h10dc, h10dn, h10de, h10ds, h10t, sgm, sgn, lbm and lbo images use the production IDL with test/<image>/servers.toml.
    python3 "$ROOT/tools/stubgen/stubgen.py" --idl "$ROOT/idl" --api "$ROOT/api" \
        --servers "$ROOT/test/$IMAGE/servers.toml" --out "$GEN"
elif [ "$IMAGE" = h9cms ]; then
    # The image h9cms is h9cm with the stamps of Spec SB: the same servers.toml.
    python3 "$ROOT/tools/stubgen/stubgen.py" --idl "$ROOT/idl" --api "$ROOT/api" \
        --servers "$ROOT/test/h9cm/servers.toml" --out "$GEN"
elif [ "$IMAGE" = sg ]; then
    # The image sg uses the production IDL with test/sg/image/servers.toml:
    # test/sg/ holds the probes of SG R1.
    python3 "$ROOT/tools/stubgen/stubgen.py" --idl "$ROOT/idl" --api "$ROOT/api" \
        --servers "$ROOT/test/sg/image/servers.toml" --out "$GEN"
elif [ "$IMAGE" = h10 ]; then
    # The image h10 uses the production IDL with test/h10/imagen/servers.toml
    # (Spec H10, H10e): test/h10/ holds the probes of H10 R1.
    python3 "$ROOT/tools/stubgen/stubgen.py" --idl "$ROOT/idl" --api "$ROOT/api" \
        --servers "$ROOT/test/h10/imagen/servers.toml" --out "$GEN"
elif [ "$IMAGE" = s11n ]; then
    # The native S11 image adds the test service sinkctl (Spec S11, R4).
    python3 "$ROOT/tools/stubgen/stubgen.py" --idl "$ROOT/idl" --idl "$ROOT/test/s11/idl" --api "$ROOT/api" \
        --api "$ROOT/test/s11/api" --servers "$ROOT/test/s11n/servers.toml" --out "$GEN"
elif [ "$IMAGE" = s11 ]; then
    # The S11 image adds the test service sinkctl and the test API SINKAPI (Spec S11, R3).
    python3 "$ROOT/tools/stubgen/stubgen.py" --idl "$ROOT/idl" --idl "$ROOT/test/s11/idl" --api "$ROOT/api" \
        --api "$ROOT/test/s11/api" --servers "$ROOT/test/s11/servers.toml" --out "$GEN"
    # SINKAPI.DLL: only the stubs, like the DLLs of scripts/guest.sh.
    wasm -q -fo="$ROOT/out/guest/sinkapi_stubs.o" "$GEN/guest/sinkapi_stubs.asm"
    cat > "$ROOT/out/guest/sinkapi.lnk" <<LNK
system os2v2_dll
option quiet
option internalrelocs
option togglerelocs
option offset=0x1E800000
name $ROOT/out/guest/SINKAPI.DLL
file $ROOT/out/guest/sinkapi_stubs.o
@$GEN/guest/sinkapi_exports.lnk
LNK
    wlink @"$ROOT/out/guest/sinkapi.lnk"
elif [ "$IMAGE" = s9p ]; then
    # The image s9p uses the production IDL with test/s9p/servers.toml (S9, R7).
    python3 "$ROOT/tools/stubgen/stubgen.py" --idl "$ROOT/idl" --api "$ROOT/api" \
        --servers "$ROOT/test/s9p/servers.toml" --out "$GEN"
fi

cmake -S "$ROOT" -B "$BUILD_DIR" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$ROOT/kernel/seL4/gcc.cmake" \
    -DCROSS_COMPILER_PREFIX= \
    -DOS2SEL4_IMAGE="$IMAGE" \
    -DOS2SEL4_GEN="$GEN" \
    ${I8_MODO:+-DI8_MODO="$I8_MODO"} \
    -C "$ROOT/configs/$CONFIG.cmake"
ninja -C "$BUILD_DIR"

# Multiboot images (ELF32 kernel and root task) and ELF with symbols for gdb.
cp "$BUILD_DIR/images/kernel-x86_64-pc99" "$OUT_DIR/kernel.elf32"
cp "$BUILD_DIR/images/roottask-image-x86_64-pc99" "$OUT_DIR/roottask.elf"
cp "$BUILD_DIR/kernel/kernel.elf" "$OUT_DIR/kernel.elf"

# B boots in Fusion with BIOS firmware: an ISO with GRUB that loads the same
# images through multiboot. The ELF32 kernel of B leaves a hole between
# .boot.bss and .text; without --quirk-modules-after-kernel GRUB puts the root
# task there and seL4 fails with «mods_end_paddr > boot_state.ki_p_reg.end».
# SOURCE_DATE_EPOCH pins the ISO dates to the last commit, so two builds of
# the same commit give the same file.
if [ "$CONFIG" = B ]; then
    ISO_ROOT="$BUILD_DIR/iso"
    mkdir -p "$ISO_ROOT/boot/grub"
    cp "$OUT_DIR/kernel.elf32" "$OUT_DIR/roottask.elf" "$ISO_ROOT/boot/"
    cat > "$ISO_ROOT/boot/grub/grub.cfg" <<GRUB
set timeout=0
set default=0
menuentry "os2sel4 B" {
    multiboot --quirk-modules-after-kernel /boot/kernel.elf32 $KERNEL_CMDLINE
    module /boot/roottask.elf
}
GRUB
    SOURCE_DATE_EPOCH=$(git -c safe.directory="$ROOT" -C "$ROOT" log -1 --format=%ct)
    export SOURCE_DATE_EPOCH
    # SOURCE_DATE_EPOCH alone does not pin the dates xorriso receives from
    # grub-mkrescue: the file dates, the volume dates and the UUID (derived
    # from a date) are passed explicitly.
    ISO_UUID=$(date -u -d "@$SOURCE_DATE_EPOCH" +%Y%m%d%H%M%S00)
    grub-mkrescue -d /usr/lib/grub/i386-pc -o "$OUT_DIR/os2sel4.iso" "$ISO_ROOT" -- \
        -volume_date all_file_dates "=$SOURCE_DATE_EPOCH" \
        -volume_date c "=$SOURCE_DATE_EPOCH" \
        -volume_date m "=$SOURCE_DATE_EPOCH" \
        -volume_date uuid "$ISO_UUID" 2>&1 \
        | grep -v '^xorriso : UPDATE' || true
    [ -f "$OUT_DIR/os2sel4.iso" ] || die "grub-mkrescue no produjo out/B/os2sel4.iso"
fi

echo "$HUELLA" > "$BUILD_DIR/huella.txt"

echo "Imágenes de $CONFIG ($IMAGE) en out/$CONFIG$SUFFIX/:"
ls -l "$OUT_DIR"
