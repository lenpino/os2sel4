"""Carga y validación de las entradas de stubgen (Spec S2, R1 y enmienda S3).

Lee los servidores (`idl/servers.toml`, D-57), la IDL de servicios internos
(`idl/*.toml`, D-30), el mapa de la API OS/2 (`api/<dll>.toml`) y los errores
(`api/errors.toml`). Ante la primera entrada inválida lanza `ErrorEsquema` con
el mensaje `archivo:clave: motivo`.
"""

import re
import tomllib
from dataclasses import dataclass, field
from pathlib import Path

# Tipos de llamador (D-55, enmienda S3 E3): nombre en servers.toml y valor de
# GEN_KIND_*. El tipo 4 (fallo) no es un cliente válido.
CLIENTES = {"os2": 1, "native": 2, "server": 3}
SERVIDOR_ROOT = "root"
ARCHIVO_SERVIDORES = "servers.toml"
TIPOS_IDL = ("u32", "i32", "bytes")
TIPOS_PARAM = ("u32", "i32", "addr", "ptr")
DIRECCIONES = ("in", "out", "inout")
CLASES = ("remote", "local", "const")
ACCIONES = ("error", "exception")

# Errores que emite el código generado (sección "Validación generada").
ERRORES_USADOS = ("ERROR_INVALID_FUNCTION", "ERROR_INVALID_PARAMETER", "ERROR_INVALID_ADDRESS")

# Límites del mensaje de transporte (D-52): palabras de 32 bits y segmentos.
MAX_PALABRAS = 8
MAX_SEGMENTOS = 2

U32_MAX = 0xFFFFFFFF
RE_NOMBRE_IDL = re.compile(r"[a-z][a-z0-9_]*\Z")
RE_IDENT = re.compile(r"[A-Za-z_][A-Za-z0-9_]*\Z")
RE_DLL = re.compile(r"[A-Z][A-Z0-9_]*\Z")
ARCHIVO_ERRORES = "errors.toml"


class ErrorEsquema(Exception):
    """Entrada inválida; el texto es `archivo:clave: motivo`."""

    def __init__(self, archivo, clave, motivo):
        super().__init__(f"{archivo}:{clave}: {motivo}")


@dataclass
class Campo:
    """Entrada `in` u `out` de una operación de la IDL."""

    nombre: str
    tipo: str
    max: int | None = None


@dataclass
class Operacion:
    nombre: str
    id: int
    reply: bool
    suma: str | None  # campo `out` que suma la fragmentación, o None
    entradas: list[Campo]
    salidas: list[Campo]
    servicio: "Servicio" = field(repr=False, default=None)

    @property
    def etiqueta(self):
        """Etiqueta del mensaje: (id_servicio << 8) | id_op."""
        return (self.servicio.id << 8) | self.id

    @property
    def nombre_completo(self):
        return f"{self.servicio.nombre}.{self.nombre}"

    def campo_in(self, nombre):
        return next((c for c in self.entradas if c.nombre == nombre), None)

    def campo_out(self, nombre):
        return next((c for c in self.salidas if c.nombre == nombre), None)


@dataclass
class Servicio:
    nombre: str
    id: int
    servidor: str
    operaciones: list[Operacion]
    archivo: str


@dataclass
class Parametro:
    """Parámetro de una API del mapa, en el orden de la pila."""

    nombre: str
    tipo: str
    dir: str | None = None
    size: int | str | None = None  # entero fijo o nombre de un parámetro u32
    to: str | None = None
    desde: str | None = None  # clave `from` del TOML


@dataclass
class Export:
    ordinal: int
    nombre: str
    clase: str
    source: str
    op: Operacion | None = None
    on_bad_pointer: str | None = None
    params: list[Parametro] = field(default_factory=list)
    impl: str | None = None
    valor: int | None = None


@dataclass
class Dll:
    nombre: str
    id: int
    exports: list[Export]
    archivo: str


@dataclass
class Error:
    nombre: str
    valor: int
    source: str


