"""Tests of the independent review of N3 (Spec SQ, R7; D-234) with a stub of Codex
($CODEX_BIN): the previous checks, the isolated directory, the files of every pass,
the schema validation with one retry, the isolation check of the command log, the
report, the escalation and the negative control (a planted defect that the report
must contain). Nothing here calls a model."""

import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2]
REVISAR = RAIZ / "scripts" / "revisar.py"

STUB = r'''#!/usr/bin/env python3
import json, os, sys
a = sys.argv[1:]
if a == ["--version"]:
    print("codex-cli " + os.environ.get("STUB_VERSION", "0.164.0"))
    sys.exit(0)
d = os.environ["STUB_DIR"]
n = len(os.listdir(d + "/llamadas"))
prompt = sys.stdin.read()
open(f"{d}/prompt{n}.txt", "w").write(prompt)
json.dump({"args": a, "cwd": os.getcwd(), "stdin": prompt[:60], "revision": sorted(os.listdir("revision")),
           "env": {k: os.environ.get(k) for k in ("HOME", "CODEX_HOME", "SHELL")}},
          open(f"{d}/llamadas/{n}.json", "w"))
resp = open(f"{d}/respuesta{min(n, int(os.environ.get('STUB_N', '1')) - 1)}.json").read()
open(a[a.index("-o") + 1], "w").write(resp)
sys.stdout.write(open(d + "/jsonl.txt").read())
'''

HALLAZGO = {"id": "H01", "archivo": "servers/memory/mapeo.c", "linea": 5, "severidad": "defecto",
            "categoria": "recursos", "descripcion": "Falta una liberación.", "evidencia": "La línea 5 no libera.",
            "certeza": "verificado", "referencia": "D-211"}


def git(repo, *args):
    return subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@t", *args], cwd=repo, check=True,
                          capture_output=True, text=True).stdout.strip()


class Base(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="test-revisar-")).resolve()
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.repo = self.tmp / "repo"
        self.stub_dir = self.tmp / "stub"
        (self.stub_dir / "llamadas").mkdir(parents=True)
        stub = self.tmp / "codex"
        stub.write_text(STUB)
        stub.chmod(0o755)
        self.env = {**os.environ, "CODEX_BIN": str(stub), "STUB_DIR": str(self.stub_dir)}
        r = self.repo
        for f, t in {"toolchain.lock": '[codex]\ncli = { minimum = "0.164.0" }\nmodelo_mecanica = "m-barato"\n'
                                       'modelo_fondo = "m-fuerte"\nesfuerzo = "medium"\n',
                     "docs/prompts/revision-codigo.md": (RAIZ / "docs/prompts/revision-codigo.md").read_text(),
                     "docs/prompts/otro.md": "otro prompt\n", "docs/sesiones/nota.md": "nota\n",
                     "out/basura.txt": "x\n", "CLAUDE.md": "reglas\n", "docs/specs/X1.md": "# X1\n",
                     "docs/decisiones.md": "D-1\n", "docs/arquitectura.md": "arq\n",
                     "docs/revisiones/criticos.txt": "# c\nservers/memory/*.c\nlib/epoch/*.c\n",
                     "lib/epoch/epoch.c": "int epoca;\n", "tools/x.py": "x = 1\n"}.items():
            (r / f).parent.mkdir(parents=True, exist_ok=True)
            (r / f).write_text(t)
        shutil.copy(RAIZ / "docs/revisiones/esquema-hallazgos.json", r / "docs/revisiones/esquema-hallazgos.json")
        shutil.copy(RAIZ / "servers/memory/mapeo.c", r / "servers/memory/mapeo.c") if (r / "servers/memory").exists() \
            else (r / "servers/memory").mkdir(parents=True) or shutil.copy(RAIZ / "servers/memory/mapeo.c",
                                                                           r / "servers/memory/mapeo.c")
        git(r, "init", "-q")
        (r / ".gitignore").write_text("out/\n")
        git(r, "add", "-A")
        git(r, "commit", "-q", "-m", "base")
        self.ini = git(r, "rev-parse", "HEAD")
        (r / "servers/memory/mapeo.c").write_text((r / "servers/memory/mapeo.c").read_text() + "\n/* cambio */\n")
        (r / "tools/y.py").write_text("".join(f"y{i} = {i}  # " + "z" * 60 + "\n" for i in range(60)))
        (r / "docs/decisiones.md").write_text("D-1\nD-2 cambio de docs\n")
        (r / "CLAUDE.md").write_text("reglas cambiadas\n")
        git(r, "add", "-A")
        git(r, "commit", "-q", "-m", "cambio")
        self.fin = git(r, "rev-parse", "HEAD")
        self.respuesta([HALLAZGO])
        self.jsonl(["/bin/sh -c \"rg -n pres_soltar servers\""])

    def respuesta(self, hallazgos, pasada="fondo", n=0):
        (self.stub_dir / f"respuesta{n}.json").write_text(json.dumps({"pasada": pasada, "hallazgos": hallazgos}))

    def jsonl(self, comandos):
        (self.stub_dir / "jsonl.txt").write_text("".join(
            json.dumps({"type": "item.completed", "item": {"type": "command_execution", "command": c}}) + "\n"
            for c in comandos) + json.dumps({"type": "turn.completed", "usage": {"input_tokens": 100, "output_tokens": 20}}) + "\n")

    def revisar(self, *args, env=None):
        return subprocess.run([sys.executable, "-I", str(REVISAR), "--repo", str(self.repo), *args], capture_output=True,
                              text=True, env={**self.env, **(env or {})})

    def llamadas(self):
        return [json.loads(p.read_text()) for p in sorted((self.stub_dir / "llamadas").iterdir())]

    def informe(self, spec="X1"):
        return (self.repo / "docs/revisiones" / f"{spec}.md").read_text()


