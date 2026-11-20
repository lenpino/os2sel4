#!/usr/bin/env python3
"""Reproduce the S12 documentary checks and the historical bootstrap rejection."""

import argparse
import hashlib
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path
from time import perf_counter_ns

ROOT = Path(__file__).resolve().parents[3]
R1 = ROOT / "knowledge/extraction/incremental.py"
R3 = ROOT / "knowledge/publication/publish.py"
sys.path.insert(0, str(R1.parent))
sys.path.insert(0, str(ROOT / "knowledge/validation"))
from storage import Sources, atomic_json, require
from t1_authorization import T0, T0_ADVANCE, T0_MANIFEST, unique_citation

BASE = "8b742bb2f294c7420eb3d704de932f52ea870e90"
APPROVED = "3eb0201190a3167edb32248946e2071b9f4c0207"
CLOSE = "80fdde2a525a0aa731a2b6c1255f1373e108a7d7"
ACT = "7a8e37c21748c641a1409b43a439d634fa695aea"
RUN = "2a9a7f0985a1a6f62da206a8112b63cbbd2054d4"
DETECTION = "58f0da9f62d9ca4d89e8bcd6960c3cf560e94ae1"
FIX = "9c48bfc69b0f6b00e62c4dacf047fb67c4b8229c"
VERIFY = "e085c1cf36c8ee88a09a392fa0586d8d0a93799d"
MINUTES = "docs/sesiones/2026-11-02.md"
SPEC = "docs/specs/S12.md"
REGISTER = "docs/decisiones.md"
PROBE = "docs/investigacion/s0/2026-11-11/"
AUDIT_RESULT = "docs/revision-bugs/cierre-bug008-2026-11-13.md"
CLOSURE_QUOTE = "**S12 cerrada (12 de noviembre de 2026; `42e46bb`, `80fdde2`):**"
APPROVAL_QUOTE = "R1 a R6 aprobados para implementar (10 de noviembre de 2026), con D-255."
ENV = dict(os.environ, LC_ALL="C", GIT_CONFIG_GLOBAL=os.devnull, GIT_CONFIG_NOSYSTEM="1",
           GIT_AUTHOR_DATE="2026-11-20T00:00:00Z", GIT_COMMITTER_DATE="2026-11-20T00:00:00Z",
           GIT_AUTHOR_NAME="T1-R4 diagnostic fixture", GIT_COMMITTER_NAME="T1-R4 diagnostic fixture",
           GIT_AUTHOR_EMAIL="fixture@example.invalid", GIT_COMMITTER_EMAIL="fixture@example.invalid")

WITNESSES = (
    ("approval", APPROVED, SPEC, APPROVAL_QUOTE),
    ("definitive_closure", ACT, MINUTES, CLOSURE_QUOTE),
    ("original_partial_scope", BASE, REGISTER,
     "Reemplaza el provisional de D-224 (3) para la falta de espacio"),
    ("specialization", CLOSE, REGISTER, "cierra D-254, 1 y 3; precisa D-224, 1 a 4"),
    ("late_fault_survives", CLOSE, REGISTER,
     "una falla tardía al copiar desde el invitado sigue D-224 (3)"),
    ("per_chunk", CLOSE, REGISTER, "se mantiene la atomicidad por trozo de (4) como desviación documentada"),
    ("historic_window", BASE, REGISTER, "Tamaño y umbral de la ventana (cierra los pendientes de D-224; S11, R5)"),
    ("environment", RUN, PROBE + "README.md",
     "Grupo J completo (`S0.CMD J`) en ArcaOS 20.45, con la VM en **4\n"
     "procesadores** (`sistema procesadores=4`, índice 26 de `DosQuerySysInfo`)."),
    ("filesystem", RUN, PROBE + "README.md", "Unidad de trabajo `C:` con JFS; disquete FAT de 1,44 MB en `A:`"),
    ("exclusion", RUN, PROBE + "README.md", "solo para archivos regulares (D-254, 5)"),
    ("scope_observed", RUN, PROBE + "README.md",
     "En las 34 corridas con solapamiento, todas las llamadas\n"
     "devolvieron 0 con todos los bytes, y ninguna tuvo intercalado:\n- `mismo_1m`: dos segmentos enteros"),
    ("scope_limit", RUN, PROBE + "README.md",
     "el solapamiento de las marcas no garantiza que las dos\nllamadas compitieran dentro del sistema de archivos"),
    ("bug_detection", DETECTION, "docs/revision-bugs/s12-2026-11-12.md",
     "Se confirmó un hallazgo nuevo, BUG-008, de prioridad P2."),
    ("bug_implementation", FIX, "servers/objects/README.md",
     "rechazado. Después de un rechazo, la apertura siguiente vuelve a llamar al\n  dueño (BUG-008)."),
    ("bug_verification", VERIFY, AUDIT_RESULT, "Reproductor original de BUG-008 | 24 comprobaciones, 0 fallas"),
    ("bug_closure", VERIFY, AUDIT_RESULT, "**BUG-008 está cerrado y verificado en host**"),
    ("bug_environment", VERIFY, AUDIT_RESULT, "Ambos comandos terminaron con código 0, con ASan y UBSan."),
)


