"""Host tests of scripts/preflight.py: the conditions of a valid run of
scripts/ci.sh. Each type is seen to pass and to block, over a small repository
made for the test; the last ones run scripts/ci.sh itself, blocked, and check
the real catalogue."""

import json
import os
import socket
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
import preflight  # noqa: E402

CI_SH = """#!/usr/bin/env bash
VARIANTS_A=(s1 s3)
VARIANTS_B=(s1 s3)
TESTS_A=(s3)
TESTS_B=(s3)
"""
BUILD_SH = """case "$IMAGE" in
    s1) SUFFIX="" ;;
    s3) SUFFIX="-s3" ;;
    h9cm) SUFFIX="-h9cm" ;;
esac
"""
CONDITION = """[[condicion]]
id = "una"
titulo = "t"
tipo = "comando"
shell = "true"
nivel = "bloquea"
donde = "inicio"
porque = "p"
antecedente = "a"
resuelve = "agente"
pasos = ["x"]
"""


def git(cwd, *args):
    return subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.com", "-c", "commit.gpgsign=false",
                           "-c", "protocol.file.allow=always", *args],
                          cwd=cwd, check=True, capture_output=True, text=True).stdout.strip()


class Base(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name).resolve()
        self.root = self.tmp / "repo"
        self.root.mkdir()
        git(self.root, "init", "-q")
        self.write("scripts/ci.sh", CI_SH)
        self.write("scripts/build.sh", BUILD_SH)
        self.write("scripts/test-s3.sh", "")
        self.write("idl/a.toml", "x = 1\n")
        self.write("lib/a.c", "int a;\n")
        self.write("toolchain.lock", '[k]\nv = "1.2+b"\n')
        self.write(".gitignore", "out/\n")
        self.commit()

    def write(self, name, text):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")
        return path

    def commit(self):
        git(self.root, "add", "-A")
        git(self.root, "commit", "-q", "-m", "c")
        return git(self.root, "rev-parse", "HEAD")

    def check(self, kind, _ctx=None, **params):
        return preflight.TYPES[kind][0](params, _ctx or self.ctx())

    def ctx(self, **options):
        return preflight.Context(self.root, **options)

    def build(self, name, stamp=None, home=None):
        d = self.root / "out" / name
        d.mkdir(parents=True)
        (d / "CMakeCache.txt").write_text(f"CMAKE_HOME_DIRECTORY:INTERNAL={home or self.root}\n")
        if stamp:
            (d / "huella.txt").write_text(stamp + "\n")
        return d