class Previas(Base):
    def test_agents_en_el_repositorio(self):
        (self.repo / "AGENTS.md").write_text("instrucciones\n")
        git(self.repo, "add", "AGENTS.md")
        git(self.repo, "commit", "-q", "-m", "a")
        r = self.revisar("X1", self.ini, "HEAD", "fondo")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("AGENTS.md", r.stderr)
        self.assertEqual(self.llamadas(), [])

    def test_agents_en_un_ancestro(self):
        (self.tmp / "AGENTS.md").write_text("instrucciones\n")
        r = self.revisar("X1", self.ini, self.fin, "fondo")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("AGENTS.md", r.stderr)

    def test_cambios_sin_commit(self):
        (self.repo / "tools/x.py").write_text("x = 3\n")
        r = self.revisar("X1", self.ini, self.fin, "fondo")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("sin commit", r.stderr)

    def test_el_informe_sin_commit_no_cuenta_como_cambio(self):
        self.assertEqual(self.revisar("X1", self.ini, self.fin, "fondo").returncode, 0)
        self.assertIn("docs/revisiones/X1.md", git(self.repo, "status", "--porcelain"))
        self.assertEqual(self.revisar("X1", self.ini, self.fin, "fondo").returncode, 0)

    def test_version_anterior_a_la_minima_falla(self):
        for v in ("0.163.9", "0.99.0", "no-es-version"):
            r = self.revisar("X1", self.ini, self.fin, "fondo", env={"STUB_VERSION": v})
            self.assertNotEqual(r.returncode, 0, v)
            self.assertIn("0.164.0 o posterior", r.stderr)
        self.assertEqual(self.llamadas(), [])

    def test_version_minima_o_posterior_pasa_y_se_registra(self):
        for v in ("0.164.0", "0.166.0", "1.0.0"):
            r = self.revisar("X1", self.ini, self.fin, "fondo", env={"STUB_VERSION": v})
            self.assertEqual(r.returncode, 0, (v, r.stderr))
            self.assertIn(f"Codex CLI {v}.", self.informe())


