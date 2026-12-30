"""Loading and validation of the stubgen inputs (Spec S2, R1; amendments S3 and S8).

Reads the servers (`idl/servers.toml`, D-57), the IDL split into `core/` and
`os2/` (D-130), the neutral statuses (`core/status.toml`, D-128), the OS/2 API
map (`api/<dll>.toml`) and the errors with their default translation
(`api/errors.toml`). On the first invalid input it raises `ErrorEsquema` with
the message `file:key: reason`.
"""

import re
import tomllib
from dataclasses import dataclass, field
from pathlib import Path

# Caller kinds (D-55, amendment S3 E3): name in servers.toml and value of
# GEN_KIND_*. Kind 4 (fault) is not a valid client.
CLIENTES = {"os2": 1, "native": 2, "server": 3}
SERVIDOR_ROOT = "root"
SERVIDOR_PERSONALIDAD = "personality"  # symbolic name of idl/os2/ (D-130)
# Spec S9: process server and its life cycle protocol (D-197, D-198).
SERVIDOR_PROC = "proc"
PROTOCOLO_CICLO = "proclife"
# Spec ST: the time server is the only writer of the clock page (D-190).
SERVIDOR_TIME = "time"
OP_ALARMA = "alarm"  # time.alarm (SM, R1; D-218)
# Spec H10, H10d (D-348, rule 1 of section 2): text.break_subscribe; console
# signals each subscriber server with KAL42_NOTIFY_BREAK.
SERVICIO_TEXT = "text"
OP_RUPTURA = "break_subscribe"
PROTOCOLO_XFER = "xfer"  # Spec S11: drain of the transfer windows (D-223)
PROTOCOLO_FILES = "files"   # Spec H7, R1 (D-289): the holds of the files server
# Spec H7, R4 (D-296, 2): the only protocol whose operations an implementer may
# defer (servers.toml, defers); no other protocol gets deferred support.
PROTOCOLOS_DIFERIBLES = ("io",)
SERVIDOR_MEMORIA = "memory"
MODOS_STARTUP = ("serial", "parallel")
ARCHIVO_SERVIDORES = "servers.toml"
ARCHIVO_ESTADOS = "status.toml"
CAPAS = ("core", "os2")

# IDL types (D-127). The semantic ones are generated as one-field structures;
# `offset` is the only signed one.
TIPOS_SEMANTICOS = ("vaddr", "size", "offset", "objid", "handle", "procid", "instant", "duration")
TIPOS_IDL = ("u32", "i32", "u64", *TIPOS_SEMANTICOS, "status", "bytes")
TIPOS_64 = ("u64", *TIPOS_SEMANTICOS)
TIPOS_PARAM = ("u32", "i32", "addr", "ptr")
# Spec H6b, R6 (D-274): parameters of a 16-bit map (convention pascal16). A
# u16 is a u32 of the model and a ptr16 a ptr; ancho16 keeps their width in
# the frame (2 and 4 bytes, fuentes.md «Marco de una llamada lejana de 16
# bits»), and the scalar a ptr16 points to is 2 bytes (USHORT).
TIPOS_16 = {"u16": ("u32", 2), "ptr16": ("ptr", 4)}
CONVENCIONES = ("system", "pascal16")
DIRECCIONES = ("in", "out", "inout")
# Spec H6, R2 (decision 5 of H6): "provisional" is exported by the guest DLL
# with a stub, but the monitor does not dispatch it: the call takes the
# unknown-ordinal path of D-23.
CLASES = ("remote", "private", "local", "const", "provisional")
# Private ordinals (Spec S6b, R1): protocol between the server and the
# DOSCALLS trampoline. Generated like the remote ones but not exported.
ORDINAL_PRIVADO_MIN = 0xFF00
ORDINAL_PRIVADO_MAX = 0xFFFF
# Startup list of the personality (Spec S6b, R1; D-147).
MAX_STARTUP = 32
# Spec H10, H10a (D-343, 7): entries of libpath, the root of a drive («X:\\»);
# since H10b (D-344, 6) also «.», the current directory of the process at its
# creation. OS2EXEC_MAX_LIBPATH of lib/os2exec.
MAX_LIBPATH = 8
RE_LIBPATH = re.compile(r"^([A-Za-z]:\\|\.)$")
# Spec H10, H10b (D-288 and its precision of 18 December 2026; D-344, 7): the
# letters of an image and the volume of files that each one names. Without
# drives, the mapping of D-288; C: is always mapped, because a process without
# a parent starts in C:\ (D-339, 4). OS2PATH_MAPPED_MAX and OS2PATH_VOLUME_MAX
# of lib/os2name/os2path.h.
DRIVES_D288 = {"C": "ram", "D": "bootfs", "E": "disk"}
MAX_DRIVES = 8
RE_DRIVE = re.compile(r"[A-Z]\Z")
RE_VOLUME = re.compile(r"[a-z][a-z0-9]{0,5}\Z")
ACCIONES = ("error", "exception")

# Errors emitted by the generated code (section "Validación generada").
ERRORES_USADOS = ("ERROR_INVALID_FUNCTION", "ERROR_INVALID_PARAMETER", "ERROR_INVALID_ADDRESS")

# Statuses used by the generated code (D-128): malformed reply, unknown label,
# internal error and invalid handle of the route cache (D-123).
ESTADOS_USADOS = ("OK", "INVALID_ARGUMENT", "NOT_SUPPORTED", "INTERNAL", "INVALID_HANDLE")
# Value of range_error and of else of an output table that is not translated
# to an APIRET: the dispatch calls gen_internal_error (R1 amendment).
INTERNO = "INTERNAL"

# Limits of the transport message (D-52, D-127): 64-bit words and segments.
MAX_PALABRAS = 8
MAX_SEGMENTOS = 2
# Bytes per segment with the seL4 transport (S3, R2): 120 message registers
# (seL4_MsgMaxLength) minus 10 of header, 8 bytes each, divided by 2.
MSG_MAX_MRS = 120
CABECERA_MRS = MAX_PALABRAS + MAX_SEGMENTOS
MAX_BYTES = (MSG_MAX_MRS - CABECERA_MRS) * 8 // MAX_SEGMENTOS

# Retired service ids (D-126: 1 was `handle`).
IDS_RETIRADOS = {1: "handle"}

# Spec S11 (D-221): range of window_bits of [limits]; 2^window_bits fits in a
# slot step. The value is only written in idl/servers.toml (D-245, 8).
RANGO_VENTANA_BITS = (12, 16)

U32_MAX = 0xFFFFFFFF
U64_MAX = 0xFFFFFFFFFFFFFFFF
RE_NOMBRE_IDL = re.compile(r"[a-z][a-z0-9_]*\Z")
RE_ESTADO = re.compile(r"[A-Z][A-Z0-9_]*\Z")
RE_IDENT = re.compile(r"[A-Za-z_][A-Za-z0-9_]*\Z")
RE_DLL = re.compile(r"[A-Z][A-Z0-9_]*\Z")
ARCHIVO_ERRORES = "errors.toml"


class ErrorEsquema(Exception):
    """Invalid input; the text is `file:key: reason`."""

    def __init__(self, archivo, clave, motivo):
        super().__init__(f"{archivo}:{clave}: {motivo}")


@dataclass
class Campo:
    """`in` or `out` entry of an IDL operation."""

    nombre: str
    tipo: str
    max: int | None = None
    window: bool = False  # Spec S11: travels by the transfer window above the threshold (D-224)
    cuenta: str | None = None  # Spec S11: output field with the effective amount of a window output


@dataclass
class Operacion:
    nombre: str
    id: int
    reply: bool
    suma: str | None  # `out` field that adds up the fragmentation, or None
    entradas: list[Campo]
    salidas: list[Campo]
    servicio: "Servicio" = field(repr=False, default=None)
    errores: list[str] | None = None  # statuses (core) or APIRETs (os2) it declares
    route: str | None = None  # handle input it is routed by (D-123)
    invalida: str | None = None  # handle input removed from the cache after OK
    deferred: bool = False  # Spec S9: the reply may be deferred (D-200)
    callers: list[str] | None = None  # Spec S9: allowed servers (D-201), None = by clients
    # Spec S12, R1 (D-255, 2): names of the total length of the call and of the
    # offset of each chunk within it, or None. Two request words after the
    # window word; the caller fills them in every chunk.
    extension: tuple[str, str] | None = None

    @property
    def etiqueta(self):
        """Message label: (service_id << 8) | op_id."""
        return (self.servicio.id << 8) | self.id

    @property
    def nombre_completo(self):
        return f"{self.servicio.nombre}.{self.nombre}"

    @property
    def neutra(self):
        """True if it replies with a neutral status (core) and not an APIRET (os2)."""
        return self.servicio.capa == "core"

    @property
    def ventana(self):
        """The window field (Spec S11), or None."""
        return next((c for c in self.entradas + self.salidas if c.window), None)

    def campo_in(self, nombre):
        return next((c for c in self.entradas if c.nombre == nombre), None)

    def campo_out(self, nombre):
        return next((c for c in self.salidas if c.nombre == nombre), None)

    def estados(self):
        """Statuses (core) or APIRETs (os2) other than 0 that the operation declares.

        The statuses that the demultiplexer answers without declaring them
        (malformed message, unknown label) do not count: for the client they
        are an internal error (R1 amendment).
        """
        return list(self.errores or [])


@dataclass
class Servicio:
    nombre: str
    id: int
    servidor: str | None  # resolved name; None in a protocol
    operaciones: list[Operacion]
    archivo: str
    capa: str = "core"
    protocolo: bool = False
    implementadores: list[str] = field(default_factory=list)
    callers: list[str] | None = None  # Spec S9: default of its operations (D-201)
    # Spec H7, R1 (D-281): named constants of the service, [(NAME, value)], in
    # include/gen_<service>_const.h; neutral concepts that a map table may name.
    constantes: list = field(default_factory=list)

    def servidores(self):
        """Servers that serve the service (the fixed one or the implementers)."""
        return self.implementadores if self.protocolo else [self.servidor]


@dataclass
class Tabla:
    """Declarative `values` or `bits` table of a map parameter (D-129)."""

    clase: str  # "values" or "bits"
    pares: list[tuple[int, int]]  # (os2, core)
    otro: str | None  # APIRET of `else`
    source: str
    defecto: int | None = None  # `else_value`: core value of the rows not listed (input values, D-173)


# Spec H6, R7 (E1): widths of the fields of a map structure. Spec SG, R2: u64,
# only `from` a u64 output, for the private records of DOSCALLS.
ANCHOS_CAMPO = {"u8": 1, "u16": 2, "u32": 4, "u64": 8}
# Spec H6, R7 (E2): closed rules of the length in the first field.
REGLAS_LONGITUD = ("truncate", "minimum")


@dataclass
class CampoStruct:
    """Field of a map structure (Spec H6, R7, E1): `from` an output of the
    operation, optionally through a `values` table, or a constant `value`. The
    length field of E2 has neither. In a structure that the call reads (Spec
    SG, R3), every field has `to`, an input of the operation."""

    nombre: str
    offset: int
    tipo: str
    desde: str | None = None
    valor: int | None = None
    values: Tabla | None = None
    range_error: str | None = None   # only INTERNAL: a narrowing that does not fit
    hacia: str | None = None

    @property
    def ancho(self):
        return ANCHOS_CAMPO[self.tipo]

    @property
    def fin(self):
        return self.offset + self.ancho


@dataclass
class Longitud:
    """`length` of a structure (Spec H6, R7, E2): its field holds the length
    that the caller gives and receives.

    truncate: below the width of the field nothing is written; equal to it,
    only the size goes to the field; up to the size, the length is rounded
    down to the end of the last complete field and those bytes are written;
    above the size, `over` bytes are written. minimum: below the size the
    APIRET of `error` is returned and nothing is written; otherwise the whole
    structure is written and the field gets the size."""

    campo: str
    regla: str
    source: str
    over: int | None = None
    error: str | None = None


@dataclass
class Struct:
    """Structure of the guest written by the dispatch (Spec H6, R7, E1), or
    read by it (Spec SG, R3), if its fields have `to`."""

    nombre: str
    size: int
    source: str
    campos: list[CampoStruct]
    longitud: Longitud | None = None

    @property
    def entrada(self):
        return any(c.hacia is not None for c in self.campos)

    def campo(self, nombre):
        return next((c for c in self.campos if c.nombre == nombre), None)

    def fines(self):
        """Ends of the fields, ascending, without repeats (E2, truncate)."""
        return sorted({c.fin for c in self.campos})


@dataclass
class Ausente:
    """`absent` of a structure parameter (Spec H6, R7, E3): if the output
    `cuando` is 0, only the listed fields are written, with these values."""

    cuando: str
    escribe: dict[str, int]


@dataclass
class Parametro:
    """Parameter of a map API, in stack order."""

    nombre: str
    tipo: str
    dir: str | None = None
    size: int | str | None = None  # fixed integer or name of a u32 parameter
    to: str | None = None
    desde: str | None = None  # `from` key of the TOML
    values: Tabla | None = None
    bits: Tabla | None = None
    range_error: str | None = None
    range_max: int | None = None  # highest value without range_error (default 0xFFFFFFFF; D-173)
    escala: int | None = None  # Spec ST: `scale` key, integer factor of a u32 towards u64 or duration
    conversion: "Conversion | None" = None  # ST E1: `convert` key, reserved conversion of the monitor
    # Spec S12, R4: `convert_errors`, APIRET of every reason of a bytes conversion.
    errores_conv: dict[str, str] = field(default_factory=dict)
    # Spec S12, R5 (precision of D-128): `on_error`, fixed value of an output with
    # the listed APIRETs.
    en_error: "EnError | None" = None
    # Spec H6, R7: `struct` (E1, E2) instead of `size`, its `absent` (E3) and
    # `truncate` (E5), the source of cutting an input to the max of its field.
    struct: Struct | None = None
    ausente: Ausente | None = None
    recorte: str | None = None
    # Spec H6b, R6: width in the frame of a u16 (2) or ptr16 (4); None in a 32-bit map.
    ancho16: int | None = None
    # Spec H7, R2 (D-290, 6): `from` with a list of u32 outputs, written in
    # order into an output ptr of 4 bytes each (pRes of DosExecPgm).
    desdes: list[str] | None = None
    # Spec H7, R2 (D-290): `convert_with`, the addr parameters a conversion also reads.
    con: list[str] | None = None
    # Spec H7, R3 (D-294): `also_to`, a second u32 input that receives the value
    # as the guest gave it (after the checks of its table), not converted.
    tambien: str | None = None

    @property
    def tabla(self):
        return self.values or self.bits


@dataclass
class EnError:
    """`on_error = { value, status }` of a 4-byte output (Spec S12, R5; precision of
    D-128): if the resulting APIRET is in `status`, the monitor writes `valor`
    there and no other output; with any other APIRET, D-128 applies."""

    valor: int
    status: list[int]
    nombres: list[str] = field(default_factory=list)  # APIRET names, filled when validated


@dataclass
class AccionLocal:
    """Reserved target of a special rule that the monitor does itself, without
    IPC (Spec ST: monitor.yield, D-191); the dispatch returns APIRET 0."""

    nombre_completo: str
    funcion: str  # hook of gen_dispatch.h that the monitor implements
    neutra: bool = False
    entradas: tuple = ()
    salidas: tuple = ()
    reply: bool = True


# Spec ST (D-191): DosSleep(0) gives up the rest of the time slice in the monitor.
ACCIONES_LOCALES = {"monitor.yield": AccionLocal("monitor.yield", "gen_monitor_yield")}


@dataclass
class AccionMonitor:
    """Spec H7b, R1 (implementation decision 2): the operation of a private
    export that the monitor serves itself, without IPC. The dispatch reads the
    u32 arguments of `params`, in order, and returns what the hook
    `uint32_t <funcion>(uint32_t, ...)` of gen_dispatch.h returns; the hook
    may replace the state of the vCPU and not return to the stub."""

    nombre_completo: str
    funcion: str
    params: tuple
    ventana: None = None
    suma: None = None
    neutra: bool = False
    reply: bool = True


# Spec H7b, R1 (decision 2): monitor.context loads a CONTEXTRECORD of the
# guest into the vCPU of the calling thread (continuation of an exception,
# D-297, D-299). Spec H10, H10d, rule 5: monitor.signal_return loads it the
# same way and only then tells os2 the return of the handler of signal. A
# closed table, as GANCHOS.
OPS_MONITOR = {
    "monitor.context": AccionMonitor("monitor.context", "gen_monitor_context", ("pctx",)),
    "monitor.signal_return": AccionMonitor("monitor.signal_return", "gen_monitor_signal_return", ("pctx", "signal")),
}


@dataclass
class Conversion:
    """Reserved conversion of an input parameter that the monitor computes
    (ST amendment E1). The hook of gen_dispatch.h is
    `bool <funcion>(uint32_t, gen_word_t *)`; false is an internal error."""

    nombre: str
    origen: str  # type of the map parameter
    destino: str  # IDL type of the input field
    funcion: str
    # Spec S12, R4: a conversion towards bytes returns a reason, its index in
    # this tuple. The first is OK and the last FALLA (the guest memory cannot
    # be read: on_bad_pointer); the map gives the APIRET of the others
    # (`convert_errors`, D-129). The hook is `uint32_t <funcion>(uint32_t addr,
    # uint8_t *buf, uint32_t cap, uint32_t *len)`.
    motivos: tuple = ()
    # Spec H7, R2 (D-290, D-291): addr parameters without `to` that the map
    # names in `convert_with`, passed to the hook after addr, in that order.
    extra: int = 0
    # Spec H7, R2 (D-290): the conversion goes to a bytes with window (one
    # chunk, written by the hook into the window), not to the message.
    a_ventana: bool = False

    @property
    def a_bytes(self):
        return self.destino == "bytes"

    def motivos_con_apiret(self):
        return self.motivos[1:-1]


# ST amendment E1 (D-215): closed table of the conversions of the map.
# monitor.tick_deadline: DosSleep(msec) with msec > 0 -> the instant of the
# first point of the tick grid strictly after now + msec (lib/os2tick).
# monitor.sem_deadline (Spec SM, R3 and R4; D-218, D-247): DosRequestMutexSem(ulTimeout)
# -> the instant of the expiry, 0 or UINT64_MAX for the two reserved values.
# monitor.file_name (Spec S12, R4; D-116, D-254, 4): pszFileName of DosOpen ->
# the canonical name of files (lib/os2name, whose enum os2name_motivo has the
# same reasons in the same order).
# monitor.open_mode (Spec H7, R1; D-281): fsOpenMode of DosOpen, already
# checked by its bits table, -> the neutral open mode of objref.open
# (lib/os2name). It is the only conversion that follows a table.
# monitor.replace_refusal (Spec SG, R3; D-352, 12): ulAttribute of DosOpen -> the
# attributes of files.toml that refuse a replacement (lib/os2name).
# monitor.exec_block (Spec H7, R2; D-290, D-291): pName of DosExecPgm, with
# pArg and pEnv in convert_with, -> the block of the Spec H7 («Bloque de
# DosExecPgm»), written whole into the window of the call.
CONVERSIONES = {
    "monitor.open_mode": Conversion("monitor.open_mode", "u32", "u32", "gen_monitor_open_mode"),
    # Spec SG, R3 (D-352, 12): ulAttribute of DosOpen -> the attributes that refuse a replacement.
    "monitor.replace_refusal": Conversion("monitor.replace_refusal", "u32", "u32", "gen_monitor_replace_refusal"),
    # Spec H7, R3 (D-287, 4): the target of DosDupHandle read from its inout ptr.
    "monitor.dup_target": Conversion("monitor.dup_target", "u32", "u32", "gen_monitor_dup_target"),
    # Spec H7, R4 (D-295, 5): cb of DosCreatePipe -> the capacity in bytes.
    "monitor.pipe_size": Conversion("monitor.pipe_size", "u32", "size", "gen_monitor_pipe_size"),
    "monitor.tick_deadline": Conversion("monitor.tick_deadline", "u32", "instant", "gen_monitor_tick_deadline"),
    "monitor.sem_deadline": Conversion("monitor.sem_deadline", "u32", "instant", "gen_monitor_sem_deadline"),
    "monitor.file_name": Conversion("monitor.file_name", "addr", "bytes", "gen_monitor_file_name",
                                    ("OK", "VACIO", "UNIDAD", "RUTA", "COMODIN", "CARACTER", "LARGO", "DIRECTORIO",
                                     "FALLA")),
    "monitor.exec_block": Conversion("monitor.exec_block", "addr", "bytes", "gen_monitor_exec_block",
                                     ("OK", "LARGO", "FALLA"), extra=2, a_ventana=True),
}