class Types(Base):
    def test_comando(self):
        self.assertEqual(self.check("comando", shell="echo v 1.2+b", salida="v {lock:k.v}$"), [])
        self.assertIn("v 1.3", self.check("comando", shell="echo v 1.3", salida="v {lock:k.v}$")[0]["detalle"])
        self.assertEqual(self.check("comando", shell="echo roto; exit 4")[0]["detalle"], "roto")
        self.assertIn("4", self.check("comando", shell="exit 4")[0]["detalle"])
        self.assertEqual(self.check("comando", shell="true", vacia=True), [])
        self.assertEqual(len(self.check("comando", shell="echo a; echo b", vacia=True)), 2)

    def test_archivos_texto_programas(self):
        self.assertEqual(self.check("archivos", rutas=["lib/*.c"]), [])
        self.assertEqual(len(self.check("archivos", rutas=["lib/*.c", "lib/*.x"])), 1)
        self.assertEqual(self.check("texto", archivos=["lib/a.c"], exigido=["^int a"], prohibido=["double"]), [])
        self.assertEqual(len(self.check("texto", archivos=["lib/a.c"], exigido=["double"], prohibido=["^int"])), 2)
        self.assertEqual(len(self.check("texto", archivos=["lib/*.x"], exigido=["a"])), 1)
        self.assertEqual(len(self.check("programas", nombres=["git", "no-existe-este"])), 1)

    def test_disco_y_carga(self):
        self.assertEqual(self.check("disco", minimo_gb={"contenedor": 0, "run": 1e9}), [])
        self.assertEqual(len(self.check("disco", self.ctx(run=True), minimo_gb={"contenedor": 0, "run": 1e9})), 1)
        self.assertEqual(self.check("carga", maximo_por_cpu=1e6), [])
        self.assertEqual(len(self.check("carga", maximo_por_cpu=-1)), 1)

    def test_puertos(self):
        with socket.socket() as s:
            s.bind(("127.0.0.1", 0))
            port = s.getsockname()[1]
            self.assertEqual(self.check("puertos", puertos=[port]), [])
            s.listen()
            self.assertEqual(len(self.check("puertos", puertos=[port])), 1)

    def test_corrida_activa(self):
        self.write("scripts/build.sh", "echo listo; read -r _\n")
        other = self.tmp / "otra/scripts"
        other.mkdir(parents=True)
        (other / "build.sh").write_text("echo listo; read -r _\n")
        rule, ctx = r"^build\.sh$", self.ctx(container=True)
        for cwd, blocked in ((other.parent, 0), (self.root, 1)):
            p = subprocess.Popen(["bash", "scripts/build.sh"], cwd=cwd, stdin=subprocess.PIPE, stdout=subprocess.PIPE)
            try:
                p.stdout.readline()
                self.assertEqual(len(self.check("corrida_activa", ctx, guiones=rule)), blocked)
            finally:
                p.communicate(b"\n")
        self.assertEqual(self.check("corrida_activa", ctx, guiones=rule), [])

    def test_revision(self):
        first = git(self.root, "rev-parse", "HEAD")
        self.assertEqual(self.check("revision", self.ctx(commit=first[:10])), [])
        self.write("lib/a.c", "int b;\n")
        self.commit()
        self.assertIn("se esperaba", self.check("revision", self.ctx(commit=first))[0]["detalle"])
        self.assertIn("no existe", self.check("revision", self.ctx(commit="nada"))[0]["detalle"])
        self.assertEqual(self.check("revision"), [])

    def test_operaciones(self):
        self.write("idl/p.toml", '[service]\nname = "p"\n[[op]]\nname = "uno"\n[[op]]\nname = "dos"\n')
        self.write("test/p.c", "void p_uno(void) {}\nvoid p_dos_mas(void) {}\n")
        found = self.check("operaciones", idl="idl/p.toml", archivos=["test/p.c"])
        self.assertEqual([f["detalle"] for f in found], ["test/p.c: falta la función p_dos"])

    def test_listas_ci(self):
        self.assertEqual(self.check("listas_ci"), [])
        self.write("scripts/ci.sh", CI_SH.replace("TESTS_B=(s3)", "TESTS_B=(s3 s4)").replace("_A=(s1 s3)", "_A=(s1 s3 zz)"))
        self.assertEqual(len(self.check("listas_ci")), 3)

    def test_submodulos(self):
        lib = self.tmp / "lib"
        lib.mkdir()
        git(lib, "init", "-q")
        (lib / "a").write_text("1")
        git(lib, "add", "a")
        git(lib, "commit", "-q", "-m", "1")
        git(self.root, "submodule", "--quiet", "add", str(lib), "kernel/x")
        good = git(lib, "rev-parse", "HEAD")
        self.write("toolchain.lock", f'c = "{good}"\n')
        self.commit()
        rule = {"commits": {"kernel/x": "c"}}
        self.assertEqual(self.check("submodulos", **rule), [])
        self.write("kernel/x/a", "2")
        self.assertIn("cambios sin commit", self.check("submodulos", **rule)[0]["detalle"])
        git(self.root / "kernel/x", "commit", "-qam", "2")
        self.assertIn("git submodule update", self.check("submodulos", **rule)[0]["comandos"][0])
        self.write("toolchain.lock", 'c = "0"\n')
        self.assertIn("toolchain.lock", self.check("submodulos", **rule)[0]["detalle"])
        clone = self.tmp / "clon"
        git(self.tmp, "clone", "-q", str(self.root), str(clone))
        found = self.check("submodulos", preflight.Context(clone), **rule)
        self.assertIn("no está descargado", found[0]["detalle"])

    def test_git_externo(self):
        self.assertEqual(self.check("git_externo"), [])
        git(self.root, "worktree", "add", "-q", str(self.tmp / "wt"))
        self.assertIn("worktree", self.check("git_externo", preflight.Context(self.tmp / "wt"))[0]["detalle"])
        git(self.tmp, "clone", "-q", "--shared", str(self.root), str(self.tmp / "sh"))
        self.assertIn("faltan objetos", self.check("git_externo", preflight.Context(self.tmp / "sh"))[0]["detalle"])

    def test_compilaciones(self):
        inputs = {"entradas": ["^idl/"]}
        now = preflight.stamp(self.ctx(), inputs["entradas"])
        self.build("build-A-s3", "vieja")       # ci.sh builds it again
        self.build("build-check-os2-link")      # not an image
        good = self.build("build-B-h9cm", now)
        self.assertEqual(self.check("compilaciones", **inputs), [])
        self.write("lib/a.c", "int otra;\n")    # not an input of the generated code
        self.assertEqual(self.check("compilaciones", **inputs), [])
        self.write("idl/nuevo.toml", "")        # a new file, still without git add
        found = self.check("compilaciones", **inputs)
        self.assertEqual(found[0]["comandos"], ["scripts/build.sh B h9cm"])
        (good / "huella.txt").unlink()
        self.assertIn("sin huella", self.check("compilaciones", **inputs)[0]["detalle"])
        self.build("build-A-vieja", now)
        self.assertIn("mv out/build-A-vieja", self.check("compilaciones", **inputs)[0]["comandos"][0])

    def test_cache_cmake(self):
        self.build("build-A")
        self.assertEqual(self.check("cache_cmake"), [])
        self.build("build-B", home="/otra")
        self.assertEqual(self.check("cache_cmake")[0]["comandos"], ["scripts/build.sh --limpio B"])
        self.assertEqual(self.check("cache_cmake", self.ctx(clean=True)), [])

    def test_fechas(self):
        path = self.root / "lib/a.c"
        os.utime(path, (1, 1))                                  # an old date alone is no fault
        self.build("build-A", preflight.stamp(self.ctx(), ["^idl/"]))
        self.assertEqual(self.check("fechas"), [])
        time.sleep(0.05)
        path.write_text("int c;\n")
        self.assertEqual(self.check("fechas"), [])              # a normal edit
        os.utime(path, (1, 1))                                  # as tar leaves it
        self.assertEqual(self.check("fechas")[0]["comandos"], ["touch lib/a.c"])
        self.assertEqual(self.check("fechas", self.ctx(clean=True)), [])
        os.utime(path)
        self.assertEqual(self.check("fechas"), [])


