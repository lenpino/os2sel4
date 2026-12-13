"""Directed checks for the host verifiers of H9a and H9b."""

import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
H9 = ROOT / "docs/investigacion/h9"


def run(script, *args):
    return subprocess.run(
        [sys.executable, "-I", str(ROOT / "scripts" / script), *map(str, args)],
        capture_output=True,
        text=True,
        check=False,
    )


def h9a(tmp):
    logs = H9 / "2026-12-11-h9a-r3/A"
    counts = []
    for boot in (1, 2):
        source = logs / f"serial-{boot}.log"
        control = run("h9a.py", "serial", source, boot)
        changed = tmp / source.name
        serial, n = re.subn(
            r"^(H9A arranque=\d+) id=0x[0-9a-fA-F]+ ", r"\1 ",
            source.read_text(), flags=re.MULTILINE,
        )
        assert n == 1
        changed.write_text(serial)
        result = run("h9a.py", "serial", changed, boot)
        counts.append((control.returncode, result.returncode))
        print(f"H9a boot {boot}: control={control.returncode} missing id={result.returncode}")
    return all(control == 0 and missing == 1 for control, missing in counts)


def h9b(tmp):
    oracle = H9 / "2026-12-11-h9b-r1"
    base = (oracle / "H9B-A.TXT").read_text(encoding="latin-1").splitlines()
    writes = (oracle / "H9B-B.TXT").read_text(encoding="latin-1").splitlines()
    cases = [line for line in base if line.startswith("H9B ") and " sha256=" in line]
    write = next(line for line in writes if line.startswith("H9B 5.escritura "))
    write = write.replace(" open=0 ", " open=5 ").replace(" close=0 ", " close=- ")
    cases.insert(-1, write)
    assert len(cases) == 24

    def manifest(path, records):
        path.write_text(
            "H9B inicio casos=123456\n"
            + "\n".join(records)
            + f"\nH9B fin lineas={len(records) + 2}\n",
            encoding="latin-1",
        )
        return run("h9b_contrastar.py", "os2", path)

    control = manifest(tmp / "complete.log", cases)
    bad_hash = re.sub(r"sha256=[0-9a-f]{64}$", "sha256=" + "0" * 64, cases[0])
    single = manifest(tmp / "bad-hash.log", [bad_hash, *cases[1:]])
    duplicate = manifest(tmp / "duplicate.log", [bad_hash, *cases])
    print(f"H9b: control={control.returncode} wrong hash={single.returncode} "
          f"wrong hash before duplicate={duplicate.returncode}")
    return control.returncode == 0 and single.returncode == 1 and duplicate.returncode == 1


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        results = [check(Path(directory)) for check in (h9a, h9b)]
    sys.exit(0 if all(results) else 1)