@dataclass
class Servidor:
    """Servidor de `servers.toml` (D-57). La root task es el de nombre «root»."""

    nombre: str
    id: int
    clientes: list[str]
    elf: str | None = None
    boot_order: int | None = None
    prioridad: int | None = None
    pool_percent: int | None = None
    ioports: list[tuple[int, int]] = field(default_factory=list)
    personality: bool = False
    bootfs: bool = False
    cnode_bits: int = 12        # enmienda S5: radix del CNode del servidor
    untyped_bits: int | None = None  # enmienda S5: Untyped propio del servidor


@dataclass
class BootTask:
    nombre: str
    elf: str
    prioridad: int


@dataclass
class Servidores:
    root: Servidor
    servidores: list[Servidor]  # ordenados por boot_order
    boot_tasks: list[BootTask]
    max_tasks: int
    max_threads: int
    task_untyped_bits: int
    archivo: str
    load_window_bits: int = 28  # enmienda S5: ventana de carga (D-82)

    def todos(self):
        """Servidores y root task, ordenados por id."""
        return sorted(self.servidores + [self.root], key=lambda s: s.id)

    def por_nombre(self, nombre):
        return next((s for s in self.todos() if s.nombre == nombre), None)

    def personalidad(self):
        """Servidor con `personality`, o None."""
        return next((s for s in self.servidores if s.personality), None)


@dataclass
class Modelo:
    servicios: list[Servicio]
    dlls: list[Dll]
    errores: list[Error]
    servidores: Servidores = None


# --- Utilidades de validación ----------------------------------------------


def _leer_toml(ruta, archivo):
    try:
        with open(ruta, "rb") as f:
            return tomllib.load(f)
    except tomllib.TOMLDecodeError as e:
        raise ErrorEsquema(archivo, "-", f"TOML inválido: {e}") from None


def _claves(tabla, archivo, clave, obligatorias, opcionales=()):
    """Comprueba que `tabla` sea una tabla con las claves permitidas."""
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


# --- IDL --------------------------------------------------------------------


def _cargar_campo(t, archivo, clave):
    _claves(t, archivo, clave, ("name", "type"), ("max",))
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
    return Campo(nombre, tipo, maximo)


def _cargar_operacion(t, archivo, clave):
    _claves(t, archivo, clave, ("name", "id", "reply"), ("fragment", "in", "out"))
    nombre = _texto(t["name"], archivo, f"{clave}.name", RE_NOMBRE_IDL)
    clave = f"op[{nombre}]"
    ident = _entero(t["id"], archivo, f"{clave}.id", 1, 255)
    reply = t["reply"]
    if not isinstance(reply, bool):
        raise ErrorEsquema(archivo, f"{clave}.reply", "se esperaba true o false")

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
    palabras_in = sum(c.tipo != "bytes" for c in entradas)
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
        _claves(t["fragment"], archivo, f"{clave}.fragment", ("sum",))
        suma = _texto(t["fragment"]["sum"], archivo, f"{clave}.fragment.sum")
        destino = next((c for c in salidas if c.nombre == suma), None)
        if destino is None or destino.tipo != "u32":
            raise ErrorEsquema(archivo, f"{clave}.fragment.sum", f"«{suma}» no es una salida u32")
        if sum(c.tipo == "bytes" for c in entradas) != 1:
            raise ErrorEsquema(
                archivo, f"{clave}.fragment", "una operación fragmentable lleva exactamente un bytes de entrada"
            )
        if any(c.tipo == "bytes" for c in salidas):
            raise ErrorEsquema(archivo, f"{clave}.fragment", "una operación fragmentable no lleva bytes de salida")
    return Operacion(nombre, ident, reply, suma, entradas, salidas)


