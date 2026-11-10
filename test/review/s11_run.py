"""Keep S11 probes separate from the older bug reproductions."""
import json
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[2]
out = root / "out/review-s11"
results = {}
for case in ("race", "native-short", "monitor-truncated", "native-truncated"):
    result = subprocess.run([str(out / "s11_generated"), case], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    (out / f"{case}.log").write_bytes(result.stdout)
    results[case] = result.returncode
    print(f"{case}: exit={result.returncode}; {result.stdout.decode(errors='replace').strip()}")
(out / "results.json").write_text(json.dumps(results, indent=2) + "\n")
raise SystemExit(int(any(results.values())))
