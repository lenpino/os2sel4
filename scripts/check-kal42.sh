#!/usr/bin/env bash
# kal42 naming rule (Spec SK, R4; D-214).
# 1. Names: fails if a file (versioned, or new and not ignored) outside docs/,
#    out/ and kernel/ uses a name with the project prefix that is not in
#    scripts/kal42-exceptions.txt (build and personality names of the
#    inventory of SK), or if the prefix appears in a path.
# 2. Implementations: runs stubgen into a temporary directory for every IDL
#    that the builds and the host tests use, and fails if the function a
#    server implements for an operation of a core/ service is not
#    kal42_ipc_<service>_<op> (P1, P5), or if one of os2/ has the prefix.
# The checker is scripts/check_kal42.py. os_*, gen_/GEN_ and the unprefixed
# internal names are not checked.
# Exits with 0 if both checks pass.
# Usage: scripts/check-kal42.sh
# Runs in the container; from macOS it re-runs itself there automatically.

set -euo pipefail
source "$(dirname "$0")/common.sh"
container_exec "$0" "$@"

cd "$ROOT"
git ls-files -z --cached --others --exclude-standard |
    python3 -I "$ROOT/scripts/check_kal42.py" names "$ROOT/scripts/kal42-exceptions.txt"

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

# Generates the code of one IDL set into $TMP/<name> and checks it.
# Usage: impl NAME API [--servers FILE] IDL...
impl() {
    local name=$1 api=$2 servers=() idl=() args=()
    shift 2
    if [ "${1:-}" = --servers ]; then
        servers=(--servers "$2")
        shift 2
    fi
    for d in "$@"; do
        idl+=("$d")
        args+=(--idl "$d")
    done
    echo "== kal42: $name"
    python3 "$ROOT/tools/stubgen/stubgen.py" "${args[@]}" --api "$api" "${servers[@]}" --out "$TMP/$name" >/dev/null
    python3 -I "$ROOT/scripts/check_kal42.py" impl "$TMP/$name" "$api" "${idl[@]}" "${servers[@]}"
}

impl idl "$ROOT/api" "$ROOT/idl"
impl s3 "$ROOT/api" --servers "$ROOT/test/s3/servers.toml" "$ROOT/idl" "$ROOT/test/s3/idl"
impl s9 "$ROOT/api" --servers "$ROOT/test/s9/servers.toml" "$ROOT/idl" "$ROOT/test/s9/idl"
impl st "$ROOT/api" --servers "$ROOT/test/st/servers.toml" "$ROOT/idl" "$ROOT/test/st/idl"
impl ejemplo "$ROOT/test/host/ejemplo/api" "$ROOT/test/host/ejemplo/idl"
