#!/usr/bin/env python3
"""Keys and contrast of the image h10ds (Spec H10, H10d, section 6; d3, steps
2 and 3; test/h10ds/README.md).

Usage:
  h10ds.py teclas vnc PORT COM1_LOG OUT_DIR
  h10ds.py comprobar COM1_LOG COM2_LOG CPIO_DIR OUT_DIR

teclas follows COM1, where the probes write their instructions (handle 2)
and their records (handle 1), and answers each instruction once, after it
appears and never by a fixed time, by the VNC of the VM on 127.0.0.1:PORT:
  «KID <case>: WAITING. Press Ctrl+C once now.»               Ctrl+C
  «KID: inside the handler ... Press Ctrl+C once more NOW»     Ctrl+C
  «KID <case>: now type z and Enter.»                          z, Enter
  «PARENT: the child has ended. Press Ctrl+C once now.»        Ctrl+C
These are the instructions that the operator followed in ArcaOS
(docs/investigacion/h10/2026-12-20-pre-h10c/arcaos.md, 3.2, and
2026-12-21-pre-h10c-2/arcaos.md, 3.1). After the line «S0 H10DS.sh
dir_rc=...» it plays the session of H10SH.EXE (criterion 7) step by step.
Leaves teclas.txt in OUT_DIR.

comprobar checks the SHA-256 of the four binaries in the CPIO,
contrasts every case with SIG2.TXT and SIG3.TXT (values and order, without
times, version, CPU or the path of the module), checks the order that the
times of the run give and, in m0, m1, m2, f2, f6 and r1, where those times
can be equal, the order of the events of COM2, the session of H10SH.EXE and, at the end, that no
process, wait or mark is left. Leaves comprobacion.txt and contraste.txt in
OUT_DIR and exits with 0 if all match.
"""

import difflib
import hashlib
import re
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "scripts"))
from h10c import Vnc, com1  # noqa: E402
from h10t import H10SH_SHA  # noqa: E402

SIG2_TXT = ROOT / "docs/investigacion/h10/2026-12-20-pre-h10c/arcaos/salida/SIG2.TXT"
SIG3_TXT = ROOT / "docs/investigacion/h10/2026-12-21-pre-h10c-2/arcaos/salida/SIG3.TXT"

# The probes that ran in ArcaOS (out/borrador-h10-2026-12-15/H10d-d3-claude-code.txt,
# step 2; SHA256.TXT of the first session), and H10SH.EXE 0.2 (Spec H10SH, 6; D-355).
SHA256 = {
    "H10SIG2.EXE": "8404d57a993f946985eb703f9d3e0f17c903cbdb14635f775eee57d053c24678",
    "H10SIG3.EXE": "9c631e051eb7abbb9436387e69c5e9fce19e2c0f79d93c6b8e5713dd0070f0c7",
    "H10KID.EXE": "3ff90202bdf5b1875551a4594a44ed4b74a8a5c302ed7b7e3024ec0e42f8a793",
    "H10SH.EXE": H10SH_SHA,
}

CASES = {"H10SIG2": ["auto", "m0", "m1", "m2", "f1", "f2", "f3", "f4", "n1", "n2", "n3", "b1", "b2"],
         "H10SIG3": ["a3", "a4", "a5", "m4", "f5", "f6", "r1", "r2", "r3"]}

# --- Keys --------------------------------------------------------------------------------

def tokens(texto):
    """Each key of texto as a list of names held together: <ret>, <ctrl-x>,
    upper case letters with Shift, and the other characters as they are."""
    out = []
    for m in re.finditer(r"<([a-z-]+)>|(.)", texto, re.S):
        nombre, c = m.group(1), m.group(2)
        if nombre is not None:
            out.append(["ctrl", nombre[5:]] if nombre.startswith("ctrl-") else [nombre])
        elif c.isupper():
            out.append(["shift", c.lower()])
        else:
            out.append([c])
    return out