class Program(Base):
    def run_main(self, catalog, *args, **env):
        self.write("scripts/preflight.toml", catalog)
        self.write("scripts/preflight.py", (ROOT / "scripts/preflight.py").read_text(encoding="utf-8"))
        clean = {k: v for k, v in os.environ.items() if k not in ("OS2SEL4_CONTAINER", "CI_DESDE_HOST")}
        return subprocess.run([sys.executable, "-I", "scripts/preflight.py", *args], cwd=self.root,
                              env={**clean, **env}, capture_output=True, text=True)

    def test_pasa(self):
        r = self.run_main(CONDITION)
        self.assertEqual((r.returncode, r.stderr), (0, ""))
        data = json.loads((self.root / "out/previa/host.json").read_text())
        self.assertTrue(data["permitida"])

    def test_bloquea_y_explica(self):
        r = self.run_main(CONDITION.replace('"true"', '"echo motivo; exit 1"'), "--run")
        self.assertEqual(r.returncode, 3)
        for text in ("[1] una", "encontrado: motivo", "por qué importa: p", "paso 1: x", "scripts/ci.sh --previa --run"):
            self.assertIn(text, r.stdout)
        data = json.loads((self.root / "out/previa/host.json").read_text())
        self.assertFalse(data["permitida"])
        self.assertEqual(data["condiciones"][0]["hallazgos"][0]["detalle"], "motivo")

    def test_huella(self):
        catalog = CONDITION + CONDITION.replace('"una"', '"dos"').replace('"comando"', '"compilaciones"').replace(
            'shell = "true"', 'entradas = ["^idl/"]')
        build = self.build("build-A")
        r = self.run_main(catalog, "--huella", str(build))
        self.assertEqual(r.returncode, 0)
        self.assertIn(" lib/a.c", r.stdout)
        (build / "huella.txt").write_text(r.stdout)
        os.utime(self.write("lib/a.c", "int d;\n"), (1, 1))
        r = self.run_main(catalog, "--huella", str(build))
        self.assertEqual((r.returncode, r.stdout), (3, ""))
        self.assertIn("touch lib/a.c", r.stderr)

    def test_aviso_no_bloquea(self):
        r = self.run_main(CONDITION.replace('"true"', '"false"').replace('"bloquea"', '"avisa"'))
        self.assertEqual(r.returncode, 0)
        self.assertIn("aviso una", (self.root / "out/previa/host.resumen").read_text())

    def test_lo_que_no_se_puede_evaluar_bloquea(self):
        r = self.run_main(CONDITION.replace('"true"', '"sleep 5"\nlimite_s = 0.1'))
        self.assertEqual(r.returncode, 3)
        self.assertIn("no se pudo evaluar", r.stdout)

    def test_aceptar(self):
        fails = CONDITION.replace('"true"', '"false"')
        self.assertEqual(self.run_main(fails, "--aceptar", "una=una razón larga").returncode, 2)
        fails += 'acepta = "usuario"\n'
        self.assertEqual(self.run_main(fails, "--aceptar", "una=corta").returncode, 2)
        self.assertEqual(self.run_main(fails, "--aceptar", "otra=una razón larga").returncode, 2)
        self.assertIn("autorización expresa del usuario", self.run_main(fails).stdout)
        self.assertEqual(self.run_main(fails, "--aceptar", "una=una razón larga").returncode, 0)
        self.assertIn("ACEPTADA una: una razón larga", (self.root / "out/previa/host.resumen").read_text())

    def test_catalogo_invalido_bloquea(self):
        for bad in ("", "x = ", CONDITION + CONDITION, CONDITION.replace('"comando"', '"nada"'),
                    CONDITION.replace("shell", "shel"), CONDITION.replace('antecedente = "a"\n', ""),
                    CONDITION.replace('"bloquea"', '"bloqueo"')):
            r = self.run_main(bad)
            self.assertEqual(r.returncode, 3, bad)
            self.assertIn("no es válido", r.stdout)

    def test_donde(self):
        catalog = CONDITION.replace('"true"', '"false"')
        self.assertEqual(self.run_main(catalog, OS2SEL4_CONTAINER="1").returncode, 3)
        both = {"OS2SEL4_CONTAINER": "1", "CI_DESDE_HOST": "1"}
        self.assertEqual(self.run_main(catalog, **both).returncode, 0)      # the host checked it
        self.assertEqual(self.run_main(catalog.replace('"inicio"', '"contenedor"'), **both).returncode, 3)
        self.assertEqual(self.run_main(catalog.replace('"inicio"', '"host"'), **both).returncode, 0)
        self.assertEqual(self.run_main(catalog + 'modos = ["run"]\n').returncode, 0)