def _cargar_idl(dirs_idl, servidores):
    servicios = []
    por_nombre, por_id = {}, {}
    nombres_srv = tuple(s.nombre for s in servidores.todos())
    rutas = [r for d in dirs_idl for r in sorted(Path(d).glob("*.toml")) if r.name != ARCHIVO_SERVIDORES]
    for ruta in rutas:
        archivo = str(ruta)
        doc = _leer_toml(ruta, archivo)
        _claves(doc, archivo, "(raíz)", ("service",), ("op",))
        s = doc["service"]
        _claves(s, archivo, "service", ("name", "id", "server"))
        nombre = _texto(s["name"], archivo, "service.name", RE_NOMBRE_IDL)
        ident = _entero(s["id"], archivo, "service.id", 1, 255)
        servidor = _opcion(s["server"], archivo, "service.server", nombres_srv)
        if nombre in por_nombre:
            raise ErrorEsquema(archivo, "service.name", f"nombre «{nombre}» duplicado (ya en {por_nombre[nombre]})")
        if ident in por_id:
            raise ErrorEsquema(archivo, "service.id", f"id {ident} duplicado (ya en {por_id[ident]})")
        por_nombre[nombre] = por_id[ident] = archivo

        servicio = Servicio(nombre, ident, servidor, [], archivo)
        nombres_op, ids_op = set(), set()
        for i, t in enumerate(_lista(doc.get("op", []), archivo, "op")):
            op = _cargar_operacion(t, archivo, f"op[{i}]")
            if op.nombre in nombres_op:
                raise ErrorEsquema(archivo, f"op[{op.nombre}].name", f"nombre «{op.nombre}» duplicado")
            if op.id in ids_op:
                raise ErrorEsquema(archivo, f"op[{op.nombre}].id", f"id {op.id} duplicado")
            nombres_op.add(op.nombre)
            ids_op.add(op.id)
            op.servicio = servicio
            servicio.operaciones.append(op)
        servicios.append(servicio)
    return servicios


# --- Mapa ---------------------------------------------------------------------


def _tipo_enlazado(p):
    """Tipo de la IDL al que debe enlazarse el parámetro `p`."""
    if p.tipo in ("u32", "addr"):
        return "u32"
    if p.tipo == "i32":
        return "i32"
    return "u32" if p.size == 4 else "bytes"


def _cargar_param(t, archivo, clave, local):
    _claves(t, archivo, clave, ("name", "type"), ("dir", "size", "to", "from"))
    nombre = _texto(t["name"], archivo, f"{clave}.name", RE_IDENT)
    clave = f"{clave.rsplit('[', 1)[0]}[{nombre}]"
    tipo = _opcion(t["type"], archivo, f"{clave}.type", TIPOS_PARAM)
    p = Parametro(nombre, tipo)
    if tipo == "ptr":
        if "dir" not in t:
            raise ErrorEsquema(archivo, f"{clave}.dir", "ptr sin dir")
        if "size" not in t:
            raise ErrorEsquema(archivo, f"{clave}.size", "ptr sin size")
        p.dir = _opcion(t["dir"], archivo, f"{clave}.dir", DIRECCIONES)
        if isinstance(t["size"], str):
            p.size = _texto(t["size"], archivo, f"{clave}.size", RE_IDENT)
        else:
            p.size = _entero(t["size"], archivo, f"{clave}.size", 1, U32_MAX)
    else:
        for k in ("dir", "size"):
            if k in t:
                raise ErrorEsquema(archivo, f"{clave}.{k}", f"{k} solo se admite en ptr")
    for k in ("to", "from"):
        if k in t:
            if local:
                raise ErrorEsquema(archivo, f"{clave}.{k}", f"una API local no lleva {k}")
            setattr(p, "to" if k == "to" else "desde", _texto(t[k], archivo, f"{clave}.{k}", RE_NOMBRE_IDL))
    return p, clave