# Instructions of the probes, answered at every appearance.
REGLAS = [
    (r"KID \w+: WAITING\. Press Ctrl\+C once now\.", "<ctrl-c>"),
    (r"Press Ctrl\+C once more NOW", "<ctrl-c>"),
    (r"KID \w+: now type z and Enter\.", "z<ret>"),
    (r"PARENT: the child has ended\. Press Ctrl\+C once now\.", "<ctrl-c>"),
]
INICIO_SH = r"S0 H10DS\.sh dir_rc=\d+\r?\n"
PROMPT = r"\[D:\\\]"
# The session of H10SH.EXE, in order (step 3 of the borrador of d3).
SESION_SH = [
    (PROMPT, "<ctrl-c>"),                                     # 1. Ctrl+C at the prompt
    (PROMPT, "ver<ret>"),                                     #    another prompt; VER
    (r"H10SH 0\.2[^\n]*\n" + PROMPT, "H10KID sig sh.leer leer nada<ret>"),
    (r"ESPERANDO: pulse Ctrl\+C una vez", "<ctrl-c>"),       # 2. Ctrl+C at ESPERANDO
    (PROMPT, "H10KID sig sh.bucle bucle nada<ret>"),
    (r"ESPERANDO: pulse Ctrl\+C una vez", "<ctrl-c>"),       #    a loop without reads
    (PROMPT, "ver<ret>"),                                     #    a later command
    (r"H10SH 0\.2[^\n]*\n" + PROMPT, "exit<ret>"),            # 3. EXIT
]
FIN = r"S0 H10DS\.fin ok=1"


def teclas(args):
    modo, puerto, log, out = args
    if modo != "vnc":
        raise SystemExit("h10ds.py teclas: solo vnc (B)")
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    k = Vnc(int(puerto))
    reglas = [(re.compile(p), t) for p, t in REGLAS]
    pos, paso, ok, t0 = 0, -1, True, time.time()
    ultimo = time.time()
    with open(out / "teclas.txt", "w") as r:
        while True:
            texto = com1(log)
            if re.compile(FIN).search(texto, pos):
                break
            if time.time() - ultimo > 300:
                r.write(f"FALLA sin marca nueva en 300 s después de {pos}\n")
                ok = False
                break
            if paso < 0:
                candidatos = [(m, t, p.pattern) for p, t in reglas if (m := p.search(texto, pos))]
                m_sh = re.compile(INICIO_SH).search(texto, pos)
                if m_sh and all(m_sh.start() < m.start() for m, _, _ in candidatos):
                    pos, paso, ultimo = m_sh.end(), 0, time.time()
                    r.write(f"{time.time() - t0:8.1f} s  inicio de H10SH en {m_sh.start()}\n")
                    continue
                if not candidatos:
                    time.sleep(0.1)
                    continue
                m, texto_teclas, patron = min(candidatos, key=lambda c: c[0].start())
            else:
                if paso == len(SESION_SH):
                    time.sleep(0.2)
                    continue
                patron, texto_teclas = SESION_SH[paso]
                m = re.compile(patron).search(texto, pos)
                if m is None:
                    time.sleep(0.1)
                    continue
                paso += 1
            pos, ultimo = m.end(), time.time()
            time.sleep(0.15)
            combos = tokens(texto_teclas)
            for c in combos:
                k.tecla(c)
            r.write(f"{time.time() - t0:8.1f} s  marca {m.group(0)!r} en {m.start()}: {texto_teclas!r}\n")
            r.flush()
        if ok and paso != len(SESION_SH):
            r.write(f"FALLA la sesión de H10SH quedó en el paso {paso} de {len(SESION_SH)}\n")
            ok = False
    print(f"h10ds teclas: {'ok' if ok else 'FALLA'} ({out / 'teclas.txt'})")
    return 0 if ok else 1


# --- Contrast ----------------------------------------------------------------------------

RE_LINEA = re.compile(r"S0 (\w+)\.(\S+) (\w+)=(.*?)\r?$", re.M)
# Not compared: times (QSV_MS_COUNT and durations), the number of sleeps of
# 100 ms, and the header (version, CPU) and the path of the module.
NO_COMPARA = re.compile(r"^t_|_t$|_t_|_ms$|^sleeps$|^module$")
# Spec H10, «sleeps_interrupted in the contrast of d3»: in m4, f5 and r3
# thread 1 of H10SIG3 repeats DosSleep(100) and counts the calls that do not
# return 0. The probe does not control whether the key comes during a sleep
# (322) or between two (a sleep that ended returns 0 and the signal comes at
# its return); h10de forces both orders, p1.sleep (322) and p3.sleep (0). The
# field is not compared with ArcaOS there: it must be 0 or 1, and both values
# are written.
SLEEPS_LIBRE = {("H10SIG3", c) for c in ("m4", "f5", "r3")}


