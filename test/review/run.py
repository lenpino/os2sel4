"""Record regression results; a nonzero probe exit means a bug is present."""
import json
import os
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[2]
output = root / "out" / "review"
cases = {
    "exec_terminate": [str(output / "exec_terminate")],
    "objects_close": [str(output / "objects_retry"), "close"],
    "objects_exit": [str(output / "objects_retry"), "exit"],
    "objclient_race": [str(output / "objclient_race")],
}
results = {}
for name, command in cases.items():
    env = dict(os.environ)
    if name == "objclient_race":
        env["TSAN_OPTIONS"] = "halt_on_error=1:exitcode=66"
    process = subprocess.run(command, cwd=root, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    (output / f"{name}.log").write_bytes(process.stdout)
    results[name] = {"returncode": process.returncode, "log": f"out/review/{name}.log"}
    print(f"{name}: exit={process.returncode}; {results[name]['log']}")
(output / "results.json").write_text(json.dumps(results, indent=2) + "\n")
# Preserve normal test semantics: green only when all regression probes pass.
raise SystemExit(int(any(result["returncode"] != 0 for result in results.values())))
