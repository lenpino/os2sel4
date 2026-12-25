#!/usr/bin/env python3
"""Witness on the Mac for the image i8 in B (bounded diagnosis of I-8, step 2;
test/i8/README.md). Outside the VM: no debugger, and it does not attach to the
VM nor change it.

  i8_testigo.py muestrear VMX COM2 SALIDA   samples until SALIDA.fin exists
  i8_testigo.py analizar SALIDA COM2         prints the analysis

muestrear: every 50 ms or less, with the monotonic clock of the Mac
(time.monotonic_ns), it writes one line «<t_ns> <cpu_ns> <size>»: the CPU time
used so far by the process vmware-vmx of the VM VMX (user + system) and the
size in bytes of the COM2 log. vmware-vmx is setuid root, so proc_pid_rusage
of libproc fails with EPERM without sudo; then the CPU time is read with
«ps -o time=», which needs no sudo, with a resolution of 10 ms («-» if neither
works). The header lines say which one was used.

analizar: with the lines «I8 inicio … edad_ms=<a>» and «I8 FIN … edad_ms=<b>»
of COM2 it finds, from the sizes, the instant of the Mac when each one was
complete, and compares the duration by the guest (b − a) with the duration by
the Mac. For every gap of i8espera and i8gira (age and length) it gives the
CPU used by vmware-vmx in the same interval of the Mac, placed by the line of
the start, as a fraction of one CPU.
"""

import ctypes
import ctypes.util
import os
import re
import subprocess
import sys
import time

PERIODO_NS = 25_000_000   # 25 ms, under the 50 ms asked
RUSAGE_INFO_V2 = 2


class RusageInfoV2(ctypes.Structure):
    _fields_ = [("ri_uuid", ctypes.c_uint8 * 16), ("ri_user_time", ctypes.c_uint64),
                ("ri_system_time", ctypes.c_uint64), ("ri_pkg_idle_wkups", ctypes.c_uint64),
                ("ri_interrupt_wkups", ctypes.c_uint64), ("ri_pageins", ctypes.c_uint64),
                ("ri_wired_size", ctypes.c_uint64), ("ri_resident_size", ctypes.c_uint64),
                ("ri_phys_footprint", ctypes.c_uint64), ("ri_proc_start_abstime", ctypes.c_uint64),
                ("ri_proc_exit_abstime", ctypes.c_uint64), ("ri_child_user_time", ctypes.c_uint64),
                ("ri_child_system_time", ctypes.c_uint64), ("ri_child_pkg_idle_wkups", ctypes.c_uint64),
                ("ri_child_interrupt_wkups", ctypes.c_uint64), ("ri_child_pageins", ctypes.c_uint64),
                ("ri_child_elapsed_abstime", ctypes.c_uint64), ("ri_diskio_bytesread", ctypes.c_uint64),
                ("ri_diskio_byteswritten", ctypes.c_uint64)]


def _libproc():
    lib = ctypes.CDLL(ctypes.util.find_library("proc") or "/usr/lib/libproc.dylib", use_errno=True)
    lib.proc_pid_rusage.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.POINTER(RusageInfoV2)]
    return lib


def _timebase():
    """ri_user_time and ri_system_time are in mach absolute time units."""
    class Tb(ctypes.Structure):
        _fields_ = [("numer", ctypes.c_uint32), ("denom", ctypes.c_uint32)]
    libc = ctypes.CDLL(ctypes.util.find_library("c"))
    tb = Tb()
    libc.mach_timebase_info(ctypes.byref(tb))
    return tb.numer, tb.denom


def cpu_ps(pid):
    """CPU time of pid in ns from «ps -o time=» ([[h:]m:]s.cc), or None."""
    r = subprocess.run(["ps", "-o", "time=", "-p", str(pid)], capture_output=True, text=True)
    campo = r.stdout.strip()
    if r.returncode != 0 or not campo:
        return None
    seg = 0.0
    for parte in campo.split(":"):
        seg = seg * 60 + float(parte)
    return int(round(seg * 1e9))


def pid_vmx(vmx):
    """The pid of the process vmware-vmx whose command line names vmx, or None."""
    r = subprocess.run(["pgrep", "-f", "vmware-vmx.*" + re.escape(vmx)], capture_output=True, text=True)
    pids = [int(x) for x in r.stdout.split()]
    return pids[0] if pids else None


