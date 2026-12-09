"""I-3 of docs/incidencias.md: the tools of knowledge/ with Python 3.10 and
git 2.34. Sources.ref_exists keeps the exit codes of «git show-ref --exists»
(0 exists, 2 does not exist, another one an error) with «git show-ref
--verify -q», and tomllib falls back to tomli."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

KNOWLEDGE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(KNOWLEDGE / "validation"))
from storage import Sources


def git(repo, *args):
    subprocess.run(["git", "-C", str(repo), *args], check=True, capture_output=True)


class RefExists(unittest.TestCase):
    def test_existe_no_existe_y_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            repo = Path(tmp, "r")
            repo.mkdir()
            git(repo, "init", "-q")
            git(repo, "-c", "user.name=t", "-c", "user.email=t@t", "commit", "-q", "--allow-empty", "-m", "x")
            git(repo, "update-ref", "refs/knowledge/current", "HEAD")
            sources = Sources(repo)
            self.assertEqual(sources.ref_exists("refs/knowledge/current"), 0)
            self.assertEqual(sources.ref_exists("refs/knowledge/trials/x/current"), 2)
            # A ref that points to a missing object, and a directory that is not a repository: errors.
            (repo / ".git/refs/knowledge/roto").write_text("0" * 39 + "1\n")
            self.assertNotIn(sources.ref_exists("refs/knowledge/roto"), (0, 2))
            nada = Path(tmp, "nada")
            nada.mkdir()
            self.assertNotIn(Sources(nada).ref_exists("refs/knowledge/current"), (0, 2))

    def test_misma_respuesta_que_exists(self):
        # Where git has --exists, both forms agree on the three cases.
        version = subprocess.run(["git", "show-ref", "--exists", "HEAD"], capture_output=True)
        if b"unknown option" in version.stderr or version.returncode == 129:
            self.skipTest("git sin show-ref --exists")
        with tempfile.TemporaryDirectory() as tmp:
            repo = Path(tmp)
            git(repo, "init", "-q")
            git(repo, "-c", "user.name=t", "-c", "user.email=t@t", "commit", "-q", "--allow-empty", "-m", "x")
            git(repo, "update-ref", "refs/knowledge/current", "HEAD")
            sources = Sources(repo)
            for ref in ("refs/knowledge/current", "refs/knowledge/otra"):
                exists = subprocess.run(["git", "-C", tmp, "show-ref", "--exists", ref], capture_output=True)
                self.assertEqual(sources.ref_exists(ref), exists.returncode, ref)


class Toml(unittest.TestCase):
    def test_respaldo_tomli(self):
        sys.path.insert(0, str(KNOWLEDGE / "extraction"))
        import extract
        self.assertEqual(extract.tomllib.loads('a = 1\n'), {"a": 1})


if __name__ == "__main__":
    unittest.main()