# Spec H7, R2 (D-290, 3; D-291, 4; D-292, 1): the only operation outside core/
# with a window. It may also defer its reply (the handler copies the block
# first, D-292, 3) and carry a second bytes, an output in the message. Its
# server, the personality, is exempt from D-223 (2) to (4) only while this is
# its only operation with a window.
OP_VENTANA_OS2 = "os2proc.exec_pgm"

# Spec H7, R1: the conversions applied to the value that a bits table left.
CONVERSIONES_TRAS_BITS = ("monitor.open_mode",)


@dataclass
class Gancho:
    """Hook of the generated dispatch that the monitor implements (Spec H6b,
    R3; D-275, 9). With `antes`, it is called once the arguments are read and
    converted, before the request is sent; otherwise, after a reply with
    APIRET 0 and before the outputs are written. Its arguments are the u32
    fields `campos` of the operation (inputs or outputs), in that order."""

    nombre: str
    funcion: str
    antes: bool
    campos: tuple


# Spec H7b, R1 (implementation decision 1): the only remote entries whose
# export may point to a local wrapper of the guest DLL instead of the stub:
# DosExit (DOSCALLS 234), for the re-entry in the termination notice (D-303,
# 4). It is not a general mechanism of interceptors.
ENVOLTORIOS = {("DOSCALLS", 234)}


# Spec H6b, R3: closed table of the hooks of the map. monitor.ldt_alloc and
# monitor.ldt_free publish and retire the LDT descriptors of an object of
# DosAllocMem and DosFreeMem; monitor.ldt_exit retires those of the thread
# that ends, before DosExit is sent (rule A8.2; D-277).
GANCHOS = {
    "monitor.ldt_alloc": Gancho("monitor.ldt_alloc", "gen_monitor_ldt_alloc", False, ("addr", "size", "flags")),
    "monitor.ldt_free": Gancho("monitor.ldt_free", "gen_monitor_ldt_free", False, ("addr", "size")),
    "monitor.ldt_exit": Gancho("monitor.ldt_exit", "gen_monitor_ldt_exit", True, ("action",)),
}


@dataclass
class Especial:
    """Special value rule (D-129): if `param` equals `valor`, `op` is called."""

    param: str
    valor: int
    op: "Operacion | AccionLocal"


@dataclass
class Export:
    ordinal: int
    nombre: str
    clase: str
    source: str
    op: Operacion | None = None
    on_bad_pointer: str | None = None
    # Spec S10, R6b (D-237): the APIRET of on_bad_pointer = "error", by default
    # ERROR_INVALID_ADDRESS (D-51).
    bad_pointer_error: str | None = None
    params: list[Parametro] = field(default_factory=list)
    impl: str | None = None
    valor: int | None = None
    status_map: dict[str, str] = field(default_factory=dict)
    especiales: list[Especial] = field(default_factory=list)
    # Spec S12, R4 (D-256): `fixed_server`, input field -> server whose id it
    # carries (the owner of DosOpen), not a guest parameter.
    fijos: dict[str, str] = field(default_factory=dict)
    # Spec S12, R4: a fixed server that this configuration (servers.toml) does
    # not have; the monitor does not dispatch the export (unknown ordinal, D-23).
    sin_servidor: str | None = None
    # Spec H6, R7 (E4): inout ptrs whose value is the size of another ptr.
    tamanos_ptr: set[str] = field(default_factory=set)
    # Spec H6b, R3: hook of the monitor (GANCHOS), or None.
    gancho: "Gancho | None" = None
    # Spec H6b, R6 (D-274, A): bytes of arguments that retf n removes; None in a 32-bit map.
    marco: int | None = None
    # Spec H7, R2 (D-291, 4): u32 output whose value is the APIRET, or None.
    apiret: str | None = None
    # Spec H7, R3 (D-294, 3): `fixed_value`, input field -> (name, value) of a
    # [[constant]] of the map file, not a guest parameter.
    valores_fijos: dict[str, tuple[str, int]] = field(default_factory=dict)
    # Spec H7b, R1 (implementation decision 1): `wrapper`, the local function
    # of the guest DLL that the ordinal exports instead of the remote stub;
    # only the entries of ENVOLTORIOS. The stub is generated as always.
    envoltorio: str | None = None

    @property
    def despachada(self):
        """True if the monitor dispatches it (remote or private, Spec S6b)."""
        return self.clase in ("remote", "private")

    @property
    def con_stub(self):
        """True if the guest DLL has a VMCALL stub for it (dispatched or provisional, Spec H6, R2)."""
        return self.despachada or self.clase == "provisional"


@dataclass
class Dll:
    nombre: str
    id: int
    exports: list[Export]
    archivo: str
    convencion: str = "system"   # Spec H6b, R6: or "pascal16" (D-274)
    # Spec H7, R3 (D-294, 3): [[constant]] of the map file, [(NAME, value, source)].
    constantes: list = field(default_factory=list)


@dataclass
class Error:
    nombre: str
    valor: int
    source: str


@dataclass
class Estado:
    nombre: str
    valor: int
    descripcion: str


@dataclass
class Traduccion:
    """Default translation of a status to an APIRET (`[[status_map]]`)."""

    estado: str
    apiret: str
    source: str


@dataclass
class Servidor:
    """Server of `servers.toml` (D-57). The root task is the one named «root»."""

    nombre: str
    id: int
    clientes: list[str]
    elf: str | None = None
    boot_order: int | None = None
    prioridad: int | None = None
    pool_percent: int | None = None
    ioports: list[tuple[int, int]] = field(default_factory=list)
    irq: tuple[int, int] | None = None  # Spec ST: (ioapic, pin), name reserved by D-64
    device_memory: tuple[int, int] | None = None  # Spec H8, R3: physical range [first, last] of device memory
    personality: bool = False
    bootfs: bool = False
    cnode_bits: int = 12        # amendment S5: CNode radix of the server
    untyped_bits: int | None = None  # amendment S5: own Untyped of the server
    implements: list[str] = field(default_factory=list)  # amendment S8: protocols (D-125)
    startup: list[str] = field(default_factory=list)  # amendment S6b: programs launched (D-147)
    startup_env: list[str] = field(default_factory=list)  # amendment S6b: environment strings (D-152)
    libpath: list[str] = field(default_factory=list)  # Spec H10, H10a: LIBPATH of the personality (D-343, 7)
    drives: dict[str, str] | None = None  # Spec H10, H10b: letter -> volume of files; None is D-288
    calls: list[str] = field(default_factory=list)  # Spec S9: servers it may call (D-201)
    exit_order: int | None = None  # Spec S9: order in the proclife sequence (D-198)
    deferred_slots: int = 0  # Spec S9: bank of deferred replies (D-200)
    startup_mode: str = "serial"  # Spec S9: startup in series or in parallel (D-201)
    window: bool = False  # Spec S11: maps the transfer windows of its callers (D-222)
    defers: list[str] = field(default_factory=list)  # Spec H7, R4: protocol ops it defers (D-296, 2)
    request_stacks: tuple[int, int] = (0, 0)  # Spec SR, R1: (number, bytes) of its stacks of requests (D-358)


@dataclass
class BootTask:
    nombre: str
    elf: str
    prioridad: int


@dataclass(frozen=True)
class Presupuesto:
    """A budget of [memory_policy] (Spec S10, R4; D-211): effective value =
    min(max(base × percent / 100, minimo), maximo), in bytes (frames) or in
    slots. { percent } has minimo 0 and maximo PRESUPUESTO_SIN_TOPE; an
    absolute value has percent 0 and minimo = maximo."""
    percent: int
    minimo: int
    maximo: int


@dataclass
class Servidores:
    root: Servidor
    servidores: list[Servidor]  # sorted by boot_order
    boot_tasks: list[BootTask]
    max_tasks: int
    max_threads: int
    task_untyped_bits: int
    archivo: str
    # The values of [limits] have no default here nor in the loader: they are
    # written once, in the [limits] of the file (D-245, 8).
    load_window_bits: int  # amendment S5: load window (D-82)
    max_handles: int  # amendment S8: indices 0 .. max_handles - 1 (D-124)
    max_procs: int  # Spec S9: processes of proc (D-199)
    os2_max_procs: int  # Spec S9: processes of the personality (D-199)
    os2_timer_interval: int  # ST E1: OS/2 tick in tenths of ms (D-215)
    # Spec S10, R4 (D-211): [memory_policy], budget name -> Presupuesto.
    memory_policy: dict
    os2_max_sems: int  # Spec SM, R2: mutex semaphores per process of the personality (D-217)
    window_bits: int  # Spec S11: size of a transfer window (D-221)
    window_threshold: int  # Spec S11: above this, a window field goes by the window (D-224)
    files_space: int  # Spec S12, R2: bytes of file data of the files server (D-255, 3)
    pipes_space: int  # Spec H7, R4: bytes of the buffers of the pipes server (D-295, 5)
    pipes_max: int  # Spec H7, R4: pipes of the pipes server (D-295, 5)
    os2_module_space: int  # Spec H10, H10a: bytes of the reserve of module bytes of os2 (D-343)

    def todos(self):
        """Servers and root task, sorted by id."""
        return sorted(self.servidores + [self.root], key=lambda s: s.id)

    def por_nombre(self, nombre):
        return next((s for s in self.todos() if s.nombre == nombre), None)

    def personalidad(self):
        """Server with `personality`, or None."""
        return next((s for s in self.servidores if s.personality), None)

    def proc(self):
        """Process server (Spec S9), or None."""
        return next((s for s in self.servidores if s.nombre == SERVIDOR_PROC), None)

    def con_ventana(self):
        """Servers with `window` (Spec S11, D-222), sorted by id."""
        return sorted((s for s in self.servidores if s.window), key=lambda s: s.id)


@dataclass
class Modelo:
    servicios: list[Servicio]
    dlls: list[Dll]
    errores: list[Error]
    servidores: Servidores = None
    estados: list[Estado] = field(default_factory=list)
    traducciones: list[Traduccion] = field(default_factory=list)

    def protocolos(self):
        return [s for s in self.servicios if s.protocolo]


# Spec S11 (D-221, D-222): transfer window of a slot. In the task, every slot
# takes VENTANA_PASO bytes from VENTANA_TAREA (the window and the rest as a
# guard); in a server with window = true, one step per (pid, slot) from
# VENTANA_SERVIDOR.
VENTANA_TAREA = 0x12_0000_0000
VENTANA_SERVIDOR = 0x60_0000_0000
VENTANA_PASO = 0x2_0000
# Regions of a task or server that the windows must not touch (D-77, D-82,
# D-86, D-213, S5 and the memory windows).
# Spec SR, R1 (D-358): the stacks of the requests of a server. The unmapped part
# below each one is at least half of the step, more than any frame.
PILAS_PETICION = 0x70_0000_0000
PILA_PETICION_PASO = 0x2_0000
PILAS_PETICION_MAX = 64
REGIONES_OCUPADAS = [
    ("pilas de peticiones", PILAS_PETICION, PILAS_PETICION + PILAS_PETICION_MAX * PILA_PETICION_PASO),
    ("ventana host", 0x10_0000_0000, 0x11_0000_0000),
    ("mapa de páginas y épocas", 0x11_0000_0000, 0x12_0000_0000),
    ("ventana de carga", 0x20_0000_0000, 0x30_0000_0000),
    ("ventana temporal de memoria", 0x30_0000_0000, 0x40_0000_0000),
    ("mapas de memoria", 0x40_0000_0000, 0x50_0000_0000),
    ("VSpace nativo", 0x50_0000_0000, 0x51_0000_0000),
]


# --- Validation helpers ------------------------------------------------------


def _leer_toml(ruta, archivo):
    try:
        with open(ruta, "rb") as f:
            return tomllib.load(f)
    except tomllib.TOMLDecodeError as e:
        raise ErrorEsquema(archivo, "-", f"TOML inválido: {e}") from None


def _claves(tabla, archivo, clave, obligatorias, opcionales=()):
    """Checks that `tabla` is a table with the allowed keys."""
    if not isinstance(tabla, dict):
        raise ErrorEsquema(archivo, clave, "se esperaba una tabla")
    for k in obligatorias:
        if k not in tabla:
            raise ErrorEsquema(archivo, f"{clave}.{k}", "falta la clave obligatoria")
    for k in sorted(tabla):
        if k not in obligatorias and k not in opcionales:
            raise ErrorEsquema(archivo, f"{clave}.{k}", "clave desconocida")


def _entero(valor, archivo, clave, minimo, maximo):
    if not isinstance(valor, int) or isinstance(valor, bool):
        raise ErrorEsquema(archivo, clave, "se esperaba un entero")
    if not minimo <= valor <= maximo:
        raise ErrorEsquema(archivo, clave, f"{valor} fuera del rango {minimo}..{maximo}")
    return valor


def _texto(valor, archivo, clave, patron=None):
    if not isinstance(valor, str) or not valor:
        raise ErrorEsquema(archivo, clave, "se esperaba un texto no vacío")
    if patron is not None and not patron.match(valor):
        raise ErrorEsquema(archivo, clave, f"«{valor}» no cumple {patron.pattern}")
    return valor


def _opcion(valor, archivo, clave, opciones):
    if valor not in opciones:
        raise ErrorEsquema(archivo, clave, f"«{valor}» no es uno de {', '.join(opciones)}")
    return valor


def _lista(valor, archivo, clave):
    if not isinstance(valor, list):
        raise ErrorEsquema(archivo, clave, "se esperaba una lista")
    return valor


def _bool(valor, archivo, clave):
    if not isinstance(valor, bool):
        raise ErrorEsquema(archivo, clave, "se esperaba true o false")
    return valor


# --- Statuses (D-128) ---------------------------------------------------------


def _cargar_estados(rutas):
    """Reads the single `core/status.toml`; returns the list of `Estado`."""
    if not rutas:
        raise ErrorEsquema(f"core/{ARCHIVO_ESTADOS}", "-", "no existe")
    if len(rutas) > 1:
        raise ErrorEsquema(str(rutas[1]), "-", f"{ARCHIVO_ESTADOS} repetido (ya en {rutas[0]})")
    ruta = rutas[0]
    archivo = str(ruta)
    doc = _leer_toml(ruta, archivo)
    _claves(doc, archivo, "(raíz)", ("status",))
    estados, nombres, valores = [], set(), {}
    for i, t in enumerate(_lista(doc["status"], archivo, "status")):
        _claves(t, archivo, f"status[{i}]", ("name", "value", "description"))
        nombre = _texto(t["name"], archivo, f"status[{i}].name", RE_ESTADO)
        clave = f"status[{nombre}]"
        if nombre in nombres:
            raise ErrorEsquema(archivo, f"{clave}.name", f"nombre «{nombre}» duplicado")
        valor = _entero(t["value"], archivo, f"{clave}.value", 0, 0x7FFFFFFF)
        if valor in valores:
            raise ErrorEsquema(archivo, f"{clave}.value", f"valor {valor} duplicado (ya en status[{valores[valor]}])")
        nombres.add(nombre)
        valores[valor] = nombre
        estados.append(Estado(nombre, valor, _texto(t["description"], archivo, f"{clave}.description")))
    for usado in ESTADOS_USADOS:
        if usado not in nombres:
            raise ErrorEsquema(archivo, "status", f"falta «{usado}», que usa el código generado")
    if next(e for e in estados if e.nombre == "OK").valor != 0:
        raise ErrorEsquema(archivo, "status[OK].value", "OK debe valer 0")
    return estados


# --- IDL --------------------------------------------------------------------


def _cargar_campo(t, archivo, clave):
    _claves(t, archivo, clave, ("name", "type"), ("max", "window", "count"))
    nombre = _texto(t["name"], archivo, f"{clave}.name", RE_NOMBRE_IDL)
    clave = f"{clave.rsplit('[', 1)[0]}[{nombre}]"
    tipo = _opcion(t["type"], archivo, f"{clave}.type", TIPOS_IDL)
    maximo = None
    if tipo == "bytes":
        if "max" not in t:
            raise ErrorEsquema(archivo, f"{clave}.max", "bytes sin max")
        maximo = _entero(t["max"], archivo, f"{clave}.max", 1, U32_MAX)
    elif "max" in t:
        raise ErrorEsquema(archivo, f"{clave}.max", f"max solo se admite en bytes, no en {tipo}")
    ventana = _bool(t.get("window", False), archivo, f"{clave}.window")
    cuenta = t.get("count")
    if ventana and tipo != "bytes":
        raise ErrorEsquema(archivo, f"{clave}.window", f"window solo se admite en bytes, no en {tipo}")
    if cuenta is not None:
        cuenta = _texto(cuenta, archivo, f"{clave}.count", RE_NOMBRE_IDL)
    if "count" in t and not ventana:
        raise ErrorEsquema(archivo, f"{clave}.count", "count solo se admite con window")
    return Campo(nombre, tipo, maximo, ventana, cuenta)