def git(repo, *args):
    return subprocess.run(["git", "-C", str(repo), *args], env=ENV,
                          capture_output=True, check=True).stdout


def source(commit, path, quote):
    return dict(commit=commit, path=path, quote=quote)


def row(body, identifier):
    rows = [line for line in body.splitlines() if line.startswith(f"| {identifier} |")]
    require(len(rows) <= 1, f"fila ambigua: {identifier}")
    return rows[0] if rows else None


def documentary(repo):
    reader = Sources(repo)
    docs, locators = {}, []
    for name, revision, path, quote in WITNESSES:
        citation = unique_citation(reader, source(revision, path, quote), VERIFY)
        body = docs.setdefault((revision, path), reader.blob(revision, path))
        line = body.count("\n", 0, body.index(quote)) + 1
        locators.append(dict(check=name, line=line, **citation))
    for name in ("ARCHIVOS-HILOS.TXT", "ARCHIVOS-PROCESOS.TXT"):
        key = (RUN, PROBE + name)
        docs[key] = reader.blob(*key)
    before, after = (docs[revision, REGISTER] for revision in (BASE, CLOSE))
    unchanged = [item for item in ("D-223", "D-224", "D-253")
                 if (literal := row(before, item)) is not None and literal == row(after, item)]
    require(unchanged == ["D-223", "D-224", "D-253"], "cambió una fila de supervivencia")
    require(row(before, "D-255") is None and row(after, "D-255"), "D-255 no apareció en el intervalo")
    archive = []
    for (revision, path), body in sorted(docs.items()):
        raw = body.encode()
        archive.append(dict(commit=revision, path=path, bytes=len(raw), sha256=hashlib.sha256(raw).hexdigest()))
    require(reader.ancestor(BASE, APPROVED) and reader.ancestor(APPROVED, CLOSE)
            and reader.ancestor(CLOSE, ACT) and reader.ancestor(ACT, DETECTION)
            and reader.ancestor(DETECTION, VERIFY) and reader.ancestor(FIX, VERIFY)
            and reader.ancestor(VERIFY, T0_ADVANCE), "orden recuperado incongruente")
    return dict(witnesses=locators, documents=archive, unchanged_rows=unchanged,
                new_row="D-255", documentary_cut=BASE, technical_close=CLOSE, closure_act=ACT,
                approval=APPROVED, bug="BUG-008", audit_state_at_closure="pending")


def receipt(repo, cutoff):
    raw = git(repo, "show", f"{T0}:{T0_MANIFEST}")
    return dict(version=1, source_cut=cutoff, scope=[], missing_sources=[],
                base=dict(commit=T0, source_cut=T0, advance_commit=T0_ADVANCE,
                          manifest=dict(path=T0_MANIFEST, sha256=hashlib.sha256(raw).hexdigest())),
                audit=dict(state="pending", scope="S12 al cierre", reason="la auditoría se documentó después"),
                spec=dict(id="S12", scope="S12 completa", conditions=[],
                          approved_version=source(APPROVED, SPEC, APPROVAL_QUOTE),
                          approval=dict(kind="unconditional", spec="S12", scope="S12 completa",
                                        source=source(APPROVED, SPEC, APPROVAL_QUOTE)),
                          closure=dict(kind="definitive", spec="S12", scope="S12 completa", commit=CLOSE,
                                       source=source(ACT, MINUTES, CLOSURE_QUOTE))))