def _enlazar(exp, op, claves, archivo, clave):
    """Valida `to`/`from` de una API remota contra su operación."""
    enlaces_in, enlaces_out = {}, {}
    for p in exp.params:
        cp = claves[p.nombre]
        esperado = _tipo_enlazado(p)
        lee = p.tipo != "ptr" or p.dir in ("in", "inout")
        escribe = p.tipo == "ptr" and p.dir in ("out", "inout")
        if p.to is not None:
            if not lee:
                raise ErrorEsquema(archivo, f"{cp}.to", "un ptr de salida no lleva to")
            campo = op.campo_in(p.to)
            if campo is None:
                raise ErrorEsquema(archivo, f"{cp}.to", f"«{p.to}» no existe en {op.nombre_completo}.in")
            if campo.tipo != esperado:
                raise ErrorEsquema(
                    archivo, f"{cp}.to", f"«{p.to}» es {campo.tipo} y el parámetro requiere {esperado}"
                )
            if p.to in enlaces_in:
                raise ErrorEsquema(archivo, f"{cp}.to", f"«{p.to}» ya está enlazado con {enlaces_in[p.to]}")
            enlaces_in[p.to] = p.nombre
        elif p.tipo == "ptr" and lee:
            raise ErrorEsquema(archivo, f"{cp}.to", "un ptr de entrada necesita to")
        if p.desde is not None:
            if not escribe:
                raise ErrorEsquema(archivo, f"{cp}.from", "from solo se admite en un ptr de salida")
            campo = op.campo_out(p.desde)
            if campo is None:
                raise ErrorEsquema(archivo, f"{cp}.from", f"«{p.desde}» no existe en {op.nombre_completo}.out")
            if campo.tipo != esperado:
                raise ErrorEsquema(
                    archivo, f"{cp}.from", f"«{p.desde}» es {campo.tipo} y el parámetro requiere {esperado}"
                )
            if p.desde in enlaces_out:
                raise ErrorEsquema(
                    archivo, f"{cp}.from", f"«{p.desde}» ya está enlazado con {enlaces_out[p.desde]}"
                )
            enlaces_out[p.desde] = p.nombre
        elif escribe:
            raise ErrorEsquema(archivo, f"{cp}.from", "un ptr de salida necesita from")
    for campo in op.entradas:
        if campo.nombre not in enlaces_in:
            raise ErrorEsquema(
                archivo, f"{clave}.params", f"la entrada «{campo.nombre}» de {op.nombre_completo} no está enlazada"
            )


def _cargar_export(t, archivo, ops):
    if not isinstance(t, dict):
        raise ErrorEsquema(archivo, "export", "se esperaba una tabla")
    ordinal = _entero(t.get("ordinal"), archivo, "export.ordinal", 1, 0xFFFF)
    clave = f"export[{ordinal}]"
    if "source" not in t:
        raise ErrorEsquema(archivo, f"{clave}.source", "entrada sin source")
    clase = _opcion(t.get("kind"), archivo, f"{clave}.kind", CLASES)
    comunes = ("ordinal", "name", "kind", "source")
    if clase == "remote":
        _claves(t, archivo, clave, comunes + ("op", "on_bad_pointer"), ("params",))
    elif clase == "local":
        _claves(t, archivo, clave, comunes + ("impl",), ("params",))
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
    if clase == "local":
        exp.impl = _texto(t["impl"], archivo, f"{clave}.impl", RE_IDENT)

    claves = {}
    for i, pt in enumerate(_lista(t.get("params", []), archivo, f"{clave}.params")):
        p, cp = _cargar_param(pt, archivo, f"{clave}.params[{i}]", clase == "local")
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
            if otro.tipo != "u32":
                raise ErrorEsquema(
                    archivo, f"{claves[p.nombre]}.size", f"«{p.size}» es {otro.tipo}, no u32"
                )

    if clase == "remote":
        nombre_op = _texto(t["op"], archivo, f"{clave}.op")
        op = ops.get(nombre_op)
        if op is None:
            raise ErrorEsquema(archivo, f"{clave}.op", f"op «{nombre_op}» no existe")
        exp.op = op
        exp.on_bad_pointer = _opcion(t["on_bad_pointer"], archivo, f"{clave}.on_bad_pointer", ACCIONES)
        _enlazar(exp, op, claves, archivo, clave)
    return exp