def _cargar_operacion(t, archivo, clave, capa, protocolo, nombres_estado, nombres_error, servicio=None):
    opcionales = ("fragment", "in", "out", "invalidates", "errors")
    opcionales += ("route", "deferred", "callers") if capa == "core" else ()
    # Spec S10, R8 (D-209): DosWaitThread defers its reply in the personality.
    opcionales += ("deferred",) if capa != "core" else ()
    _claves(t, archivo, clave, ("name", "id", "reply"), opcionales)
    nombre = _texto(t["name"], archivo, f"{clave}.name", RE_NOMBRE_IDL)
    clave = f"op[{nombre}]"
    ident = _entero(t["id"], archivo, f"{clave}.id", 1, 255)
    reply = _bool(t["reply"], archivo, f"{clave}.reply")

    campos = {}
    listas = {}
    for lado in ("in", "out"):
        listas[lado] = []
        for i, c in enumerate(_lista(t.get(lado, []), archivo, f"{clave}.{lado}")):
            campo = _cargar_campo(c, archivo, f"{clave}.{lado}[{i}]")
            if campo.nombre in campos:
                raise ErrorEsquema(
                    archivo, f"{clave}.{lado}[{campo.nombre}]", f"nombre «{campo.nombre}» duplicado"
                )
            campos[campo.nombre] = campo
            listas[lado].append(campo)
    entradas, salidas = listas["in"], listas["out"]

    if not reply and salidas:
        raise ErrorEsquema(archivo, f"{clave}.out", "una operación sin respuesta no tiene salidas")
    # Spec S12, R1 (D-255, 2): fragment.total and fragment.offset name the total
    # length of the call and the offset of every chunk; both or neither.
    extension = None
    if isinstance(t.get("fragment"), dict) and ("total" in t["fragment"] or "offset" in t["fragment"]):
        f = t["fragment"]
        if "total" not in f or "offset" not in f:
            raise ErrorEsquema(archivo, f"{clave}.fragment", "total y offset van juntos (D-255, 2)")
        total = _texto(f["total"], archivo, f"{clave}.fragment.total", RE_NOMBRE_IDL)
        offset = _texto(f["offset"], archivo, f"{clave}.fragment.offset", RE_NOMBRE_IDL)
        if total == offset:
            raise ErrorEsquema(archivo, f"{clave}.fragment.offset", f"«{offset}» repite el nombre de total")
        for k, n in (("total", total), ("offset", offset)):
            if n in campos:
                raise ErrorEsquema(archivo, f"{clave}.fragment.{k}", f"«{n}» ya es un campo de la operación")
        extension = (total, offset)
    # Spec S11 (D-224): one word of the request with the length of the window.
    palabras_in = sum(c.tipo != "bytes" for c in entradas) + sum(c.window for c in entradas + salidas)
    palabras_in += 2 if extension else 0
    palabras_out = sum(c.tipo != "bytes" for c in salidas) + (1 if reply else 0)
    segmentos = sum(c.tipo == "bytes" for c in entradas + salidas)
    if palabras_in > MAX_PALABRAS:
        raise ErrorEsquema(archivo, f"{clave}.in", f"más de {MAX_PALABRAS} palabras en la petición")
    if palabras_out > MAX_PALABRAS:
        raise ErrorEsquema(
            archivo, f"{clave}.out", f"más de {MAX_PALABRAS} palabras en la respuesta (incluido el estado)"
        )
    if segmentos > MAX_SEGMENTOS:
        raise ErrorEsquema(archivo, clave, f"más de {MAX_SEGMENTOS} segmentos de bytes")

    suma = None
    if "fragment" in t:
        _claves(t["fragment"], archivo, f"{clave}.fragment", ("sum",), ("total", "offset"))
        suma = _texto(t["fragment"]["sum"], archivo, f"{clave}.fragment.sum")
        destino = next((c for c in salidas if c.nombre == suma), None)
        if destino is None or destino.tipo not in ("u32", "size"):
            raise ErrorEsquema(archivo, f"{clave}.fragment.sum", f"«{suma}» no es una salida u32 o size")
        # Spec S11 (D-224): with window, a fragmentable output is possible.
        ventana_salida = [c for c in salidas if c.window]
        if ventana_salida:
            if entradas and any(c.tipo == "bytes" for c in entradas):
                raise ErrorEsquema(archivo, f"{clave}.fragment", "una operación con salida por ventana lleva un solo bytes")
            if ventana_salida[0].cuenta != suma:
                raise ErrorEsquema(archivo, f"{clave}.fragment.sum", "el campo de cantidad de la salida por ventana es sum")
        else:
            if sum(c.tipo == "bytes" for c in entradas) != 1:
                raise ErrorEsquema(
                    archivo, f"{clave}.fragment", "una operación fragmentable lleva exactamente un bytes de entrada"
                )
            if any(c.tipo == "bytes" for c in salidas):
                raise ErrorEsquema(archivo, f"{clave}.fragment", "una operación fragmentable no lleva bytes de salida")
    else:
        # Without fragmentation, every bytes travels in a single message (D-62);
        # a window field is limited by the window instead (Spec S11).
        for lado, lista in (("in", entradas), ("out", salidas)):
            for c in lista:
                if c.tipo == "bytes" and not c.window and c.max > MAX_BYTES:
                    raise ErrorEsquema(
                        archivo, f"{clave}.{lado}[{c.nombre}].max",
                        f"{c.max} supera gen_max_bytes() = {MAX_BYTES} y la operación no lleva fragment",
                    )

    con_ventana = [c for c in entradas + salidas if c.window]
    # Spec H7, R2 (D-290, 3; D-291, 4; D-292, 1): the named exception.
    exec_os2 = capa == "os2" and f"{servicio}.{nombre}" == OP_VENTANA_OS2
    if con_ventana:
        if capa != "core" and not exec_os2:
            raise ErrorEsquema(archivo, clave, f"window solo se admite en core/ (D-222) y en {OP_VENTANA_OS2} (D-290)")
        otros_bytes = [c for c in entradas + salidas if c.tipo == "bytes" and not c.window]
        if exec_os2:
            # One window input and at most one bytes output in the message (pObjname, D-291, 4).
            if (len(con_ventana) > 1 or con_ventana[0] not in entradas or len(otros_bytes) > 1
                    or any(c not in salidas for c in otros_bytes)):
                raise ErrorEsquema(archivo, clave, f"{OP_VENTANA_OS2} lleva un bytes de entrada con window y "
                                   "a lo sumo un bytes de salida en el mensaje (D-291, 4)")
        elif len(con_ventana) > 1 or otros_bytes:
            raise ErrorEsquema(archivo, clave, "una operación con window lleva exactamente un bytes (D-224)")
        if not reply:
            raise ErrorEsquema(archivo, clave, "una operación con window tiene respuesta")
        if con_ventana[0] in salidas:
            cuenta = next((c for c in salidas if c.nombre == con_ventana[0].cuenta), None)
            if cuenta is None or cuenta.tipo not in ("u32", "size"):
                raise ErrorEsquema(archivo, f"{clave}.out[{con_ventana[0].nombre}].count",
                                   "una salida con window nombra su campo de cantidad (out u32 o size, D-224)")
        elif con_ventana[0].cuenta is not None:
            raise ErrorEsquema(archivo, f"{clave}.in[{con_ventana[0].nombre}].count", "count solo se admite en una salida")
        if t.get("deferred") and not exec_os2:
            raise ErrorEsquema(archivo, clave, "una operación con window no se difiere (D-223)")

    op = Operacion(nombre, ident, reply, suma, entradas, salidas, extension=extension)

    # core/ declares neutral statuses; os2/, the APIRETs of errors.toml it can
    # return today (D-128; refinement of the R1 amendment).
    if "errors" not in t:
        if capa == "core":
            raise ErrorEsquema(archivo, f"{clave}.errors", "una operación de core/ declara sus estados")
        if reply:
            raise ErrorEsquema(archivo, f"{clave}.errors", "una operación de os2/ con respuesta declara sus APIRET")
    errores = []
    for e in _lista(t.get("errors", []), archivo, f"{clave}.errors"):
        _opcion(e, archivo, f"{clave}.errors", nombres_estado if capa == "core" else nombres_error)
        if e == "OK":
            raise ErrorEsquema(archivo, f"{clave}.errors", "OK no es un error")
        if e in errores:
            raise ErrorEsquema(archivo, f"{clave}.errors", f"«{e}» repetido")
        errores.append(e)
    if not reply and errores:
        raise ErrorEsquema(archivo, f"{clave}.errors", "una operación sin respuesta no devuelve estados")
    op.errores = errores

    for k, attr in (("route", "route"), ("invalidates", "invalida")):
        if k not in t:
            continue
        nombre_h = _texto(t[k], archivo, f"{clave}.{k}", RE_NOMBRE_IDL)
        campo = op.campo_in(nombre_h)
        if campo is None or campo.tipo != "handle":
            raise ErrorEsquema(archivo, f"{clave}.{k}", f"«{nombre_h}» no es una entrada handle")
        if not reply:
            raise ErrorEsquema(archivo, f"{clave}.{k}", "una operación sin respuesta no lleva " + k)
        setattr(op, attr, nombre_h)
    if op.route and not protocolo:
        raise ErrorEsquema(archivo, f"{clave}.route", "route solo se admite en un servicio con protocol = true")
    if op.route and "INVALID_HANDLE" not in op.errores:
        raise ErrorEsquema(archivo, f"{clave}.errors", "una operación con route declara INVALID_HANDLE (D-123)")

    # Spec S9: deferred reply (D-200) and callers (D-201); the server checks
    # come after loading servers.toml (_verificar_s9).
    if "deferred" in t:
        op.deferred = _bool(t["deferred"], archivo, f"{clave}.deferred")
        if op.deferred and not reply:
            raise ErrorEsquema(archivo, f"{clave}.deferred", "una operación sin respuesta no se difiere")
        if op.deferred and protocolo:
            raise ErrorEsquema(archivo, f"{clave}.deferred", "una operación de un protocolo no se difiere")
        if op.deferred and any(c.tipo == "bytes" for c in salidas) and not exec_os2:
            # Spec H7, R2 (D-291, 4): the deferred reply of exec_pgm carries no bytes.
            raise ErrorEsquema(archivo, f"{clave}.deferred", "una operación diferida no lleva bytes de salida")
    if "callers" in t:
        op.callers = _nombres(t["callers"], archivo, f"{clave}.callers")
    return op


def _nombres(valor, archivo, clave):
    """Non-empty list of distinct IDL names (calls and callers, Spec S9)."""
    lista = _lista(valor, archivo, clave)
    if not lista:
        raise ErrorEsquema(archivo, clave, "se esperaba al menos un nombre")
    vistos = []
    for n in lista:
        _texto(n, archivo, clave, RE_NOMBRE_IDL)
        if n in vistos:
            raise ErrorEsquema(archivo, clave, f"«{n}» repetido")
        vistos.append(n)
    return vistos


def _nombres_op(valor, archivo, clave):
    """Spec H7, R4 (D-296, 2): non-empty list of distinct «service.op» names."""
    lista = _lista(valor, archivo, clave)
    if not lista:
        raise ErrorEsquema(archivo, clave, "se esperaba al menos una operación")
    vistos = []
    for n in lista:
        partes = _texto(n, archivo, clave).split(".")
        if len(partes) != 2 or not all(RE_NOMBRE_IDL.fullmatch(x) for x in partes):
            raise ErrorEsquema(archivo, clave, f"«{n}» no es «servicio.operación»")
        if n in vistos:
            raise ErrorEsquema(archivo, clave, f"«{n}» repetido")
        vistos.append(n)
    return vistos


def _rutas_idl(dirs_idl):
    """IDL files per layer; rejects services outside core/ and os2/ (D-130)."""
    estados, servicios = [], []
    for d in dirs_idl:
        d = Path(d)
        for ruta in sorted(d.glob("*.toml")):
            if ruta.name != ARCHIVO_SERVIDORES:
                raise ErrorEsquema(str(ruta), "-", "servicio fuera de core/ y os2/ (D-130)")
        for capa in CAPAS:
            for ruta in sorted((d / capa).glob("*.toml")):
                if ruta.name == ARCHIVO_ESTADOS:
                    if capa != "core":
                        raise ErrorEsquema(str(ruta), "-", f"{ARCHIVO_ESTADOS} va en core/")
                    estados.append(ruta)
                else:
                    servicios.append((capa, ruta))
    return estados, servicios


def _cargar_idl(dirs_idl, servidores, nombres_estado, nombres_error, rutas):
    servicios = []
    por_nombre, por_id = {}, {}
    nombres_srv = tuple(s.nombre for s in servidores.todos())
    pers = servidores.personalidad()
    for capa, ruta in rutas:
        archivo = str(ruta)
        doc = _leer_toml(ruta, archivo)
        _claves(doc, archivo, "(raíz)", ("service",), ("op", "constant"))
        s = doc["service"]
        _claves(s, archivo, "service", ("name", "id"), ("server", "protocol", "callers"))
        nombre = _texto(s["name"], archivo, "service.name", RE_NOMBRE_IDL)
        ident = _entero(s["id"], archivo, "service.id", 1, 255)
        if ident in IDS_RETIRADOS:
            raise ErrorEsquema(archivo, "service.id", f"id {ident} retirado (era «{IDS_RETIRADOS[ident]}», D-126)")
        protocolo = _bool(s.get("protocol", False), archivo, "service.protocol")
        if protocolo == ("server" in s):
            raise ErrorEsquema(archivo, "service", "lleva server o protocol = true, uno de los dos")
        servidor = None
        if protocolo:
            if capa != "core":
                raise ErrorEsquema(archivo, "service.protocol", "un protocolo va en core/")
        elif capa == "os2":
            if s["server"] != SERVIDOR_PERSONALIDAD:
                raise ErrorEsquema(
                    archivo, "service.server", f"un servicio de os2/ usa server = \"{SERVIDOR_PERSONALIDAD}\" (D-130)"
                )
            if pers is None:
                raise ErrorEsquema(archivo, "service.server", "ningún servidor tiene personality")
            servidor = pers.nombre
        else:
            servidor = _opcion(s["server"], archivo, "service.server", nombres_srv)
            if pers is not None and servidor == pers.nombre:
                raise ErrorEsquema(
                    archivo, "service.server", f"un servicio de core/ no va en la personalidad «{servidor}» (D-130)"
                )
        if nombre in por_nombre:
            raise ErrorEsquema(archivo, "service.name", f"nombre «{nombre}» duplicado (ya en {por_nombre[nombre]})")
        if ident in por_id:
            raise ErrorEsquema(archivo, "service.id", f"id {ident} duplicado (ya en {por_id[ident]})")
        por_nombre[nombre] = por_id[ident] = archivo

        servicio = Servicio(nombre, ident, servidor, [], archivo, capa, protocolo)
        if "callers" in s:
            if capa != "core":
                raise ErrorEsquema(archivo, "service.callers", "callers solo se admite en core/")
            servicio.callers = _nombres(s["callers"], archivo, "service.callers")
        servicio.constantes = _constantes(doc.get("constant", []), archivo)
        nombres_op, ids_op = set(), set()
        for i, t in enumerate(_lista(doc.get("op", []), archivo, "op")):
            op = _cargar_operacion(t, archivo, f"op[{i}]", capa, protocolo, nombres_estado, nombres_error, nombre)
            if op.nombre in nombres_op:
                raise ErrorEsquema(archivo, f"op[{op.nombre}].name", f"nombre «{op.nombre}» duplicado")
            if op.id in ids_op:
                raise ErrorEsquema(archivo, f"op[{op.nombre}].id", f"id {op.id} duplicado")
            nombres_op.add(op.nombre)
            ids_op.add(op.id)
            op.servicio = servicio
            servicio.operaciones.append(op)
        servicios.append(servicio)
    servicios.sort(key=lambda s: s.id)
    _enlazar_protocolos(servicios, servidores)
    return servicios


def _constantes(valor, archivo):
    """Spec H7, R1 (D-281): [[constant]] of a service, name and value (u32)."""
    lista, vistos = [], set()
    for i, t in enumerate(_lista(valor, archivo, "constant")):
        clave = f"constant[{i}]"
        _claves(t, archivo, clave, ("name", "value"))
        nombre = _texto(t["name"], archivo, f"{clave}.name", RE_ESTADO)
        if nombre in vistos:
            raise ErrorEsquema(archivo, f"{clave}.name", f"constante «{nombre}» duplicada")
        vistos.add(nombre)
        lista.append((nombre, _entero(t["value"], archivo, f"{clave}.value", 0, U32_MAX)))
    return lista


def _enlazar_protocolos(servicios, servidores):
    """`implements` of servers.toml against the protocols of the IDL (D-125)."""
    protocolos = {s.nombre: s for s in servicios if s.protocolo}
    for srv in servidores.servidores:
        for p in srv.implements:
            if p not in protocolos:
                raise ErrorEsquema(
                    servidores.archivo, f"server[{srv.nombre}].implements", f"«{p}» no es un protocolo de la IDL"
                )
            protocolos[p].implementadores.append(srv.nombre)
    for p in protocolos.values():
        # Spec S11 (D-223): xfer has implementers only in the images with a server with window;
        # Spec H7, R1 (D-289): files, only in the images with the server files.
        if not p.implementadores and p.nombre not in (PROTOCOLO_XFER, PROTOCOLO_FILES):
            raise ErrorEsquema(p.archivo, "service.protocol", f"el protocolo «{p.nombre}» no tiene implementadores")


# --- Map ---------------------------------------------------------------------

# Input conversions (D-129): parameter type → {IDL type: conversion}.
# "directo" copies the value, "ceros" and "signo" extend to 64 bits and "cache"
# completes the handle with the route cache (D-123).
CONV_ENTRADA = {
    "u32": {"u32": "directo", "u64": "ceros", "vaddr": "ceros", "size": "ceros", "handle": "cache"},
    "i32": {"i32": "directo", "offset": "signo"},
    "addr": {"u32": "directo", "vaddr": "ceros"},
}
# Targets of a scaled u32 (Spec ST).
ESCALA_DESTINOS = ("u64", "duration")
# Targets of an input table (values or bits).
TABLA_ENTRADA = ("u32", "u64", "vaddr", "size")
# 4-byte scalar outputs: direct or with a range check.
SALIDA_DIRECTA = ("u32", "i32")
SALIDA_RANGO = ("u64", "vaddr", "size", "offset")


def _cargar_tabla(t, archivo, clave, clase, nombres_error):
    obligatorias = ("tabla", "source")
    if clase == "values":
        if "else" in t and "else_value" in t:
            raise ErrorEsquema(archivo, f"{clave}.else_value", "una tabla values lleva else o else_value, no los dos")
        if "else_value" not in t:
            obligatorias += ("else",)
        _claves(t, archivo, clave, obligatorias, ("else_value",) if "else_value" in t else ())
    else:
        _claves(t, archivo, clave, obligatorias, ("else",))
    pares = []
    for i, par in enumerate(_lista(t["tabla"], archivo, f"{clave}.tabla")):
        if not isinstance(par, list) or len(par) != 2:
            raise ErrorEsquema(archivo, f"{clave}.tabla[{i}]", "cada fila es [os2, núcleo]")
        if clase == "values":
            pares.append((_entero(par[0], archivo, f"{clave}.tabla[{i}]", 0, U32_MAX),
                          _entero(par[1], archivo, f"{clave}.tabla[{i}]", 0, U64_MAX)))
        else:
            pares.append((_entero(par[0], archivo, f"{clave}.tabla[{i}]", 0, 31),
                          _entero(par[1], archivo, f"{clave}.tabla[{i}]", 0, 63)))
    otro = None
    if "else" in t:
        otro = _opcion(t["else"], archivo, f"{clave}.else", nombres_error + (INTERNO,))
    defecto = None
    if "else_value" in t:
        defecto = _entero(t["else_value"], archivo, f"{clave}.else_value", 0, U64_MAX)
    return Tabla(clase, pares, otro, _texto(t["source"], archivo, f"{clave}.source"), defecto)


