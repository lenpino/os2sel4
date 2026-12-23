"""Tests of the stubgen changes of Spec H10, H10d, stage d1 (D-348): the
service interrupt (raise and clear, only from the personality) in console,
pipes and time; INTERRUPTED in io.read, io.write and text.key_read; the CSpace
region of the break notifications in console and the break_client field of the
boot table (the servers that may call text.break_subscribe). They run on the
real idl/, api/ and servers.toml, changing one thing per test."""

import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[3]


def generate(change=None):
    """Runs stubgen on a copy of idl/ and api/; returns (code, stderr, files)."""
    with tempfile.TemporaryDirectory() as tmp:
        for d in ("idl", "api"):
            shutil.copytree(RAIZ / d, Path(tmp, d))
        if change:
            path = Path(tmp, change[0])
            text = path.read_text()
            assert change[1] in text, "el cambio no se aplica"
            path.write_text(text.replace(change[1], change[2], 1))
        r = subprocess.run([sys.executable, str(RAIZ / "tools" / "stubgen" / "stubgen.py"), "--idl", "idl", "--api",
                            "api", "--out", "out"], cwd=tmp, capture_output=True, text=True)
        files = {}
        if r.returncode == 0:
            out = Path(tmp, "out")
            for f in out.rglob("*"):
                if f.is_file() and f.suffix in (".h", ".c"):
                    files[str(f.relative_to(out))] = f.read_text()
    return r.returncode, r.stderr.strip(), files


class Interrupt(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.code, cls.err, cls.files = generate()

    def test_generates(self):
        self.assertEqual((self.code, self.err), (0, ""))

    def test_demux_in_the_three_servers(self):
        for srv in ("console", "pipes", "time"):
            h = self.files[f"servers/{srv}/gen_interrupt_demux.h"]
            self.assertIn("kal42_ipc_interrupt_raise(const struct gen_caller *caller, os_procid_t proc, uint32_t tid)", h)
            self.assertIn("kal42_ipc_interrupt_clear(const struct gen_caller *caller, os_procid_t proc, uint32_t tid)", h)
        others = [n for n in self.files if n.endswith("gen_interrupt_demux.h")]
        self.assertEqual(sorted(others), sorted(f"servers/{s}/gen_interrupt_demux.h" for s in ("console", "pipes", "time")))

    def test_only_the_personality_calls(self):
        c = self.files["servers/time/gen_interrupt_demux.c"]
        self.assertIn("OS_ACCESS_DENIED", c)

    def test_interrupted_declared(self):
        # The declared status check of the demultiplexers (D-128) admits
        # INTERRUPTED in io.read and io.write of console and pipes and in
        # text.key_read; the files server does not wait and declares the same IDL.
        for srv in ("console", "pipes"):
            c = self.files[f"servers/{srv}/gen_io_demux.c"]
            self.assertEqual(c.count("st == OS_INTERRUPTED"), 2, srv)
        self.assertIn("st == OS_INTERRUPTED", self.files["servers/console/gen_text_demux.c"])

    def test_no_access_denied_fails(self):
        code, err, _ = generate(("idl/core/interrupt.toml", 'errors = ["ACCESS_DENIED"]', 'errors = []'))
        self.assertNotEqual(code, 0)
        self.assertIn("una operación con callers declara ACCESS_DENIED", err)


class BreakKey(unittest.TestCase):
    def test_region_and_client(self):
        code, err, files = generate()
        self.assertEqual((code, err), (0, ""))
        self.assertIn("#define GEN_SLOT_NOTIFY_BREAK(id) (592 + (id))", files["include/gen_cspace.h"])
        self.assertIn("kal42_ipc_text_break_subscribe(const struct gen_caller *caller, uint32_t on)",
                      files["servers/console/gen_text_demux.h"])
        self.assertIn("kal42_ipc_text_break_take(const struct gen_caller *caller, uint32_t *count, uint32_t *session)",
                      files["servers/console/gen_text_demux.h"])
        c = files["roottask/gen_boot_table.c"]
        blocks = re.findall(r'\.name = "(\w+)",.*?\.break_client = (\d)', c, re.S)
        self.assertEqual(sorted(n for n, v in blocks if v == "1"), ["os2"])
        self.assertEqual(len(blocks), 8)

    def test_without_callers_no_client(self):
        code, err, files = generate(("idl/core/text.toml",
                                     'id = 17\nreply = true\ncallers = ["personality"]\nerrors = ["ACCESS_DENIED"]',
                                     'id = 17\nreply = true\nerrors = []'))
        self.assertEqual(code, 0, err)
        self.assertNotIn(".break_client = 1", files["roottask/gen_boot_table.c"])


if __name__ == "__main__":
    unittest.main()
