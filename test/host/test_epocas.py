"""Exhaustive model of the epoch protocol of D-213 (Spec S10, R5a): every
interleaving under sequential consistency (the total order of seq_cst, D-213)
of two readers, one collector and the owner of the space, with two
retirements of the same physical frame, stop_thread and the reuse of a slot.

Actors (each step is one atomic access to G, S[k] or the page map entry, or a
local step):
  - reader 1 on slot 1: two spans;
  - reader 0 on slot 0: two spans, stopped for good by the owner at any point;
  - reader 0' on slot 0 (reuse of the slot): one span, started by the owner
    after it clears S[0] (D-213, B2);
  - collector (memory): the page p is mapped to frame f; retirement (map
    invalid, EPT with sentinel, fetch_add), reclamation when (E) holds, the
    same frame committed again at p, a second retirement and reclamation;
  - owner: mark reader 0 as ended (the view of the personality and of memory
    about which threads are alive), stop it for good (stop_thread: its TCB
    never runs again), clear S[0], start reader 0'. Between the mark and the
    stop, reader 0 may still be inside a span.
A span of reader k: e = load(G); store(S[k], e); load the map entry (if
invalid, no access); access the frame; store(S[k], 0). The reclamation sweeps
the slots one load per step and restarts if one is active with S[k] < t.

Invariant: no reader accesses a frame that is RECLAIMED or FREE, nor one that
went through RECLAIMED after the reader validated it (the frame reused). The
model also checks that the protocol is not vacuous: both reclamations happen
in some execution, and so does an access to a RETIRED frame.

Mutants of the protocol, each of which must break the invariant: the
retirement increments G before invalidating the map; a reader reuses the
translation of its previous span (C); the owner clears S[0] before stopping
the reader (B2); G starts at 0; the reclamation accepts S[k] = t - 1; the
reader publishes S[k] after validating; the reclamation checks only the
slots of the readers that are alive in that view, skipping the slot of a
reader marked as ended that has not been stopped and cleared yet; the reader
stores S[k] = 0 before accessing.
"""

import unittest

INVALIDO = -1
LIVE, RETIRED, RECLAIMED, FREE = "LIVE", "RETIRED", "RECLAIMED", "FREE"
SLOTS = 2

# Reader program counters.
R_G, R_S, R_MAPA, R_ACCESO, R_SALIR, R_FIN = range(6)


class Mutacion:
    NINGUNA = ""
    RETIRO_INVERTIDO = "retiro: fetch_add antes de invalidar el mapa"
    SIN_REVALIDAR = "lector: reutiliza la traducción del tramo anterior (C)"
    LIMPIAR_ANTES = "dueño: S[0] = 0 antes de detener el lector (B2)"
    G_CERO = "G empieza en 0"
    UMBRAL_MENOS_UNO = "recuperación: acepta S[k] = t - 1"
    PUBLICAR_TARDE = "lector: publica S[k] después de validar"
    SOLO_VIVOS = "recuperación: revisa solo las ranuras de los lectores vivos"
    SALIR_ANTES = "lector: S[k] = 0 antes de acceder"


# Collector program: a list of operations, executed one step at a time.
COLECTOR = ("invalidar", "fetch_add", "barrer", "recuperar", "liberar", "comprometer",
            "invalidar", "fetch_add", "barrer", "recuperar", "liberar", "fin")