def _cargar_param(t, archivo, clave, local, nombres_error, structs=None):
    _claves(t, archivo, clave, ("name", "type"),
            ("dir", "size", "to", "from", "values", "bits", "range_error", "range_max", "scale", "convert",
             "convert_errors", "convert_with", "on_error", "struct", "absent", "truncate", "also_to"))
    nombre = _texto(t["name"], archivo, f"{clave}.name", RE_IDENT)
    clave = f"{clave.rsplit('[', 1)[0]}[{nombre}]"
    tipo = _opcion(t["type"], archivo, f"{clave}.type", TIPOS_PARAM + tuple(TIPOS_16))
    tipo, ancho16 = TIPOS_16.get(tipo, (tipo, None))
    p = Parametro(nombre, tipo, ancho16=ancho16)
    if tipo == "ptr":
        if "dir" not in t:
            raise ErrorEsquema(archivo, f"{clave}.dir", "ptr sin dir")
        if "size" not in t and "struct" not in t:
            raise ErrorEsquema(archivo, f"{clave}.size", "ptr sin size")
        if "size" in t and "struct" in t:
            raise ErrorEsquema(archivo, f"{clave}.struct", "un ptr lleva size o struct, no los dos")
        p.dir = _opcion(t["dir"], archivo, f"{clave}.dir", DIRECCIONES)
        if "struct" in t:
            _cargar_param_struct(p, t, archivo, clave, local, structs or {})
        elif isinstance(t["size"], str):
            p.size = _texto(t["size"], archivo, f"{clave}.size", RE_IDENT)
        else:
            p.size = _entero(t["size"], archivo, f"{clave}.size", 1, U32_MAX)
    else:
        for k in ("dir", "size", "struct"):
            if k in t:
                raise ErrorEsquema(archivo, f"{clave}.{k}", f"{k} solo se admite en ptr")
    if "absent" in t and p.struct is None:
        raise ErrorEsquema(archivo, f"{clave}.absent", "absent solo acompaña a struct")
    if "truncate" in t:
        # Spec H6, R7 (E5): only an input ptr towards a bytes field, with its source.
        if tipo != "ptr" or p.dir != "in" or "to" not in t or local:
            raise ErrorEsquema(archivo, f"{clave}.truncate", "truncate solo se admite en un ptr de entrada con to")
        tr = t["truncate"]
        if not isinstance(tr, dict):
            raise ErrorEsquema(archivo, f"{clave}.truncate", "se esperaba una tabla")
        _claves(tr, archivo, f"{clave}.truncate", ("source",))
        p.recorte = _texto(tr["source"], archivo, f"{clave}.truncate.source")
    for k in ("to", "from", "values", "bits", "range_error", "range_max", "scale", "convert", "convert_errors",
              "convert_with", "on_error"):
        if k in t and local:
            raise ErrorEsquema(archivo, f"{clave}.{k}", f"una API local no lleva {k}")
    if "to" in t:
        p.to = _texto(t["to"], archivo, f"{clave}.to", RE_NOMBRE_IDL)
    if "also_to" in t:
        # Spec H7, R3 (D-294): only a u32 that already goes to another input.
        if local or tipo != "u32" or "to" not in t:
            raise ErrorEsquema(archivo, f"{clave}.also_to", "also_to solo se admite en un u32 con to")
        p.tambien = _texto(t["also_to"], archivo, f"{clave}.also_to", RE_NOMBRE_IDL)
    if isinstance(t.get("from"), list):
        # Spec H7, R2 (D-290, 6): several u32 outputs into one output ptr, 4 bytes each.
        p.desdes = [_texto(x, archivo, f"{clave}.from", RE_NOMBRE_IDL) for x in t["from"]]
        if len(p.desdes) < 2 or len(set(p.desdes)) != len(p.desdes):
            raise ErrorEsquema(archivo, f"{clave}.from", "una lista from lleva al menos dos salidas distintas")
        if tipo != "ptr" or p.dir != "out" or p.size != 4 * len(p.desdes):
            raise ErrorEsquema(archivo, f"{clave}.from",
                               "una lista from va en un ptr de salida de 4 bytes por salida")
        for k in ("values", "bits", "range_error", "on_error"):
            if k in t:
                raise ErrorEsquema(archivo, f"{clave}.{k}", f"una lista from no lleva {k}")
    elif "from" in t:
        p.desde = _texto(t["from"], archivo, f"{clave}.from", RE_NOMBRE_IDL)
    if "values" in t and "bits" in t:
        raise ErrorEsquema(archivo, f"{clave}.bits", "un parámetro lleva values o bits, no los dos")
    for k in ("values", "bits"):
        if k in t:
            setattr(p, k, _cargar_tabla(t[k], archivo, f"{clave}.{k}", k, nombres_error))
    if "range_error" in t:
        p.range_error = _opcion(t["range_error"], archivo, f"{clave}.range_error", nombres_error + (INTERNO,))
    if "range_max" in t:
        if "range_error" not in t:
            raise ErrorEsquema(archivo, f"{clave}.range_max", "range_max solo acompaña a range_error")
        p.range_max = _entero(t["range_max"], archivo, f"{clave}.range_max", 0, U32_MAX)
    if "scale" in t:
        # Spec ST: the product of any u32 must fit in 64 bits.
        p.escala = _entero(t["scale"], archivo, f"{clave}.scale", 2, U64_MAX // U32_MAX)
    if "convert" in t:
        # ST amendment E1: only the conversions of the closed table, alone.
        nombre_conv = _texto(t["convert"], archivo, f"{clave}.convert")
        p.conversion = CONVERSIONES.get(nombre_conv)
        if p.conversion is None:
            raise ErrorEsquema(archivo, f"{clave}.convert", f"conversión «{nombre_conv}» no existe "
                               f"(admitidas: {', '.join(CONVERSIONES)})")
        for k in ("from", "values", "bits", "range_error", "scale"):
            # Spec H7, R1: monitor.open_mode converts what its bits table left.
            if k == "bits" and p.conversion.nombre in CONVERSIONES_TRAS_BITS:
                continue
            # Spec H7, R3: an inout ptr converts the value it reads and writes its from.
            if k == "from" and tipo == "ptr" and p.dir == "inout" and not p.conversion.a_bytes:
                continue
            if k in t:
                raise ErrorEsquema(archivo, f"{clave}.convert", f"convert no se combina con {k}")
        if p.conversion.nombre in CONVERSIONES_TRAS_BITS and "bits" not in t:
            raise ErrorEsquema(archivo, f"{clave}.convert", f"{nombre_conv} va después de una tabla bits")
        if "to" not in t:
            raise ErrorEsquema(archivo, f"{clave}.convert", "convert va con to (un campo de entrada)")
        if p.conversion.extra != len(_lista(t.get("convert_with", []), archivo, f"{clave}.convert_with")):
            raise ErrorEsquema(archivo, f"{clave}.convert_with",
                               f"{nombre_conv} lee {p.conversion.extra} direcciones más en convert_with")
    if "convert_with" in t:
        if p.conversion is None:
            raise ErrorEsquema(archivo, f"{clave}.convert_with", "convert_with solo acompaña a convert")
        p.con = [_texto(x, archivo, f"{clave}.convert_with", RE_IDENT) for x in t["convert_with"]]
        if len(set(p.con)) != len(p.con) or p.nombre in p.con:
            raise ErrorEsquema(archivo, f"{clave}.convert_with", "convert_with nombra parámetros distintos y otros")
    if "convert_errors" in t:
        if p.conversion is None or not p.conversion.a_bytes:
            raise ErrorEsquema(archivo, f"{clave}.convert_errors", "convert_errors solo acompaña a una conversión a bytes")
        ce = t["convert_errors"]
        if not isinstance(ce, dict):
            raise ErrorEsquema(archivo, f"{clave}.convert_errors", "se esperaba una tabla")
        for motivo in sorted(ce):
            _opcion(motivo, archivo, f"{clave}.convert_errors", p.conversion.motivos_con_apiret())
            p.errores_conv[motivo] = _opcion(ce[motivo], archivo, f"{clave}.convert_errors.{motivo}", nombres_error)
    if p.conversion is not None and p.conversion.a_bytes:
        # Spec S12, R4: every reason of the conversion has its APIRET (D-129).
        faltan = [m for m in p.conversion.motivos_con_apiret() if m not in p.errores_conv]
        if faltan:
            raise ErrorEsquema(archivo, f"{clave}.convert_errors", f"falta el APIRET de {', '.join(faltan)}")
    if "on_error" in t:
        p.en_error = _cargar_en_error(t["on_error"], archivo, f"{clave}.on_error")
    return p, clave


def _cargar_param_struct(p, t, archivo, clave, local, structs):
    """Spec H6, R7 (E1 to E3): a ptr whose memory is a structure of the map."""
    if local:
        raise ErrorEsquema(archivo, f"{clave}.struct", "una API local no lleva struct")
    nombre = _texto(t["struct"], archivo, f"{clave}.struct", RE_IDENT)
    p.struct = structs.get(nombre)
    if p.struct is None:
        raise ErrorEsquema(archivo, f"{clave}.struct", f"struct «{nombre}» no existe en este archivo")
    for k in ("to", "from", "values", "bits", "range_error", "range_max", "scale", "convert", "convert_errors",
              "on_error", "truncate"):
        if k in t:
            raise ErrorEsquema(archivo, f"{clave}.{k}", f"un ptr con struct no lleva {k}")
    esperado = "inout" if p.struct.longitud else "in" if p.struct.entrada else "out"
    if p.dir != esperado:
        raise ErrorEsquema(archivo, f"{clave}.dir", f"struct «{nombre}» va en un ptr {esperado}"
                           + (" (lee su longitud)" if p.struct.longitud else ""))
    if "absent" in t:
        a = t["absent"]
        ca = f"{clave}.absent"
        if not isinstance(a, dict):
            raise ErrorEsquema(archivo, ca, "se esperaba una tabla")
        _claves(a, archivo, ca, ("when", "write"))
        if p.struct.longitud or p.struct.entrada:
            raise ErrorEsquema(archivo, ca, "absent no se combina con length ni con una estructura de entrada")
        cuando = _texto(a["when"], archivo, f"{ca}.when", RE_NOMBRE_IDL)
        w = a["write"]
        if not isinstance(w, dict) or not w:
            raise ErrorEsquema(archivo, f"{ca}.write", "se esperaba una tabla no vacía")
        escribe = {}
        for campo in sorted(w):
            c = p.struct.campo(campo)
            if c is None:
                raise ErrorEsquema(archivo, f"{ca}.write", f"«{campo}» no es un campo de {nombre}")
            escribe[campo] = _entero(w[campo], archivo, f"{ca}.write.{campo}", 0, (1 << (8 * c.ancho)) - 1)
        p.ausente = Ausente(cuando, escribe)


def _cargar_struct(t, archivo, nombres_error):
    """[[struct]] of a map file (Spec H6, R7, E1 and E2)."""
    if not isinstance(t, dict):
        raise ErrorEsquema(archivo, "struct", "se esperaba una tabla")
    nombre = _texto(t.get("name"), archivo, "struct.name", RE_IDENT)
    clave = f"struct[{nombre}]"
    _claves(t, archivo, clave, ("name", "size", "source", "fields"), ("length",))
    size = _entero(t["size"], archivo, f"{clave}.size", 1, 4096)
    st = Struct(nombre, size, _texto(t["source"], archivo, f"{clave}.source"), [])
    ocupado = [None] * size
    for i, ct in enumerate(_lista(t["fields"], archivo, f"{clave}.fields")):
        cc = f"{clave}.fields[{i}]"
        if not isinstance(ct, dict):
            raise ErrorEsquema(archivo, cc, "se esperaba una tabla")
        _claves(ct, archivo, cc, ("name", "offset", "type"), ("from", "to", "value", "values", "range_error"))
        cn = _texto(ct["name"], archivo, f"{cc}.name", RE_IDENT)
        cc = f"{clave}.fields[{cn}]"
        if st.campo(cn) is not None:
            raise ErrorEsquema(archivo, cc, f"campo «{cn}» duplicado")
        c = CampoStruct(cn, _entero(ct["offset"], archivo, f"{cc}.offset", 0, size - 1),
                        _opcion(ct["type"], archivo, f"{cc}.type", tuple(ANCHOS_CAMPO)))
        if c.fin > size:
            raise ErrorEsquema(archivo, f"{cc}.offset", f"el campo termina en {c.fin}, después de size {size}")
        for b in range(c.offset, c.fin):
            if ocupado[b] is not None:
                raise ErrorEsquema(archivo, f"{cc}.offset", f"se solapa con «{ocupado[b]}»")
            ocupado[b] = cn
        if "from" in ct and "value" in ct:
            raise ErrorEsquema(archivo, cc, "un campo lleva from o value, no los dos")
        maximo = (1 << (8 * c.ancho)) - 1
        if "value" in ct:
            c.valor = _entero(ct["value"], archivo, f"{cc}.value", 0, maximo)
        if "from" in ct:
            c.desde = _texto(ct["from"], archivo, f"{cc}.from", RE_NOMBRE_IDL)
        if "to" in ct:
            # Spec SG, R3: an input of the operation, read as it is.
            c.hacia = _texto(ct["to"], archivo, f"{cc}.to", RE_NOMBRE_IDL)
            if c.desde is not None or c.valor is not None:
                raise ErrorEsquema(archivo, cc, "un campo con to no lleva from ni value")
            if c.tipo not in ("u32", "u64"):
                raise ErrorEsquema(archivo, f"{cc}.type", "un campo con to es u32 o u64")
        for k in ("values", "range_error"):
            if k in ct and c.desde is None:
                raise ErrorEsquema(archivo, f"{cc}.{k}", f"{k} solo acompaña a from")
        if "values" in ct:
            c.values = _cargar_tabla(ct["values"], archivo, f"{cc}.values", "values", nombres_error)
            # Spec H6, R8 (D-272, 2): else = "INTERNAL", or else_value, the
            # value of the field for the rows not listed (VKey: 0).
            if c.values.defecto is None and c.values.otro != INTERNO:
                raise ErrorEsquema(archivo, f"{cc}.values.else",
                                   "la tabla de un campo declara else = \"INTERNAL\" (salida de un servidor neutral) "
                                   "o else_value")
            if c.values.defecto is not None and c.values.defecto > maximo:
                raise ErrorEsquema(archivo, f"{cc}.values.else_value", f"valor fuera de {c.tipo}")
            if any(os2 > maximo for os2, _ in c.values.pares):
                raise ErrorEsquema(archivo, f"{cc}.values", f"valor fuera de {c.tipo}")
            if any(v > U32_MAX for _, v in c.values.pares):
                raise ErrorEsquema(archivo, f"{cc}.values", "valor del núcleo fuera de u32")
            _sin_repetir(c.values, 1, archivo, f"{cc}.values")
        if "range_error" in ct:
            c.range_error = _opcion(ct["range_error"], archivo, f"{cc}.range_error", (INTERNO,))
            if c.values or c.tipo in ("u32", "u64"):
                raise ErrorEsquema(archivo, f"{cc}.range_error", "range_error solo se admite al reducir sin tabla")
        if c.tipo == "u64" and ((c.desde is None and c.hacia is None) or c.values):
            raise ErrorEsquema(archivo, f"{cc}.type", "un campo u64 solo lleva from, sin values, o to")
        if c.desde is not None and c.tipo not in ("u32", "u64") and not c.values and c.range_error is None:
            raise ErrorEsquema(archivo, f"{cc}.range_error", f"reducir a {c.tipo} requiere range_error")
        st.campos.append(c)
    st.campos.sort(key=lambda c: c.offset)
    if not st.campos:
        raise ErrorEsquema(archivo, f"{clave}.fields", "una struct tiene al menos un campo")
    if st.entrada and ("length" in t or any(c.hacia is None for c in st.campos)):
        raise ErrorEsquema(archivo, f"{clave}.fields", "una estructura de entrada lleva to en todos sus campos, sin length")
    if "length" in t:
        st.longitud = _cargar_longitud(t["length"], archivo, f"{clave}.length", st, nombres_error)
    for c in st.campos:
        if c.desde is None and c.valor is None and c.hacia is None and (st.longitud is None or c.nombre != st.longitud.campo):
            raise ErrorEsquema(archivo, f"{clave}.fields[{c.nombre}]", "un campo lleva from o value")
    return st


def _cargar_longitud(t, archivo, clave, st, nombres_error):
    if not isinstance(t, dict):
        raise ErrorEsquema(archivo, clave, "se esperaba una tabla")
    regla = _opcion(t.get("rule"), archivo, f"{clave}.rule", REGLAS_LONGITUD)
    if regla == "truncate":
        _claves(t, archivo, clave, ("field", "rule", "over", "source"))
    else:
        _claves(t, archivo, clave, ("field", "rule", "error", "source"))
    nombre = _texto(t["field"], archivo, f"{clave}.field", RE_IDENT)
    c = st.campo(nombre)
    if c is None:
        raise ErrorEsquema(archivo, f"{clave}.field", f"«{nombre}» no es un campo de {st.nombre}")
    if c.offset != 0 or c.tipo == "u8" or c.desde is not None or c.valor is not None:
        raise ErrorEsquema(archivo, f"{clave}.field", "la longitud es el primer campo, u16 o u32, sin from ni value")
    lon = Longitud(nombre, regla, _texto(t["source"], archivo, f"{clave}.source"))
    if regla == "truncate":
        lon.over = _entero(t["over"], archivo, f"{clave}.over", c.fin + 1, st.size)
        if lon.over not in st.fines():
            raise ErrorEsquema(archivo, f"{clave}.over", f"{lon.over} no es el final de un campo")
    else:
        lon.error = _opcion(t["error"], archivo, f"{clave}.error", nombres_error)
    return lon


def _cargar_en_error(t, archivo, clave):
    """on_error = { value = <u32>, status = [<APIRET>, ...] } (Spec S12, R5;
    precision of D-128). The list is required; the export checks it."""
    if not isinstance(t, dict):
        raise ErrorEsquema(archivo, clave, "se esperaba una tabla")
    _claves(t, archivo, clave, ("value", "status"))
    valor = _entero(t["value"], archivo, f"{clave}.value", 0, U32_MAX)
    status = []
    for i, s in enumerate(_lista(t["status"], archivo, f"{clave}.status")):
        v = _entero(s, archivo, f"{clave}.status[{i}]", 1, U32_MAX)
        if v in status:
            raise ErrorEsquema(archivo, f"{clave}.status", f"{v} repetido")
        status.append(v)
    if not status:
        raise ErrorEsquema(archivo, f"{clave}.status", "la lista de APIRET es obligatoria")
    return EnError(valor, status)


def ancho_escalar(p):
    """Bytes of the scalar a ptr reads or writes: 4, or 2 for a ptr16 (Spec H6b, R6)."""
    return 2 if p.ancho16 else 4


def _es_escalar_4(p):
    """True if the parameter provides or receives a scalar value (not bytes)."""
    return p.tipo != "ptr" or p.size == ancho_escalar(p)


def _validar_entrada(p, campo, cp, archivo, op):
    """Conversion of an input parameter towards `campo` (D-129)."""
    clave = f"{cp}.to"
    es_bytes = not _es_escalar_4(p)
    if p.ancho16 and p.tipo == "ptr" and campo.tipo == "bytes":
        es_bytes = True   # Spec H6b, R6: a PBYTE of 2 bytes, like pCell of VioScrollUp
    if p.conversion is not None and p.conversion.a_bytes:
        # Spec S12, R4: an address read by the monitor towards a bytes field in the message.
        conv = p.conversion
        if p.tipo != conv.origen or campo.tipo != "bytes":
            raise ErrorEsquema(archivo, f"{cp}.convert", f"{conv.nombre} va de un parámetro {conv.origen} a "
                               f"bytes, no de {p.tipo} a {campo.tipo}")
        if conv.a_ventana:
            # Spec H7, R2 (D-290): the whole block in one chunk of the window.
            if not campo.window or op.suma is not None or op.extension:
                raise ErrorEsquema(archivo, f"{cp}.convert", f"{conv.nombre} va a un bytes con window, sin fragment")
        elif campo.window or op.suma is not None:
            raise ErrorEsquema(archivo, f"{cp}.convert", f"{conv.nombre} va a un bytes del mensaje, sin window ni fragment")
        if not op.reply:
            raise ErrorEsquema(archivo, f"{cp}.convert", f"{conv.nombre} requiere una operación con respuesta")
        return
    if campo.tipo == "bytes" or es_bytes:
        if campo.tipo != "bytes" or not es_bytes:
            esperado = "bytes" if es_bytes else {"ptr": "u32", "addr": "u32"}.get(p.tipo, p.tipo)
            raise ErrorEsquema(archivo, clave, f"«{p.to}» es {campo.tipo} y el parámetro requiere {esperado}")
        if p.tabla:
            raise ErrorEsquema(archivo, f"{cp}.{p.tabla.clase}", "una tabla no se aplica a bytes")
        return
    origen = "u32" if p.tipo == "ptr" else p.tipo
    if p.conversion is not None:
        # ST amendment E1: strict types of the conversion.
        conv = p.conversion
        # Spec H7, R3: an inout ptr of 4 bytes converts the u32 it reads.
        tipo = "u32" if p.tipo == "ptr" and p.dir == "inout" and _es_escalar_4(p) else p.tipo
        if tipo != conv.origen or campo.tipo != conv.destino:
            raise ErrorEsquema(archivo, f"{cp}.convert", f"{conv.nombre} va de un parámetro {conv.origen} a "
                               f"{conv.destino}, no de {p.tipo} a {campo.tipo}")
        return
    if p.escala is not None:
        # Spec ST: a u32 scaled towards u64 or duration (DosSleep: msec × 10^6).
        if p.tipo != "u32" or campo.tipo not in ESCALA_DESTINOS or p.tabla:
            raise ErrorEsquema(archivo, f"{cp}.scale",
                               f"scale va de un parámetro u32 sin tabla a {', '.join(ESCALA_DESTINOS)}")
        return
    if campo.tipo == "duration":
        raise ErrorEsquema(archivo, clave, f"«{p.to}» es duration: un u32 llega a él solo con scale")
    if p.tabla:
        if origen != "u32" or campo.tipo not in TABLA_ENTRADA:
            raise ErrorEsquema(archivo, f"{cp}.{p.tabla.clase}",
                               f"una tabla de entrada va de u32 a {', '.join(TABLA_ENTRADA)}, no a {campo.tipo}")
        if p.tabla.otro is None and p.tabla.defecto is None:
            raise ErrorEsquema(archivo, f"{cp}.{p.tabla.clase}.else",
                               "una tabla de entrada declara el APIRET de los valores sin fila")
        if p.values and p.values.defecto is not None and campo.tipo == "u32" and p.values.defecto > U32_MAX:
            raise ErrorEsquema(archivo, f"{cp}.values.else_value", "valor del núcleo fuera de u32")
        if p.tabla.otro == INTERNO:
            raise ErrorEsquema(archivo, f"{cp}.{p.tabla.clase}.else",
                               "INTERNAL solo se admite en una salida: una entrada la elige el invitado")
        if p.bits and campo.tipo == "u32" and any(b > 31 for _, b in p.bits.pares):
            raise ErrorEsquema(archivo, f"{cp}.bits", "bit del núcleo fuera de u32")
        if p.values and campo.tipo == "u32" and any(v > U32_MAX for _, v in p.values.pares):
            raise ErrorEsquema(archivo, f"{cp}.values", "valor del núcleo fuera de u32")
        _sin_repetir(p.tabla, 0, archivo, f"{cp}.{p.tabla.clase}")
        return
    if campo.tipo not in CONV_ENTRADA[origen]:
        raise ErrorEsquema(archivo, clave, f"«{p.to}» es {campo.tipo} y el parámetro {origen} no se convierte a él")
    if campo.tipo == "handle" and p.tipo == "ptr":
        raise ErrorEsquema(archivo, clave, "un handle se completa desde un parámetro u32, no desde un ptr")
    if campo.tipo == "handle":
        if not op.neutra:
            raise ErrorEsquema(archivo, clave, "un handle se completa con la caché solo en una operación de core/")
        if "INVALID_HANDLE" not in op.errores:
            raise ErrorEsquema(archivo, clave,
                               f"completar «{p.to}» con la caché exige que {op.nombre_completo} declare INVALID_HANDLE")


def _validar_comprobacion(p, cp, archivo):
    """Spec S12, R4: a `values` table on a u32 without `to` only checks the
    value (peaop2 of DosOpen must be null); a value without a row gives `else`."""
    if p.tipo != "u32" or not p.values:
        raise ErrorEsquema(archivo, f"{cp}.{p.tabla.clase}", "una tabla requiere to o from "
                           "(sin ellos, solo una tabla values de un u32, que comprueba el valor)")
    if p.values.defecto is not None or p.values.otro is None:
        raise ErrorEsquema(archivo, f"{cp}.values.else", "una tabla de comprobación declara else, sin else_value")
    if p.values.otro == INTERNO:
        raise ErrorEsquema(archivo, f"{cp}.values.else",
                           "INTERNAL solo se admite en una salida: una entrada la elige el invitado")
    _sin_repetir(p.values, 0, archivo, f"{cp}.values")


def _validar_salida(p, campo, cp, archivo):
    """Conversion of `campo` towards an output ptr (D-129)."""
    clave = f"{cp}.from"
    w = ancho_escalar(p)
    if campo.tipo == "bytes" or p.size != w:
        if campo.tipo != "bytes" or (p.size == w and not p.ancho16):
            esperado = "bytes" if p.size != w else f"un escalar de {w} bytes"
            raise ErrorEsquema(archivo, clave, f"«{p.desde}» es {campo.tipo} y el parámetro requiere {esperado}")
        if p.tabla or p.range_error:
            raise ErrorEsquema(archivo, clave, "bytes no lleva tabla ni range_error")
        return
    if w == 2 and not p.tabla:
        # Spec H6b, R6: a USHORT output narrows any core value to 16 bits.
        if campo.tipo == "handle" or p.range_error is None:
            raise ErrorEsquema(archivo, f"{cp}.range_error",
                               f"«{p.desde}» va a un USHORT: reducir a 16 bits requiere range_error")
        if p.range_max is not None and p.range_max > 0xFFFF:
            raise ErrorEsquema(archivo, f"{cp}.range_max", "range_max de un USHORT no pasa de 0xFFFF")
        if p.range_max is None:
            p.range_max = 0xFFFF
        if campo.tipo not in SALIDA_DIRECTA + SALIDA_RANGO:
            raise ErrorEsquema(archivo, clave, f"«{p.desde}» es {campo.tipo} y no se convierte a 16 bits")
        return
    if campo.tipo == "handle":
        # Spec S12, R4 (D-124): the guest sees the index of the handle (HFILE).
        if p.tabla or p.range_error:
            raise ErrorEsquema(archivo, clave, "un handle sale como su índice, sin tabla ni range_error")
        return
    if p.tabla:
        if campo.tipo not in SALIDA_DIRECTA + ("u64", "vaddr", "size"):
            raise ErrorEsquema(archivo, f"{cp}.{p.tabla.clase}", f"una tabla no se aplica a {campo.tipo}")
        if p.values and p.values.defecto is not None:
            raise ErrorEsquema(archivo, f"{cp}.values.else_value", "else_value solo se admite en una entrada")
        if p.values and p.values.otro is None:
            raise ErrorEsquema(archivo, f"{cp}.values.else", "falta el APIRET de los valores sin fila")
        if p.bits and p.bits.otro is not None:
            raise ErrorEsquema(archivo, f"{cp}.bits.else",
                               "una tabla de bits de salida descarta los bits sin fila y no lleva else")
        _sin_repetir(p.tabla, 1, archivo, f"{cp}.{p.tabla.clase}")
        if p.range_error:
            raise ErrorEsquema(archivo, f"{cp}.range_error", "una tabla de salida no reduce el ancho")
        return
    if campo.tipo in SALIDA_RANGO:
        if p.range_error is None:
            raise ErrorEsquema(archivo, f"{cp}.range_error",
                               f"«{p.desde}» es {campo.tipo}: reducir a 32 bits requiere range_error")
    elif campo.tipo in SALIDA_DIRECTA:
        if p.range_error:
            raise ErrorEsquema(archivo, f"{cp}.range_error", f"«{p.desde}» es {campo.tipo}: no hay reducción")
    else:
        raise ErrorEsquema(archivo, clave, f"«{p.desde}» es {campo.tipo} y no se convierte a 32 bits")


def _sin_repetir(tabla, lado, archivo, clave):
    """In the lookup direction, every value appears only once."""
    vistos = set()
    for par in tabla.pares:
        if par[lado] in vistos:
            raise ErrorEsquema(archivo, f"{clave}.tabla", f"{par[lado]} repetido")
        vistos.add(par[lado])


def _enlazar(exp, op, claves, archivo, clave):
    """Validates `to`/`from` and the conversions of a remote API against its operation."""
    enlaces_in, enlaces_out = {c: "fixed_server" for c in exp.fijos}, {}
    enlaces_in.update({c: "fixed_value" for c in exp.valores_fijos})
    for p in exp.params:
        cp = claves[p.nombre]
        if p.tambien is not None:
            # Spec H7, R3 (D-294): the second input of also_to, a u32 bound once.
            campo = op.campo_in(p.tambien)
            if campo is None or campo.tipo != "u32":
                raise ErrorEsquema(archivo, f"{cp}.also_to", f"«{p.tambien}» no es una entrada u32 de {op.nombre_completo}")
            if p.tambien in enlaces_in or p.tambien == p.to:
                raise ErrorEsquema(archivo, f"{cp}.also_to", f"«{p.tambien}» ya está enlazado")
            enlaces_in[p.tambien] = p.nombre
        if p.struct is not None:
            _enlazar_struct(p, op, cp, archivo, enlaces_in, enlaces_out)
            continue
        lee = p.tipo != "ptr" or p.dir in ("in", "inout")
        escribe = p.tipo == "ptr" and p.dir in ("out", "inout")
        if p.tabla and p.to is None and p.desde is None:
            _validar_comprobacion(p, cp, archivo)
        if p.range_error and p.desde is None:
            raise ErrorEsquema(archivo, f"{cp}.range_error", "range_error solo se admite con from")
        if p.to is not None and p.desde is not None and (p.tabla or p.range_error):
            raise ErrorEsquema(archivo, cp, "un inout con tabla o range_error es ambiguo")
        if p.to is not None:
            if not lee:
                raise ErrorEsquema(archivo, f"{cp}.to", "un ptr de salida no lleva to")
            campo = op.campo_in(p.to)
            if campo is None:
                raise ErrorEsquema(archivo, f"{cp}.to", f"«{p.to}» no existe en {op.nombre_completo}.in")
            _validar_entrada(p, campo, cp, archivo, op)
            if p.to in enlaces_in:
                raise ErrorEsquema(archivo, f"{cp}.to", f"«{p.to}» ya está enlazado con {enlaces_in[p.to]}")
            enlaces_in[p.to] = p.nombre
        elif p.tipo == "ptr" and lee and p.nombre not in exp.tamanos_ptr:
            raise ErrorEsquema(archivo, f"{cp}.to", "un ptr de entrada necesita to")
        for nombre in p.desdes or ():
            # Spec H7, R2 (D-290, 6): every name is a u32 output, bound once.
            campo = op.campo_out(nombre)
            if campo is None or campo.tipo != "u32":
                raise ErrorEsquema(archivo, f"{cp}.from", f"«{nombre}» no es una salida u32 de {op.nombre_completo}")
            if nombre in enlaces_out:
                raise ErrorEsquema(archivo, f"{cp}.from", f"«{nombre}» ya está enlazado con {enlaces_out[nombre]}")
            enlaces_out[nombre] = p.nombre
        if p.desde is not None:
            if not escribe:
                raise ErrorEsquema(archivo, f"{cp}.from", "from solo se admite en un ptr de salida")
            campo = op.campo_out(p.desde)
            if campo is None:
                raise ErrorEsquema(archivo, f"{cp}.from", f"«{p.desde}» no existe en {op.nombre_completo}.out")
            _validar_salida(p, campo, cp, archivo)
            if p.desde in enlaces_out:
                raise ErrorEsquema(
                    archivo, f"{cp}.from", f"«{p.desde}» ya está enlazado con {enlaces_out[p.desde]}"
                )
            enlaces_out[p.desde] = p.nombre
        elif escribe and not p.desdes:
            raise ErrorEsquema(archivo, f"{cp}.from", "un ptr de salida necesita from")
    for campo in op.entradas:
        if campo.nombre not in enlaces_in:
            raise ErrorEsquema(
                archivo, f"{clave}.params", f"la entrada «{campo.nombre}» de {op.nombre_completo} no está enlazada"
            )
    if op.route and claves_tipo(exp, op.route) != "u32":
        raise ErrorEsquema(archivo, f"{clave}.params", f"el handle de route «{op.route}» se enlaza con un u32")


def _enlazar_struct(p, op, cp, archivo, enlaces_in, enlaces_out):
    """Spec H6, R7 (E1, E3): every field `from` and the `when` of absent are
    u32 outputs (u64 for a u64 field; Spec SG, R2) of a core/ operation with reply; outputs are written only with
    OK (D-128). A structure may use an output in several fields. A field `to` is
    the only source of an input of its width (Spec SG, R3)."""
    if not op.neutra or not op.reply:
        raise ErrorEsquema(archivo, f"{cp}.struct", "struct solo se admite con una operación de core/ con respuesta")
    for c in p.struct.campos:
        if c.hacia is None:
            continue
        campo = op.campo_in(c.hacia)
        if campo is None or campo.tipo != c.tipo:
            raise ErrorEsquema(archivo, f"{cp}.struct",
                               f"fields[{c.nombre}].to: «{c.hacia}» no es una entrada {c.tipo} de {op.nombre_completo}")
        if c.hacia in enlaces_in:
            raise ErrorEsquema(archivo, f"{cp}.struct", f"«{c.hacia}» ya está enlazado con {enlaces_in[c.hacia]}")
        enlaces_in[c.hacia] = p.nombre
    usadas = []
    for c in p.struct.campos:
        if c.desde is not None:
            usadas.append((c.desde, f"fields[{c.nombre}].from", "u64" if c.tipo == "u64" else "u32"))
    if p.ausente is not None:
        usadas.append((p.ausente.cuando, "absent.when", "u32"))
    for nombre, donde, tipo in usadas:
        campo = op.campo_out(nombre)
        if campo is None:
            raise ErrorEsquema(archivo, f"{cp}.struct", f"{donde}: «{nombre}» no existe en {op.nombre_completo}.out")
        if campo.tipo != tipo:
            raise ErrorEsquema(archivo, f"{cp}.struct", f"{donde}: «{nombre}» es {campo.tipo}, no {tipo}")
        if enlaces_out.get(nombre, p.nombre) != p.nombre:
            raise ErrorEsquema(archivo, f"{cp}.struct", f"«{nombre}» ya está enlazado con {enlaces_out[nombre]}")
        enlaces_out[nombre] = p.nombre


def claves_tipo(exp, campo):
    """Type of the export parameter bound to the input `campo`."""
    p = next((q for q in exp.params if q.to == campo), None)
    return None if p is None else p.tipo


def _cargar_status_map(t, archivo, clave, op, nombres_error, nombres_estado):
    if op is None or not op.neutra:
        raise ErrorEsquema(archivo, f"{clave}.status_map", "status_map solo se admite con una operación de core/")
    if not isinstance(t, dict):
        raise ErrorEsquema(archivo, f"{clave}.status_map", "se esperaba una tabla")
    mapa = {}
    for estado in sorted(t):
        _opcion(estado, archivo, f"{clave}.status_map", nombres_estado)
        if estado in ("OK", "INTERNAL"):
            raise ErrorEsquema(archivo, f"{clave}.status_map.{estado}", f"{estado} no se traduce a APIRET (D-128)")
        mapa[estado] = _opcion(t[estado], archivo, f"{clave}.status_map.{estado}", nombres_error)
    return mapa


def _cargar_especiales(t, archivo, clave, exp, ops):
    especiales = []
    params = {p.nombre: p for p in exp.params}
    for i, e in enumerate(_lista(t, archivo, f"{clave}.special")):
        ce = f"{clave}.special[{i}]"
        _claves(e, archivo, ce, ("param", "value", "op"))
        nombre = _texto(e["param"], archivo, f"{ce}.param", RE_IDENT)
        p = params.get(nombre)
        if p is None or p.tipo != "u32":
            raise ErrorEsquema(archivo, f"{ce}.param", f"«{nombre}» no es un parámetro u32 de la API")
        valor = _entero(e["value"], archivo, f"{ce}.value", 0, U32_MAX)
        nombre_op = _texto(e["op"], archivo, f"{ce}.op")
        op = ACCIONES_LOCALES.get(nombre_op) or ops.get(nombre_op)
        if op is None:
            raise ErrorEsquema(archivo, f"{ce}.op", f"op «{nombre_op}» no existe")
        if op.entradas or op.salidas or not op.reply:
            raise ErrorEsquema(archivo, f"{ce}.op", f"«{nombre_op}» debe responder y no tener entradas ni salidas")
        if any(x.param == nombre and x.valor == valor for x in especiales):
            raise ErrorEsquema(archivo, f"{ce}.value", f"{valor} repetido para «{nombre}»")
        especiales.append(Especial(nombre, valor, op))
    return especiales


def _cargar_fijos(t, archivo, clave, op, servidores):
    """fixed_server = { field = "server" } (Spec S12, R4; D-256): a u32 input with the id of a server.
    Returns (fields, the first server missing from this configuration or None)."""
    if not isinstance(t, dict) or not t:
        raise ErrorEsquema(archivo, f"{clave}.fixed_server", "se esperaba una tabla no vacía")
    fijos, falta = {}, None
    for campo in sorted(t):
        c = op.campo_in(campo)
        if c is None:
            raise ErrorEsquema(archivo, f"{clave}.fixed_server", f"«{campo}» no existe en {op.nombre_completo}.in")
        if c.tipo != "u32":
            raise ErrorEsquema(archivo, f"{clave}.fixed_server.{campo}", f"«{campo}» es {c.tipo}, no u32")
        nombre = _texto(t[campo], archivo, f"{clave}.fixed_server.{campo}", RE_IDENT)
        if servidores.por_nombre(nombre) is None and falta is None:
            falta = nombre
        fijos[campo] = nombre
    return fijos, falta


def _cargar_valores_fijos(t, archivo, clave, op, constantes, exp):
    """fixed_value = { field = "CONSTANT" } (Spec H7, R3; D-294, 3): a u32 input
    with the value of a [[constant]] of the same map file."""
    if not isinstance(t, dict) or not t:
        raise ErrorEsquema(archivo, f"{clave}.fixed_value", "se esperaba una tabla no vacía")
    fijos = {}
    for campo in sorted(t):
        c = op.campo_in(campo)
        if c is None:
            raise ErrorEsquema(archivo, f"{clave}.fixed_value", f"«{campo}» no existe en {op.nombre_completo}.in")
        if c.tipo != "u32":
            raise ErrorEsquema(archivo, f"{clave}.fixed_value.{campo}", f"«{campo}» es {c.tipo}, no u32")
        if campo in exp.fijos:
            raise ErrorEsquema(archivo, f"{clave}.fixed_value.{campo}", f"«{campo}» ya es fixed_server")
        nombre = _texto(t[campo], archivo, f"{clave}.fixed_value.{campo}", RE_IDENT)
        if nombre not in constantes:
            raise ErrorEsquema(archivo, f"{clave}.fixed_value.{campo}", f"la constante «{nombre}» no existe en el archivo")
        fijos[campo] = (nombre, constantes[nombre])
    return fijos


def _cargar_constantes_mapa(valor, archivo):
    """Spec H7, R3 (D-294, 3): [[constant]] of a map file: name, u32 value and source."""
    salida = []
    for i, t in enumerate(_lista(valor, archivo, "constant")):
        clave = f"constant[{i}]"
        if not isinstance(t, dict):
            raise ErrorEsquema(archivo, clave, "se esperaba una tabla")
        _claves(t, archivo, clave, ("name", "value", "source"))
        nombre = _texto(t["name"], archivo, f"{clave}.name", RE_IDENT)
        if any(n == nombre for n, _, _ in salida):
            raise ErrorEsquema(archivo, f"{clave}.name", f"constante «{nombre}» duplicada")
        salida.append((nombre, _entero(t["value"], archivo, f"{clave}.value", 0, U32_MAX),
                       _texto(t["source"], archivo, f"{clave}.source")))
    return salida


def _cargar_export(t, archivo, ops, nombres_error, nombres_estado, servidores, structs=None, constantes=None):
    if not isinstance(t, dict):
        raise ErrorEsquema(archivo, "export", "se esperaba una tabla")
    ordinal = _entero(t.get("ordinal"), archivo, "export.ordinal", 1, 0xFFFF)
    clave = f"export[{ordinal}]"
    if "source" not in t:
        raise ErrorEsquema(archivo, f"{clave}.source", "entrada sin source")
    clase = _opcion(t.get("kind"), archivo, f"{clave}.kind", CLASES)
    privado = ORDINAL_PRIVADO_MIN <= ordinal <= ORDINAL_PRIVADO_MAX
    rango = f"0x{ORDINAL_PRIVADO_MIN:X}..0x{ORDINAL_PRIVADO_MAX:X}"
    if clase == "private" and not privado:
        raise ErrorEsquema(archivo, f"{clave}.ordinal", f"un ordinal privado va en el rango {rango}")
    if clase != "private" and privado:
        raise ErrorEsquema(archivo, f"{clave}.ordinal", f"el rango {rango} es de los ordinales privados")
    comunes = ("ordinal", "name", "kind", "source")
    if clase in ("remote", "private"):
        _claves(t, archivo, clave, comunes + ("op", "on_bad_pointer"),
                ("params", "status_map", "special", "bad_pointer_error", "fixed_server", "hook", "apiret",
                 "fixed_value", "wrapper"))
    elif "wrapper" in t:
        # Spec H7b, R1: a wrapper replaces the export of a remote stub; any other kind has none.
        raise ErrorEsquema(archivo, f"{clave}.wrapper", f"wrapper requiere una entrada remote con stub, no {clase}")
    elif clase == "local":
        _claves(t, archivo, clave, comunes + ("impl",), ("params",))
    elif clase == "provisional":
        _claves(t, archivo, clave, comunes)
    else:
        _claves(t, archivo, clave, comunes + ("value",))
    exp = Export(
        ordinal,
        _texto(t["name"], archivo, f"{clave}.name", RE_IDENT),
        clase,
        _texto(t["source"], archivo, f"{clave}.source"),
    )
    if clase == "const":
        exp.valor = _entero(t["value"], archivo, f"{clave}.value", 0, U32_MAX)
        return exp
    if clase == "provisional":
        return exp
    if clase == "local":
        exp.impl = _texto(t["impl"], archivo, f"{clave}.impl", RE_IDENT)
    if clase == "private" and t.get("op") in OPS_MONITOR:
        return _cargar_accion_monitor(t, archivo, clave, exp)

    claves = {}
    for i, pt in enumerate(_lista(t.get("params", []), archivo, f"{clave}.params")):
        p, cp = _cargar_param(pt, archivo, f"{clave}.params[{i}]", clase == "local", nombres_error, structs)
        if p.nombre in claves:
            raise ErrorEsquema(archivo, cp, f"nombre «{p.nombre}» duplicado")
        claves[p.nombre] = cp
        exp.params.append(p)
    por_nombre = {p.nombre: p for p in exp.params}
    for p in exp.params:
        if isinstance(p.size, str):
            otro = por_nombre.get(p.size)
            if otro is None:
                raise ErrorEsquema(archivo, f"{claves[p.nombre]}.size", f"«{p.size}» no es un parámetro de la API")
            if otro.tipo == "ptr":
                # Spec H6, R7 (E4): the value of an inout ptr of 4 bytes, read first.
                w = ancho_escalar(otro)
                if clase == "local" or otro.dir != "inout" or otro.size != w or "to" in _crudo(t, otro.nombre):
                    raise ErrorEsquema(archivo, f"{claves[p.nombre]}.size",
                                       f"«{p.size}» es un ptr: solo uno inout de {w} bytes sin to da el tamaño")
                exp.tamanos_ptr.add(otro.nombre)
            elif otro.tipo != "u32":
                raise ErrorEsquema(
                    archivo, f"{claves[p.nombre]}.size", f"«{p.size}» es {otro.tipo}, no u32"
                )

    if clase in ("remote", "private"):
        nombre_op = _texto(t["op"], archivo, f"{clave}.op")
        op = ops.get(nombre_op)
        if op is None:
            raise ErrorEsquema(archivo, f"{clave}.op", f"op «{nombre_op}» no existe")
        exp.op = op
        exp.on_bad_pointer = _opcion(t["on_bad_pointer"], archivo, f"{clave}.on_bad_pointer", ACCIONES)
        if "bad_pointer_error" in t:
            if exp.on_bad_pointer != "error":
                raise ErrorEsquema(archivo, f"{clave}.bad_pointer_error",
                                   "bad_pointer_error solo se admite con on_bad_pointer = \"error\"")
            exp.bad_pointer_error = _opcion(t["bad_pointer_error"], archivo, f"{clave}.bad_pointer_error",
                                            nombres_error)
        if "fixed_server" in t:
            exp.fijos, exp.sin_servidor = _cargar_fijos(t["fixed_server"], archivo, clave, op, servidores)
            for p in exp.params:
                if p.to in exp.fijos:
                    raise ErrorEsquema(archivo, f"{claves[p.nombre]}.to", f"«{p.to}» ya es fixed_server")
        if "fixed_value" in t:
            exp.valores_fijos = _cargar_valores_fijos(t["fixed_value"], archivo, clave, op, constantes or {}, exp)
        _enlazar(exp, op, claves, archivo, clave)
        if "status_map" in t:
            exp.status_map = _cargar_status_map(t["status_map"], archivo, clave, op, nombres_error, nombres_estado)
        if "special" in t:
            exp.especiales = _cargar_especiales(t["special"], archivo, clave, exp, ops)
        if "hook" in t:
            exp.gancho = _cargar_gancho(t["hook"], archivo, clave, op)
        _verificar_con(exp, claves, archivo)
        if "apiret" in t:
            exp.apiret = _cargar_apiret(t["apiret"], archivo, clave, exp, op)
        if "wrapper" in t:
            if clase != "remote":
                raise ErrorEsquema(archivo, f"{clave}.wrapper", "wrapper requiere una entrada remote con stub, no private")
            exp.envoltorio = _texto(t["wrapper"], archivo, f"{clave}.wrapper", RE_IDENT)
            if exp.envoltorio == exp.nombre:
                raise ErrorEsquema(archivo, f"{clave}.wrapper", "el envoltorio no puede llamarse como el stub")
    return exp


def _cargar_accion_monitor(t, archivo, clave, exp):
    """Spec H7b, R1 (decision 2): a private export served by the monitor
    (OPS_MONITOR): its params are exactly the u32 of the operation, in order,
    with no other key; on_bad_pointer = "error" covers an unreadable block of
    arguments."""
    acc = OPS_MONITOR[t["op"]]
    _claves(t, archivo, clave, ("ordinal", "name", "kind", "source", "op", "on_bad_pointer", "params"))
    if t["on_bad_pointer"] != "error":
        raise ErrorEsquema(archivo, f"{clave}.on_bad_pointer", f"{acc.nombre_completo} requiere on_bad_pointer = \"error\"")
    params = _lista(t["params"], archivo, f"{clave}.params")
    nombres = []
    for i, pt in enumerate(params):
        cp = f"{clave}.params[{i}]"
        if not isinstance(pt, dict):
            raise ErrorEsquema(archivo, cp, "se esperaba una tabla")
        _claves(pt, archivo, cp, ("name", "type"))
        if pt["type"] != "u32":
            raise ErrorEsquema(archivo, f"{cp}.type", f"{acc.nombre_completo} solo recibe u32")
        nombres.append(_texto(pt["name"], archivo, f"{cp}.name", RE_IDENT))
    if tuple(nombres) != acc.params:
        raise ErrorEsquema(archivo, f"{clave}.params", f"{acc.nombre_completo} recibe {', '.join(acc.params)}")
    exp.op = acc
    exp.on_bad_pointer = "error"
    exp.params = [Parametro(n, "u32") for n in nombres]
    return exp


def _verificar_con(exp, claves, archivo):
    """Spec H7, R2 (D-290): every parameter of convert_with is an addr without
    to, from, table or conversion, read only by that conversion."""
    usados = {}
    for p in exp.params:
        for n in p.con or ():
            q = next((x for x in exp.params if x.nombre == n), None)
            if q is None:
                raise ErrorEsquema(archivo, f"{claves[p.nombre]}.convert_with", f"«{n}» no es un parámetro de la API")
            if q.tipo != "addr" or q.to or q.desde or q.tabla or q.conversion or q.escala:
                raise ErrorEsquema(archivo, f"{claves[p.nombre]}.convert_with",
                                   f"«{n}» debe ser un addr sin to, from, tabla ni conversión")
            if n in usados:
                raise ErrorEsquema(archivo, f"{claves[p.nombre]}.convert_with", f"«{n}» ya lo lee {usados[n]}")
            usados[n] = p.nombre


def _cargar_apiret(valor, archivo, clave, exp, op):
    """Spec H7, R2 (D-291, 4): the operation answers OK in the transport and the
    APIRET of the API is its u32 output `apiret`; only the operation named in
    OP_VENTANA_OS2 uses it. The values it may carry are the errors of the
    operation (and 0): another one is an internal error of the monitor."""
    nombre = _texto(valor, archivo, f"{clave}.apiret", RE_NOMBRE_IDL)
    if op.nombre_completo != OP_VENTANA_OS2:
        raise ErrorEsquema(archivo, f"{clave}.apiret", f"apiret solo se admite en {OP_VENTANA_OS2} (D-291, 4)")
    campo = op.campo_out(nombre)
    if campo is None or campo.tipo != "u32":
        raise ErrorEsquema(archivo, f"{clave}.apiret", f"«{nombre}» no es una salida u32 de {op.nombre_completo}")
    if any(p.desde == nombre or nombre in (p.desdes or ()) for p in exp.params):
        raise ErrorEsquema(archivo, f"{clave}.apiret", f"«{nombre}» es el APIRET: no va a un parámetro")
    if exp.status_map or exp.especiales or exp.gancho or any(p.en_error for p in exp.params):
        raise ErrorEsquema(archivo, f"{clave}.apiret", "apiret no se combina con status_map, special, hook ni on_error")
    return nombre


def _cargar_gancho(valor, archivo, clave, op):
    """Spec H6b, R3: `hook`, a name of GANCHOS whose fields are u32 fields of
    op (inputs only for a hook before the request), on an operation without
    window or fragments, and with reply for a hook after it."""
    g = GANCHOS.get(_opcion(valor, archivo, f"{clave}.hook", tuple(GANCHOS)))
    if (not op.reply and not g.antes) or op.ventana is not None or op.suma is not None:
        raise ErrorEsquema(archivo, f"{clave}.hook",
                           f"{g.nombre} requiere una operación sin ventana ni fragmentos"
                           + ("" if g.antes else " y con respuesta"))
    for c in g.campos:
        campo = next((x for x in op.entradas if x.nombre == c), None)
        if campo is None and not g.antes:
            campo = next((x for x in op.salidas if x.nombre == c), None)
        if campo is None or campo.tipo != "u32":
            raise ErrorEsquema(archivo, f"{clave}.hook",
                               f"{g.nombre} necesita el campo u32 «{c}» de {op.nombre_completo}"
                               + (" entre sus entradas" if g.antes else ""))
    return g


def _crudo(t, nombre):
    """The TOML table of the parameter `nombre` of export `t`."""
    return next(q for q in t.get("params", []) if q.get("name") == nombre)


def estados_de_export(exp):
    """Neutral statuses declared by the operations that the dispatch of `exp` calls."""
    ops = [exp.op] + [e.op for e in exp.especiales]
    todos = []
    for op in ops:
        if not op.neutra:
            continue
        for e in op.estados():
            if e not in todos:
                todos.append(e)
    return todos


def _verificar_traduccion(exp, archivo, por_omision):
    """Completeness (D-128): every declared status except INTERNAL has an APIRET."""
    clave = f"export[{exp.ordinal}].status_map"
    estados = estados_de_export(exp)
    for e in exp.status_map:
        if e not in estados:
            raise ErrorEsquema(archivo, clave, f"«{e}» no es un estado que pueda recibir {exp.op.nombre_completo}")
    for e in estados:
        if e == "INTERNAL":
            continue
        if e not in exp.status_map and e not in por_omision:
            raise ErrorEsquema(archivo, clave, f"falta la traducción de «{e}» ({exp.op.nombre_completo})")


def apirets_de_export(exp, por_omision):
    """Names of the APIRETs that the dispatch of `exp` can return (Spec S12, R5)."""
    res = set()
    for op in [exp.op] + [e.op for e in exp.especiales]:
        if isinstance(op, (AccionLocal, AccionMonitor)):
            continue
        if op.neutra:
            res.update(exp.status_map.get(e, por_omision.get(e)) for e in op.estados() if e != "INTERNAL")
        else:
            res.update(op.estados())
    if exp.on_bad_pointer == "error":
        res.add(exp.bad_pointer_error or "ERROR_INVALID_ADDRESS")
    for p in exp.params:
        if p.tabla and p.tabla.otro not in (None, INTERNO):
            res.add(p.tabla.otro)
        if p.range_error not in (None, INTERNO):
            res.add(p.range_error)
        res.update(p.errores_conv.values())
        if (p.tipo == "ptr" and p.to is not None and p.conversion is None and exp.op.suma is None
                and p.recorte is None and exp.op.campo_in(p.to).tipo == "bytes"):
            res.add("ERROR_INVALID_PARAMETER")   # size above the field or the window
        if p.struct is not None and p.struct.longitud is not None and p.struct.longitud.error is not None:
            res.add(p.struct.longitud.error)     # Spec H6, R7 (E2): rule minimum
    return res


def _verificar_en_error(exp, archivo, por_omision, valores_error):
    """on_error (Spec S12, R5; precision of D-128): only on a 4-byte output of a
    core/ operation with reply, whose other outputs never set an APIRET after
    being written; every listed APIRET is reachable from this export. In an
    operation with a window output, only on the output that carries its count
    (precision of D-128 of 24 December 2026): the other outputs are written
    chunk by chunk. A new status there needs the same check as 95 of DosRead:
    no chunk was copied when it comes (D-296, 2)."""
    for p in exp.params:
        if p.en_error is None:
            continue
        clave = f"export[{exp.ordinal}].params[{p.nombre}].on_error"
        if p.tipo != "ptr" or p.dir != "out" or p.size != 4 or p.desde is None:
            raise ErrorEsquema(archivo, clave, "on_error va en un ptr de salida de 4 bytes con from")
        if not exp.op.neutra or not exp.op.reply:
            raise ErrorEsquema(archivo, clave, "on_error solo se admite en una operación de core/ con respuesta")
        for q in exp.params:
            otro = (q.tabla.otro if q.desde is not None and q.values else None) or q.range_error
            if otro not in (None, INTERNO):
                raise ErrorEsquema(archivo, clave, f"«{q.nombre}» da un APIRET después de escribirse")
            if q.desde is not None and exp.op.campo_out(q.desde).window \
                    and exp.op.campo_out(q.desde).cuenta != p.desde:
                raise ErrorEsquema(archivo, clave, f"«{q.nombre}» se escribe por trozos de la ventana")
        alcanzables = apirets_de_export(exp, por_omision)
        p.en_error.nombres = []
        for v in p.en_error.status:
            nombres = sorted(n for n in alcanzables if valores_error.get(n) == v)
            if not nombres:
                raise ErrorEsquema(archivo, f"{clave}.status", f"{v} no es un APIRET que pueda dar {exp.nombre}")
            p.en_error.nombres.append(nombres[0])


def _verificar_convencion(exp, convencion, archivo):
    """Spec H6b, R6 (D-274): a pascal16 map has only remote entries whose
    parameters are u16 and ptr16, and its frame size is that of the signature
    (4 per ptr16 and 2 per u16, D-274, A); a 32-bit map has neither type."""
    clave = f"export[{exp.ordinal}]"
    con16 = [p.nombre for p in exp.params if p.ancho16]
    if convencion == "system":
        if con16:
            raise ErrorEsquema(archivo, f"{clave}.params[{con16[0]}].type", "u16 y ptr16 solo van en un mapa pascal16")
        return
    if exp.clase != "remote":
        raise ErrorEsquema(archivo, f"{clave}.kind", "un mapa pascal16 solo tiene entradas remote")
    for p in exp.params:
        if not p.ancho16:
            raise ErrorEsquema(archivo, f"{clave}.params[{p.nombre}].type", "un mapa pascal16 solo usa u16 y ptr16")
        if p.en_error is not None:
            raise ErrorEsquema(archivo, f"{clave}.params[{p.nombre}].on_error", "on_error no se admite en pascal16")
    if exp.especiales:
        raise ErrorEsquema(archivo, f"{clave}.special", "special no se admite en pascal16")
    exp.marco = sum(p.ancho16 for p in exp.params)


def _cargar_mapa(dirs_api, ops, nombres_error, nombres_estado, por_omision, servidores, valores_error):
    """Reads the map of DLLs of the directories `dirs_api` (test images add their own)."""
    dlls = []
    por_nombre, por_id = {}, {}
    rutas = [r for d in dirs_api for r in sorted(Path(d).glob("*.toml"))]
    for ruta in rutas:
        if ruta.name == ARCHIVO_ERRORES:
            continue
        archivo = str(ruta)
        doc = _leer_toml(ruta, archivo)
        _claves(doc, archivo, "(raíz)", ("dll",), ("export", "struct", "constant"))
        d = doc["dll"]
        _claves(d, archivo, "dll", ("name", "id"), ("convention",))
        nombre = _texto(d["name"], archivo, "dll.name", RE_DLL)
        ident = _entero(d["id"], archivo, "dll.id", 1, 0xFFFF)
        convencion = _opcion(d.get("convention", "system"), archivo, "dll.convention", CONVENCIONES)
        if nombre in por_nombre:
            raise ErrorEsquema(archivo, "dll.name", f"nombre «{nombre}» duplicado (ya en {por_nombre[nombre]})")
        if ident in por_id:
            raise ErrorEsquema(archivo, "dll.id", f"id {ident} duplicado (ya en {por_id[ident]})")
        por_nombre[nombre] = por_id[ident] = archivo

        dll = Dll(nombre, ident, [], archivo, convencion, _cargar_constantes_mapa(doc.get("constant", []), archivo))
        constantes = {n: v for n, v, _ in dll.constantes}
        # Spec H6, R7 (E1): the structures of a map file are its own.
        structs = {}
        for st in _lista(doc.get("struct", []), archivo, "struct"):
            st = _cargar_struct(st, archivo, nombres_error)
            if st.nombre in structs:
                raise ErrorEsquema(archivo, f"struct[{st.nombre}].name", f"struct «{st.nombre}» duplicada")
            structs[st.nombre] = st
        usadas = set()
        ordinales, nombres = set(), set()
        for t in _lista(doc.get("export", []), archivo, "export"):
            exp = _cargar_export(t, archivo, ops, nombres_error, nombres_estado, servidores, structs, constantes)
            usadas.update(p.struct.nombre for p in exp.params if p.struct is not None)
            if exp.ordinal in ordinales:
                raise ErrorEsquema(archivo, f"export[{exp.ordinal}].ordinal", f"ordinal {exp.ordinal} duplicado")
            if exp.nombre in nombres:
                raise ErrorEsquema(archivo, f"export[{exp.ordinal}].name", f"nombre «{exp.nombre}» duplicado")
            _verificar_convencion(exp, convencion, archivo)
            if exp.envoltorio is not None and (nombre, exp.ordinal) not in ENVOLTORIOS:
                raise ErrorEsquema(archivo, f"export[{exp.ordinal}].wrapper",
                                   f"solo {', '.join(f'{d}.{o}' for d, o in sorted(ENVOLTORIOS))} admite un envoltorio "
                                   "(Spec H7b, R1, decisión de implementación 1)")
            if exp.despachada and not isinstance(exp.op, AccionMonitor):
                _verificar_traduccion(exp, archivo, por_omision)
                _verificar_en_error(exp, archivo, por_omision, valores_error)
            ordinales.add(exp.ordinal)
            nombres.add(exp.nombre)
            dll.exports.append(exp)
        for nombre_st in sorted(set(structs) - usadas):
            raise ErrorEsquema(archivo, f"struct[{nombre_st}]", "struct sin uso")
        dll.exports.sort(key=lambda e: e.ordinal)
        dlls.append(dll)
    return dlls


# --- Servers (amendment S3, E1 and E2) ------------------------------------------

# Spec S12, R2: bytes of file data of the files server; from one block to
# 64 MB (the server keeps them in its own memory, D-140).
RANGO_FILES_SPACE = (4096, 1 << 26)
# Spec H7, R4 (D-295, 5): bytes of the pipe buffers, from one 512-byte block to
# 16 MB, and the number of pipes.
RANGO_PIPES_SPACE = (512, 1 << 24)
RANGO_PIPES_MAX = (1, 1024)
# Spec H10, H10a (precision of D-343): bytes of the static reserve of module
# bytes of the personality, from one page to 64 MB.
RANGO_OS2_MODULE_SPACE = (4096, 1 << 26)

# Keys of [limits], all of them required (D-245, 8), and their ranges (E2).
LIMITES = ("max_tasks", "max_threads", "task_untyped_bits", "load_window_bits", "max_handles", "max_procs",
           "os2_max_procs", "os2_timer_interval", "os2_max_sems", "window_bits", "window_threshold", "files_space",
           "pipes_space", "pipes_max", "os2_module_space")
RANGO_MAX_TASKS = (2, 256)
RANGO_MAX_THREADS = (2, 16)
RANGO_UNTYPED_BITS = (16, 28)
RANGO_ID_SERVIDOR = (1, 15)
RANGO_PRIORIDAD = (1, 254)
RANGO_POOL = (1, 90)
# Amendment S5 (D-82, D-83). The CNode of a server has at least the 2^12 slots
# of E4; the load window fits in one PD (1 GB) of the personality.
CNODE_BITS = 12  # E4; default of cnode_bits
RANGO_CNODE_BITS = (CNODE_BITS, 20)
RANGO_LOAD_WINDOW_BITS = (16, 30)
SLOT_BITS = 5  # seL4_SlotBits on x86_64: 32 bytes per slot
# Amendment S8 (D-124): handle indices per process.
RANGO_MAX_HANDLES = (3, 65536)
# Spec S9 (D-199, D-200): bank of deferred replies (DEFERRED region of the
# CSpace) and exit order. Spec SM, R2 (D-217): mutex semaphores per OS/2 process.
RANGO_OS2_MAX_SEMS = (1, 4096)   # the HMTX holds index + 1 in 16 bits
DEFERRED_MAX = 1024
IOPORT_MAX = 4  # Spec ST: I/O port ranges per server (slot 5 and IOPORT_EXTRA)
RANGO_EXIT_ORDER = (0, 255)  # Spec ST: time has 0 (absence is None, not 0)
# ST amendment E1 (D-215): interval of the OS/2 tick in tenths of ms, the
# only source of QSV_TIMER_INTERVAL and of the period of the tick grid; its
# value is limits.os2_timer_interval.
RANGO_OS2_TIMER_INTERVAL = (1, 10000)
# Spec S10, R4 (D-211): budgets of [memory_policy], with their unit (the key of
# the absolute form), and the initial values of experimentation.
PRESUPUESTO_SIN_TOPE = (1 << 64) - 1
PRESUPUESTOS = {"critical_reserve": "bytes", "space_quota": "bytes", "critical_slots": "slots"}
POLITICA_POR_OMISION = {
    "critical_reserve": Presupuesto(12, 0, PRESUPUESTO_SIN_TOPE),
    "space_quota": Presupuesto(25, 0, PRESUPUESTO_SIN_TOPE),
    "critical_slots": Presupuesto(12, 0, PRESUPUESTO_SIN_TOPE),
}
RANGO_PRESUPUESTO_BYTES = (0x1000, 1 << 40)
RANGO_PRESUPUESTO_SLOTS = (1, 1 << 32)


def _clientes(valor, archivo, clave):
    lista = _lista(valor, archivo, clave)
    vistos = []
    for c in lista:
        _opcion(c, archivo, clave, tuple(CLIENTES))
        if c in vistos:
            raise ErrorEsquema(archivo, clave, f"«{c}» repetido")
        vistos.append(c)
    return vistos


def _ioports(valor, archivo, clave):
    rangos = _lista(valor, archivo, clave)
    # E4: the first range in slot 5, the others in the IOPORT_EXTRA region (Spec ST).
    if not 1 <= len(rangos) <= IOPORT_MAX:
        raise ErrorEsquema(archivo, clave, f"se admiten de 1 a {IOPORT_MAX} rangos (una ranura por rango en E4)")
    salida = []
    for r in rangos:
        if not isinstance(r, list) or len(r) != 2:
            raise ErrorEsquema(archivo, clave, "cada rango es [primero, último]")
        primero = _entero(r[0], archivo, clave, 0, 0xFFFF)
        ultimo = _entero(r[1], archivo, clave, 0, 0xFFFF)
        if primero > ultimo:
            raise ErrorEsquema(archivo, clave, f"rango {primero:#x}..{ultimo:#x} invertido")
        if any(primero <= u and p <= ultimo for p, u in salida):
            raise ErrorEsquema(archivo, clave, f"rango {primero:#x}..{ultimo:#x} solapado con otro")
        salida.append((primero, ultimo))
    return salida


# Spec H8, R3: the physical range of device memory of a server ends below 2^52
# (the physical address width that seL4 accepts on x86_64 and the larger of
# the other targets); a frame is 4 KB.
DEVMEM_PAGINA = 0x1000
DEVMEM_LIMITE = 1 << 52


def _request_stacks(valor, archivo, clave):
    """request_stacks = { count, kb } (Spec SR, R1; D-358): the stacks of the
    requests of a server, that the root task maps from PILAS_PETICION, one at
    the end of each PILA_PETICION_PASO; the rest of the step stays unmapped."""
    _claves(valor, archivo, clave, ("count", "kb"))
    n = _entero(valor["count"], archivo, f"{clave}.count", 1, PILAS_PETICION_MAX)
    kb = _entero(valor["kb"], archivo, f"{clave}.kb", 4, PILA_PETICION_PASO // 2 // 1024)
    if kb % 4 != 0:
        raise ErrorEsquema(archivo, f"{clave}.kb", "se esperan páginas completas de 4 KB")
    return n, kb * 1024


def _device_memory(valor, archivo, clave):
    """device_memory = [[first, last]] (Spec H8, R3): one physical range of
    device memory, page aligned, that the root task maps in the server at
    KAL42_DEVMEM_BASE. Only one range per server."""
    rangos = _lista(valor, archivo, clave)
    if len(rangos) != 1:
        raise ErrorEsquema(archivo, clave, "se admite un solo rango [primero, último]")
    r = rangos[0]
    if not isinstance(r, list) or len(r) != 2:
        raise ErrorEsquema(archivo, clave, "cada rango es [primero, último]")
    primero = _entero(r[0], archivo, clave, 0, DEVMEM_LIMITE - 1)
    ultimo = _entero(r[1], archivo, clave, 0, DEVMEM_LIMITE - 1)
    if primero > ultimo:
        raise ErrorEsquema(archivo, clave, f"rango {primero:#x}..{ultimo:#x} invertido")
    if primero % DEVMEM_PAGINA != 0 or (ultimo + 1) % DEVMEM_PAGINA != 0:
        raise ErrorEsquema(archivo, clave, f"rango {primero:#x}..{ultimo:#x} no alineado a páginas de 4 KB")
    return (primero, ultimo)


def _irq(valor, archivo, clave):
    """irq = { ioapic = n, pin = n } (Spec ST; the name was reserved by D-64)."""
    if not isinstance(valor, dict):
        raise ErrorEsquema(archivo, clave, "se esperaba una tabla { ioapic, pin }")
    _claves(valor, archivo, clave, ("ioapic", "pin"))
    return (_entero(valor["ioapic"], archivo, f"{clave}.ioapic", 0, 0xFF),
            _entero(valor["pin"], archivo, f"{clave}.pin", 0, 0xFF))


def _drives(valor, archivo, clave):
    """Spec H10, H10b: the map of letters, {"C" = "ram", ...}; C: mapped, at most MAX_DRIVES."""
    if not isinstance(valor, dict) or not valor:
        raise ErrorEsquema(archivo, clave, "se espera una tabla no vacía de letra = volumen")
    if len(valor) > MAX_DRIVES:
        raise ErrorEsquema(archivo, clave, f"a lo más {MAX_DRIVES} letras (OS2PATH_MAPPED_MAX)")
    for letra, vol in valor.items():
        if not RE_DRIVE.match(letra):
            raise ErrorEsquema(archivo, f"{clave}.{letra}", "se espera una letra mayúscula, de A a Z")
        _texto(vol, archivo, f"{clave}.{letra}", RE_VOLUME)
    if "C" not in valor:
        raise ErrorEsquema(archivo, clave, "falta C: (un proceso sin padre empieza en C:\\, D-339, 4)")
    return dict(sorted(valor.items()))


def _cadenas(valor, archivo, clave, maximo):
    """Non-empty printable ASCII strings (startup and startup_env, Spec S6b)."""
    lista = _lista(valor, archivo, clave)
    if maximo is not None and len(lista) > maximo:
        raise ErrorEsquema(archivo, clave, f"más de {maximo} entradas")
    for i, c in enumerate(lista):
        _texto(c, archivo, f"{clave}[{i}]")
        if any(not 0x20 <= ord(ch) < 0x7F for ch in c):
            raise ErrorEsquema(archivo, f"{clave}[{i}]", "solo se admiten caracteres ASCII imprimibles")
    return list(lista)


def _implements(valor, archivo, clave):
    vistos = []
    for p in _lista(valor, archivo, clave):
        _texto(p, archivo, clave, RE_NOMBRE_IDL)
        if p in vistos:
            raise ErrorEsquema(archivo, clave, f"«{p}» repetido")
        vistos.append(p)
    return vistos


def _presupuesto(valor, archivo, clave, unidad):
    """Spec S10, R4 (D-211): { percent = p }, { <unidad> = n } or { percent =
    p, min = a, max = b }; bytes are whole pages."""
    if not isinstance(valor, dict):
        raise ErrorEsquema(archivo, clave, "se esperaba una tabla")
    formas = ({"percent"}, {unidad}, {"percent", "min", "max"})
    if set(valor) not in formas:
        raise ErrorEsquema(archivo, clave, f"se esperaba {{ percent }}, {{ {unidad} }} o {{ percent, min, max }}")
    rango = RANGO_PRESUPUESTO_BYTES if unidad == "bytes" else RANGO_PRESUPUESTO_SLOTS

    def absoluto(k):
        n = _entero(valor[k], archivo, f"{clave}.{k}", *rango)
        if unidad == "bytes" and n % 0x1000 != 0:
            raise ErrorEsquema(archivo, f"{clave}.{k}", f"{n} no es múltiplo de 4096 (páginas enteras)")
        return n

    if unidad in valor:
        n = absoluto(unidad)
        return Presupuesto(0, n, n)
    p = _entero(valor["percent"], archivo, f"{clave}.percent", 1, 100)
    if "min" not in valor:
        return Presupuesto(p, 0, PRESUPUESTO_SIN_TOPE)
    a, b = absoluto("min"), absoluto("max")
    if a > b:
        raise ErrorEsquema(archivo, f"{clave}.min", f"min {a} mayor que max {b}")
    return Presupuesto(p, a, b)


def _politica(valor, archivo):
    """[memory_policy] (Spec S10, R4; D-211); every budget is optional."""
    _claves(valor, archivo, "memory_policy", (), tuple(PRESUPUESTOS))
    politica = dict(POLITICA_POR_OMISION)
    for k, unidad in PRESUPUESTOS.items():
        if k in valor:
            politica[k] = _presupuesto(valor[k], archivo, f"memory_policy.{k}", unidad)
    return politica


def _limites(doc, archivo, ruta_limites):
    """[limits] of the file or, when it has none, of `ruta_limites` (D-245, 8):
    the test images take every limit from idl/servers.toml. Returns the table
    and the file it comes from."""
    if "limits" in doc:
        return doc["limits"], archivo
    if ruta_limites is None or Path(ruta_limites).resolve() == Path(archivo).resolve():
        raise ErrorEsquema(archivo, "(raíz).limits", "falta la clave obligatoria")
    ruta_limites = Path(ruta_limites)
    archivo_limites = str(ruta_limites)
    if not ruta_limites.is_file():
        raise ErrorEsquema(archivo_limites, "-", "no existe")
    otro = _leer_toml(ruta_limites, archivo_limites)
    if "limits" not in otro:
        raise ErrorEsquema(archivo_limites, "(raíz).limits", "falta la clave obligatoria")
    return otro["limits"], archivo_limites


def _cargar_servidores(ruta, ruta_limites=None):
    ruta = Path(ruta)
    archivo = str(ruta)
    if not ruta.is_file():
        raise ErrorEsquema(archivo, "-", "no existe")
    doc = _leer_toml(ruta, archivo)
    _claves(doc, archivo, "(raíz)", ("root", "server"), ("limits", "boot_task", "memory_policy"))

    r = doc["root"]
    _claves(r, archivo, "root", ("id", "clients"))
    root = Servidor(
        SERVIDOR_ROOT,
        _entero(r["id"], archivo, "root.id", *RANGO_ID_SERVIDOR),
        _clientes(r["clients"], archivo, "root.clients"),
    )

    lim, al = _limites(doc, archivo, ruta_limites)
    _claves(lim, al, "limits", LIMITES)
    max_tasks = _entero(lim["max_tasks"], al, "limits.max_tasks", *RANGO_MAX_TASKS)
    max_threads = _entero(lim["max_threads"], al, "limits.max_threads", *RANGO_MAX_THREADS)
    bits = _entero(lim["task_untyped_bits"], al, "limits.task_untyped_bits", *RANGO_UNTYPED_BITS)
    ventana = _entero(lim["load_window_bits"], al, "limits.load_window_bits", *RANGO_LOAD_WINDOW_BITS)
    max_handles = _entero(lim["max_handles"], al, "limits.max_handles", *RANGO_MAX_HANDLES)
    # Spec S9 (D-199): at most max_tasks - 1 processes (PID 0 is not used).
    max_procs = _entero(lim["max_procs"], al, "limits.max_procs", 1, max_tasks - 1)
    os2_max_procs = _entero(lim["os2_max_procs"], al, "limits.os2_max_procs", 1, max_procs)
    intervalo = _entero(lim["os2_timer_interval"], al, "limits.os2_timer_interval", *RANGO_OS2_TIMER_INTERVAL)
    os2_max_sems = _entero(lim["os2_max_sems"], al, "limits.os2_max_sems", *RANGO_OS2_MAX_SEMS)
    window_bits = _entero(lim["window_bits"], al, "limits.window_bits", *RANGO_VENTANA_BITS)
    window_threshold = _entero(lim["window_threshold"], al, "limits.window_threshold", 0, MAX_BYTES)
    files_space = _entero(lim["files_space"], al, "limits.files_space", *RANGO_FILES_SPACE)
    pipes_space = _entero(lim["pipes_space"], al, "limits.pipes_space", *RANGO_PIPES_SPACE)
    pipes_max = _entero(lim["pipes_max"], al, "limits.pipes_max", *RANGO_PIPES_MAX)
    os2_module_space = _entero(lim["os2_module_space"], al, "limits.os2_module_space", *RANGO_OS2_MODULE_SPACE)

    servidores = []
    por_nombre, por_id, por_orden = {}, {}, {}
    con_pool = con_personalidad = None
    for i, t in enumerate(_lista(doc["server"], archivo, "server")):
        _claves(t, archivo, f"server[{i}]", ("name", "id", "elf", "boot_order", "priority", "clients"),
                ("untyped_pool_percent", "ioports", "irq", "device_memory", "personality", "bootfs", "cnode_bits", "untyped_bits",
                 "implements", "startup", "startup_env", "calls", "exit_order", "deferred_slots", "startup_mode", "window", "defers",
                 "libpath", "drives", "request_stacks"))
        nombre = _texto(t["name"], archivo, f"server[{i}].name", RE_NOMBRE_IDL)
        clave = f"server[{nombre}]"
        if nombre in por_nombre or nombre in (SERVIDOR_ROOT, SERVIDOR_PERSONALIDAD):
            raise ErrorEsquema(archivo, f"{clave}.name", f"nombre «{nombre}» duplicado o reservado")
        ident = _entero(t["id"], archivo, f"{clave}.id", *RANGO_ID_SERVIDOR)
        if ident == root.id:
            raise ErrorEsquema(archivo, f"{clave}.id", f"id {ident} es el de root")
        if ident in por_id:
            raise ErrorEsquema(archivo, f"{clave}.id", f"id {ident} duplicado (ya en server[{por_id[ident]}])")
        orden = _entero(t["boot_order"], archivo, f"{clave}.boot_order", 1, 0xFFFF)
        if orden in por_orden:
            raise ErrorEsquema(
                archivo, f"{clave}.boot_order", f"boot_order {orden} duplicado (ya en server[{por_orden[orden]}])"
            )
        s = Servidor(
            nombre,
            ident,
            _clientes(t["clients"], archivo, f"{clave}.clients"),
            elf=_texto(t["elf"], archivo, f"{clave}.elf"),
            boot_order=orden,
            prioridad=_entero(t["priority"], archivo, f"{clave}.priority", *RANGO_PRIORIDAD),
        )
        if "untyped_pool_percent" in t:
            s.pool_percent = _entero(t["untyped_pool_percent"], archivo, f"{clave}.untyped_pool_percent", *RANGO_POOL)
            if con_pool is not None:
                raise ErrorEsquema(
                    archivo, f"{clave}.untyped_pool_percent", f"untyped_pool_percent ya está en server[{con_pool}]"
                )
            con_pool = nombre
        if "ioports" in t:
            s.ioports = _ioports(t["ioports"], archivo, f"{clave}.ioports")
        if "irq" in t:
            s.irq = _irq(t["irq"], archivo, f"{clave}.irq")
        if "device_memory" in t:
            s.device_memory = _device_memory(t["device_memory"], archivo, f"{clave}.device_memory")
        if "personality" in t:
            s.personality = _bool(t["personality"], archivo, f"{clave}.personality")
            if s.personality:
                if con_personalidad is not None:
                    raise ErrorEsquema(
                        archivo, f"{clave}.personality", f"personality ya está en server[{con_personalidad}]"
                    )
                con_personalidad = nombre
        if "bootfs" in t:
            s.bootfs = _bool(t["bootfs"], archivo, f"{clave}.bootfs")
        if "implements" in t:
            s.implements = _implements(t["implements"], archivo, f"{clave}.implements")
        for k in ("startup", "startup_env", "libpath"):
            if k not in t:
                continue
            if not s.personality:
                raise ErrorEsquema(archivo, f"{clave}.{k}", f"{k} solo se admite en el servidor con personality")
            maximo = {"startup": MAX_STARTUP, "libpath": MAX_LIBPATH}.get(k)
            setattr(s, k, _cadenas(t[k], archivo, f"{clave}.{k}", maximo))
        # Spec H10, H10a (D-343, 7): the root of a drive; since H10b, also «.» (D-344, 6).
        for i, c in enumerate(s.libpath):
            if not RE_LIBPATH.match(c):
                raise ErrorEsquema(archivo, f"{clave}.libpath[{i}]", "se espera la raíz de una unidad, «X:\\», o «.»")
        if "drives" in t:
            if not s.personality:
                raise ErrorEsquema(archivo, f"{clave}.drives", "drives solo se admite en el servidor con personality")
            s.drives = _drives(t["drives"], archivo, f"{clave}.drives")
        # Spec S9 (D-198, D-200, D-201); calls is checked once every server is known.
        if "calls" in t:
            s.calls = _nombres(t["calls"], archivo, f"{clave}.calls")
        if "exit_order" in t:
            s.exit_order = _entero(t["exit_order"], archivo, f"{clave}.exit_order", *RANGO_EXIT_ORDER)
        if (s.exit_order is not None) != (PROTOCOLO_CICLO in s.implements):
            raise ErrorEsquema(archivo, f"{clave}.exit_order",
                               f"exit_order va si y solo si el servidor implementa {PROTOCOLO_CICLO} (D-198)")
        if "deferred_slots" in t:
            if s.personality:
                raise ErrorEsquema(archivo, f"{clave}.deferred_slots",
                                   "el banco de la personalidad lo calcula stubgen: os2_max_procs × "
                                   "(max_threads − 1) (D-209)")
            s.deferred_slots = _entero(t["deferred_slots"], archivo, f"{clave}.deferred_slots", 0, DEFERRED_MAX)
        if "window" in t:
            s.window = _bool(t["window"], archivo, f"{clave}.window")
        # Spec H7, R4 (D-296, 2): checked against the IDL in _verificar_diferibles.
        if "defers" in t:
            s.defers = _nombres_op(t["defers"], archivo, f"{clave}.defers")
        if "startup_mode" in t:
            if not s.personality:
                raise ErrorEsquema(archivo, f"{clave}.startup_mode",
                                   "startup_mode solo se admite en el servidor con personality")
            s.startup_mode = _opcion(t["startup_mode"], archivo, f"{clave}.startup_mode", MODOS_STARTUP)
        if "request_stacks" in t:
            s.request_stacks = _request_stacks(t["request_stacks"], archivo, f"{clave}.request_stacks")
        s.cnode_bits = _entero(t.get("cnode_bits", CNODE_BITS), archivo, f"{clave}.cnode_bits", *RANGO_CNODE_BITS)
        s.untyped_bits = _entero(t.get("untyped_bits", bits), archivo, f"{clave}.untyped_bits", *RANGO_UNTYPED_BITS)
        if s.cnode_bits + SLOT_BITS >= s.untyped_bits:
            raise ErrorEsquema(
                archivo, f"{clave}.cnode_bits",
                f"un CNode de 2^{s.cnode_bits} ranuras no cabe en un Untyped de 2^{s.untyped_bits} bytes",
            )
        por_nombre[nombre] = por_id[ident] = por_orden[orden] = nombre
        servidores.append(s)

    for n in range(1, len(servidores) + 1):
        if n not in por_orden:
            raise ErrorEsquema(archivo, "server.boot_order", f"falta boot_order {n} (sin huecos desde 1)")
    servidores.sort(key=lambda s: s.boot_order)
    _verificar_calls(servidores, root, archivo)
    ordenes = {}
    for s in servidores:
        if s.exit_order is None:
            continue
        if s.exit_order in ordenes:
            raise ErrorEsquema(archivo, f"server[{s.nombre}].exit_order",
                               f"exit_order {s.exit_order} duplicado (ya en server[{ordenes[s.exit_order]}])")
        ordenes[s.exit_order] = s.nombre
    _verificar_capacidad_time(servidores, max_tasks, max_threads, archivo)
    _banco_personalidad(servidores, os2_max_procs, max_threads, archivo)

    boot_tasks, nombres_bt = [], set()
    for i, t in enumerate(_lista(doc.get("boot_task", []), archivo, "boot_task")):
        _claves(t, archivo, f"boot_task[{i}]", ("name", "elf", "priority"))
        nombre = _texto(t["name"], archivo, f"boot_task[{i}].name", RE_NOMBRE_IDL)
        clave = f"boot_task[{nombre}]"
        if nombre in nombres_bt:
            raise ErrorEsquema(archivo, f"{clave}.name", f"nombre «{nombre}» duplicado")
        nombres_bt.add(nombre)
        boot_tasks.append(
            BootTask(
                nombre,
                _texto(t["elf"], archivo, f"{clave}.elf"),
                _entero(t["priority"], archivo, f"{clave}.priority", *RANGO_PRIORIDAD),
            )
        )

    srv = Servidores(root, servidores, boot_tasks, max_tasks, max_threads, bits, archivo, ventana, max_handles,
                     max_procs, os2_max_procs, intervalo, _politica(doc.get("memory_policy", {}), archivo),
                     os2_max_sems, window_bits, window_threshold, files_space, pipes_space, pipes_max, os2_module_space)
    _verificar_cspace(srv)
    _verificar_ventanas(srv)
    return srv


def rangos_ventanas(srv):
    """Spec S11 (D-221, D-222): (name, first address, end) of the transfer windows of a task and of a server."""
    tarea = VENTANA_TAREA + srv.max_threads * VENTANA_PASO
    servidor = VENTANA_SERVIDOR + srv.max_tasks * srv.max_threads * VENTANA_PASO
    return [("ventanas de la tarea", VENTANA_TAREA, tarea), ("ventanas del servidor", VENTANA_SERVIDOR, servidor)]


def _verificar_ventanas(srv):
    """The windows do not overlap the other regions of a VSpace (Spec S11)."""
    for nombre, ini, fin in rangos_ventanas(srv):
        for otra, a, b in REGIONES_OCUPADAS:
            if ini < b and a < fin:
                raise ErrorEsquema(srv.archivo, "limits", f"las {nombre} se solapan con la región {otra}")


def hilos_posibles(servidores, max_tasks, max_threads):
    """Threads that may wait at once: every thread of every process and the one of every server (Spec ST)."""
    return (max_tasks - 1) * max_threads + len(servidores)


def banco_personalidad(os2_max_procs, max_threads):
    """Bank of deferred replies of the personality (Spec S10, R8; D-209): one
    DosWaitThread per thread of every OS/2 process."""
    return os2_max_procs * (max_threads - 1)


def _banco_personalidad(servidores, os2_max_procs, max_threads, archivo):
    """Spec S10, R8 (D-209): deferred_slots of the personality, computed and checked against DEFERRED."""
    pers = next((s for s in servidores if s.personality), None)
    if pers is None:
        return
    n = banco_personalidad(os2_max_procs, max_threads)
    if n > DEFERRED_MAX:
        raise ErrorEsquema(archivo, f"server[{pers.nombre}]",
                           f"el banco de la personalidad, os2_max_procs × (max_threads − 1) = {n}, no cabe en "
                           f"la región DEFERRED de {DEFERRED_MAX} ranuras (D-209)")
    pers.deferred_slots = n


def _verificar_capacidad_time(servidores, max_tasks, max_threads, archivo):
    """Spec ST: the queue and the bank of time hold one wait per possible
    thread, so QUOTA_EXCEEDED cannot happen (DosSleep maps it to 8 as a
    documented deviation)."""
    time = next((s for s in servidores if s.nombre == SERVIDOR_TIME), None)
    if time is None:
        return
    total = hilos_posibles(servidores, max_tasks, max_threads)
    if time.deferred_slots < total:
        raise ErrorEsquema(archivo, f"server[{SERVIDOR_TIME}].deferred_slots",
                           f"{time.deferred_slots} ranuras para {total} hilos posibles "
                           f"((max_tasks − 1) × max_threads + {len(servidores)} servidores)")


def _verificar_calls(servidores, root, archivo):
    """calls names existing servers (or root), and the call graph has no cycle (D-201)."""
    nombres = {s.nombre for s in servidores} | {root.nombre}
    grafo = {s.nombre: s.calls for s in servidores}
    for s in servidores:
        for n in s.calls:
            if n == s.nombre:
                raise ErrorEsquema(archivo, f"server[{s.nombre}].calls", "un servidor no se llama a sí mismo")
            if n not in nombres:
                raise ErrorEsquema(archivo, f"server[{s.nombre}].calls", f"«{n}» no es un servidor")
    # Depth-first search; the first back edge found closes a cycle.
    estado = {}

    def visitar(n, camino):
        estado[n] = "abierto"
        for m in grafo.get(n, []):
            if estado.get(m) == "abierto":
                ciclo = camino[camino.index(m):] + [m]
                raise ErrorEsquema(archivo, f"server[{n}].calls",
                                   f"ciclo en el grafo de llamadas: {' → '.join(ciclo)} (D-201)")
            if m not in estado:
                visitar(m, camino + [m])
        estado[n] = "cerrado"

    for s in servidores:
        if s.nombre not in estado:
            visitar(s.nombre, [s.nombre])


def _alcanzables(srv, desde):
    """Servers reachable from `desde` through calls (without itself)."""
    grafo = {s.nombre: s.calls for s in srv.servidores}
    vistos, pila = set(), list(grafo.get(desde, []))
    while pila:
        n = pila.pop()
        if n not in vistos:
            vistos.add(n)
            pila.extend(grafo.get(n, []))
    return vistos


def _verificar_s9(servicios, srv):
    """Callers, deferred replies and proclife against servers.toml (Spec S9)."""
    pers = srv.personalidad()
    por_nombre = {s.nombre: s for s in srv.todos()}
    for svc in servicios:
        if svc.callers is not None:
            _resolver_callers(svc.callers, svc, srv, por_nombre, pers, svc.archivo, "service.callers")
        for op in svc.operaciones:
            clave = f"op[{op.nombre}]"
            if op.callers is not None:
                _resolver_callers(op.callers, svc, srv, por_nombre, pers, svc.archivo, f"{clave}.callers")
            else:
                op.callers = svc.callers
            if op.callers is not None and op.reply and "ACCESS_DENIED" not in op.errores:
                raise ErrorEsquema(svc.archivo, f"{clave}.errors",
                                   "una operación con callers declara ACCESS_DENIED (D-201)")
            if op.deferred:
                for n in svc.servidores():
                    if por_nombre[n].deferred_slots == 0:
                        raise ErrorEsquema(svc.archivo, f"{clave}.deferred",
                                           f"el servidor «{n}» no tiene deferred_slots (D-200)")
    ciclo = next((s for s in servicios if s.protocolo and s.nombre == PROTOCOLO_CICLO), None)
    if ciclo is not None:
        debajo = _alcanzables(srv, SERVIDOR_PROC) if srv.proc() is not None else set()
        for n in ciclo.implementadores:
            if n not in debajo:
                raise ErrorEsquema(srv.archivo, f"server[{n}].implements",
                                   f"implementa {PROTOCOLO_CICLO} sin estar por debajo de {SERVIDOR_PROC} (D-198)")


def _verificar_s11(servicios, srv):
    """Spec S11 (D-223): every server with window implements xfer and proclife, memory is the last in proclife,
    and every server of an operation with window has window."""
    for svc in servicios:
        if any(op.ventana is not None for op in svc.operaciones):
            for n in svc.servidores():
                if not srv.por_nombre(n).window:
                    raise ErrorEsquema(svc.archivo, "service", f"el servidor «{n}» no tiene window (D-222)")
    for s in srv.con_ventana():
        if s.personality and _personalidad_exenta(servicios, s):
            continue   # Spec H7, R2 (D-292, 1): exempt from D-223 (2) to (4)
        for p in (PROTOCOLO_XFER, PROTOCOLO_CICLO):
            if p not in s.implements:
                raise ErrorEsquema(srv.archivo, f"server[{s.nombre}].implements",
                                   f"un servidor con window implementa {p} (D-223)")
    mem = next((s for s in srv.servidores if s.nombre == SERVIDOR_MEMORIA), None)
    if mem is not None and mem.exit_order is not None:
        ultimo = max(s.exit_order for s in srv.servidores if s.exit_order is not None)
        if mem.exit_order != ultimo:
            raise ErrorEsquema(srv.archivo, f"server[{SERVIDOR_MEMORIA}].exit_order",
                               "memoria es la última en proclife (D-223)")


def _verificar_diferibles(servicios, srv):
    """Spec H7, R4 (D-296, 2): every operation of defers belongs to a protocol of
    PROTOCOLOS_DIFERIBLES that the server implements and has a reply, and the
    server has a bank of deferred replies (D-200). The server meets D-223 in
    full: with window it already implements xfer and proclife (_verificar_s11)."""
    ops = {f"{svc.nombre}.{op.nombre}": (svc, op) for svc in servicios for op in svc.operaciones}
    for s in srv.servidores:
        clave = f"server[{s.nombre}].defers"
        for n in s.defers:
            if n not in ops:
                raise ErrorEsquema(srv.archivo, clave, f"«{n}» no es una operación de la IDL")
            svc, op = ops[n]
            if not svc.protocolo or svc.nombre not in PROTOCOLOS_DIFERIBLES:
                raise ErrorEsquema(srv.archivo, clave, f"«{n}»: solo se difieren operaciones de "
                                   f"{', '.join(PROTOCOLOS_DIFERIBLES)} (D-296, 2)")
            if svc.nombre not in s.implements:
                raise ErrorEsquema(srv.archivo, clave, f"«{n}»: el servidor no implementa {svc.nombre}")
            if not op.reply:
                raise ErrorEsquema(srv.archivo, clave, f"«{n}» no tiene respuesta")
        if s.defers and s.deferred_slots == 0:
            raise ErrorEsquema(srv.archivo, clave, f"el servidor «{s.nombre}» no tiene deferred_slots (D-200)")


def difiere(op, servidor):
    """Spec S9 and Spec H7, R4: the server defers op, by the IDL (deferred) or by
    its defers in servers.toml (D-296, 2)."""
    return op.deferred or f"{op.servicio.nombre}.{op.nombre}" in servidor.defers


def _personalidad_exenta(servicios, pers):
    """Spec H7, R2 (D-292, 1): the personality with window is exempt from
    D-223 (2) to (4) only while its only operation with a window is
    OP_VENTANA_OS2. A personality that is a window server of another
    operation, or that has none, is not exempt."""
    con = [op.nombre_completo for svc in servicios if pers.nombre in svc.servidores()
           for op in svc.operaciones if op.ventana is not None]
    return con == [OP_VENTANA_OS2]


def _resolver_callers(nombres, svc, srv, por_nombre, pers, archivo, clave):
    """Checks a callers list: existing servers that call the server of the service."""
    for n in nombres:
        if n == SERVIDOR_PERSONALIDAD:
            if pers is None:
                raise ErrorEsquema(archivo, clave, "ningún servidor tiene personality")
            llamador = pers
        elif n in por_nombre:
            llamador = por_nombre[n]
        else:
            raise ErrorEsquema(archivo, clave, f"«{n}» no es un servidor")
        for destino in svc.servidores():
            if destino not in llamador.calls:
                raise ErrorEsquema(archivo, clave, f"«{llamador.nombre}» no tiene a «{destino}» en calls (D-201)")


def callers_servidores(op, srv):
    """Names of the servers allowed by the callers of `op` (Spec S9), sorted by id."""
    nombres = set()
    for n in op.callers or []:
        nombres.add(srv.personalidad().nombre if n == SERVIDOR_PERSONALIDAD else n)
    return sorted(nombres, key=lambda n: srv.por_nombre(n).id)


def clientes_alarma(srv, servicios):
    """Names of the servers that may call time.alarm (SM, R1; D-218), sorted by id."""
    for svc in servicios:
        if svc.nombre == SERVIDOR_TIME:
            for op in svc.operaciones:
                if op.nombre == OP_ALARMA and op.callers is not None:
                    return callers_servidores(op, srv)
    return []


def clientes_ruptura(srv, servicios):
    """Names of the servers that may call text.break_subscribe (Spec H10, H10d; D-348), sorted by id."""
    for svc in servicios:
        if svc.nombre == SERVICIO_TEXT:
            for op in svc.operaciones:
                if op.nombre == OP_RUPTURA and op.callers is not None:
                    return callers_servidores(op, srv)
    return []


# CSpace layout (E4): CNode of 2^CNODE_BITS slots (at least; amendment S5).
POOL_MAX = 1024


def regiones_cspace(srv):
    """E4 slot regions as (name, first, last), with the limits of `srv`."""
    t, p = srv.max_threads, srv.max_tasks
    return [
        ("CNODE", 1, 1),
        ("VSPACE", 2, 2),
        ("BOOT", 3, 3),
        ("ENDPOINT", 4, 4),
        ("IOPORT", 5, 5),
        ("PERSONALITY_VSPACE", 6, 6),  # memory only (amendment S5, D-82)
        ("IRQ", 7, 7),  # servers with irq: IRQ handler (Spec ST)
        ("FAULT", 8, 8 + t - 1),
        ("IOPORT_EXTRA", 24, 24 + IOPORT_MAX - 2),  # ranges 2 and later of ioports (Spec ST)
        ("SERVER", 64, 64 + (t - 1) * 16 + 15),
        ("NOTIFY", 512, 512 + t - 1),
        ("VCPU", 512 + t, 512 + 2 * t - 1),  # OS/2 tasks only (D-95, amendment S4)
        # proc only: notification of every owner server, by id (Spec S9, D-197)
        ("NOTIFY_OWNER", 544, 544 + 15),
        # time only: notification of every alarm client server, by id (SM, R1; D-218)
        ("NOTIFY_ALARM", 560, 560 + 15),
        # memory only: VSpace of every server with window = true, by id (Spec S11, D-222)
        ("WINDOW_VSPACE", 576, 576 + 15),
        # console only: notification of every break client server, by id (Spec H10, H10d; D-348)
        ("NOTIFY_BREAK", 592, 592 + 15),
        ("PROC", 1024, 1024 + p * 2 - 1),
        ("POOL", 2048, 2048 + POOL_MAX - 1),  # memory only
        ("DEFERRED", 3072, 3072 + DEFERRED_MAX - 1),  # bank of deferred replies (Spec S9, D-200)
    ]


def _verificar_cspace(srv):
    """Checks that no E4 region overlaps another or exceeds the CNode."""
    regiones = sorted(regiones_cspace(srv), key=lambda r: r[1])
    for (n1, _, u1), (n2, p2, _) in zip(regiones, regiones[1:]):
        if p2 <= u1:
            raise ErrorEsquema(srv.archivo, "limits", f"las regiones {n1} y {n2} del CSpace se solapan")
    nombre, _, ultima = regiones[-1]
    if ultima >= 1 << CNODE_BITS:
        raise ErrorEsquema(srv.archivo, "limits", f"la región {nombre} del CSpace no cabe en {1 << CNODE_BITS} ranuras")


# --- Errors and default translation -------------------------------------------------


def _cargar_errores(dir_api, nombres_estado):
    ruta = Path(dir_api) / ARCHIVO_ERRORES
    archivo = str(ruta)
    if not ruta.is_file():
        raise ErrorEsquema(archivo, "-", "no existe")
    doc = _leer_toml(ruta, archivo)
    _claves(doc, archivo, "(raíz)", (), ("error", "status_map"))
    errores, nombres = [], set()
    for i, t in enumerate(_lista(doc.get("error", []), archivo, "error")):
        _claves(t, archivo, f"error[{i}]", ("name",), ("value", "source"))
        nombre = _texto(t["name"], archivo, f"error[{i}].name", RE_IDENT)
        clave = f"error[{nombre}]"
        if "source" not in t:
            raise ErrorEsquema(archivo, f"{clave}.source", "entrada sin source")
        if "value" not in t:
            raise ErrorEsquema(archivo, f"{clave}.value", "falta la clave obligatoria")
        if nombre in nombres:
            raise ErrorEsquema(archivo, f"{clave}.name", f"nombre «{nombre}» duplicado")
        nombres.add(nombre)
        errores.append(
            Error(
                nombre,
                _entero(t["value"], archivo, f"{clave}.value", 0, U32_MAX),
                _texto(t["source"], archivo, f"{clave}.source"),
            )
        )
    for usado in ERRORES_USADOS:
        if usado not in nombres:
            raise ErrorEsquema(archivo, "error", f"falta «{usado}», que usa el código generado")

    traducciones, vistos = [], set()
    for i, t in enumerate(_lista(doc.get("status_map", []), archivo, "status_map")):
        _claves(t, archivo, f"status_map[{i}]", ("status", "apiret"), ("source",))
        estado = _opcion(t["status"], archivo, f"status_map[{i}].status", nombres_estado)
        clave = f"status_map[{estado}]"
        if "source" not in t:
            raise ErrorEsquema(archivo, f"{clave}.source", "entrada sin source")
        if estado in ("OK", "INTERNAL"):
            raise ErrorEsquema(archivo, f"{clave}.status", f"{estado} no se traduce a APIRET (D-128)")
        if estado in vistos:
            raise ErrorEsquema(archivo, f"{clave}.status", f"«{estado}» repetido")
        vistos.add(estado)
        apiret = _opcion(t["apiret"], archivo, f"{clave}.apiret", tuple(sorted(nombres)))
        traducciones.append(Traduccion(estado, apiret, _texto(t["source"], archivo, f"{clave}.source")))
    return errores, traducciones


def cargar(dirs_idl, dirs_api, archivo_servidores=None):
    """Loads and validates the inputs; returns a `Modelo`.

    `dirs_idl` is a directory or a list of directories that are combined (E6);
    `core/` and `os2/` are read from each (D-130). `dirs_api` likewise, the
    first one with errors.toml. Without `archivo_servidores` the `servers.toml`
    of the first directory is used; a servers file without [limits] takes
    them from that one (D-245, 8).
    """
    if isinstance(dirs_idl, (str, Path)):
        dirs_idl = [dirs_idl]
    if isinstance(dirs_api, (str, Path)):
        dirs_api = [dirs_api]
    if archivo_servidores is None:
        archivo_servidores = Path(dirs_idl[0]) / ARCHIVO_SERVIDORES
    # A servers file without [limits] takes them from the first directory (D-245, 8).
    servidores = _cargar_servidores(archivo_servidores, Path(dirs_idl[0]) / ARCHIVO_SERVIDORES)
    rutas_estados, rutas_servicios = _rutas_idl(dirs_idl)
    estados = _cargar_estados(rutas_estados)
    nombres_estado = tuple(e.nombre for e in estados)
    errores, traducciones = _cargar_errores(dirs_api[0], nombres_estado)
    nombres_error = tuple(sorted(e.nombre for e in errores))
    servicios = _cargar_idl(dirs_idl, servidores, nombres_estado, nombres_error, rutas_servicios)
    _verificar_s9(servicios, servidores)
    _verificar_s11(servicios, servidores)
    _verificar_diferibles(servicios, servidores)
    ops = {op.nombre_completo: op for s in servicios for op in s.operaciones}
    por_omision = {t.estado: t.apiret for t in traducciones}
    dlls = _cargar_mapa(dirs_api, ops, nombres_error, nombres_estado, por_omision, servidores,
                        {e.nombre: e.valor for e in errores})
    return Modelo(servicios, dlls, errores, servidores, estados, traducciones)
