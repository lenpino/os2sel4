#!/usr/bin/env python3
"""Ejecuta la calificación local del canal T1 en un Git bare desechable."""

import json
import multiprocessing
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "knowledge" / "tests"))
from test_t1_r3 import (
    CURRENT, Context, Invalid, PublicationR3, Sources, Store, digest, git,
    pin_approval, publish, query_cli, recover, run_cli,
)

PROCESS = multiprocessing.get_context("fork")
TIMEOUT = 90


def wait(process, expected=0):
    process.join(TIMEOUT)
    if process.is_alive():
        process.kill()
        process.join()
        raise RuntimeError("Proceso de ensayo sin respuesta")
    assert process.exitcode == expected, (process.pid, process.exitcode, expected)


def receive(connection):
    assert connection.poll(TIMEOUT), "El proceso no emitió su resultado"
    return connection.recv()


def denied(action, reason):
    try:
        action()
    except Invalid as error:
        assert reason in str(error), str(error)
        return str(error)
    raise AssertionError(f"Se esperaba rechazo por {reason}")


def independent_clone(root, source, name):
    destination = root / name
    git(root, "clone", "--no-local", "--bare", "--quiet", source.as_uri(), str(destination))
    git(destination, "fetch", "--no-tags", source.as_uri(), f"{CURRENT}:{CURRENT}")
    assert not (destination / "objects" / "info" / "alternates").exists()
    return destination


def daemon_service(root, service):
    # Git real por stdio, con recepción deshabilitada por defecto.
    request = f"{service} /compartido.git\0host=localhost\0".encode()
    return subprocess.run(
        ["git", "daemon", "--inetd", "--export-all", "--informative-errors",
         f"--base-path={root}", str(root)],
        input=f"{len(request) + 4:04x}".encode() + request,
        capture_output=True, timeout=15, check=False,
    )


