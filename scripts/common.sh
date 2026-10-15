# Funciones comunes de los scripts de S1. Se incluye con «source».

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
IMAGE=os2sel4-build

# Verdadero si el script corre dentro del contenedor de build.
in_container() { [ "${OS2SEL4_CONTAINER:-}" = 1 ]; }

# Si el script se llamó desde macOS, lo reejecuta en el contenedor con el
# repositorio montado en /os2sel4. Uso: container_exec "$0" "$@"
container_exec() {
    in_container && return 0
    local script=$1; shift
    docker build -q -t "$IMAGE" "$ROOT/build" >/dev/null
    local tty=()
    [ -t 0 ] && [ -t 1 ] && tty=(-it)
    exec docker run --rm ${tty[@]+"${tty[@]}"} \
        -v "$ROOT:/os2sel4" -w /os2sel4 \
        "$IMAGE" "scripts/$(basename "$script")" "$@"
}

die() { echo "error: $*" >&2; exit 1; }

# Valida el nombre de configuración (A o B).
check_config() {
    case "${1:-}" in
        A|B) ;;
        *) die "configuración desconocida «${1:-}» (use A o B)" ;;
    esac
}

# Línea de comandos del kernel en todas las imágenes (Spec S7, R3; D-61): el
# kernel y seL4_DebugPutChar escriben en COM2 (serial.log); COM1 (com1.log)
# queda para el servidor de consola. QEMU la recibe con -append y B en la
# línea multiboot de grub.cfg.
KERNEL_CMDLINE="console_port=0x2f8 debug_port=0x2f8"

# Ejecuta un comando en el contenedor (o directamente si ya se está en él),
# sin reemplazar el script actual. Las rutas deben ser relativas a la raíz.
container_run() {
    if in_container; then
        (cd "$ROOT" && "$@")
        return
    fi
    docker build -q -t "$IMAGE" "$ROOT/build" >/dev/null
    docker run --rm -v "$ROOT:/os2sel4" -w /os2sel4 "$IMAGE" "$@"
}
