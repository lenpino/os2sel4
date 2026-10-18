#!/usr/bin/env bash
# Static portability rule (Spec S6b, R0; D-145, D-146). Fails if a C or
# assembly file (versioned, or new and not ignored) outside the zones of D-143 uses seL4_X86_, <sel4/arch/, VMX
# or EPT as an identifier or a header. Comments and string literals do not
# count. The current exceptions are listed by path in
# scripts/portability-exceptions.txt.
# Zones of D-143: monitor/ and guest/ (OS/2 execution layer) and any arch/
# directory. kernel/, out/ and docs/ are not scanned.
# Exits with 0 if no file breaks the rule.
# Usage: scripts/check-portability.sh [--list]
#   --list  prints every file outside the zones that breaks the rule,
#           ignoring the exception list, and exits with 0
# Runs in the container; from macOS it re-runs itself there automatically.

set -euo pipefail
source "$(dirname "$0")/common.sh"
container_exec "$0" "$@"

MODE=check
case "${1:-}" in
    "") ;;
    --list) MODE=list ;;
    *) die "opción desconocida «$1» (use --list u omítala)" ;;
esac

# The checker reads the file list on its standard input.
read -r -d '' CHECKER <<'PY' || true
import re
import sys

mode, exceptions_path = sys.argv[1], sys.argv[2]
paths = [p for p in sys.stdin.read().split("\0") if p]


def in_zone(path):
    parts = path.split("/")
    if parts[0] in ("monitor", "guest", "kernel", "out", "docs"):
        return True
    return "arch" in parts[:-1]


# Comments, string and character literals; replaced by a space so that the
# tokens on both sides stay apart.
STRIP = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'',
                   re.S)
INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.M)
IDENT = re.compile(r'[A-Za-z_][A-Za-z0-9_]*')
# Words inside an identifier: split at underscores and at case changes, so
# that ROOT_DEPTH does not match EPT and seL4_TCB_SetEPTRoot does.
WORD = re.compile(r'[A-Z]+(?=[A-Z][a-z])|[A-Z]*[a-z0-9]+|[A-Z]+|[0-9]+')


def bad_ident(name):
    if "seL4_X86_" in name:
        return True
    for part in name.split("_"):
        for w in WORD.findall(part):
            if re.match(r'(EPT|VMX|vmx|ept)', w):
                # A caps run starting with EPT or VMX (EPTPD), or a word
                # equal to ept or starting with vmx (ept_pd, vmx_entry).
                if w.isupper() or w.startswith("vmx") or w == "ept":
                    return True
    return False


def findings(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        text = f.read()
    found = set()
    for inc in INCLUDE.findall(STRIP.sub(lambda m: m.group(0) if m.group(0).startswith('"') else " ", text)):
        if inc.startswith("sel4/arch/"):
            found.add("<" + inc + ">")
    for name in IDENT.findall(STRIP.sub(" ", text)):
        if bad_ident(name):
            found.add(name)
    return sorted(found)


exceptions = []
with open(exceptions_path, encoding="utf-8") as f:
    for line in f:
        line = line.split("#", 1)[0].strip()
        if line:
            exceptions.append(line)

status = 0
hits = {}
for path in paths:
    if in_zone(path):
        continue
    f = findings(path)
    if f:
        hits[path] = f

if mode == "list":
    for path in sorted(hits):
        print(f"{path}: {' '.join(hits[path][:6])}{' ...' if len(hits[path]) > 6 else ''}")
    sys.exit(0)

for exc in exceptions:
    if exc not in paths:
        print(f"portabilidad: la excepción {exc} no es un archivo versionado")
        status = 1
for path in sorted(hits):
    if path not in exceptions:
        print(f"portabilidad: {path} usa {' '.join(hits[path])} fuera de las zonas de D-143")
        status = 1
for exc in exceptions:
    if exc in paths and exc not in hits:
        print(f"portabilidad: aviso: la excepción {exc} no tiene apariciones que la regla detecte")
if status == 0:
    print(f"portabilidad: sin apariciones fuera de las zonas de D-143 ({len(exceptions)} excepciones)")
sys.exit(status)
PY

cd "$ROOT"
git ls-files -z --cached --others --exclude-standard -- '*.c' '*.h' '*.S' '*.s' '*.asm' '*.inc' |
    python3 -I -c "$CHECKER" "$MODE" "$ROOT/scripts/portability-exceptions.txt"