def corridas(texto, probe):
    """{case: [runs]}: one run per «S0 <probe>.cabecera» line, each a list of
    (process, case, field, value) up to the next header of the probe; process
    P for the parent, K for the child."""
    out, actual = {}, None
    for p, caso, campo, valor in RE_LINEA.findall(texto):
        if p == probe and caso == "cabecera":
            actual = []
            continue
        if actual is None or p not in (probe, probe + "K"):
            continue
        actual.append(("K" if p.endswith("K") else "P", caso, campo, valor))
        if p == probe and caso not in ("prep", "fin", "cabecera"):
            out.setdefault(caso, [])
            if not out[caso] or out[caso][-1] is not actual:
                out[caso].append(actual)
    return out


def comparables(corrida, proceso, sin_sleeps=False):
    """The compared (case, field, value) of one process, in order. kid_t_timer
    is a time, or 0 when the timer never asked: it becomes kid_timer_asked.
    With sin_sleeps, sleeps_interrupted is left out (SLEEPS_LIBRE)."""
    out = []
    for p, caso, campo, valor in corrida:
        if p != proceso or (sin_sleeps and campo == "sleeps_interrupted"):
            continue
        if campo == "kid_t_timer":
            out.append((caso, "kid_timer_asked", "1" if valor != "0" else "0"))
        elif not NO_COMPARA.search(campo):
            out.append((caso, campo, valor))
    return out


def tiempos(corrida):
    return {(p, campo): int(v) for p, _, campo, v in corrida if re.fullmatch(r"\d+", v)}


def orden(caso, t):
    """The order that the borrador of d3 requires, from the times of one run.
    Returns (rule, holds) or None when the case has no rule."""
    g = lambda p, c: t.get((p, c))   # noqa: E731
    if caso in ("m0", "m1", "m2", "f2", "f6", "r1"):
        a, s, b = g("K", "kid_t_end"), g("P", "parent_sig1_t"), g("P", "t_return")
        return ("fin del hijo <= señal del padre <= retorno de DosExecPgm",
                None not in (a, s, b) and a <= s <= b, f"{a} {s} {b}")
    if caso in ("m4", "f5", "r3"):
        s, a = g("P", "parent_sig1_t"), g("K", "kid_t_end")
        return ("señal del padre < fin del hijo", None not in (s, a) and s < a, f"{s} {a}")
    if caso == "a3":
        s, f = g("K", "kid_sig2_t"), g("K", "kid_first_t_leave")
        return ("segunda señal < fin del primer manejador", None not in (s, f) and s < f, f"{s} {f}")
    if caso == "a4":
        s, f = g("K", "kid_sig2_t"), g("K", "kid_first_t_leave")
        return ("fin del primer manejador <= segunda señal", None not in (s, f) and f <= s, f"{f} {s}")
    if caso == "a5":
        pr, s, ack, f = (g("K", "kid_first_t_prompt"), g("K", "kid_sig2_t"), g("K", "kid_first_t_ack"),
                         g("K", "kid_first_t_leave"))
        ok = None not in (pr, s, ack, f) and pr + 5000 <= s <= ack and s < f
        return ("pedido + 5000 ms (inicio del reconocimiento) <= segunda señal <= retorno del "
                "reconocimiento, y < fin del manejador", ok, f"{pr} {s} {ack} {f}")
    return None


# Spec H10, «Difference found in d3»: in these cases the three times of the
# order rule may be equal, by the resolution of the clock (in the runs the
# times advance in steps of about 31 ms), so the times
# do not tell the order apart. The order is also required in the events of
# COM2: the end of the child, then the delivery of the signal to the parent.
ORDEN_COM2 = {("H10SIG2", c) for c in ("m0", "m1", "m2", "f2")} | {("H10SIG3", c) for c in ("f6", "r1")}


def orden_com2(com2):
    """{(probe, case): (holds, detail)} for the cases of ORDEN_COM2. The
    children of the launcher (pid 1) come in the order of CASES; the child of
    a probe is the program that it starts."""
    lineas = com2.splitlines()
    hijos_de = {}
    for i, l in enumerate(lineas):
        m = re.match(r"os2: execpgm \S+ pid=(\d+) padre=(\d+) ", l)
        if m:
            hijos_de.setdefault(m.group(2), []).append(m.group(1))
    casos = [(p, c) for p in ("H10SIG2", "H10SIG3") for c in CASES[p]]
    out = {}
    for (probe, caso), padre in zip(casos, hijos_de.get("1", [])):
        if (probe, caso) not in ORDEN_COM2:
            continue
        hijo = (hijos_de.get(padre) or [None])[0]
        fin = next((i for i, l in enumerate(lineas) if re.match(rf"os2: fin pid={hijo} ", l)), None)
        entrega = next((i for i, l in enumerate(lineas) if re.match(rf"os2: senal entregar pid={padre} tipo=1$", l)),
                       None)
        out[(probe, caso)] = (None not in (fin, entrega) and fin < entrega,
                              f"padre pid {padre}, hijo pid {hijo}: fin en la línea {None if fin is None else fin + 1}, "
                              f"entrega en la línea {None if entrega is None else entrega + 1}")
    return out