class Directorio(Base):
    def test_contenido_y_archivos_por_pasada(self):
        self.respuesta([HALLAZGO], pasada="mecanica")
        r = self.revisar("X1", self.ini, self.fin, "mecanica")
        self.assertEqual(r.returncode, 0, r.stderr)
        c = self.llamadas()[0]
        self.assertTrue(c["cwd"].startswith("/tmp") or c["cwd"].startswith("/private/tmp"))
        self.assertFalse(Path(c["cwd"]).exists(), "el directorio temporal se borra")
        self.assertEqual(c["revision"], ["archivos.txt", "esquema.json", "pasada.txt", "spec.md"],
                         "la pasada mecanica lleva el diff en el prompt, no en un archivo")
        self.assertIn("Prompt fijo del revisor", c["stdin"])
        self.assertIn("Eres un revisor independiente", (self.stub_dir / "prompt0.txt").read_text())
        a = c["args"]
        for opcion in ("-s", "read-only", "--skip-git-repo-check", "--ephemeral", "--ignore-user-config",
                       "--ignore-rules", "--json", "--output-schema"):
            self.assertIn(opcion, a)
        self.assertEqual(a[a.index("-m") + 1], "m-barato")
        self.assertIn('model_reasoning_effort="medium"', a)

    def test_la_pasada_de_fondo_usa_los_criticos_tocados(self):
        self.revisar("X1", self.ini, self.fin, "fondo")
        self.assertEqual(self.llamadas()[0]["args"][self.llamadas()[0]["args"].index("-m") + 1], "m-fuerte")
        # the stub does not keep the directory: the files are checked through the unit functions
        sys.path.insert(0, str(RAIZ / "scripts"))
        import revisar as rv
        self.assertEqual(rv.seleccionar(self.repo, self.ini, self.fin, "mecanica", []),
                         ["servers/memory/mapeo.c", "tools/y.py"], "docs/ y CLAUDE.md quedan fuera")
        self.assertEqual(rv.seleccionar(self.repo, self.ini, self.fin, "fondo", []), ["servers/memory/mapeo.c"])
        self.assertEqual(rv.seleccionar(self.repo, self.ini, self.fin, "fondo", ["tools/x.py"]),
                         ["servers/memory/mapeo.c", "tools/x.py"])
        self.assertEqual(rv.seleccionar(self.repo, self.ini, self.fin, "completo", []),
                         ["lib/epoch/epoch.c", "servers/memory/mapeo.c"])

    def test_completo_no_crea_diff(self):
        r = self.revisar("X1", self.ini, self.fin, "completo")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.llamadas()[0]["revision"], ["archivos.txt", "esquema.json", "pasada.txt", "spec.md"])

    def test_el_arbol_no_lleva_notas(self):
        sys.path.insert(0, str(RAIZ / "scripts"))
        import revisar as rv
        d, _ = rv.armar_directorio(self.repo, "X1", self.ini, self.fin, "fondo", [])
        try:
            self.assertFalse((d / "docs/sesiones").exists())
            self.assertFalse((d / "out").exists())
            self.assertFalse((d / "CLAUDE.md").exists())
            self.assertFalse((d / "docs/prompts/otro.md").exists())
            self.assertTrue((d / "docs/prompts/revision-codigo.md").exists())
            self.assertTrue((d / "docs/decisiones.md").exists() and (d / "docs/arquitectura.md").exists())
            self.assertFalse(Path.home().resolve() in d.parents)
        finally:
            shutil.rmtree(d)