def _cargar_mapa(dir_api, ops):
    dlls = []
    por_nombre, por_id = {}, {}
    for ruta in sorted(Path(dir_api).glob("*.toml")):
        if ruta.name == ARCHIVO_ERRORES:
            continue
        archivo = str(ruta)
        doc = _leer_toml(ruta, archivo)
        _claves(doc, archivo, "(raíz)", ("dll",), ("export",))
        d = doc["dll"]
        _claves(d, archivo, "dll", ("name", "id"))
        nombre = _texto(d["name"], archivo, "dll.name", RE_DLL)
        ident = _entero(d["id"], archivo, "dll.id", 1, 0xFFFF)
        if nombre in por_nombre:
            raise ErrorEsquema(archivo, "dll.name", f"nombre «{nombre}» duplicado (ya en {por_nombre[nombre]})")
        if ident in por_id:
            raise ErrorEsquema(archivo, "dll.id", f"id {ident} duplicado (ya en {por_id[ident]})")
        por_nombre[nombre] = por_id[ident] = archivo

        dll = Dll(nombre, ident, [], archivo)
        ordinales, nombres = set(), set()
        for t in _lista(doc.get("export", []), archivo, "export"):
            exp = _cargar_export(t, archivo, ops)
            if exp.ordinal in ordinales:
                raise ErrorEsquema(archivo, f"export[{exp.ordinal}].ordinal", f"ordinal {exp.ordinal} duplicado")
            if exp.nombre in nombres:
                raise ErrorEsquema(archivo, f"export[{exp.ordinal}].name", f"nombre «{exp.nombre}» duplicado")
            ordinales.add(exp.ordinal)
            nombres.add(exp.nombre)
            dll.exports.append(exp)
        dll.exports.sort(key=lambda e: e.ordinal)
        dlls.append(dll)
    return dlls


# --- Servidores (enmienda S3, E1 y E2) -------------------------------------------

# Rangos de los límites (E2).
RANGO_MAX_TASKS = (2, 256)
RANGO_MAX_THREADS = (2, 16)
RANGO_UNTYPED_BITS = (16, 28)
RANGO_ID_SERVIDOR = (1, 15)
RANGO_PRIORIDAD = (1, 254)
RANGO_POOL = (1, 90)
# Enmienda S5 (D-82, D-83). El CNode de un servidor tiene al menos las 2^12
# ranuras de E4; la ventana de carga cabe en un PD (1 GB) de la personalidad.
CNODE_BITS = 12  # E4; por omisión de cnode_bits
RANGO_CNODE_BITS = (CNODE_BITS, 20)
RANGO_LOAD_WINDOW_BITS = (16, 30)
SLOT_BITS = 5  # seL4_SlotBits en x86_64: 32 bytes por ranura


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
    # E4 reserva una sola ranura para la cap de puertos E/S.
    if len(rangos) != 1:
        raise ErrorEsquema(archivo, clave, "se admite exactamente un rango (una ranura en E4)")
    r = rangos[0]
    if not isinstance(r, list) or len(r) != 2:
        raise ErrorEsquema(archivo, clave, "cada rango es [primero, último]")
    primero = _entero(r[0], archivo, clave, 0, 0xFFFF)
    ultimo = _entero(r[1], archivo, clave, 0, 0xFFFF)
    if primero > ultimo:
        raise ErrorEsquema(archivo, clave, f"rango {primero:#x}..{ultimo:#x} invertido")
    return [(primero, ultimo)]


def _bool(valor, archivo, clave):
    if not isinstance(valor, bool):
        raise ErrorEsquema(archivo, clave, "se esperaba true o false")
    return valor


def _cargar_servidores(ruta):
    ruta = Path(ruta)
    archivo = str(ruta)
    if not ruta.is_file():
        raise ErrorEsquema(archivo, "-", "no existe")
    doc = _leer_toml(ruta, archivo)
    _claves(doc, archivo, "(raíz)", ("root", "limits", "server"), ("boot_task",))

    r = doc["root"]
    _claves(r, archivo, "root", ("id", "clients"))
    root = Servidor(
        SERVIDOR_ROOT,
        _entero(r["id"], archivo, "root.id", *RANGO_ID_SERVIDOR),
        _clientes(r["clients"], archivo, "root.clients"),
    )

    lim = doc["limits"]
    _claves(lim, archivo, "limits", ("max_tasks", "max_threads", "task_untyped_bits"), ("load_window_bits",))
    max_tasks = _entero(lim["max_tasks"], archivo, "limits.max_tasks", *RANGO_MAX_TASKS)
    max_threads = _entero(lim["max_threads"], archivo, "limits.max_threads", *RANGO_MAX_THREADS)
    bits = _entero(lim["task_untyped_bits"], archivo, "limits.task_untyped_bits", *RANGO_UNTYPED_BITS)
    ventana = _entero(lim.get("load_window_bits", 28), archivo, "limits.load_window_bits", *RANGO_LOAD_WINDOW_BITS)

    servidores = []
    por_nombre, por_id, por_orden = {}, {}, {}
    con_pool = con_personalidad = None
    for i, t in enumerate(_lista(doc["server"], archivo, "server")):
        _claves(t, archivo, f"server[{i}]", ("name", "id", "elf", "boot_order", "priority", "clients"),
                ("untyped_pool_percent", "ioports", "personality", "bootfs", "cnode_bits", "untyped_bits"))
        nombre = _texto(t["name"], archivo, f"server[{i}].name", RE_NOMBRE_IDL)
        clave = f"server[{nombre}]"
        if nombre in por_nombre or nombre == SERVIDOR_ROOT:
            raise ErrorEsquema(archivo, f"{clave}.name", f"nombre «{nombre}» duplicado")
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

    srv = Servidores(root, servidores, boot_tasks, max_tasks, max_threads, bits, archivo, ventana)
    _verificar_cspace(srv)
    return srv