def sha_cpio(cpio, anotar):
    for nombre, esperado in SHA256.items():
        f = Path(cpio) / nombre
        visto = hashlib.sha256(f.read_bytes()).hexdigest() if f.exists() else "ausente"
        anotar(visto == esperado, f"SHA-256 de {nombre} en el CPIO: {visto}")


def contrastar(texto, anotar, tabla, com2=""):
    for probe, archivo in (("H10SIG2", SIG2_TXT), ("H10SIG3", SIG3_TXT)):
        arca = corridas(archivo.read_text(encoding="latin-1"), probe)
        nuestra = corridas(texto, probe)
        for caso in CASES[probe]:
            corr_a, corr_o = arca.get(caso, []), nuestra.get(caso, [])
            if not corr_a:
                anotar(False, f"{probe} {caso}: sin corrida en {archivo.name}")
                continue
            if len(corr_o) != 1:
                anotar(False, f"{probe} {caso}: {len(corr_o)} corridas en os2sel4, se espera 1")
                continue
            o = corr_o[0]
            for i, a in enumerate(corr_a):
                etiqueta = f"{probe} {caso}" + (f" (corrida {i + 1} de ArcaOS)" if len(corr_a) > 1 else "")
                for proceso, nombre in (("P", "padre"), ("K", "hijo")):
                    libre = (probe, caso) in SLEEPS_LIBRE
                    ca, co = comparables(a, proceso, libre), comparables(o, proceso, libre)
                    tabla.append(f"== {etiqueta}, {nombre}")
                    for linea in difflib.unified_diff([f"{c}.{f}={v}" for c, f, v in ca],
                                                      [f"{c}.{f}={v}" for c, f, v in co],
                                                      "ArcaOS", "os2sel4", n=0, lineterm=""):
                        tabla.append("   " + linea)
                    anotar(ca == co, f"{etiqueta}, {nombre}: {len(ca)} valores en ArcaOS, {len(co)} en os2sel4"
                           + ("" if ca == co else ", DIFIEREN (contraste.txt)"))
                r = orden(caso, tiempos(a))
                if r and i == 0:
                    tabla.append(f"   orden en ArcaOS: {r[0]}: {r[2]} -> {'sí' if r[1] else 'no'}")
            if (probe, caso) in SLEEPS_LIBRE:
                valor = lambda c: next((v for p, _, f, v in c if p == "P" and f == "sleeps_interrupted"),  # noqa: E731
                                       None)
                anotar(valor(o) in ("0", "1"),
                       f"{probe} {caso}, sleeps_interrupted no se compara: 0 o 1; os2sel4 {valor(o)}, "
                       f"ArcaOS {', '.join(str(valor(a)) for a in corr_a)}")
            r = orden(caso, tiempos(o))
            if r:
                anotar(r[1], f"{probe} {caso}, orden: {r[0]} (os2sel4: {r[2]})")
            if (probe, caso) in ORDEN_COM2:
                ok, detalle = orden_com2(com2).get((probe, caso), (False, "sin eventos en COM2"))
                anotar(ok, f"{probe} {caso}, orden en COM2: fin del hijo antes de la entrega al padre ({detalle})")


def sesion_sh(texto, anotar):
    m = re.search(INICIO_SH, texto)
    if m is None:
        anotar(False, "H10SH: sin la línea «S0 H10DS.sh dir_rc»")
        return
    s = texto[m.end():]
    prompts = [p for p in re.finditer(PROMPT, s)]
    anotar(len(prompts) >= 2, f"H10SH: {len(prompts)} prompts")
    if len(prompts) < 2:
        return
    entre = s[prompts[0].end():prompts[1].start()].strip()
    anotar(entre == "", f"H10SH 1: Ctrl+C en el prompt da otro prompt sin mensaje (entre ambos: {entre!r})")
    anotar(re.search(r"ver\r?\n\s*H10SH 0\.2 ", s) is not None, "H10SH 1: VER responde después")
    for caso in ("leer", "bucle"):
        mm = re.search(rf"H10KID sig sh\.{caso} {caso} nada\r?\n(.*?){PROMPT}", s, re.S)
        cuerpo = mm.group(1) if mm else ""
        lineas = [x.strip() for x in cuerpo.splitlines() if x.strip()]
        esperado = ["ESPERANDO: pulse Ctrl+C una vez", "H10SH: program ended, codeTerminate=3 codeResult=0"]
        anotar(lineas == esperado, f"H10SH sh.{caso}: {lineas!r}")
    anotar(len(re.findall(r"ver\r?\n\s*H10SH 0\.2 ", s)) == 2, "H10SH: el VER posterior responde")
    anotar(re.search(r"exit\r?\n", s) is not None, "H10SH: EXIT")


