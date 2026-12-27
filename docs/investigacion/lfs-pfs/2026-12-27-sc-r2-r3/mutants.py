#!/usr/bin/env python3
"""Named mutants of the state that lib/files/fat16.c keeps (Spec SC, section 7,
«Mutation»; Spec SQ). scripts/mutar.py makes only generic changes; these are
wrong updates of the free count, the hint and the cache (R3; the ones of R2
passed over the code of R2 with the text of its scan).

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
    ("count: scan starts at one", "uint32_t c, off, n = 0, first", "uint32_t c, off, n = 1, first", ""),
    ("count: scan misses the last cluster", "for (c = 2; c <= f->clusters + 1; c++) {\n        off", "for (c = 2; c <= f->clusters; c++) {\n        off", ""),
    ("known after a failed growth", "    if (m > 0)\n        f->free_known = 0;\n", "", ""),
    ("known after a failed release", "        return OS_OK;\n    f->free_known = 0;\n", "        return OS_OK;\n", ""),
    ("never known after a growth", "f->hint = prev + 1;   /* the search left no free cluster below the last one taken */\n        f->free_known = 1;", "f->hint = prev + 1;", ""),
    ("never known after a release", "f->hint = lowest;\n        f->free_known = 1;", "f->hint = lowest;", ""),
    ("release makes an unknown count known", "    if (known) {", "    if (known || 1) {", ""),
    ("known after a failed scan", "    for (c = 2; c <= f->clusters + 1; c++) {\n        off", "    f->free_known = 1;\n    for (c = 2; c <= f->clusters + 1; c++) {\n        off", ""),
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
    ("cache: a write does not change the copy", "    if ((k = find_copy(f, lba)) != 0)\n        copy_sector(k->d, buf);\n    return OS_OK;", "    k = find_copy(f, lba);\n    return k == 0 ? OS_OK : OS_OK;", ""),
    ("cache: the copy changes before the write", "    struct fat16_copy *k;\n\n    if (f->vista->escribir", "    struct fat16_copy *k = find_copy(f, lba);\n\n    if (k != 0)\n        copy_sector(k->d, buf);\n    if (f->vista->escribir", "a failed write empties the cache at once, so the early copy is never read"),
    ("cache: a failed write keeps the copies", "        f->fallas++;\n        empty_cache(f);", "        f->fallas++;", ""),
    ("cache: a failed write keeps the data copy", "        f->cache[i].used = 0;\n    }\n    f->last_data.lba = 0;", "        f->cache[i].used = 0;\n    }", ""),
    ("cache: a failed write keeps the metadata", "        empty_cache(f);\n        return OS_IO_ERROR;", "        f->last_data.lba = 0;\n        return OS_IO_ERROR;", ""),
    ("cache: a failed read adds a copy", "        f->fallas++;\n        return OS_IO_ERROR;\n    }\n    if (kind", "        f->fallas++;\n        oldest_copy(f)->lba = lba;\n        return OS_IO_ERROR;\n    }\n    if (kind", ""),
    ("cache: a hit does not count as a use", "        k->used = ++f->now;\n        copy_sector(buf, k->d);", "        copy_sector(buf, k->d);", ""),
    ("cache: replaces the most recent", "if (f->cache[i].used < o->used)", "if (f->cache[i].used > o->used)", ""),
    ("cache: one sector fewer", "    for (i = 1; i < FAT16_CACHE_SECTORS; i++)", "    for (i = 1; i < FAT16_CACHE_SECTORS - 1u; i++)", ""),
    ("cache: the last element is not looked up", "    for (i = 0; i < FAT16_CACHE_SECTORS; i++) {\n        if (f->cache[i].lba == lba)", "    for (i = 0; i < FAT16_CACHE_SECTORS - 1u; i++) {\n        if (f->cache[i].lba == lba)", ""),
    ("cache: the scan enters", "lba_fat(f, 0, c), SECTOR_ONCE", "lba_fat(f, 0, c), SECTOR_META", ""),
    ("cache: data enter as metadata", "SECTOR_DATA, f->sector)", "SECTOR_META, f->sector)", ""),
    ("cache: data of a write are kept", "(st = leer_sector(f, lba, SECTOR_ONCE, f->sector))", "(st = leer_sector(f, lba, SECTOR_DATA, f->sector))", ""),
    ("cache: data are not kept", "SECTOR_DATA, f->sector)", "SECTOR_ONCE, f->sector)", ""),
    ("cache: the mount keeps the copies", "    f->now = 0;\n    empty_cache(f);", "    f->now = 0;", ""),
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