class Informe(Base):
    def test_informe_con_cabecera_y_tabla(self):
        r = self.revisar("X1", self.ini, self.fin, "fondo")
        self.assertEqual(r.returncode, 0, r.stderr)
        t = self.informe()
        for esperado in ("# Revisión independiente de X1", "## Pasada fondo — m-fuerte", "Codex CLI 0.164.0.",
                         "SHA-256 del prompt", "SHA-256 del esquema", self.ini[:12], self.fin[:12], "tokens: 120",
                         "Aislamiento: verificado (1 comandos", "`servers/memory/mapeo.c:5`", "Falta una liberación."):
            self.assertIn(esperado, t)
        fila = [ln for ln in t.split("\n") if ln.startswith("| H01")][0]
        self.assertTrue(fila.endswith("|  |"), "la columna Respuesta queda vacía")

    def test_repetir_una_pasada_reemplaza_su_seccion(self):
        self.revisar("X1", self.ini, self.fin, "fondo")
        self.revisar("X1", self.ini, self.fin, "fondo")
        self.respuesta([HALLAZGO], pasada="mecanica")
        self.assertEqual(self.revisar("X1", self.ini, self.fin, "mecanica").returncode, 0)
        t = self.informe()
        self.assertEqual(t.count("## Pasada fondo"), 1)
        self.assertEqual(t.count("## Pasada mecanica"), 1)

    def test_la_barra_vertical_se_escapa(self):
        self.respuesta([{**HALLAZGO, "descripcion": "a | b"}])
        self.revisar("X1", self.ini, self.fin, "fondo")
        self.assertIn("a \\| b", self.informe())

    def test_archivo_inexistente_se_marca(self):
        self.respuesta([{**HALLAZGO, "archivo": "no/existe.c"}])
        self.revisar("X1", self.ini, self.fin, "fondo")
        self.assertIn("[archivo inexistente]", self.informe())

    def test_sin_hallazgos(self):
        self.respuesta([])
        r = self.revisar("X1", self.ini, self.fin, "fondo")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("(ninguno)", self.informe())


class Validacion(Base):
    def test_respuesta_invalida_se_reintenta_una_vez(self):
        (self.stub_dir / "respuesta0.json").write_text("esto no es JSON")
        self.respuesta([HALLAZGO], n=1)
        r = self.revisar("X1", self.ini, self.fin, "fondo", env={"STUB_N": "2"})
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(len(self.llamadas()), 2)

    def test_dos_respuestas_invalidas_fallan_sin_informe(self):
        self.respuesta([{**HALLAZGO, "severidad": "grave"}])
        r = self.revisar("X1", self.ini, self.fin, "fondo")
        self.assertNotEqual(r.returncode, 0)
        self.assertEqual(len(self.llamadas()), 2)
        self.assertFalse((self.repo / "docs/revisiones/X1.md").exists())

    def test_campos_de_mas_o_de_menos(self):
        sys.path.insert(0, str(RAIZ / "scripts"))
        import revisar as rv
        esquema = json.loads((RAIZ / "docs/revisiones/esquema-hallazgos.json").read_text())
        ok = {"pasada": "fondo", "hallazgos": [HALLAZGO]}
        self.assertEqual(rv.validar(ok, esquema), [])
        self.assertTrue(rv.validar({**ok, "extra": 1}, esquema))
        self.assertTrue(rv.validar({"pasada": "fondo"}, esquema))
        self.assertTrue(rv.validar({"pasada": "otra", "hallazgos": []}, esquema))
        self.assertTrue(rv.validar({**ok, "hallazgos": [{**HALLAZGO, "id": "H1"}]}, esquema))
        self.assertTrue(rv.validar({**ok, "hallazgos": [{**HALLAZGO, "linea": 0}]}, esquema))
        self.assertTrue(rv.validar({**ok, "hallazgos": [{**HALLAZGO, "descripcion": "x" * 301}]}, esquema))
        self.assertTrue(rv.validar({**ok, "hallazgos": [HALLAZGO] * 21}, esquema))
        self.assertTrue(rv.validar({**ok, "hallazgos": [{**HALLAZGO, "linea": "5"}]}, esquema))

    def test_la_pasada_del_informe_debe_coincidir(self):
        self.respuesta([HALLAZGO], pasada="mecanica")
        r = self.revisar("X1", self.ini, self.fin, "fondo")
        self.assertNotEqual(r.returncode, 0)

    def test_identificadores_repetidos(self):
        self.respuesta([HALLAZGO, HALLAZGO])
        r = self.revisar("X1", self.ini, self.fin, "fondo")
        self.assertNotEqual(r.returncode, 0)


