#!/usr/bin/env python3
"""Named mutants of the state that lib/files/fat16.c keeps (Spec SC, section 7,
«Mutation»; Spec SQ). scripts/mutar.py makes only generic changes; these are
wrong updates of the free count, the hint and the cache.

Usage: python3 -I mutants.py [--jobs N]   (from the root of the repository, in the container)
Each mutant is one substitution, which must match exactly once, in a copy of
fat16.c; the host tests of test/files over the FAT16 PFS must fail with it.
«equivalent» ones say why no test can fail. Exits with 1 if another one survives.
"""
import argparse
import os
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path.cwd()
TESTS = ["test_fat16_state", "test_fat16_sectors", "test_fat16_same_writes", "test_fat16", "test_fat16_escritura",
         "test_directories"]

MUTANTS = [
    # (name, old, new, reason if equivalent)
    ("count: growth not subtracted", "f->free_clusters -= m;", "", ""),
    ("count: growth subtracts one", "f->free_clusters -= m;", "f->free_clusters -= 1;", ""),
    ("count: release not added", "f->free_clusters += k;", "", ""),
    ("count: scan starts at one", "uint32_t c, v = 0, n = 0, first", "uint32_t c, v = 0, n = 1, first", ""),
    ("count: scan misses the last cluster", "for (c = 2; c <= f->clusters + 1; c++) {\n        if ((st = fat_leer(f, &f->fat_a, 0, c, &v)) != OS_OK)\n            return st;\n        if (v != FAT16_LIBRE)\n            continue;\n        if (n++",
     "for (c = 2; c <= f->clusters; c++) {\n        if ((st = fat_leer(f, &f->fat_a, 0, c, &v)) != OS_OK)\n            return st;\n        if (v != FAT16_LIBRE)\n            continue;\n        if (n++", ""),
    ("known after a failed growth", "    if (m > 0)\n        f->free_known = 0;\n", "", ""),
    ("known after a failed release", "        return OS_OK;\n    f->free_known = 0;\n", "        return OS_OK;\n", ""),
    ("never known after a growth", "f->hint = prev + 1;   /* the search left no free cluster below the last one taken */\n        f->free_known = 1;", "f->hint = prev + 1;", ""),
    ("never known after a release", "f->hint = lowest;\n        f->free_known = 1;", "f->hint = lowest;", ""),
    ("release makes an unknown count known", "    if (known) {", "    if (known || 1) {", ""),
    ("known after a failed scan", "    fat_soltar(&f->fat_a);\n    for (c = 2; c <= f->clusters + 1; c++) {\n        if ((st = fat_leer(f, &f->fat_a, 0, c, &v)) != OS_OK)\n            return st;\n        if (v",
     "    fat_soltar(&f->fat_a);\n    f->free_known = 1;\n    for (c = 2; c <= f->clusters + 1; c++) {\n        if ((st = fat_leer(f, &f->fat_a, 0, c, &v)) != OS_OK)\n            return st;\n        if (v", ""),
    ("mount keeps the count known", "    f->free_known = 0;\n    f->free_clusters = 0;", "    f->free_clusters = 0;", ""),
    ("hint: one too high after a growth", "f->hint = prev + 1;", "f->hint = prev + 2;", ""),
    ("hint: at the first cluster taken", "f->hint = prev + 1;", "f->hint = primero_nuevo;", ""),
    ("hint: not lowered by a release", "f->hint = lowest;", "", ""),
    ("hint: lowered to the first of the chain", "        if (c < *lowest)\n            *lowest = c;", "        if (c < *lowest && k + 1 == 0)\n            *lowest = c;", ""),
    ("hint: of the last cluster freed", "        if (c < *lowest)\n", "        if (c != *lowest)\n", ""),
    ("hint: last free of the scan", "if (n++ == 0)\n            first = c;", "n++;\n        first = c;", ""),
    ("search from cluster 2", "c = f->hint; i < m", "c = 2; i < m", ""),
    ("no scan in a growth", "    if (m > 0 && (st = know_free(f)) != OS_OK)\n        return st;\n", "", ""),
    ("scan in every growth", "if (m > 0 && (st = know_free(f))", "if ((st = know_free(f))", ""),
]


def run(i, m):
    name, old, new, _ = m
    d = ROOT / "out/sc-mutants" / str(i)
    shutil.rmtree(d, ignore_errors=True)
    d.mkdir(parents=True)
    for x in ("lib", "test", "roottask"):
        shutil.copytree(ROOT / x, d / x)
    p = d / "lib/files/fat16.c"
    s = p.read_text()
    if s.count(old) != 1:
        return name, f"NOT APPLIED ({s.count(old)} matches)"
    p.write_text(s.replace(old, new))
    killed = []
    for t in TESTS:
        b = subprocess.run(["make", "-C", str(d / "test/files"), str(d / "bin" / t), f"OUT={d / 'bin'}",
                            f"GEN={ROOT / 'out/gen'}"], capture_output=True, text=True)
        if b.returncode != 0:
            shutil.rmtree(d, ignore_errors=True)
            return name, "INVALID (does not build)"
        try:
            r = subprocess.run([str(d / "bin" / t)], capture_output=True, timeout=300)
            if r.returncode != 0:
                killed.append(t)
        except subprocess.TimeoutExpired:
            killed.append(t + " (time)")
    shutil.rmtree(d, ignore_errors=True)
    return name, "killed by " + ", ".join(killed) if killed else "SURVIVES"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--only", default="", help="only the mutants whose name contains it")
    ap.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 4) // 2))
    a = ap.parse_args()
    mutants = [m for m in MUTANTS if a.only in m[0]]
    bad = 0
    with ThreadPoolExecutor(a.jobs) as ex:
        for m, (name, result) in zip(mutants, ex.map(lambda x: run(*x), enumerate(mutants))):
            if m[3] and result == "SURVIVES":
                result = "survives, equivalent: " + m[3]
            elif not result.startswith("killed"):
                bad += 1
            print(f"{name}: {result}")
    print(f"{len(mutants)} mutants, {bad} to look at")
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
