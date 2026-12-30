"""Test of R3: wdump of the test DOSCALLS.DLL lists exactly the 10 remote
DOSCALLS ordinals. scripts/stubgen.sh links the DLL."""

import re
import subprocess
import sys
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[3]
DLL = RAIZ / "out" / "test-dll" / "DOSCALLS.DLL"
sys.path.insert(0, str(RAIZ / "tools" / "stubgen"))

import modelo  # noqa: E402

RE_ENTRADA = re.compile(r"ordinal = ([0-9A-F]+)\s+flags = \w+\s+offset = \w+\s+EXPORTED")


class DllDePrueba(unittest.TestCase):
    def test_wdump_lista_los_ordinales_remotos(self):
        self.assertTrue(DLL.is_file(), f"falta {DLL}; ejecute scripts/stubgen.sh")
        salida = subprocess.run(["wdump", "-q", str(DLL)], check=True, capture_output=True, text=True).stdout
        exportados = sorted(int(o, 16) for o in RE_ENTRADA.findall(salida))
        m = modelo.cargar(RAIZ / "idl", RAIZ / "api")
        doscalls = next(d for d in m.dlls if d.nombre == "DOSCALLS")
        remotos = sorted(e.ordinal for e in doscalls.exports if e.clase == "remote")
        # Since Spec ST, DosSleep (229); since S10 (R6b), DosQueryMem (306); since R7,
        # DosResumeThread (237) and DosCreateThread (311); since R8, DosWaitThread (349).
        # Since Spec SM, DosCreateMutexSem (331), DosCloseMutexSem (333), DosRequestMutexSem (334),
        # DosReleaseMutexSem (335) and DosQueryMutexSem (336). Since Spec S12 (R4), DosRead (281) and DosOpen (273).
        # Spec H7, R1: DosQueryModuleName (320); R2: DosKillProcess (235), DosWaitChild (280), DosExecPgm (283);
        # R3: DosSetFHState (221), DosDupHandle (260), DosQueryFHState (276) and DosSetRelMaxFH (382);
        # R4: DosCreatePipe (239). Spec H7b, R4: DosAcknowledgeSignalException (418).
        # Spec H10, H10b: DosSetDefaultDisk (220), DosFindClose (263) and DosQueryCurrentDisk (275).
        self.assertEqual(len(remotos), 35)
        # Since Spec S10 (R6; D-193) also the local thread-local memory APIs (guest/doscalls/tlm.c),
        # and since Spec H6b (R4; D-276) the pointer conversions (guest/doscalls/flatsel.asm),
        # and since Spec H7b (R1) the exception APIs 354 to 357 (guest/doscalls/xcpt.c)
        # and since R4 DosSetSignalExceptionFocus (378, guest/doscalls/senales.c).
        # DosExit (234) is exported through its wrapper (decision 1 of R1): still one entry.
        locales = sorted(e.ordinal for e in doscalls.exports if e.clase == "local")
        # Since Spec H10 (H10b), 255, 264, 265 and 274 (guest/doscalls/dirs.c) and 228 (searchp.c).
        # Since Spec SG (R2), 110, 223, 259 and 279 (guest/doscalls/fileman.c); since R3, 218, 219 and 271;
        # since R4, 226 and 270.
        self.assertEqual(locales, [110, 218, 219, 223, 226, 228, 255, 259, 264, 265, 270, 271, 274, 279, 354, 355, 356, 357,
                                   378, 425, 426, 454, 455])
        # Since Spec H6 (R2), the provisional entries of N4 (decision 5 of H6); 357 is local since H7b (R1).
        # Since H10b, 263, 264, 265, 274 and 275 are no longer provisional, and 278 is.
        provisionales = sorted(e.ordinal for e in doscalls.exports if e.clase == "provisional")
        self.assertEqual(len(provisionales), 4)   # 223, 259 and 279 are local since Spec SG (R2), 218 and 219 since R3, 270 since R4
        self.assertEqual(exportados, sorted(remotos + locales + provisionales))


if __name__ == "__main__":
    unittest.main()