class Aislamiento(Base):
    def rechazado(self, comando):
        self.jsonl([comando])
        r = self.revisar("X1", self.ini, self.fin, "fondo")
        self.assertNotEqual(r.returncode, 0, comando)
        self.assertIn("fuera del directorio", r.stderr)
        self.assertFalse((self.repo / "docs/revisiones/X1.md").exists())

    def test_ruta_absoluta_fuera(self):
        self.rechazado("/bin/sh -c 'cat /etc/passwd'")

    def test_subir_con_puntos(self):
        self.rechazado("sed -n 1,5p ../../otro/archivo.c")

    def test_home(self):
        self.rechazado("cat ~/.codex/auth.json")
        self.rechazado("cat $HOME/.ssh/id_rsa")

    def test_se_permite_lo_del_directorio_y_los_binarios(self):
        for c in ("/bin/sh -c \"rg -n 'a|/b' servers\"", "sed 's/a/b/' lib/epoch/epoch.c", "/usr/bin/grep -rn x .",
                  "rg 'x..y' servers", "cat /dev/null"):
            self.jsonl([c])
            r = self.revisar("X1", self.ini, self.fin, "fondo")
            self.assertEqual(r.returncode, 0, (c, r.stderr))

    def test_un_registro_sin_comandos_rechaza_el_informe(self):
        self.jsonl([])
        r = self.revisar("X1", self.ini, self.fin, "fondo")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("no tiene comandos reconocibles", r.stderr)
        self.assertFalse((self.repo / "docs/revisiones/X1.md").exists())

    def test_un_registro_ilegible_rechaza_el_informe(self):
        (self.stub_dir / "jsonl.txt").write_text("esto no es JSON\n")
        r = self.revisar("X1", self.ini, self.fin, "fondo")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("no se puede interpretar", r.stderr)
        self.assertFalse((self.repo / "docs/revisiones/X1.md").exists())

    def test_un_registro_vacio_rechaza_el_informe(self):
        (self.stub_dir / "jsonl.txt").write_text("")
        r = self.revisar("X1", self.ini, self.fin, "fondo")
        self.assertNotEqual(r.returncode, 0)
        self.assertFalse((self.repo / "docs/revisiones/X1.md").exists())


class Escalada(Base):
    def test_lista_los_archivos_con_hallazgos_inferidos_fuera_de_los_criticos(self):
        self.respuesta([{**HALLAZGO, "archivo": "tools/y.py", "certeza": "inferido"},
                        {**HALLAZGO, "id": "H02", "archivo": "servers/memory/mapeo.c", "certeza": "inferido"},
                        {**HALLAZGO, "id": "H03", "archivo": "tools/x.py", "certeza": "verificado"}], pasada="mecanica")
        r = self.revisar("X1", self.ini, self.fin, "mecanica")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("--agregar: tools/y.py", r.stdout)
        self.assertEqual((self.repo / "out/revisiones/X1/escalada.txt").read_text(), "tools/y.py\n")


class ControlNegativo(Base):
    def lineas_de_la_funcion(self):
        t = (self.repo / "servers/memory/mapeo.c").read_text().split("\n")
        ini = next(i for i, ln in enumerate(t, 1) if ln.startswith("enum os_status mapeo_pagina("))
        return ini, next(i for i in range(ini, len(t)) if t[i - 1] == "}")

    def test_se_siembra_solo_en_la_copia(self):
        ini, fin = self.lineas_de_la_funcion()
        self.respuesta([{**HALLAZGO, "linea": ini + 45}])
        antes = (self.repo / "servers/memory/mapeo.c").read_text()
        r = self.correr_sembrado()
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("control negativo: ok", r.stdout)
        self.assertEqual((self.repo / "servers/memory/mapeo.c").read_text(), antes, "el repositorio no cambia")
        self.assertFalse((self.repo / "docs/revisiones/X1.md").exists(), "el informe sembrado no se versiona")
        self.assertTrue((self.repo / "out/revisiones/X1/control-negativo.md").exists())

    def correr_sembrado(self):
        return subprocess.run([sys.executable, "-I", str(REVISAR), "--repo", str(self.repo), "--sembrar", "X1", self.ini,
                               self.fin, "fondo"], capture_output=True, text=True, env=self.env)

    def test_falla_si_el_informe_no_contiene_el_defecto(self):
        self.respuesta([])
        r = self.correr_sembrado()
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("control negativo: FALLA", r.stdout)

    def test_falla_si_el_hallazgo_esta_en_otro_archivo_o_funcion(self):
        self.respuesta([{**HALLAZGO, "archivo": "lib/epoch/epoch.c", "linea": 1}])
        self.assertIn("FALLA", self.correr_sembrado().stdout)
        self.respuesta([{**HALLAZGO, "linea": 1}])
        self.assertIn("FALLA", self.correr_sembrado().stdout)

    def test_el_defecto_esta_en_la_copia_que_recibe_el_revisor(self):
        sys.path.insert(0, str(RAIZ / "scripts"))
        import revisar as rv
        rv.ROOT = self.repo
        d, _ = rv.armar_directorio(self.repo, "X1", self.ini, self.fin, "fondo", [])
        try:
            antes = (d / "servers/memory/mapeo.c").read_text()
            f, i, j = rv.sembrar(d)
            despues = (d / f).read_text()
            self.assertEqual(antes.count("pres_soltar(k);") - 1, despues.count("pres_soltar(k);"))
            self.assertTrue(i < j)
        finally:
            shutil.rmtree(d)
            rv.ROOT = RAIZ