class Modelo:
    """State: (G, S, mapa, frame, colector, lectores, dueno), all tuples.

    frame = (estado, t, gen); colector = (pc, t, k); lector = (slot, pc, e, f,
    gen_validada, tramos, vivo, traduccion); dueno = pc (0 mark reader 0 as
    ended, 1 stop, 2 clear, 3 start reader 0', 4 done)."""

    def __init__(self, mutacion=Mutacion.NINGUNA):
        self.m = mutacion
        self.recuperaciones = set()
        self.acceso_retirado = False

    def inicial(self):
        g = 0 if self.m == Mutacion.G_CERO else 1
        lectores = (
            (1, R_G, 0, None, None, 2, True, None),
            (0, R_G, 0, None, None, 2, True, None),
            (0, R_G, 0, None, None, 1, False, None),   # reader 0', started by the owner
        )
        orden = COLECTOR
        if self.m == Mutacion.RETIRO_INVERTIDO:
            orden = tuple(self._invertir(COLECTOR))
        self.programa = orden
        return (g, (0,) * SLOTS, 0, (LIVE, 0, 0), (0, 0, 0), lectores, 0)

    @staticmethod
    def _invertir(prog):
        prog = list(prog)
        for i in range(len(prog) - 1):
            if prog[i] == "invalidar" and prog[i + 1] == "fetch_add":
                prog[i], prog[i + 1] = prog[i + 1], prog[i]
        return prog

    # --- Steps ---------------------------------------------------------------------

    def sucesores(self, st):
        """(successor, violation) pairs of every enabled step."""
        g, s, mapa, frame, col, lectores, dueno = st
        res = []
        for i, lec in enumerate(lectores):
            if lec[6] and lec[1] != R_FIN:
                res.append(self._paso_lector(st, i))
        if self.programa[col[0]] != "fin":
            res.append(self._paso_colector(st))
        if dueno < 4:
            res.append(self._paso_dueno(st))
        return res

    def _paso_lector(self, st, i):
        g, s, mapa, frame, col, lectores, dueno = st
        slot, pc, e, f, gen, tramos, vivo, trad = lectores[i]
        s = list(s)
        violacion = None
        publicar_tarde = self.m == Mutacion.PUBLICAR_TARDE
        if pc == R_G:
            e, pc = g, (R_MAPA if publicar_tarde else R_S)
        elif pc == R_S:
            s[slot] = e
            pc = R_ACCESO if publicar_tarde else R_MAPA
        elif pc == R_MAPA:
            if self.m == Mutacion.SIN_REVALIDAR and trad is not None:
                f, gen = trad
            elif mapa == INVALIDO:
                f, gen = None, None
            else:
                f, gen = mapa, frame[2]
            trad = (f, gen) if f is not None else trad
            if publicar_tarde:
                pc = R_S
            elif self.m == Mutacion.SALIR_ANTES:
                pc = R_SALIR
            else:
                pc = R_ACCESO
        elif pc == R_ACCESO:
            if f is not None:
                estado, _, gen_actual = frame
                if estado in (RECLAIMED, FREE) or gen_actual != gen:
                    violacion = f"lector del slot {slot} accede a un frame {estado} (gen {gen} -> {gen_actual})"
                elif estado == RETIRED:
                    self.acceso_retirado = True
            if self.m == Mutacion.SALIR_ANTES:
                tramos -= 1
                pc = R_G if tramos > 0 else R_FIN
                f = gen = None
            else:
                pc = R_SALIR
        elif pc == R_SALIR:
            s[slot] = 0
            if self.m == Mutacion.SALIR_ANTES:
                pc = R_ACCESO
            else:
                tramos -= 1
                pc = R_G if tramos > 0 else R_FIN
                f = gen = None
        lectores = list(lectores)
        lectores[i] = (slot, pc, e, f, gen, tramos, vivo, trad)
        return (g, tuple(s), mapa, frame, col, tuple(lectores), dueno), violacion

    def _paso_colector(self, st):
        g, s, mapa, frame, col, lectores, dueno = st
        pc, t, k = col
        op = self.programa[pc]
        estado, ft, gen = frame
        if op == "invalidar":
            mapa = INVALIDO     # the EPT unmapping with the sentinel does not touch the host window
            pc += 1
        elif op == "fetch_add":
            g += 1
            t = g
            estado, ft = RETIRED, t
            pc += 1
            k = 0
        elif op == "barrer":
            v = s[k]
            umbral = t - 1 if self.m == Mutacion.UMBRAL_MENOS_UNO else t
            if self.m == Mutacion.SOLO_VIVOS and not self._vivo_en_la_vista(k, dueno):
                v = 0           # the slot of a reader that is not alive in the view is skipped
            if v != 0 and v < umbral:
                k = 0           # (E) does not hold: the sweep starts again later
            elif k + 1 < SLOTS:
                k += 1
            else:
                pc += 1
        elif op == "recuperar":
            estado, gen = RECLAIMED, gen + 1
            self.recuperaciones.add(gen)
            pc += 1
        elif op == "liberar":
            estado = FREE
            pc += 1
        elif op == "comprometer":
            # The same physical frame, committed again at the same page.
            estado, ft = LIVE, 0
            mapa = 0
            pc += 1
        return (g, s, mapa, (estado, ft, gen), (pc, t, k), lectores, dueno), None

    @staticmethod
    def _vivo_en_la_vista(k, dueno):
        """True if slot k has a reader alive in the view: reader 0 until it is
        marked as ended (owner step 0), reader 0' once started (step 3)."""
        return k != 0 or dueno == 0 or dueno >= 4

    def _paso_dueno(self, st):
        g, s, mapa, frame, col, lectores, dueno = st
        lectores = list(lectores)
        s = list(s)
        detener, limpiar = (2, 1) if self.m == Mutacion.LIMPIAR_ANTES else (1, 2)
        if dueno == 0:
            pass                                          # reader 0 marked as ended; it may still run
        elif dueno == detener:
            r = lectores[1]
            lectores[1] = r[:6] + (False,) + r[7:]       # stop_thread: reader 0 never runs again
        elif dueno == limpiar:
            s[0] = 0                                      # B2: the owner clears the slot
        elif dueno == 3:
            r = lectores[2]
            lectores[2] = r[:6] + (True,) + r[7:]        # reuse of slot 0
        return (g, tuple(s), mapa, frame, col, tuple(lectores), dueno + 1), None

    # --- Exploration -------------------------------------------------------------------

    def explorar(self, limite=5_000_000):
        """Every reachable state; returns (states, first violation or None)."""
        inicio = self.inicial()
        vistos = {inicio}
        pila = [inicio]
        while pila:
            st = pila.pop()
            for nuevo, violacion in self.sucesores(st):
                if violacion is not None:
                    return len(vistos), violacion
                if nuevo not in vistos:
                    vistos.add(nuevo)
                    if len(vistos) > limite:
                        raise RuntimeError("el espacio de estados excede el límite")
                    pila.append(nuevo)
        return len(vistos), None


class ModeloD213(unittest.TestCase):
    def test_protocolo(self):
        m = Modelo()
        estados, violacion = m.explorar()
        self.assertIsNone(violacion, violacion)
        # Not vacuous: both reclamations and an access to a RETIRED frame are reachable.
        self.assertEqual(m.recuperaciones, {1, 2})
        self.assertTrue(m.acceso_retirado)
        print(f"\nmodelo D-213: {estados} estados, sin violaciones")

    def test_mutantes(self):
        for mutacion in (Mutacion.RETIRO_INVERTIDO, Mutacion.SIN_REVALIDAR, Mutacion.LIMPIAR_ANTES,
                         Mutacion.G_CERO, Mutacion.UMBRAL_MENOS_UNO, Mutacion.PUBLICAR_TARDE,
                         Mutacion.SOLO_VIVOS, Mutacion.SALIR_ANTES):
            with self.subTest(mutacion):
                estados, violacion = Modelo(mutacion).explorar()
                self.assertIsNotNone(violacion, f"el modelo no detecta: {mutacion}")
                print(f"\nmutante «{mutacion}»: {violacion} ({estados} estados)")


if __name__ == "__main__":
    unittest.main()
