#!/usr/bin/env python3
"""Runs the completion branch of test-h10.sh on synthetic COM2 logs."""

from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def main():
    script = (ROOT / "scripts/test-h10.sh").read_text()
    section = script.split('echo "          Después del paso 14', 1)[1]
    start = section.index("\nwhile :; do\n")
    end = section.index("\nfinalizar\n", start)
    decision = section[start:end]
    shell = (
        'source "$1"\n'
        'LOG="$2"\n'
        'SHPID=1\n'
        + decision + '\n'
        'printf "estado=%s\\n" "$ESTADO"\n'
        '[ "$ESTADO" = completa ]\n'
    )
    with tempfile.TemporaryDirectory() as tmp:
        log = Path(tmp) / "serial.log"
        failed = False
        for ending, expected in (("exit codigo=0", 0), ("kill", 1), ("exit codigo=7", 1)):
            log.write_text("os2: exec H10SH.EXE pid=1 hmod=1\n"
                           f"os2: fin pid=1 motivo={ending}\n")
            result = subprocess.run(
                ["bash", "-c", shell, str(ROOT / "scripts/test-h10.sh"),
                 str(ROOT / "scripts/common.sh"), str(log)],
                cwd=ROOT, input="\ns\n", text=True, capture_output=True, timeout=5, check=False,
            )
            if result.returncode not in (0, 1) or "estado=" not in result.stdout:
                raise RuntimeError(result.stdout + result.stderr)
            state = result.stdout.splitlines()[-1]
            print(f"motivo={ending}: {state}, rc={result.returncode}, esperado={expected}")
            failed |= result.returncode != expected
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