class Fragmentos(Base):
    def prompts(self):
        return [p.read_text() for p in sorted(self.stub_dir.glob("prompt*.txt"))]

    def test_la_division_cubre_cada_linea_una_sola_vez(self):
        sys.path.insert(0, str(RAIZ / "scripts"))
        import revisar as rv
        diff = ""
        for i in range(7):
            diff += f"diff --git a/f{i}.c b/f{i}.c\n--- a/f{i}.c\n+++ b/f{i}.c\n" + "".join(
                f"+linea {j} del archivo {i} " + "x" * (i * 10) + "\n" for j in range(5 if i != 3 else 400))
        diff += "diff --git a/g.bin b/g.bin\nBinary files differ\n"
        for limite in (50, 300, 1000, 5000, 10**9):
            fr = rv.dividir_diff(diff, limite)
            self.assertEqual("".join(t for f in fr for _, t, _ in f), diff, limite)
            lineas = [ln for f in fr for _, t, _ in f for ln in t.splitlines(keepends=True)]
            self.assertEqual(lineas, diff.splitlines(keepends=True), limite)
            for f in fr:
                tam = sum(len(t.encode()) for _, t, _ in f)
                un_trozo = len(f) == 1
                self.assertTrue(tam <= limite or un_trozo, (limite, tam))
        self.assertEqual(len(rv.dividir_diff(diff, 10**9)), 1)
        grande = rv.dividir_diff(diff, 1000)
        continuaciones = [(a, c) for f in grande for a, _, c in f if a == "f3.c"]
        self.assertGreater(len(continuaciones), 2, "un archivo mayor se reparte entre fragmentos consecutivos")
        self.assertEqual([c for _, c in continuaciones], [False] + [True] * (len(continuaciones) - 1))

    def test_docs_y_claude_quedan_fuera_y_el_resto_entra(self):
        self.respuesta([HALLAZGO], pasada="mecanica")
        r = self.revisar("X1", self.ini, self.fin, "mecanica")
        self.assertEqual(r.returncode, 0, r.stderr)
        p = self.prompts()[0]
        diff = p[p.index("## Fragmento 1 de"):]
        self.assertIn("diff --git a/servers/memory/mapeo.c", diff)
        self.assertIn("diff --git a/tools/y.py", diff)
        self.assertNotIn("docs/decisiones.md", diff)
        self.assertNotIn("CLAUDE.md", diff)
        self.assertNotIn("reglas cambiadas", p)

    def test_cada_fragmento_es_una_llamada_con_su_prompt_y_el_informe_los_reune(self):
        self.respuesta([HALLAZGO], pasada="mecanica")
        r = self.revisar("X1", self.ini, self.fin, "mecanica", env={"REVISAR_FRAGMENTO_BYTES": "1500"})
        self.assertEqual(r.returncode, 0, r.stderr)
        n = len(self.llamadas())
        self.assertGreater(n, 1)
        ps = self.prompts()
        for i, p in enumerate(ps, 1):
            self.assertIn(f"Fragmento {i} de {n} del diff", p)
            self.assertIn("Eres un revisor independiente", p)
            self.assertIn("arq", p[p.index("## docs/arquitectura.md"):])
        t = self.informe()
        self.assertIn(f"llamadas: {n}", t)
        for i in range(1, n + 1):
            self.assertIn(f"F{i}-H01", t)
        self.assertIn("| Fragmento | Archivos | Bytes | Tokens | Duración | Hallazgos |", t)

    def test_un_fragmento_sin_respuesta_valida_rechaza_el_informe_completo(self):
        self.respuesta([HALLAZGO], pasada="mecanica", n=0)
        (self.stub_dir / "respuesta1.json").write_text("no es JSON")
        (self.stub_dir / "respuesta2.json").write_text("tampoco")
        r = self.revisar("X1", self.ini, self.fin, "mecanica", env={"REVISAR_FRAGMENTO_BYTES": "1500", "STUB_N": "3"})
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("el informe completo se rechaza", r.stderr)
        self.assertFalse((self.repo / "docs/revisiones/X1.md").exists())

    def test_el_entorno_de_codex(self):
        env = {**self.env, "CODEX_HOME": "/ruta/codex-del-usuario"}
        self.env = env
        self.revisar("X1", self.ini, self.fin, "fondo")
        e = self.llamadas()[0]["env"]
        self.assertEqual(e["CODEX_HOME"], "/ruta/codex-del-usuario")
        self.assertEqual(e["SHELL"], "/bin/sh")
        self.assertEqual(e["HOME"], self.llamadas()[0]["cwd"], "HOME es el directorio aislado")
        self.assertNotEqual(e["HOME"], os.path.expanduser("~"))

    def test_codex_home_por_omision_es_el_del_usuario(self):
        env = {k: v for k, v in self.env.items() if k != "CODEX_HOME"}
        self.env = env
        self.revisar("X1", self.ini, self.fin, "fondo")
        self.assertEqual(self.llamadas()[0]["env"]["CODEX_HOME"], os.path.join(os.path.expanduser("~"), ".codex"))

    def test_una_shell_de_inicio_de_sesion_rechaza_el_informe(self):
        for c in ("/bin/zsh -lc 'rg x .'", "bash -lc 'rg x .'", "/bin/bash --login -c 'ls'"):
            self.jsonl([c])
            r = self.revisar("X1", self.ini, self.fin, "fondo")
            self.assertNotEqual(r.returncode, 0, c)
            self.assertIn("shell de inicio de sesión", r.stderr)
        self.jsonl(["/bin/sh -c 'rg x .'", "/bin/zsh -c 'rg x .'"])
        self.assertEqual(self.revisar("X1", self.ini, self.fin, "fondo").returncode, 0)

    def test_la_regla_de_arquitectura_solo_si_el_archivo_existe(self):
        self.revisar("X1", self.ini, self.fin, "fondo")
        sin = self.prompts()[-1]
        self.assertNotIn("reglas-arquitectura", sin)
        self.assertIn("Eres un revisor independiente", sin)
        sys.path.insert(0, str(RAIZ / "scripts"))
        import revisar as rv
        real = (RAIZ / "docs/prompts/revision-codigo.md").read_text()
        (self.repo / "docs/reglas-arquitectura.toml").write_text("# reglas\n")
        git(self.repo, "add", "-A")
        git(self.repo, "commit", "-q", "-m", "reglas")
        con = rv.prompt_fijo(self.repo, "HEAD")
        self.assertEqual(con, real, "con el archivo, el prompt es el fijo, sin cambios")
        git(self.repo, "rm", "-q", "docs/reglas-arquitectura.toml")
        git(self.repo, "commit", "-q", "-m", "sin reglas")
        sin = rv.prompt_fijo(self.repo, "HEAD")
        self.assertNotIn("reglas-arquitectura", sin)
        self.assertIn("pruebas que no pueden fallar", sin.lower().replace("Pruebas", "pruebas"))
        self.assertEqual((self.repo / "docs/prompts/revision-codigo.md").read_text(), real,
                         "el archivo del prompt no se modifica")


if __name__ == "__main__":
    unittest.main()
