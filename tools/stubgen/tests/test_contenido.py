"""Tests of R2 (S2) and R2 (amendment S8): the real IDL and map cover exactly
hello.exe and follow the tables of Spec S8 (D-122 to D-134)."""

import sys
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(RAIZ / "tools" / "stubgen"))

import modelo  # noqa: E402


def importaciones_de_hello():
    texto = (RAIZ / "test" / "fixtures" / "hello.imports.txt").read_text()
    return {l.strip() for l in texto.splitlines() if l.strip() and not l.startswith("#")}


def forma(op):
    return ([(c.nombre, c.tipo) for c in op.entradas], [(c.nombre, c.tipo) for c in op.salidas])


class Contenido(unittest.TestCase):
    def setUp(self):
        self.m = modelo.cargar(RAIZ / "idl", RAIZ / "api")
        self.svc = {s.nombre: s for s in self.m.servicios}
        self.ops = {s.nombre: {op.nombre: op for op in s.operaciones} for s in self.m.servicios}
        doscalls = next(d for d in self.m.dlls if d.nombre == "DOSCALLS")
        self.dos = {e.ordinal: e for e in doscalls.exports}

    def test_mapa_cubre_exactamente_hello_imports(self):
        # The private ordinals (Spec S6b) are not imports: they are left out.
        # Since Spec ST the map adds DosSleep (229, D-191), which hello.exe does not import,
        # since Spec S10 (R6; D-193) the local thread-local memory APIs (454 and 455)
        # since R6b (D-237) DosQueryMem (306), since R7 (D-208) DosResumeThread (237) and
        # DosCreateThread (311), since R8 (D-209) DosWaitThread (349) and since Spec SM (R2; D-217)
        # DosCreateMutexSem (331), DosCloseMutexSem (333), DosRequestMutexSem (334), DosReleaseMutexSem (335)
        # (R3) and DosQueryMutexSem (336), and since Spec S12 (R4) DosRead (281) and DosOpen (273).
        # Since Spec H6 (R2), the provisional entries of N4 are left out too (test_h6),
        # and since R7 the module TEXT32, which hello.exe does not import (test_h6).
        # Since Spec H6b (R4; D-276), the local DosFlatToSel (425) and DosSelToFlat (426),
        # and since R6 the 16-bit modules VIOCALLS and KBDCALLS (test_h6b).
        # Since Spec H7 (R1), DosQueryModuleName (320), and since R2 DosKillProcess (235),
        # DosWaitChild (280) and DosExecPgm (283); since R3 DosSetFHState (221), DosDupHandle (260),
        # DosQueryFHState (276) and DosSetRelMaxFH (382, no longer provisional).
        # Since Spec H7b (R1), the local 354 to 357 (357, no longer provisional).
        mapa = {f"{d.nombre}.{e.ordinal}" for d in self.m.dlls for e in d.exports
                if e.clase not in ("private", "provisional") and d.nombre not in ("TEXT32", "VIOCALLS", "KBDCALLS")}
        esperado = importaciones_de_hello()
        self.assertEqual(len(esperado), 11)
        self.assertEqual(mapa, esperado | {"DOSCALLS.229", "DOSCALLS.237", "DOSCALLS.306", "DOSCALLS.311",
                                           "DOSCALLS.331", "DOSCALLS.333", "DOSCALLS.334", "DOSCALLS.335",
                                           "DOSCALLS.336", "DOSCALLS.349", "DOSCALLS.281", "DOSCALLS.273",
                                           "DOSCALLS.454", "DOSCALLS.455", "DOSCALLS.425", "DOSCALLS.426",
                                           "DOSCALLS.320", "DOSCALLS.235", "DOSCALLS.280", "DOSCALLS.283",
                                           "DOSCALLS.221", "DOSCALLS.260", "DOSCALLS.276", "DOSCALLS.382",
                                           "DOSCALLS.239",   # Spec H7, R4
                                           "DOSCALLS.354", "DOSCALLS.355", "DOSCALLS.356",
                                           "DOSCALLS.357",   # Spec H7b, R1
                                           "DOSCALLS.378", "DOSCALLS.418",   # Spec H7b, R4 (D-304)
                                           # Spec H10, H10b: directories, drives and searches.
                                           "DOSCALLS.220", "DOSCALLS.255", "DOSCALLS.263", "DOSCALLS.264",
                                           "DOSCALLS.265", "DOSCALLS.274", "DOSCALLS.275", "DOSCALLS.228",
                                           # Spec SG, R2: delete and query.
                                           "DOSCALLS.110", "DOSCALLS.223", "DOSCALLS.259", "DOSCALLS.279",
                                           "DOSCALLS.271", "DOSCALLS.218", "DOSCALLS.219",   # Spec SG, R3: rename and set
                                       "DOSCALLS.226", "DOSCALLS.270"})   # Spec SG, R4: directories

    def test_clases_segun_d47(self):
        # All remote except DosQueryDBCSEnv, which is local (D-46, D-47), and the
        # thread-local memory APIs, local in DOSCALLS (Spec S10, R6; D-43, D-193).
        clases = {f"{d.nombre}.{e.ordinal}": e.clase for d in self.m.dlls for e in d.exports}
        self.assertEqual(clases.pop("NLS.6"), "local")
        self.assertEqual(clases.pop("DOSCALLS.454"), "local")
        self.assertEqual(clases.pop("DOSCALLS.455"), "local")
        # Spec H6b, R4 (D-276): the pointer conversions, local in DOSCALLS.
        self.assertEqual(clases.pop("DOSCALLS.425"), "local")
        self.assertEqual(clases.pop("DOSCALLS.426"), "local")
        # Spec H7b, R1 (D-298): the exception APIs, local in DOSCALLS, and two private ordinals.
        for o in (354, 355, 356, 357):
            self.assertEqual(clases.pop(f"DOSCALLS.{o}"), "local")
        # Spec H7b, R4 (D-304): 378 is local, over the private DOS_SIGNAL_FOCUS (0xFFFA).
        self.assertEqual(clases.pop("DOSCALLS.378"), "local")
        self.assertEqual(clases.pop("DOSCALLS.65530"), "private")
        self.assertEqual(clases.pop("DOSCALLS.65527"), "private")
        self.assertEqual(clases.pop("DOSCALLS.65528"), "private")
        self.assertEqual(clases.pop("DOSCALLS.65520"), "private")
        self.assertEqual(clases.pop("DOSCALLS.65521"), "private")
        # Spec H10, H10d, d2, part 2 c: the return of a signal handler (0xFFEE).
        self.assertEqual(clases.pop("DOSCALLS.65518"), "private")
        # Spec S13, R1: the private termination protocol.
        self.assertEqual(clases.pop("DOSCALLS.65524"), "private")
        self.assertEqual(clases.pop("DOSCALLS.65525"), "private")
        # Spec H10, H10b: 255, 264, 265 and 274 are local, over four private ordinals.
        for o in (228, 255, 264, 265, 274):   # 228: DosSearchPath (searchp.c)
            self.assertEqual(clases.pop(f"DOSCALLS.{o}"), "local")
        # Spec SG, R2 to R4: 110, 218, 219, 223, 226, 259, 270, 271 and 279 are local (fileman.c), over eight
        # private ordinals.
        for o in (110, 218, 219, 223, 226, 259, 270, 271, 279):
            self.assertEqual(clases.pop(f"DOSCALLS.{o}"), "local")
        for o in (0xFFFB, 0xFFFC, 0xFFFD, 0xFFFE, 0xFFE6, 0xFFE7, 0xFFE8, 0xFFE9, 0xFFEA, 0xFFEB, 0xFFEC, 0xFFED):
            self.assertEqual(clases.pop(f"DOSCALLS.{o}"), "private")
        # Spec H6, R2 (decision 5 of H6): the provisional entries of N4; since H10b
        # without 263, 264, 265, 274 and 275, and with 278 (precision 7 of D-344);
        # 270 was one until R4 of Spec SG.
        provisionales = sorted(k for k, v in clases.items() if v == "provisional")
        self.assertEqual(provisionales, sorted(
            [f"DOSCALLS.{o}" for o in (230, 278, 319, 321)]
            + ["NLS.5"]))
        for k in provisionales:
            clases.pop(k)
        self.assertEqual(set(clases.values()), {"remote"})

    def test_division_de_la_idl(self):
        # Spec S8, «División de la IDL» (D-130).
        tabla = {s.nombre: (s.id, s.capa, s.servidor, s.protocolo) for s in self.m.servicios}
        self.assertEqual(tabla, {
            "os2sys": (2, "os2", "os2", False),
            "os2proc": (3, "os2", "os2", False),
            "vm": (4, "core", "memory", False),
            "task": (5, "core", "root", False),
            "console": (6, "core", "console", False),
            "vmctl": (7, "core", "memory", False),
            "objects": (8, "core", "objects", False),
            "io": (9, "core", None, True),
            "objref": (10, "core", None, True),
            "os2mem": (11, "os2", "os2", False),
            "os2sem": (15, "os2", "os2", False),
            "proc": (12, "core", "proc", False),       # Spec S9 (D-197)
            "proclife": (13, "core", None, True),      # Spec S9 (D-198)
            "time": (14, "core", "time", False),       # Spec ST (D-188)
            "xfer": (16, "core", None, True),          # Spec S11 (D-223)
            "text": (18, "core", "console", False),    # Spec H6, R5 (D-263); 17 is sinkctl of the S11 tests
            "files": (19, "core", None, True),         # Spec H7, R1 (D-289)
            "interrupt": (20, "core", None, True),     # Spec H10, H10d (D-348)
        })
        self.assertTrue((RAIZ / "idl" / "servers.toml").is_file())
        for viejo in ("handle", "mem", "memctl", "process", "sysinfo", "task", "console"):
            self.assertFalse((RAIZ / "idl" / f"{viejo}.toml").exists(), viejo)

    def test_estados_d128(self):
        self.assertEqual([(e.nombre, e.valor) for e in self.m.estados], [
            ("OK", 0), ("NO_MEMORY", 1), ("INVALID_ARGUMENT", 2), ("INVALID_ADDRESS", 3), ("ACCESS_DENIED", 4),
            ("NOT_FOUND", 5), ("ALREADY_EXISTS", 6), ("QUOTA_EXCEEDED", 7), ("BUSY", 8), ("INTERRUPTED", 9),
            ("NOT_SUPPORTED", 10), ("INTERNAL", 11), ("INVALID_HANDLE", 12), ("IO_ERROR", 13),
            # Refinement of D-128 of 11 November 2026 (Spec S12, R4): 14 stays free.
            ("INVALID_REQUEST", 15),
            # Refinement of D-128 of 15 November 2026 (Spec H6, R5, decision A).
            ("INVALID_ROW", 16), ("INVALID_COLUMN", 17),
            ("PEER_CLOSED", 18),   # Spec H7, R4 (D-296, 1)
            # Spec H9, H9b R2 (D-332, 3, and its precision of 12 December 2026); no map entry yet.
            ("CORRUPT", 19), ("NAME_RANGE", 20), ("NO_VOLUME", 21),
            # Spec H9, H9c R2 (D-334, 1, 2 and 9): mapped by DosOpen only.
            ("INVALID_NAME", 22), ("DIRECTORY_FULL", 23),
            ("PATH_NOT_FOUND", 24),   # Spec H10, H10b
            ("NOT_EMPTY", 25),   # Spec SG, R4
        ])
        self.assertEqual(self.ops["io"]["seek"].errores[-1], "INVALID_REQUEST")
        # IO_ERROR (decision 22): device failure while writing or flushing.
        self.assertIn("IO_ERROR", self.ops["console"]["write"].errores)
        self.assertIn("IO_ERROR", self.ops["io"]["write"].errores)
        self.assertIn("IO_ERROR", self.ops["io"]["flush"].errores)
        self.assertNotIn("INTERNAL", self.ops["console"]["write"].errores)

    def test_task(self):
        # S3 amendment: procid and 64-bit words, without lo/hi pairs.
        t = self.ops["task"]
        self.assertEqual({n: (op.id, *forma(op)) for n, op in t.items()}, {
            "ready": (1, [], []),
            "create": (2, [("kind", "u32"), ("image", "bytes"), ("owner", "u32")], [("proc", "procid")]),
            "create_thread": (3, [("proc", "procid"), ("tid", "u32"), ("prio", "u32")], []),
            "start_thread": (4, [("proc", "procid"), ("tid", "u32")], []),
            "quiesce": (5, [("proc", "procid")], []),
            "destroy": (6, [("proc", "procid")], []),
            "fault_info": (7, [], [("proc", "procid"), ("tid", "u32"), ("type", "u32"), ("ip", "u64"),
                                   ("addr", "vaddr")]),
            "stats": (8, [], [("free", "size"), ("tasks", "u32")]),
            # Spec S10, R9 (D-208).
            "stop_thread": (9, [("proc", "procid"), ("tid", "u32")], []),
            # Spec H10, H10d, d2, part 2 a: the notification of a thread.
            "notify": (10, [("proc", "procid"), ("tid", "u32")], []),
        })
        for op in t.values():
            self.assertTrue(op.reply)
            self.assertIn("ACCESS_DENIED", op.errores)
        # Spec S9 (D-197, D-201): callers per operation; create, quiesce and
        # destroy only for proc since R6.
        self.assertEqual({n: op.callers for n, op in t.items()}, {
            "ready": None,
            "create": ["proc"],
            "create_thread": ["personality", "proc"],
            "start_thread": ["personality", "proc"],
            "quiesce": ["proc"],
            "destroy": ["proc"],
            "fault_info": ["personality", "proc"],
            "stats": ["personality"],
            "stop_thread": ["personality"],
            "notify": ["personality"],   # Spec H10, H10d, d2, part 2 a
        })
        # seL4 error other than lack of memory: INTERNAL (decision 28).
        self.assertIn("INTERNAL", t["create"].errores)
        self.assertIn("INTERNAL", t["create_thread"].errores)

    def test_vm_y_vmctl(self):
        # Spec S8, «Memoria» (D-131).
        reserva = ([("addr", "vaddr"), ("size", "size"), ("align", "size"), ("prot", "u32"), ("flags", "u32")],
                   [("base", "vaddr")])
        self.assertEqual({n: (op.id, *forma(op)) for n, op in self.ops["vm"].items()}, {
            "reserve": (1, *reserva),
            "commit": (2, [("addr", "vaddr"), ("size", "size"), ("prot", "u32")], []),
            "release": (3, [("addr", "vaddr")], []),
        })
        p = [("proc", "procid")]
        self.assertEqual({n: (op.id, *forma(op)) for n, op in self.ops["vmctl"].items()}, {
            "space_create": (1, p + [("kind", "u32")], []),
            # id 2 (space_destroy) retired: proclife.exit of memory (Spec S9, D-198).
            "reserve": (3, p + reserva[0], reserva[1]),
            # flags of commit and release: INTERNAL (Spec S10, R3; D-205).
            "commit": (4, p + [("addr", "vaddr"), ("size", "size"), ("prot", "u32"), ("flags", "u32")], []),
            "release": (5, p + [("addr", "vaddr"), ("flags", "u32")], []),
            "load_map": (6, p + [("addr", "vaddr"), ("size", "size")], [("off", "size")]),
            "load_unmap": (7, p, []),
            "stats": (8, [], [("free_frames", "u64"), ("used_frames", "u64"), ("spaces", "u32"),
                          ("tables", "bytes")]),
            # Accounting per space (Spec S10, R4; D-211), only for the personality.
            "space_stats": (9, p, [("user_frames", "u32"), ("internal_frames", "u32"), ("tables", "u32"),
                                   ("last_failure", "u32"), ("retired_frames", "u32"),
                                   ("reclaimed_frames", "u32")]),
            # Diagnostics of the pool (Spec S10, R4), only for the personality.
            "pool_stats": (10, [], [("untyped_actual", "u32"), ("untyped_total", "u32"), ("untyped_bytes", "u64"),
                                    ("untyped_used", "u64")]),
            # B2 of D-213 (Spec S13, R1; D-251, 3), only for the personality.
            "epoch_clear": (11, p + [("k", "u32")], []),
        "window_create": (12, p + [("k", "u32")], [("created", "u32")]),
        "window_destroy": (13, p + [("k", "u32")], []),
        })
        self.assertEqual(self.ops["vmctl"]["epoch_clear"].callers, ["personality"])
        self.assertEqual(self.ops["vmctl"]["epoch_clear"].errores, ["ACCESS_DENIED", "NOT_FOUND", "INVALID_ARGUMENT"])
        self.assertEqual(self.ops["vmctl"]["pool_stats"].callers, ["personality"])
        self.assertEqual(self.ops["vmctl"]["space_stats"].callers, ["personality"])
        self.assertIn("INVALID_ARGUMENT", self.ops["vmctl"]["release"].errores)
        for op in list(self.ops["vm"].values()) + list(self.ops["vmctl"].values()):
            if op.nombre not in ("stats", "pool_stats"):
                self.assertTrue(set(op.errores) >= {"ACCESS_DENIED", "NOT_FOUND"}, op.nombre_completo)

    def test_objects(self):
        # Spec S8, «Servicio objects» (D-122, D-124).
        self.assertEqual({n: (op.id, *forma(op)) for n, op in self.ops["objects"].items()}, {
            # Spec H7, R3 (D-294): the word of the personality in install, open and query.
            "install": (1, [("proc", "procid"), ("index", "u32"), ("owner", "u32"), ("obj", "objid"),
                            ("rights", "u32"), ("attrs", "u32")], [("h", "handle")]),
            "query": (2, [("index", "u32")], [("h", "handle"), ("owner", "u32"), ("rights", "u32"),
                                              ("attrs", "u32")]),
            "close": (3, [("h", "handle")], []),
            # id 4 (proc_exit) retired: proclife.exit of objects (Spec S9, D-198).
            "stats": (5, [], [("used", "u32"), ("procs", "u32")]),
            # Spec S12, R2 (D-256): the open delegated to the owner.
            "open": (6, [("owner", "u32"), ("disposition", "u32"), ("mode", "u32"), ("cbfile", "size"),
                         ("refuse_attrs", "u32"), ("attrs", "u32"), ("name", "bytes")], [("h", "handle"), ("action", "u32")]),
            # Spec H7, R3 (D-287, D-294).
            "set_attrs": (7, [("index", "u32"), ("mask", "u32"), ("value", "u32")], []),
            "dup": (8, [("index", "u32"), ("target", "u32"), ("clear", "u32")], [("h", "handle")]),
            "inherit": (9, [("parent", "procid"), ("child", "procid"), ("exclude", "u32"), ("clear", "u32")], []),
            # Spec H7, R4 (D-295, 1).
            "create_pair": (10, [("owner", "u32"), ("size", "size"), ("attrs_r", "u32"), ("attrs_w", "u32")],
                            [("h_r", "handle"), ("h_w", "handle")]),
        })
        self.assertEqual(self.ops["objects"]["close"].invalida, "h")
        self.assertEqual(set(self.ops["objects"]["install"].errores),
                         {"ACCESS_DENIED", "INVALID_ARGUMENT", "ALREADY_EXISTS", "QUOTA_EXCEEDED", "NOT_FOUND",
                          "INTERNAL"})   # INTERNAL: decision 45

    def test_protocolos(self):
        # Spec S8, «Protocolos io y objref» (D-122, D-125).
        io = self.ops["io"]
        self.assertEqual({n: (op.id, *forma(op)) for n, op in io.items()}, {
            "write": (1, [("h", "handle"), ("buf", "bytes")], [("written", "size")]),
            "flush": (2, [("h", "handle")], []),
            "seek": (3, [("h", "handle"), ("off", "offset"), ("whence", "u32")], [("pos", "offset")]),
            "query": (4, [("h", "handle")], [("class", "u32"), ("flags", "u32")]),
            # Spec S12, R1 (D-224, 1 and 2): an output by the transfer window.
            "read": (5, [("h", "handle")], [("buf", "bytes"), ("n", "size")]),
            # Spec SG, R2 (D-352): the metadata of an open file.
            "stat": (6, [("h", "handle")], [("attr", "u32"), ("valid", "u32"), ("size", "u64"), ("allocated", "u64"),
                                            ("created", "u64"), ("accessed", "u64"), ("written", "u64")]),
            # Spec SG, R3 (D-352).
            "set_stat": (7, [("h", "handle"), ("mask", "u32"), ("attr", "u32"), ("created", "u64"), ("accessed", "u64"),
                             ("written", "u64")], []),
        })
        self.assertTrue(all(op.route == "h" for op in io.values()))
        self.assertEqual(io["write"].suma, "written")
        # Spec S12, R1 (D-255, 2): every chunk of io.write carries the total and its offset.
        self.assertEqual(io["write"].extension, ("total", "chunk_off"))
        self.assertEqual(io["read"].suma, "n")
        # Spec H7, R4 (D-296, 2): io.read too, so that a pipe waits only on the first chunk.
        self.assertEqual(io["read"].extension, ("total", "chunk_off"))
        self.assertEqual({n: (op.id, *forma(op)) for n, op in self.ops["objref"].items()}, {
            "add": (1, [("proc", "procid"), ("h", "handle"), ("obj", "objid"), ("rights", "u32")], []),
            "drop": (2, [("proc", "procid"), ("h", "handle")], []),
            "drop_all": (3, [("proc", "procid")], []),
            "open": (4, [("proc", "procid"), ("h", "handle"), ("disposition", "u32"), ("mode", "u32"), ("cbfile", "size"),
                         ("refuse_attrs", "u32"), ("name", "bytes")], [("obj", "objid"), ("rights", "u32"), ("action", "u32")]),
            # Spec H7, R4 (D-295, 1).
            "create_pair": (5, [("proc", "procid"), ("h_r", "handle"), ("h_w", "handle"), ("size", "size")],
                            [("obj", "objid"), ("rights_r", "u32"), ("rights_w", "u32")]),
        })
        # Spec S12, R2 (D-256): objref.open; files implements io and objref.
        self.assertEqual(self.ops["objref"]["open"].id, 4)
        self.assertEqual(self.svc["io"].implementadores, ["console", "files", "pipes"])   # pipes: Spec H7, R4
        self.assertEqual(self.svc["objref"].implementadores, ["console", "files", "pipes"])

    def test_console(self):
        # Spec S7, R1 (D-62) and amendment S8: new stats; id 3 stays reserved (D-64).
        con = self.ops["console"]
        self.assertEqual({n: (op.id, *forma(op)) for n, op in con.items()}, {
            "write": (1, [("buf", "bytes")], [("written", "u32")]),
            "query": (2, [], [("flags", "u32")]),
            "stats": (4, [], [("refs", "u32")]),
        })
        self.assertEqual(con["write"].entradas[0].max, 440)
        self.assertIsNone(con["write"].suma)

    def test_fachada_os2(self):
        # Spec S8, «Servicios de la fachada» and decision 19 (declared errors).
        ops = {f"{s}.{n}": op for s in ("os2proc", "os2sys", "os2mem") for n, op in self.ops[s].items()}
        self.assertEqual({n: (op.id, op.reply, op.errores) for n, op in ops.items()}, {
            "os2proc.exit": (1, False, []),
            "os2proc.thread_start": (2, True, []),
            "os2proc.exception": (3, True, []),
            "os2proc.flush_all": (4, True, []),
            "os2proc.start_fail": (5, False, []),
            "os2proc.start_done": (6, True, []),
            # S10, R7 (D-208).
            # ERROR_INVALID_FUNCTION while the process terminates (Spec S13, R1; D-250, 4).
            "os2proc.create_thread": (7, True, ["ERROR_NOT_ENOUGH_MEMORY", "ERROR_MAX_THRDS_REACHED",
                                                "ERROR_INVALID_PARAMETER", "ERROR_INVALID_FUNCTION"]),
            "os2proc.resume_thread": (8, True, ["ERROR_NOT_FROZEN", "ERROR_INVALID_THREADID"]),
            # S10, R8 (D-209); 87 since the precision of D-209 of 2 November 2026.
            # ERROR_INTERRUPT: a signal cancels the wait of thread 1 (Spec H10, H10d, rule 6).
            "os2proc.wait_thread": (9, True, ["ERROR_NOT_ENOUGH_MEMORY", "ERROR_INVALID_PARAMETER",
                                              "ERROR_THREAD_NOT_TERMINATED", "ERROR_INVALID_THREADID",
                                              "ERROR_INTERRUPT"]),
            # Spec S13, R1: the private termination protocol.
            "os2proc.term_next": (10, True, []),
            "os2proc.term_done": (11, False, []),
            "os2proc.ldt_objects": (12, True, []),   # Spec H6b, R3
            "os2proc.query_module_name": (13, True, ["ERROR_INVALID_HANDLE", "ERROR_BAD_LENGTH"]),   # Spec H7, R1
            "os2proc.exec_pgm": (14, True, ["ERROR_INVALID_FUNCTION", "ERROR_FILE_NOT_FOUND",   # Spec H7, R2
                                            "ERROR_NOT_ENOUGH_MEMORY", "ERROR_INVALID_DATA", "ERROR_NO_PROC_SLOTS",
                                            "ERROR_BAD_EXE_FORMAT",
                                            "ERROR_SHARING_VIOLATION",   # Spec H10, H10a (D-343, 5)
                                            # D-203, precisions of 21 and 22 December 2026 (maintenance after H10c)
                                            "ERROR_PATH_NOT_FOUND", "ERROR_ACCESS_DENIED", "ERROR_INVALID_DRIVE",
                                            "ERROR_FILENAME_EXCED_RANGE", "ERROR_INVALID_EXE_SIGNATURE",
                                            "ERROR_NOT_READY"]),
            "os2proc.wait_child": (15, True, ["ERROR_NOT_ENOUGH_MEMORY", "ERROR_INVALID_DATA",
                                              "ERROR_WAIT_NO_CHILDREN", "ERROR_CHILD_NOT_COMPLETE",
                                              "ERROR_INTERRUPT"]),   # Spec H10, H10d, rule 6
            "os2proc.kill_process": (16, True, ["ERROR_INVALID_DATA", "ERROR_INVALID_PROCID"]),
            "os2proc.max_fh": (17, True, []),   # Spec H7, R3
            "os2proc.xcpt_end": (18, False, []),   # Spec H7b, R1
            "os2proc.signal_focus": (19, True, ["ERROR_INVALID_FUNCTION", "ERROR_ALREADY_RESET",   # Spec H7b, R4
                                                "ERROR_NESTING_TOO_DEEP"]),
            "os2proc.ack_signal": (20, True, ["ERROR_INVALID_SIGNAL_NUMBER"]),
            # Spec H10, H10b (D-344, 1 and 4): directories, drives and search handles.
            "os2proc.resolve": (21, True, []),
            "os2proc.set_current_dir": (22, True, ["ERROR_PATH_NOT_FOUND", "ERROR_INVALID_DRIVE", "ERROR_INVALID_NAME",
                                                   "ERROR_FILENAME_EXCED_RANGE", "ERROR_NOT_DOS_DISK",
                                                   "ERROR_ACCESS_DENIED", "ERROR_SHARING_VIOLATION"]),
            "os2proc.query_current_dir": (23, True, ["ERROR_INVALID_DRIVE"]),
            "os2proc.query_current_disk": (24, True, []),
            "os2proc.set_default_disk": (25, True, ["ERROR_INVALID_DRIVE"]),
            "os2proc.find_first": (26, True, ["ERROR_FILE_NOT_FOUND", "ERROR_PATH_NOT_FOUND", "ERROR_INVALID_DRIVE",
                                              "ERROR_INVALID_HANDLE", "ERROR_NO_MORE_FILES", "ERROR_NOT_DOS_DISK",
                                              "ERROR_BUFFER_OVERFLOW", "ERROR_NO_MORE_SEARCH_HANDLES",
                                              "ERROR_FILENAME_EXCED_RANGE", "ERROR_INVALID_NAME",
                                              "ERROR_ACCESS_DENIED", "ERROR_SHARING_VIOLATION"]),
            "os2proc.find_next": (27, True, ["ERROR_PATH_NOT_FOUND", "ERROR_INVALID_DRIVE", "ERROR_INVALID_HANDLE",
                                             "ERROR_NO_MORE_FILES", "ERROR_NOT_DOS_DISK", "ERROR_BUFFER_OVERFLOW",
                                             "ERROR_FILENAME_EXCED_RANGE", "ERROR_INVALID_NAME",
                                             "ERROR_ACCESS_DENIED", "ERROR_SHARING_VIOLATION"]),
            "os2proc.find_close": (28, True, ["ERROR_INVALID_HANDLE"]),
            # Spec H10, H10d, d2, part 2 a and c: the delivery and the return of a signal.
            "os2proc.signal_take": (29, True, []),
            "os2proc.signal_return": (30, True, []),
            # Spec SG, R2 (D-352).
            "os2proc.delete_file": (31, True, ["ERROR_FILE_NOT_FOUND", "ERROR_PATH_NOT_FOUND", "ERROR_ACCESS_DENIED",
                                               "ERROR_NOT_DOS_DISK", "ERROR_SHARING_VIOLATION", "ERROR_INVALID_NAME",
                                               "ERROR_FILENAME_EXCED_RANGE"]),
            "os2proc.stat_path": (32, True, ["ERROR_FILE_NOT_FOUND", "ERROR_PATH_NOT_FOUND", "ERROR_INVALID_ACCESS",
                                             "ERROR_INVALID_DRIVE", "ERROR_NOT_DOS_DISK", "ERROR_SHARING_VIOLATION",
                                             "ERROR_INVALID_NAME", "ERROR_FILENAME_EXCED_RANGE",
                                             "ERROR_INVALID_PATH"]),
            # Spec SG, R3 (D-352).
            "os2proc.move_file": (33, True, ["ERROR_INVALID_FUNCTION", "ERROR_FILE_NOT_FOUND",
                                             "ERROR_PATH_NOT_FOUND", "ERROR_ACCESS_DENIED",
                                             "ERROR_NOT_SAME_DEVICE", "ERROR_NOT_DOS_DISK",
                                             "ERROR_SHARING_VIOLATION", "ERROR_FILENAME_EXCED_RANGE",
                                             "ERROR_CIRCULARITY_REQUESTED", "ERROR_DIRECTORY_IN_CDS"]),
            "os2proc.set_path": (34, True, ["ERROR_INVALID_FUNCTION", "ERROR_FILE_NOT_FOUND", "ERROR_PATH_NOT_FOUND",
                                            "ERROR_ACCESS_DENIED", "ERROR_INVALID_ACCESS", "ERROR_INVALID_DRIVE",
                                            "ERROR_NOT_DOS_DISK", "ERROR_SHARING_VIOLATION",
                                            "ERROR_INVALID_PARAMETER", "ERROR_INVALID_NAME",
                                            "ERROR_FILENAME_EXCED_RANGE", "ERROR_INVALID_PATH"]),
            "os2proc.create_dir": (35, True, ["ERROR_INVALID_FUNCTION", "ERROR_PATH_NOT_FOUND",
                                              "ERROR_ACCESS_DENIED", "ERROR_NOT_DOS_DISK",
                                              "ERROR_SHARING_VIOLATION", "ERROR_CANNOT_MAKE",
                                              "ERROR_DISK_FULL", "ERROR_FILENAME_EXCED_RANGE"]),
            "os2proc.delete_dir": (36, True, ["ERROR_PATH_NOT_FOUND", "ERROR_ACCESS_DENIED",
                                              "ERROR_CURRENT_DIRECTORY", "ERROR_NOT_DOS_DISK",
                                              "ERROR_FILENAME_EXCED_RANGE"]),
            "os2sys.query_cp": (1, True, ["ERROR_CPLIST_TOO_SMALL", "ERROR_CP_NOT_MOVED"]),
            "os2sys.query_sysinfo": (2, True, ["ERROR_INVALID_PARAMETER", "ERROR_BUFFER_OVERFLOW"]),
            "os2mem.alloc": (1, True, ["ERROR_NOT_ENOUGH_MEMORY", "ERROR_INVALID_PARAMETER"]),
            "os2mem.free": (2, True, ["ERROR_INVALID_ADDRESS", "ERROR_ACCESS_DENIED"]),   # S10, R6 (D-193)
            "os2mem.query": (3, True, ["ERROR_INVALID_PARAMETER", "ERROR_INVALID_ADDRESS"]),   # S10, R6b (D-237)
        })
        self.assertEqual(forma(ops["os2mem.alloc"]), ([("size", "u32"), ("flags", "u32")], [("addr", "u32")]))
        # Spec H6b, R3: size, the bytes with LDT descriptors of the freed object.
        self.assertEqual(forma(ops["os2mem.free"]), ([("addr", "u32")], [("size", "u32")]))
        self.assertEqual(forma(ops["os2mem.query"]), ([("addr", "u32"), ("size", "u32")],
                                                      [("len", "u32"), ("flags", "u32")]))
        self.assertEqual(forma(ops["os2proc.flush_all"]), ([], []))
        # Spec S6b, «Enmiendas de la IDL, del mapa y de stubgen».
        self.assertEqual(forma(ops["os2proc.start_fail"]), ([("hmod", "u32"), ("eax", "u32")], []))
        self.assertEqual(forma(ops["os2proc.start_done"]), ([], []))
        # Spec S10, R7 (D-208).
        self.assertEqual(forma(ops["os2proc.create_thread"]),
                         ([("pfn", "u32"), ("param", "u32"), ("flag", "u32"), ("stack", "u32")], [("tid", "u32")]))
        self.assertEqual(forma(ops["os2proc.resume_thread"]), ([("tid", "u32")], []))
        self.assertEqual(forma(ops["os2proc.wait_thread"]), ([("tid", "u32"), ("option", "u32")], [("ended", "u32")]))
        self.assertTrue(ops["os2proc.wait_thread"].deferred)
        # Spec S13, R1.
        self.assertEqual(forma(ops["os2proc.term_next"]),
                         ([("hecha", "u32")], [("kind", "u32"), ("hmod", "u32"), ("entry", "u32")]))
        self.assertEqual(forma(ops["os2proc.term_done"]), ([], []))

    def test_mapa_de_doscalls(self):
        # Spec S8, «Mapa de DOSCALLS» (D-126).
        self.assertEqual({o: e.op.nombre_completo for o, e in self.dos.items()
                          if e.clase not in ("local", "provisional")}, {
            224: "io.query", 229: "time.wait_until", 234: "os2proc.exit", 237: "os2proc.resume_thread", 254: "io.flush", 256: "io.seek", 257: "objects.close",
            273: "objects.open", 281: "io.read", 282: "io.write", 291: "os2sys.query_cp", 299: "os2mem.alloc", 304: "os2mem.free",
            306: "os2mem.query", 311: "os2proc.create_thread", 348: "os2sys.query_sysinfo",
            320: "os2proc.query_module_name",   # Spec H7, R1
            235: "os2proc.kill_process", 280: "os2proc.wait_child", 283: "os2proc.exec_pgm",   # Spec H7, R2
            221: "objects.set_attrs", 260: "objects.dup", 276: "objects.query", 382: "os2proc.max_fh",   # Spec H7, R3
            239: "objects.create_pair",   # Spec H7, R4
            331: "os2sem.create_mutex", 333: "os2sem.close_mutex", 334: "os2sem.request_mutex",
            335: "os2sem.release_mutex", 336: "os2sem.query_mutex",
            349: "os2proc.wait_thread", 0xFFF0: "os2proc.start_fail", 0xFFF1: "os2proc.start_done",
            0xFFF4: "os2proc.term_next", 0xFFF5: "os2proc.term_done",   # Spec S13, R1
            0xFFF7: "os2proc.xcpt_end", 0xFFF8: "monitor.context",   # Spec H7b, R1
            418: "os2proc.ack_signal", 0xFFFA: "os2proc.signal_focus",   # Spec H7b, R4
            # Spec H10, H10b
            220: "os2proc.set_default_disk", 263: "os2proc.find_close", 275: "os2proc.query_current_disk",
            0xFFFB: "os2proc.set_current_dir", 0xFFFC: "os2proc.query_current_dir",
            0xFFFD: "os2proc.find_first", 0xFFFE: "os2proc.find_next",
            0xFFEE: "monitor.signal_return",   # Spec H10, H10d, d2, part 2 c
            # Spec SG, R2
            0xFFEB: "os2proc.delete_file", 0xFFEC: "os2proc.stat_path", 0xFFED: "io.stat",
            # Spec SG, R3
            0xFFE8: "os2proc.move_file", 0xFFE9: "os2proc.set_path", 0xFFEA: "io.set_stat",
            # Spec SG, R4
            0xFFE6: "os2proc.create_dir", 0xFFE7: "os2proc.delete_dir",
        })
        self.assertEqual({o: (e.nombre, e.clase) for o, e in self.dos.items() if o >= 0xFF00},
                         {0xFFF0: ("DOS_START_FAIL", "private"), 0xFFF1: ("DOS_START_DONE", "private"),
                          0xFFF4: ("DOS_TERM_NEXT", "private"), 0xFFF5: ("DOS_TERM_DONE", "private"),
                          0xFFF7: ("DOS_XCPT_END", "private"), 0xFFF8: ("DOS_XCPT_CONTEXT", "private"),
                          0xFFFA: ("DOS_SIGNAL_FOCUS", "private"),
                          0xFFFB: ("DOS_SET_DIR", "private"), 0xFFFC: ("DOS_QUERY_DIR", "private"),
                          0xFFFD: ("DOS_FIND_FIRST", "private"), 0xFFFE: ("DOS_FIND_NEXT", "private"),
                          0xFFEE: ("DOS_SIGNAL_RETURN", "private"), 0xFFEB: ("DOS_DELETE_FILE", "private"),
                          0xFFEC: ("DOS_STAT_PATH", "private"), 0xFFED: ("DOS_STAT_FILE", "private"),
                          0xFFE8: ("DOS_MOVE_FILE", "private"), 0xFFE9: ("DOS_SET_PATH", "private"),
                          0xFFEA: ("DOS_SET_FILE", "private"), 0xFFE6: ("DOS_CREATE_DIR", "private"),
                          0xFFE7: ("DOS_DELETE_DIR", "private")})
        self.assertEqual((self.dos[378].clase, self.dos[378].impl), ("local", "dos_set_signal_exception_focus"))
        self.assertEqual([p.to for p in self.dos[0xFFF4].params], ["hecha", None, None, None])
        self.assertEqual([p.to for p in self.dos[0xFFF0].params], ["hmod", "eax"])
        # Spec ST (D-191): DosSleep(0) -> monitor.yield; QUOTA_EXCEEDED -> 8 (decision 4).
        sleep = self.dos[229]
        # ST amendment E1 (D-215): the deadline of the tick grid, computed by the monitor.
        self.assertEqual([(p.nombre, p.to, p.escala, p.conversion.nombre) for p in sleep.params],
                         [("msec", "until", None, "monitor.tick_deadline")])
        self.assertEqual([(e.param, e.valor, e.op.nombre_completo) for e in sleep.especiales],
                         [("msec", 0, "monitor.yield")])
        # Spec H10, H10d, rule 6: a DosSleep cancelled by a signal gives 322.
        self.assertEqual(sleep.status_map, {"QUOTA_EXCEEDED": "ERROR_NOT_ENOUGH_MEMORY",
                                            "INTERRUPTED": "ERROR_TS_WAKEUP"})

    def test_traducciones_declarativas(self):
        # DosQueryHType: class -> low byte; pAttr: console properties (characters, output
        # and input, 0x7, since the maintenance after H10c, I-12) -> 0x8083 (D-168).
        p = {x.nombre: x for x in self.dos[224].params}
        self.assertEqual(p["pType"].values.pares, [(0, 1), (1, 2), (2, 3)])
        self.assertEqual(p["pType"].values.otro, "INTERNAL")
        self.assertIsNone(p["pAttr"].bits)
        # Spec H7, R4: the two ends of a pipe (input 4 -> 3, output 2 -> 5; PIPES, crear).
        self.assertEqual(p["pAttr"].values.pares, [(0, 0), (0x8083, 7), (3, 4), (5, 2)])
        self.assertEqual(p["pAttr"].values.otro, "INTERNAL")
        # DosResetBuffer(0xFFFF) -> os2proc.flush_all.
        (esp,) = self.dos[254].especiales
        self.assertEqual((esp.param, esp.valor, esp.op.nombre_completo), ("hFile", 0xFFFF, "os2proc.flush_all"))
        # DosSetFilePtr: method -> whence (other -> 3, D-173), 132 and 131, range 25 above 0x7FFFFFFF.
        e = self.dos[256]
        p = {x.nombre: x for x in e.params}
        self.assertEqual(e.status_map, {"NOT_SUPPORTED": "ERROR_SEEK_ON_DEVICE",
                                        "INVALID_ARGUMENT": "ERROR_NEGATIVE_SEEK",
                                        "INVALID_REQUEST": "ERROR_INVALID_FUNCTION"})
        self.assertEqual(p["method"].values.pares, [(0, 0), (1, 1), (2, 2)])
        self.assertIsNone(p["method"].values.otro)
        self.assertEqual(p["method"].values.defecto, 3)
        self.assertEqual((p["ibActual"].range_error, p["ibActual"].range_max), ("ERROR_SEEK", 0x7FFFFFFF))
        self.assertEqual((p["ib"].tipo, p["ib"].to), ("i32", "off"))
        # DosWrite: written <= cbWrite by contract (decision 18).
        p = {x.nombre: x for x in self.dos[282].params}
        self.assertEqual(p["pcbActual"].range_error, "INTERNAL")
        # DosRead (Spec S12, R4): NOT_SUPPORTED -> 1 and IO_ERROR -> 26, provisional.
        e = self.dos[281]
        # CORRUPT -> 26, provisional (Spec H9, H9b R3; D-332, precision of 12 December 2026).
        self.assertEqual(e.status_map, {"NOT_SUPPORTED": "ERROR_INVALID_FUNCTION", "IO_ERROR": "ERROR_NOT_DOS_DISK",
                                        "CORRUPT": "ERROR_NOT_DOS_DISK"})
        self.assertEqual([(x.nombre, x.to, x.desde) for x in e.params],
                         [("hFile", "h", None), ("pBuffer", None, "buf"), ("cbRead", None, None),
                          ("pcbActual", None, "n")])

    def test_traduccion_por_omision(self):
        valores = {e.nombre: e.valor for e in self.m.errores}
        self.assertEqual({t.estado: (t.apiret, valores[t.apiret]) for t in self.m.traducciones}, {
            "NO_MEMORY": ("ERROR_NOT_ENOUGH_MEMORY", 8),
            "INVALID_ARGUMENT": ("ERROR_INVALID_PARAMETER", 87),
            "INVALID_ADDRESS": ("ERROR_INVALID_ADDRESS", 487),
            "ACCESS_DENIED": ("ERROR_ACCESS_DENIED", 5),
            "INVALID_HANDLE": ("ERROR_INVALID_HANDLE", 6),
            "NOT_FOUND": ("ERROR_FILE_NOT_FOUND", 2),
            "NOT_SUPPORTED": ("ERROR_INVALID_FUNCTION", 1),
            "INTERRUPTED": ("ERROR_INTERRUPT", 95),
            "IO_ERROR": ("ERROR_WRITE_FAULT", 29),
            "INVALID_ROW": ("ERROR_VIO_ROW", 358),         # Spec H6, R5 (decision A)
            "INVALID_COLUMN": ("ERROR_VIO_COL", 359),
            "PEER_CLOSED": ("ERROR_BROKEN_PIPE", 109),     # Spec H7, R4 (D-296, 1)
        })
        self.assertTrue(all(t.source for t in self.m.traducciones))
        self.assertEqual(valores["ERROR_SEEK_ON_DEVICE"], 132)
        self.assertEqual(valores["ERROR_NEGATIVE_SEEK"], 131)
        self.assertEqual(valores["ERROR_CPLIST_TOO_SMALL"], 473)
        self.assertEqual(valores["ERROR_CP_NOT_MOVED"], 474)   # D-153
        self.assertEqual(valores["ERROR_BUFFER_OVERFLOW"], 111)

    def test_region_vcpu_d95(self):
        # D-95 (amendment S4): 512 + max_threads + tid, inside the overlap check.
        reg = {n: (p, u) for n, p, u in modelo.regiones_cspace(self.m.servidores)}
        self.assertEqual(reg["VCPU"], (528, 543))
        self.assertEqual(reg["NOTIFY"], (512, 527))

    def test_servidores(self):
        # E1 (amendment S3), amendment S5 and amendment S8 (D-124, D-125).
        srv = self.m.servidores
        self.assertEqual((srv.root.id, srv.root.clientes), (4, ["server"]))
        self.assertEqual((srv.max_tasks, srv.max_threads, srv.task_untyped_bits, srv.max_handles), (64, 16, 22, 256))
        self.assertEqual([(s.nombre, s.id, s.boot_order) for s in srv.servidores],
                         [("time", 7, 1), ("memory", 2, 2), ("objects", 5, 3), ("proc", 6, 4), ("console", 3, 5),
                          ("files", 9, 6), ("pipes", 10, 7), ("os2", 1, 8)])   # pipes: Spec H7, R4
        # Spec S9 (D-198 to D-201): call graph, participants, bank and limits.
        self.assertEqual({s.nombre: s.calls for s in srv.servidores if s.calls},
                         {"objects": ["console", "files", "pipes"],
                          "proc": ["root", "objects", "memory", "console", "files", "time", "pipes"],
                          "os2": ["root", "proc", "objects", "memory", "console", "files", "time", "pipes"]})
        # Spec H7, R4 (D-295, 3): pipes after time and before objects; memory the last.
        self.assertEqual({s.nombre: s.exit_order for s in srv.servidores if s.exit_order is not None},
                         {"time": 0, "pipes": 1, "objects": 2, "console": 3, "files": 4, "memory": 5})
        # Spec S10, R8 (D-209): the bank of the personality is os2_max_procs × (max_threads − 1).
        self.assertEqual({s.nombre: s.deferred_slots for s in srv.servidores if s.deferred_slots},
                         {"files": 1024, "proc": 63, "time": 1024, "os2": 240, "console": 1024, "pipes": 1024})
        # Spec H7, R4 (D-296, 2): only operations of io are deferred; pipes defers
        # both, and console io.read since H10c (D-347, 4).
        self.assertEqual({s.nombre: s.defers for s in srv.servidores if s.defers},
                         {"pipes": ["io.read", "io.write"], "console": ["io.read"]})
        # Spec H6, R5: the banks of time and console are max_tasks × max_threads, so a
        # wait of every thread fits and text.key_read never answers QUOTA_EXCEEDED.
        for nombre in ("time", "console", "pipes"):
            self.assertEqual(next(s for s in srv.servidores if s.nombre == nombre).deferred_slots,
                             srv.max_tasks * srv.max_threads, nombre)
        self.assertEqual((srv.max_procs, srv.os2_max_procs), (63, 16))
        self.assertEqual([s.nombre for s in srv.servidores if s.pool_percent], ["memory"])
        self.assertEqual({s.nombre: s.ioports for s in srv.servidores if s.ioports},
                         {"time": [(0x40, 0x43), (0x61, 0x61)], "console": [(0x3F8, 0x3FF)]})
        # Spec ST (D-189): IRQ 0 of the PIT through pin 2 of the IOAPIC.
        self.assertEqual({s.nombre: s.irq for s in srv.servidores if s.irq}, {"time": (0, 2), "console": (0, 4)})   # IRQ 4 of COM1 (Spec H6, R6)
        self.assertEqual([s.nombre for s in srv.servidores if s.personality], ["os2"])
        # Spec H7, R1 (D-280, 1): files mounts the bootfs as a volume. Since Spec
        # H10, H10b (closing of H10a), os2 no longer receives the CPIO.
        self.assertEqual([s.nombre for s in srv.servidores if s.bootfs], ["files"])
        self.assertEqual({s.nombre: s.implements for s in srv.servidores if s.implements},
                         {"time": ["proclife", "interrupt"], "memory": ["proclife"], "objects": ["proclife"],
                          "console": ["io", "objref", "xfer", "proclife", "interrupt"],   # interrupt: Spec H10, H10d
                          "files": ["io", "objref", "xfer", "proclife", "files"],   # Spec S12, R2; H7, R1
                          "pipes": ["io", "objref", "xfer", "proclife", "interrupt"]})   # Spec H7, R4
        # The console endpoint reaches os2 for io; console filters per service (decision 42).
        self.assertEqual(srv.por_nombre("console").clientes, ["os2", "native", "server"])
        self.assertTrue(all("ACCESS_DENIED" in op.errores for op in self.ops["console"].values()))
        self.assertEqual(
            {s.nombre: (s.cnode_bits, s.untyped_bits) for s in srv.servidores},
            {"time": (12, 22), "memory": (18, 24), "objects": (12, 22), "proc": (12, 22), "console": (12, 22), "files": (12, 23),
             "pipes": (12, 22), "os2": (12, 22)},
        )
        self.assertEqual(srv.load_window_bits, 28)
        # Production startup list is empty; the test images set their own (S6b).
        self.assertEqual((srv.por_nombre("os2").startup, srv.por_nombre("os2").startup_env), ([], []))


if __name__ == "__main__":
    unittest.main()
