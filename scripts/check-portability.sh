#!/usr/bin/env bash
# Static portability rule (Spec S6b, R0; Spec SP, R1; D-145, D-183, D-184).
# Fails if a C or assembly file (versioned, or new and not ignored) outside
# the zones of D-143 uses seL4_X86_, <sel4/arch/, VMX or EPT, an architecture
# macro (CONFIG_VTX, CONFIG_X86*, CONFIG_ARCH_*, __x86_64__, __i386__,
# __aarch64__), seL4_UserContext or inline assembly, or if it is a .S or .s
# file. Comments and string literals do not count. The checker is
# scripts/check_portability.py; the exceptions are listed in
# scripts/portability-exceptions.txt, one per line with the decision that
# allows it («path  # D-nnn»). A malformed line or an exception without
# findings is an error.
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

cd "$ROOT"
git ls-files -z --cached --others --exclude-standard -- '*.c' '*.h' '*.S' '*.s' '*.asm' '*.inc' |
    python3 -I "$ROOT/scripts/check_portability.py" "$MODE" "$ROOT/scripts/portability-exceptions.txt"