def final(texto, com2, anotar):
    v = {(c, f): x for p, c, f, x in RE_LINEA.findall(texto) if p == "H10DS"}
    for probe, casos in (("sig2", CASES["H10SIG2"]), ("sig3", CASES["H10SIG3"])):
        for caso in casos:
            c = f"{probe}.{caso}"
            vals = {f: v.get((c, f)) for f in ("exec_rc", "code_terminate", "code_result", "unset_rc")}
            anotar(vals == {"exec_rc": "0", "code_terminate": "0x00000000", "code_result": "0x00000000",
                            "unset_rc": "0"}, f"H10DS {c}: {vals} signals={v.get((c, 'signals'))}")
    sh = {f: v.get(("sh", f)) for f in ("exec_rc", "code_terminate", "code_result")}
    anotar(sh == {"exec_rc": "0", "code_terminate": "0x00000000", "code_result": "0x00000000"},
           f"H10DS sh (EXIT termina con 0): {sh}")
    anotar(v.get(("fin", "ok")) == "1", "H10DS fin ok=1")
    inicios = len(re.findall(r"^os2: (exec|execpgm) ", com2, re.M))
    fines = len(re.findall(r"^os2: fin pid=", com2, re.M))
    anotar(inicios == fines, f"COM2: procesos iniciados {inicios}, terminados {fines}")
    anotar(re.search(r"^os2: fin pid=1 motivo=exit codigo=0\r?$", com2, re.M) is not None,
           "COM2: os2: fin pid=1 motivo=exit codigo=0")
    rx = re.compile(r"^(\w+): prueba diferidas=(\d+) respondidas=(\d+) descartadas=(\d+) pendientes=(\d+) "
                    r"marcas=(\d+)\r?$", re.M)
    ultimas = {}
    for m in rx.finditer(com2):
        ultimas[m.group(1)] = tuple(int(x) for x in m.groups()[1:])
    for s in ("console", "pipes", "time", "os2"):
        c = ultimas.get(s)
        ok = c is not None and c[0] == c[1] + c[2] and c[3] == 0 and c[4] == 0
        anotar(ok, f"contadores {s}: " + ("sin línea" if c is None else
               f"diferidas={c[0]} respondidas={c[1]} descartadas={c[2]} pendientes={c[3]} marcas={c[4]}"))
    for p in ("marco invalido", "informe interno", "os2: senal suscripcion falla"):
        anotar(p not in com2, f"ninguna línea «{p}» en COM2")


def comprobar(args):
    log1, log2, cpio, out = args
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    texto, com2 = com1(log1), com1(log2)
    lineas, tabla, fallas = [], [], 0

    def anotar(ok, msg):
        nonlocal fallas
        lineas.append(("ok    " if ok else "FALLA ") + msg)
        fallas += 0 if ok else 1

    sha_cpio(cpio, anotar)
    contrastar(texto, anotar, tabla, com2)
    sesion_sh(texto, anotar)
    final(texto, com2, anotar)
    (out / "contraste.txt").write_text("\n".join(tabla) + "\n")
    with open(out / "comprobacion.txt", "w") as f:
        f.write("\n".join(lineas) + "\n")
        f.write(f"h10ds: {len(lineas) - fallas} de {len(lineas)} ok, {fallas} fallas\n")
    print(f"h10ds comprobar: {len(lineas) - fallas} de {len(lineas)} ok, {fallas} fallas ({out / 'comprobacion.txt'})")
    return 0 if fallas == 0 else 1


def main():
    if len(sys.argv) < 2 or sys.argv[1] not in ("teclas", "comprobar"):
        print(__doc__)
        return 2
    return teclas(sys.argv[2:]) if sys.argv[1] == "teclas" else comprobar(sys.argv[2:])


if __name__ == "__main__":
    sys.exit(main())