def muestrear(vmx, com2, salida):
    lib = _libproc()
    numer, denom = _timebase()
    pid = None
    fin = salida + ".fin"
    with open(salida, "w") as out:
        out.write(f"# testigo i8: t_ns monotonic, cpu_ns de vmware-vmx (proc_pid_rusage), tamaño de COM2; "
                  f"periodo {PERIODO_NS // 1_000_000} ms\n")
        proximo = time.monotonic_ns()
        avisado = False
        while not os.path.exists(fin):
            if pid is None:
                pid = pid_vmx(vmx)
                if pid is not None:
                    out.write(f"# pid vmware-vmx {pid}\n")
            cpu = "-"
            if pid is not None:
                ri = RusageInfoV2()
                if not avisado and lib.proc_pid_rusage(pid, RUSAGE_INFO_V2, ctypes.byref(ri)) == 0:
                    cpu = str((ri.ri_user_time + ri.ri_system_time) * numer // denom)
                else:
                    if not avisado:
                        out.write(f"# proc_pid_rusage falla: errno {ctypes.get_errno()}; "
                                  f"tiempo de CPU por «ps -o time=», resolución 10 ms\n")
                        avisado = True
                    v = cpu_ps(pid)
                    cpu = "-" if v is None else str(v)
            try:
                tam = os.path.getsize(com2)
            except OSError:
                tam = 0
            out.write(f"{time.monotonic_ns()} {cpu} {tam}\n")
            out.flush()
            proximo += PERIODO_NS
            espera = proximo - time.monotonic_ns()
            if espera > 0:
                time.sleep(espera / 1e9)
            else:
                proximo = time.monotonic_ns()


def leer_muestras(salida):
    muestras = []
    for linea in open(salida):
        if linea.startswith("#"):
            continue
        t, cpu, tam = linea.split()
        muestras.append((int(t), None if cpu == "-" else int(cpu), int(tam)))
    return muestras


def instante_de(muestras, fin_byte):
    """The first sample whose size reaches fin_byte: (t, t of the sample before)."""
    antes = None
    for t, _, tam in muestras:
        if tam >= fin_byte:
            return t, antes
        antes = t
    return None, antes


def cpu_entre(muestras, t0, t1):
    """CPU of vmware-vmx between t0 and t1 of the Mac, as a fraction of one CPU."""
    dentro = [(t, c) for t, c, _ in muestras if c is not None and t0 <= t <= t1]
    if len(dentro) < 2:
        return None
    (ta, ca), (tb, cb) = dentro[0], dentro[-1]
    return (cb - ca) / (tb - ta) if tb > ta else None


def analizar(salida, com2):
    datos = open(com2, "rb").read()
    texto = datos.decode("latin-1")
    muestras = leer_muestras(salida)
    if not muestras:
        print("testigo: sin muestras")
        return 1
    m_ini = re.search(r"I8 inicio modo=\S+ edad_ms=(\d+)\r?\n", texto)
    m_fin = re.search(r"I8 FIN \S+ edad_ms=(\d+)\r?\n", texto)
    if not m_ini or not m_fin:
        print("testigo: faltan las líneas de inicio o de fin en COM2")
        return 1
    t_ini, t_ini_antes = instante_de(muestras, m_ini.end())
    t_fin, t_fin_antes = instante_de(muestras, m_fin.end())
    g_ini, g_fin = int(m_ini.group(1)), int(m_fin.group(1))
    pasos = [b[0] - a[0] for a, b in zip(muestras, muestras[1:])]
    print(f"testigo: {len(muestras)} muestras, de {muestras[0][0]} a {muestras[-1][0]} ns del Mac; "
          f"intervalo máximo entre muestras {max(pasos) / 1e6 if pasos else 0:.1f} ms, "
          f"muestras sin CPU {sum(1 for m in muestras if m[1] is None)}")
    if t_ini is None or t_fin is None:
        print("testigo: el tamaño de COM2 no alcanzó una de las líneas")
        return 1
    mac_ms = (t_fin - t_ini) / 1e6
    err_ms = ((t_ini - t_ini_antes) + (t_fin - t_fin_antes)) / 1e6 if t_ini_antes and t_fin_antes else None
    print(f"testigo: duración inicio→FIN por el invitado {g_fin - g_ini} ms, por el Mac {mac_ms:.0f} ms, "
          f"diferencia {g_fin - g_ini - mac_ms:.0f} ms (incertidumbre del Mac ±{err_ms:.0f} ms)"
          if err_ms is not None else
          f"testigo: duración inicio→FIN por el invitado {g_fin - g_ini} ms, por el Mac {mac_ms:.0f} ms")
    total = cpu_entre(muestras, muestras[0][0], muestras[-1][0])
    if total is None:
        print("testigo: tiempo de CPU de vmware-vmx no disponible")
    else:
        print(f"testigo: CPU media de vmware-vmx en toda la muestra {total:.2f} de una CPU")
    for quien, edad, largo in re.findall(r"I8 (espera|gira) hueco edad_ms=(\d+) largo_us=(\d+)", texto):
        edad, largo = int(edad), int(largo)
        t0 = t_ini + (edad - g_ini) * 1_000_000
        t1 = t0 + largo * 1000
        cpu = cpu_entre(muestras, t0, t1)
        antes = cpu_entre(muestras, t0 - 1_000_000_000, t0)
        cpu_s = "sin dato" if cpu is None else f"{cpu:.2f}"
        antes_s = "sin dato" if antes is None else f"{antes:.2f}"
        print(f"testigo: hueco {quien} edad_ms={edad} largo_us={largo}: CPU de vmware-vmx durante {cpu_s}, "
              f"en el segundo anterior {antes_s}")
    return 0


def main(argv):
    if len(argv) == 5 and argv[1] == "muestrear":
        muestrear(argv[2], argv[3], argv[4])
        return 0
    if len(argv) == 4 and argv[1] == "analizar":
        return analizar(argv[2], argv[3])
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
