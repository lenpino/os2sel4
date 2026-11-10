"""Build memory probes for the current configuration and a supported 8-slot one."""
from pathlib import Path
import json
import subprocess

root = Path(__file__).resolve().parents[2]
out = root / "out/review-s11"
results = {}
for slots in (16, 8):
    dest = out / f"tables-{slots}"
    dest.mkdir(parents=True, exist_ok=True)
    servers = (root / "idl/servers.toml").read_text().replace("max_threads = 16", f"max_threads = {slots}")
    (dest / "servers.toml").write_text(servers)
    subprocess.run(["python3", str(root / "tools/stubgen/stubgen.py"), "--idl", str(root / "idl"),
                    "--api", str(root / "api"), "--servers", str(dest / "servers.toml"),
                    "--out", str(dest / "gen")], check=True)
    includes = ["test/memory/sim", "servers/memory", "lib/srvloop", "lib/boot", "lib/sel4arch", "lib/os2exec", "lib/epoch"]
    flags = ["gcc", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-O1", "-g", "-fsanitize=undefined",
             "-fno-sanitize-recover=all"]
    flags += [f"-I{root / d}" for d in includes]
    flags += [f"-I{dest / 'gen' / d}" for d in ("include", "client", "servers/memory")]
    objects = []
    for source in ("servers/memory/memory.c", "servers/memory/mapeo.c", "servers/memory/presupuesto.c",
                   "servers/memory/reservas.c", "lib/epoch/epoch.c", "test/memory/sim/sim.c"):
        obj = dest / (Path(source).stem + ".o")
        extra = ["-Dmain=memory_server_main"] if source.endswith("/memory.c") else []
        if source.endswith("/sim.c"):
            extra = ["-Darch_table_map=sim_original_arch_table_map"]
        subprocess.run(flags + extra + ["-c", str(root / source), "-o", str(obj)], check=True)
        objects.append(str(obj))
    binary = dest / "tables"
    subprocess.run(flags + [str(root / "test/review/s11_tables.c"), *objects, "-o", str(binary)], check=True)
    result = subprocess.run([str(binary)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    (dest / "result.log").write_bytes(result.stdout)
    results[str(slots)] = result.returncode
    print(f"tables-{slots}: exit={result.returncode}; {result.stdout.decode(errors='replace').strip()}", flush=True)
(out / "tables-results.json").write_text(json.dumps(results, indent=2) + "\n")
raise SystemExit(int(any(results.values())))