def laboratory(root, fixture):
    repo = root / "compartido.git"
    git(root, "clone", "--no-local", "--bare", "--quiet", fixture.source.as_uri(), str(repo))
    store = Store(repo)
    base = store.current()
    assert store.ref() is None
    report = {"base": base.describe(), "git": git(repo, "version"),
              "uid_de_los_procesos": os.getuid(), "ref": CURRENT,
              "backend": git(repo, "rev-parse", "--show-ref-format"),
              "candidatos": [candidate.sha256 for candidate in (fixture.prepared, fixture.alternate)]}

    rejected_service = daemon_service(root, "git-receive-pack")
    assert rejected_service.returncode != 0 and b"service not enabled" in rejected_service.stdout
    advertisement = daemon_service(root, "git-upload-pack")
    assert b"refs/heads/" in advertisement.stdout
    report["servicios"] = {"lectura_anunciada": True,
                           "escritura": rejected_service.stdout[4:].decode().strip()}
    args = ("--delta", str(fixture.delta_path), "--provisional", str(fixture.provisional_path))
    no_approval = run_cli(repo, "publish", *args)
    assert no_approval.returncode != 0 and b"--approval-commit" in no_approval.stderr
    wrong_approval = denied(lambda: publish(store, fixture.prepared, *fixture.approval_alt),
                            "otra operación, base o candidato")
    assert store.ref() is None
    report["rechazos_previos"] = {"sin_aprobacion_rc": no_approval.returncode,
                                  "aprobacion_ajena": wrong_approval}

    before = PROCESS.Process(target=publish, args=(store, fixture.prepared, *fixture.approval),
                             kwargs={"before_activate": lambda _: os._exit(73)})
    before.start()
    wait(before, 73)
    assert Store(repo).current().describe() == base.describe()
    assert Store(repo).ref() is None
    report["interrupcion_antes"] = {"salida": 73, "estado_consultado": base.describe()}

    barrier = PROCESS.Barrier(2, timeout=TIMEOUT)

    def compete(index, candidate, approval, port):
        attempted = []

        def rendezvous(entry):
            attempted.append(entry.git)
            barrier.wait()

        try:
            result = publish(Store(repo), candidate, *approval, before_activate=rendezvous)
        except Invalid as error:
            result = {"outcome": "rejected", "error": str(error)}
        port.send(dict(result, candidato=index, pid=os.getpid(), commits_materializados=attempted))
        port.close()

    choices = [(fixture.prepared, fixture.approval), (fixture.alternate, fixture.approval_alt)]
    actors = []
    for index, (candidate, approval) in enumerate(choices):
        incoming, outgoing = PROCESS.Pipe(duplex=False)
        actor = PROCESS.Process(target=compete, args=(index, candidate, approval, outgoing))
        actor.start()
        outgoing.close()
        actors.append((actor, incoming))
    results = []
    for actor, incoming in actors:
        wait(actor)
        with incoming:
            results.append(receive(incoming))
    assert {item["outcome"] for item in results} == {"published", "rejected"}
    assert all(len(item["commits_materializados"]) == 1 for item in results)
    winner = next(item for item in results if item["outcome"] == "published")
    loser = next(item for item in results if item["outcome"] == "rejected")
    assert "base obsoleta tras el cambio concurrente" in loser["error"], loser
    current = store.current()
    assert winner["publication"] == current.describe()
    assert loser["commits_materializados"] != [current.git]
    assert len(list(store.history(current))) == 2
    report["carrera"] = results
    selected = choices[winner["candidato"]]
    obsolete = choices[loser["candidato"]]
    retried = publish(store, selected[0], *selected[1])
    assert retried["outcome"] == "already_accepted" and retried["publication"] == winner["publication"]
    assert store.current() == current
    report["reintento_publicacion"] = retried

    # La fuente de aprobación se incorpora antes de ejecutar la recuperación.
    approval = pin_approval(fixture.source, "recover", current.id, base.id)
    git(repo, "fetch", "--no-tags", fixture.source.as_uri(), "HEAD:refs/heads/acta-recuperacion")
    before_query = query_cli(repo, "vigencia", "D-278").stdout
    reading = PROCESS.Event()
    resume = PROCESS.Event()
    incoming, outgoing = PROCESS.Pipe(duplex=False)

    def read_across_change():
        load = Store.blob

        def pause(reader_store, oid, descriptor):
            data = load(reader_store, oid, descriptor)
            if oid == current.git and descriptor["path"] == "knowledge.json" and not reading.is_set():
                reading.set()
                assert resume.wait(TIMEOUT)
            return data

        with patch.object(Store, "blob", pause):
            reader = Context.approved(Sources(repo))
            outgoing.send((reader.entry.describe(), reader.collect("vigencia", ["D-278"])))

    reader = PROCESS.Process(target=read_across_change)
    reader.start()
    outgoing.close()
    try:
        assert reading.wait(TIMEOUT)
        response_read, response_write = os.pipe()
        disconnected = PROCESS.Event()

        def lose_response():
            os.close(response_read)
            assert disconnected.wait(TIMEOUT)
            answer = recover(Store(repo), current.id, base.id, *approval)
            try:
                os.write(response_write, json.dumps(answer).encode())
            except BrokenPipeError:
                os._exit(74)
            raise AssertionError("La respuesta de recuperación debió perderse")

        server = PROCESS.Process(target=lose_response)
        server.start()
        os.close(response_read)
        os.close(response_write)
        disconnected.set()
        wait(server, 74)
        # El cliente solo dispone del fallo del canal hasta consultar desde otra sesión.
        advertised = git(root, "ls-remote", repo.as_uri(), CURRENT).split()
        clone = independent_clone(root, repo, "lector.git")
        reader_store = Store(clone)
        restored = reader_store.current()
        assert advertised == [restored.git, CURRENT]
        assert restored.id not in (base.id, current.id)
        assert restored.git != base.git
        assert restored.record["restored_from"] == base.describe()
        assert restored.record["predecessor"] == current.describe()
        assert restored.record["content"] == base.record["content"]
        assert reader_store.snapshot(restored).files == store.snapshot(base).files
        report["respuesta_perdida"] = {"salida": 74, "ref_anunciada": advertised,
                                       "restaurada": restored.describe(),
                                       "origen": restored.record["restored_from"],
                                       "predecesora": restored.record["predecessor"]}
    finally:
        resume.set()
    with incoming:
        pinned, packet = receive(incoming)
    wait(reader)
    before = json.loads(before_query)
    assert pinned == before["publication"] == current.describe()
    assert packet == before["context"]
    after_query = query_cli(clone, "vigencia", "D-278").stdout
    after = json.loads(after_query)
    assert after["publication"] == restored.describe() and after["context"] != packet
    report["coherencia"] = {"lector_fijado": pinned, "lector_nuevo": after["publication"],
                           "sha256_consulta_previa": digest(before_query),
                           "sha256_consulta_posterior": digest(after_query)}

    retry = recover(store, current.id, base.id, *approval)
    assert retry["outcome"] == "already_accepted" and retry["publication"] == restored.describe()
    assert store.current() == restored
    report["reintento_recuperacion"] = retry
    report["rechazos_posteriores"] = {
        "perdedor": denied(lambda: publish(store, obsolete[0], *obsolete[1]), "base obsoleta"),
        "retirado": denied(lambda: publish(store, selected[0], *selected[1]), "retirada por recuperación"),
    }
    assert store.current() == restored
    chain = list(reader_store.history(restored))
    assert [entry.describe() for entry in chain] == [restored.describe(), current.describe(), base.describe()]
    for entry in chain:
        reader_store.snapshot(entry)
        reader_store.catalog(entry)
        assert run_cli(clone, "show", entry.id).returncode == 0
    git(clone, "fsck", "--connectivity-only")
    report["clon_independiente"] = {"historial": [entry.describe() for entry in chain],
                                    "fsck": "ok", "alternates": False}
    return report


def main():
    overrides = set(git(ROOT, "rev-parse", "--local-env-vars").split()) | {"GIT_NAMESPACE"}
    if overrides.intersection(os.environ):
        raise SystemExit("Ejecutar sin variables Git que puedan redirigir el repositorio o sus referencias.")
    PublicationR3.setUpClass()
    try:
        with TemporaryDirectory(prefix="os2sel4-canal-") as directory:
            print(json.dumps(laboratory(Path(directory), PublicationR3), indent=2, ensure_ascii=False))
    finally:
        PublicationR3.doClassCleanups()


if __name__ == "__main__":
    main()