# Disposición del CSpace (E4): CNode de 2^CNODE_BITS ranuras (al menos; enmienda S5).
POOL_MAX = 1024


def regiones_cspace(srv):
    """Regiones de ranuras de E4 como (nombre, primera, última), con los límites de `srv`."""
    t, p = srv.max_threads, srv.max_tasks
    return [
        ("CNODE", 1, 1),
        ("VSPACE", 2, 2),
        ("BOOT", 3, 3),
        ("ENDPOINT", 4, 4),
        ("IOPORT", 5, 5),
        ("PERSONALITY_VSPACE", 6, 6),  # solo memoria (enmienda S5, D-82)
        ("RESERVED", 7, 7),
        ("FAULT", 8, 8 + t - 1),
        ("SERVER", 64, 64 + (t - 1) * 16 + 15),
        ("NOTIFY", 512, 512 + t - 1),
        ("VCPU", 512 + t, 512 + 2 * t - 1),  # solo tareas OS/2 (D-95, enmienda S4)
        ("PROC", 1024, 1024 + p * 2 - 1),
        ("POOL", 2048, 2048 + POOL_MAX - 1),
    ]


def _verificar_cspace(srv):
    """Comprueba que ninguna región de E4 se solape ni se salga del CNode."""
    regiones = sorted(regiones_cspace(srv), key=lambda r: r[1])
    for (n1, _, u1), (n2, p2, _) in zip(regiones, regiones[1:]):
        if p2 <= u1:
            raise ErrorEsquema(srv.archivo, "limits", f"las regiones {n1} y {n2} del CSpace se solapan")
    nombre, _, ultima = regiones[-1]
    if ultima >= 1 << CNODE_BITS:
        raise ErrorEsquema(srv.archivo, "limits", f"la región {nombre} del CSpace no cabe en {1 << CNODE_BITS} ranuras")


# --- Errores ------------------------------------------------------------------


def _cargar_errores(dir_api):
    ruta = Path(dir_api) / ARCHIVO_ERRORES
    archivo = str(ruta)
    if not ruta.is_file():
        raise ErrorEsquema(archivo, "-", "no existe")
    doc = _leer_toml(ruta, archivo)
    _claves(doc, archivo, "(raíz)", (), ("error",))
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
    return errores


def cargar(dirs_idl, dir_api, archivo_servidores=None):
    """Carga y valida las entradas; devuelve un `Modelo`.

    `dirs_idl` es una carpeta o una lista de carpetas que se combinan (E6). Sin
    `archivo_servidores` se usa `servers.toml` de la primera carpeta.
    """
    if isinstance(dirs_idl, (str, Path)):
        dirs_idl = [dirs_idl]
    if archivo_servidores is None:
        archivo_servidores = Path(dirs_idl[0]) / ARCHIVO_SERVIDORES
    servidores = _cargar_servidores(archivo_servidores)
    servicios = _cargar_idl(dirs_idl, servidores)
    ops = {op.nombre_completo: op for s in servicios for op in s.operaciones}
    errores = _cargar_errores(dir_api)
    dlls = _cargar_mapa(dir_api, ops)
    return Modelo(servicios, dlls, errores, servidores)