class RealTree(Base):
    def test_catalogo_del_repositorio(self):
        conditions = preflight.load_catalog(ROOT / "scripts/preflight.toml")
        for name in ("operaciones", "listas_ci", "texto", "archivos"):
            for c in (c for c in conditions if c["tipo"] == name):
                self.assertEqual(preflight.TYPES[name][0](c, preflight.Context(ROOT)), [], c["id"])

    def test_docker_credenciales(self):
        """The credential helper of Docker Desktop blocks, only on macOS, and its commands solve it."""
        c = next(c for c in preflight.load_catalog(ROOT / "scripts/preflight.toml") if c["id"] == "docker-credenciales")
        home, tools = self.tmp / "home", self.tmp / "bin"
        (home / ".docker/contexts/meta").mkdir(parents=True)
        tools.mkdir()
        config = home / ".docker/config.json"
        config.write_text('{"auths": {"x": {}}, "credsStore": "desktop", "currentContext": "desktop-linux"}')
        old = dict(os.environ)
        self.addCleanup(lambda: (os.environ.clear(), os.environ.update(old)))
        os.environ.update(HOME=str(home), PATH=f"{tools}:{old['PATH']}")
        os.environ.pop("DOCKER_CONFIG", None)
        for system, blocked in (("Linux", 0), ("Darwin", 1)):
            (tools / "uname").write_text(f"#!/bin/sh\necho {system}\n")
            (tools / "uname").chmod(0o755)
            found = preflight.check_comando(c, self.ctx())
            self.assertEqual(len(found), blocked)
        subprocess.run(["bash", "-c", found[0]["comandos"][0]], cwd=self.root, check=True)
        os.environ["DOCKER_CONFIG"] = str(self.root / "out/docker-config")
        self.assertEqual(preflight.check_comando(c, self.ctx()), [])
        self.assertEqual(json.loads((self.root / "out/docker-config/config.json").read_text()),
                         {"currentContext": "desktop-linux"})
        self.assertTrue((self.root / "out/docker-config/contexts/meta").is_dir())

    def test_ci_no_empieza(self):
        """The real ci.sh, with a condition that fails: exit 3 and out/ci untouched."""
        for name in ("ci.sh", "common.sh", "preflight.py"):
            self.write(f"scripts/{name}", (ROOT / "scripts" / name).read_text(encoding="utf-8"))
        kept = self.write("out/ci/resumen.txt", "anterior")
        self.write("scripts/preflight.toml", CONDITION.replace('"true"', '"false"'))
        for options in ([], ["--previa"], ["--limpio"]):
            r = subprocess.run(["bash", "scripts/ci.sh", *options], cwd=self.root, capture_output=True, text=True,
                               env={**os.environ, "OS2SEL4_CONTAINER": "1", "CI_DESDE_HOST": "0"})
            self.assertEqual(r.returncode, 3, r.stdout + r.stderr)
            self.assertIn("La corrida no empezó", r.stdout)
            self.assertEqual(kept.read_text(), "anterior")
        self.write("scripts/preflight.toml", CONDITION)
        r = subprocess.run(["bash", "scripts/ci.sh", "--previa"], cwd=self.root, capture_output=True, text=True,
                           env={**os.environ, "OS2SEL4_CONTAINER": "1"})
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual(kept.read_text(), "anterior")


if __name__ == "__main__":
    unittest.main()