def rejected(script, args, diagnostic):
    result = subprocess.run([sys.executable, "-B", str(script), *args], env=ENV, capture_output=True)
    require(result.returncode == 1 and result.stdout == b"" and diagnostic in result.stderr.decode(),
            f"resultado inesperado: {result.returncode} {result.stderr.decode()}")
    return dict(exit=result.returncode, stdout_bytes=len(result.stdout), diagnostic=diagnostic)


def historical_probe(repo, directory, timed):
    before = directory / "before.git"
    draft = directory / "diagnostic"
    git(directory, "init", "-q", "--bare", str(before))
    git(before, "fetch", "-q", str(repo), f"{BASE}:refs/heads/before")
    old = Sources(before)
    absent = old.git("cat-file", "-t", T0).returncode != 0
    listing = git(before, "ls-tree", "-r", BASE, "--", "knowledge", "docs/conocimiento")
    require(absent and not listing, "se encontró una publicación en el corte previo")
    history = git(repo, "log", "--all", "--reverse", "--format=%H", "--", "knowledge", "docs/conocimiento")
    first = history.decode().splitlines()[0]
    require(Sources(repo).ancestor(CLOSE, first), "la primera metadata debería ser posterior a S12")
    bootstrap = timed("historical_current_rejection", lambda: rejected(
        R3, ["--repo", str(before), "current"], "not a tree object"))
    git(directory, "clone", "--shared", "--no-checkout", "-q", str(repo), str(draft))
    name = "diagnostic-s12.json"
    results = {}
    for label, cutoff, diagnostic in (
        ("historical_cut", ACT, "cortes de la base incompatibles"),
        ("extended_source_cut", T0, "el cierre debe avanzar el corte base en la misma historia"),
    ):
        git(draft, "checkout", "-q", "--detach", cutoff)
        atomic_json(draft / name, receipt(repo, cutoff))
        git(draft, "add", name)
        git(draft, "-c", "commit.gpgsign=false", "commit", "-qm", "Diagnóstico aislado S12")
        rev = git(draft, "rev-parse", "HEAD").decode().strip()
        results[label] = timed(label, lambda: rejected(
            R1, ["--repo", str(draft), "--authorization-commit", rev, "--authorization-path", name],
            diagnostic))
    require(old.git("show-ref", "--exists", "refs/knowledge/current").returncode == 2,
            "la referencia aislada debería seguir ausente")
    return dict(previous_git_cut=BASE, previous_publication_found=False, earliest_knowledge_commit=first,
                known_approved_base=T0, known_advance_cut=T0_ADVANCE, historical_current=bootstrap,
                r1_attempts=results, reference_created=False)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", type=Path, default=ROOT)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    repo = args.repo.resolve()
    args.out.mkdir(parents=True, exist_ok=True)
    timings = {}

    def timed(name, function):
        started = perf_counter_ns()
        value = function()
        timings[name] = perf_counter_ns() - started
        return value

    reference = timed("documentary_retrieval_and_checks", lambda: documentary(repo))
    with tempfile.TemporaryDirectory(prefix="os2sel4-r4-s12-") as raw:
        directory = Path(raw)
        probe = timed("isolated_bootstrap_and_r1_diagnostics_total", lambda: historical_probe(repo, directory, timed))
    trace = dict(spec="S12", status="blocked_before_historical_delta", reference=reference, probe=probe)
    costs = dict(
        measured_ns=timings,
        documentary_documents=len(reference["documents"]),
        documentary_bytes=sum(item["bytes"] for item in reference["documents"]),
        documentary_witnesses=len(reference["witnesses"]),
        complete_incremental_cost=None,
        equivalent_complete_documentary_cost=None,
        unmeasured=["extraction", "semantic_integration", "candidate_validation", "architect_review",
                    "historical_publication", "historical_queries", "historical_recovery", "token_cost"],
        estimate=None,
    )
    atomic_json(args.out / "traza-s12.json", trace)
    atomic_json(args.out / "mediciones-s12.json", costs)


if __name__ == "__main__":
    main()
