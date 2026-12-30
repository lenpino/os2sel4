"""Generation of the boundary C code (Spec S2, R4 and R5; amendment S8; D-23,
D-24, D-32, D-52, D-122 to D-129).

Produces the types and statuses (`include/os_tipos.h`), the interfaces
(`include/`), the monitor dispatch (`monitor/`), the server demultiplexers
(`servers/`), the client stubs and the routed call (`client/`). Every function
returns a dict {relative path: text}.
"""

from modelo import (CLIENTES, CNODE_BITS, DRIVES_D288, INTERNO, OP_VENTANA_OS2, IOPORT_MAX, AccionLocal, AccionMonitor, MAX_BYTES, MAX_STARTUP, MSG_MAX_MRS, CABECERA_MRS,
                    ORDINAL_PRIVADO_MAX, ORDINAL_PRIVADO_MIN, PILAS_PETICION, PILA_PETICION_PASO, POOL_MAX, SERVIDOR_TIME, VENTANA_PASO, VENTANA_SERVIDOR,
                    VENTANA_TAREA, TIPOS_SEMANTICOS, ancho_escalar, callers_servidores, claves_tipo, clientes_alarma, clientes_ruptura, difiere,
                    regiones_cspace)

CABECERA = "/* Generado por stubgen a partir de idl/, api/ y servers.toml. No editar. */\n"

# Server that tells gen_call_route to use the cache owner (D-123).
RUTA_DUENO = "GEN_ROUTE_OWNER"


def _guarda(nombre):
    return nombre.upper().replace(".", "_").replace("/", "_")


def _h(ruta, cuerpo, incluye=()):
    """Builds a .h with an include guard."""
    g = _guarda(ruta.rsplit("/", 1)[-1])
    lineas = [CABECERA, f"#ifndef {g}", f"#define {g}", ""]
    lineas += [f"#include {i}" for i in incluye]
    if incluye:
        lineas.append("")
    return "\n".join(lineas) + "\n" + cuerpo.rstrip("\n") + f"\n\n#endif /* {g} */\n"


def _servidor_c(servidor):
    return f"GEN_SERVER_{servidor.upper()}"


def _motivo_c(conv, motivo):
    """Constant of a reason of a bytes conversion (Spec S12, R4)."""
    return f"{conv.funcion.upper()}_{motivo}"


def _segmentos(op):
    """Segment index of every bytes field: inputs first, then outputs."""
    campos = [c for c in op.entradas if c.tipo == "bytes"] + [c for c in op.salidas if c.tipo == "bytes"]
    return {c.nombre: i for i, c in enumerate(campos)}


def _palabras_in(op):
    """Request word index of every scalar input."""
    escalares = [c for c in op.entradas if c.tipo != "bytes"]
    return {c.nombre: i for i, c in enumerate(escalares)}


def _palabra_total(op):
    """Spec S12, R1 (D-255, 2): request word of the total length of the call (the
    offset of the chunk is the next one), after the scalar inputs and the
    window word; None without fragment.total."""
    if op.extension is None:
        return None
    return len(_palabras_in(op)) + (1 if op.ventana is not None else 0)


def _palabras_out(op):
    """Reply word index of every scalar output; word 0 is the status."""
    escalares = [c for c in op.salidas if c.tipo != "bytes"]
    return {c.nombre: 1 + i for i, c in enumerate(escalares)}


# --- C types and conversion to message words (D-127) ---------------------------------


def _ctipo(tipo):
    if tipo in TIPOS_SEMANTICOS:
        return f"os_{tipo}_t"
    return {"u32": "uint32_t", "i32": "int32_t", "u64": "uint64_t", "status": "enum os_status"}[tipo]


def _a_palabra(tipo, expr):
    """gen_word_t expression with the value `expr` of IDL type `tipo`."""
    if tipo in TIPOS_SEMANTICOS:
        return f"(gen_word_t)os_{tipo}_v({expr})"
    if tipo == "i32":
        return f"(gen_word_t)(uint32_t){expr}"
    return f"(gen_word_t){expr}"


def _de_palabra(tipo, w):
    """Value of IDL type `tipo` from word `w`."""
    if tipo == "offset":
        return f"os_offset((int64_t){w})"
    if tipo in TIPOS_SEMANTICOS:
        return f"os_{tipo}({w})"
    return {"u32": f"(uint32_t){w}", "i32": f"(int32_t)(uint32_t){w}", "u64": f"(uint64_t){w}",
            "status": f"(enum os_status){w}"}[tipo]


def _fuera(tipo, w):
    """C condition true if word `w` is not a valid value of `tipo`, or None."""
    if tipo in ("u32", "i32"):
        return f"{w} > 0xFFFFFFFFu"
    if tipo == "status":
        return f"{w} > 0x7FFFFFFFu"
    return None


def _estado_c(nombre):
    return f"OS_{nombre}"


def _st(op, nombre):
    """Status constant of `op`: neutral status in core/ and APIRET in os2/."""
    if op.neutra:
        return _estado_c(nombre)
    return {"INVALID_ARGUMENT": "ERROR_INVALID_PARAMETER", "NOT_SUPPORTED": "ERROR_INVALID_FUNCTION",
            "INTERNAL": "ERROR_INVALID_PARAMETER"}[nombre]


def _tipo_ret(op):
    if not op.reply:
        return "void"
    return "enum os_status" if op.neutra else "uint32_t"


def _servicio_impl(m, s):
    """Servers holding the demultiplexer of the service."""
    return s.servidores()


# --- Types and statuses ---------------------------------------------------------------


def tipos(m):
    filas = []
    ancho = max(len(e.nombre) for e in m.estados)
    for e in m.estados:
        filas.append(f"    {_estado_c(e.nombre):<{ancho + 3}} = {e.valor}, /* {e.descripcion} */")
    estados = "\n".join(filas)
    nombres = "\n".join(f'    case {_estado_c(e.nombre)}: return "{e.nombre}";' for e in m.estados)
    sem = []
    for t in TIPOS_SEMANTICOS:
        base = "int64_t" if t == "offset" else "uint64_t"
        sem.append(f"""\
typedef struct {{ {base} v; }} os_{t}_t;

static inline os_{t}_t os_{t}({base} v)
{{
    os_{t}_t r;

    r.v = v;
    return r;
}}

static inline {base} os_{t}_v(os_{t}_t x)
{{
    return x.v;
}}
""")
    cuerpo = f"""\
/*
 * Tipos de la IDL (D-109, D-127) y estados neutros (D-110, D-128). Cada tipo
 * semántico es una estructura de un campo distinta de las demás: el
 * compilador rechaza mezclarlos. Se construyen con os_<tipo>(v) y se leen con
 * os_<tipo>_v(x).
 */

/* Estados de idl/core/status.toml. */
enum os_status {{
{estados}
}};

/* Nombre del estado, para los registros (Spec S6b); "?" si no existe. */
static inline const char *os_status_name(enum os_status s)
{{
    switch (s) {{
{nombres}
    default: return "?";
    }}
}}

{chr(10).join(sem)}
/* handle (D-124): índice en los bits 0-31 y generación en los 32-63. */
static inline os_handle_t os_handle_make(uint32_t index, uint32_t gen)
{{
    return os_handle((uint64_t)gen << 32 | index);
}}

static inline uint32_t os_handle_index(os_handle_t h)
{{
    return (uint32_t)h.v;
}}

static inline uint32_t os_handle_gen(os_handle_t h)
{{
    return (uint32_t)(h.v >> 32);
}}

/* procid (D-132): índice del PID en los bits 0-23 y generación en los 32-63. */
#define OS_PROCID_INDEX_MASK 0xFFFFFFu

static inline os_procid_t os_procid_make(uint32_t index, uint32_t gen)
{{
    return os_procid((uint64_t)gen << 32 | (index & OS_PROCID_INDEX_MASK));
}}

static inline uint32_t os_procid_index(os_procid_t p)
{{
    return (uint32_t)p.v & OS_PROCID_INDEX_MASK;
}}

static inline uint32_t os_procid_gen(os_procid_t p)
{{
    return (uint32_t)(p.v >> 32);
}}
"""
    return {"include/os_tipos.h": _h("os_tipos.h", cuerpo, ("<stdint.h>",))}


# --- Interfaces -------------------------------------------------------------------


def interfaces(m):
    servidores = ",\n".join(f"    {_servidor_c(s.nombre)} = {s.id}" for s in m.servidores.todos())
    tipos_llamador = "\n".join(f"#define GEN_KIND_{n.upper()} {v}" for n, v in CLIENTES.items())
    implementan = "\n".join(
        f"#define GEN_IMPLEMENTS_{p.nombre.upper()} ("
        + (" | ".join(f"(1u << {_servidor_c(n)})" for n in p.implementadores) or "0u") + ")"
        for p in m.protocolos()
    ) or "/* (sin protocolos) */"
    transporte = f"""\
/*
 * Interfaz de transporte (Spec S2, "Interfaces"; enmienda S8; D-24, D-52,
 * D-127). lib/transport-sel4/ la implementa sobre seL4; test/host/ la
 * implementa en falso.
 */

#define GEN_MSG_WORDS 8
#define GEN_MSG_SEGS 2

/*
 * Palabra de mensaje: seL4_Word, de 64 bits en x86-64 y AArch64 (D-127). El
 * transporte de seL4 comprueba que coincidan los tamaños.
 */
typedef uint64_t gen_word_t;

/*
 * Bytes por segmento con el transporte de seL4: ({MSG_MAX_MRS} registros de
 * mensaje menos {CABECERA_MRS} de cabecera) x 8 bytes / 2 segmentos. stubgen
 * rechaza un bytes sin fragment cuyo max lo supere; gen_max_bytes() puede
 * devolver otro valor en el transporte falso de las pruebas.
 */
#define GEN_MAX_BYTES {MAX_BYTES}u

/* Valor de retorno de los demultiplexores. */
#define GEN_DEMUX_NO_REPLY 0
#define GEN_DEMUX_REPLY 1

/* Servidores (servers.toml, D-57); el valor es el id del servidor. */
enum gen_server {{
{servidores}
}};

/* Servidores que implementan cada protocolo (D-125): máscara de bits por id. */
{implementan}

/* Tipo de llamador, bits 56-63 del badge (D-55). */
{tipos_llamador}
#define GEN_KIND_FAULT 4

/* Llamador, según el badge del endpoint (D-13, D-55). */
struct gen_caller {{
    uint32_t kind, pid, tid;
}};

/*
 * Mensaje: etiqueta (id_servicio << 8) | id_op, hasta 8 palabras y hasta 2
 * segmentos de bytes. Los segmentos son los búferes de gen_seg_buf(i). En la
 * petición, seg_len es la longitud de un bytes de entrada o la capacidad de
 * uno de salida; en la respuesta, la longitud real de cada bytes de salida.
 * En la respuesta, w[0] es el estado (neutro en core/, APIRET en os2/) y
 * siguen las salidas escalares; nwords = 0 indica que el transporte no pudo
 * entregar una respuesta válida.
 */
struct gen_msg {{
    uint32_t label;
    uint32_t nwords;
    gen_word_t w[GEN_MSG_WORDS];
    uint32_t nsegs;
    uint8_t *seg[GEN_MSG_SEGS];
    uint32_t seg_len[GEN_MSG_SEGS];
}};

/* Envía la petición y espera la respuesta. */
void gen_call(enum gen_server server, const struct gen_msg *req, struct gen_msg *rep);

/* Envía sin esperar respuesta. */
void gen_send(enum gen_server server, const struct gen_msg *msg);

/* Bytes que caben en cada segmento. */
uint32_t gen_max_bytes(void);

/*
 * Spec S11 (D-101, D-224): ventana de transferencia del hilo cliente nativo, o
 * NULL si no tiene (un servidor). lib/transport-sel4/ la implementa; test/host/,
 * en falso.
 */
uint8_t *gen_client_window(void);

/*
 * Búfer del hilo actual para el segmento i (0 o 1), de gen_max_bytes() bytes.
 * Los dos están disponibles a la vez. El contenido es válido hasta la
 * siguiente gen_call o gen_send del mismo hilo; la respuesta llega en el
 * mismo búfer.
 */
uint8_t *gen_seg_buf(unsigned i);

#ifdef GEN_CHECK_STATUS
/*
 * Pruebas (D-128): el demultiplexor llama a esta función cuando una operación
 * devuelve un estado (core/) o un APIRET (os2/) distinto de 0 que no declara
 * en errors.
 */
void gen_status_undeclared(uint32_t label, uint32_t status);
#endif

/*
 * Respuesta diferida (Spec S9; D-200). Una operación con deferred = true
 * tiene gen_<servicio>_<op>_defer y _reply. La ficha lleva el índice de la
 * ranura del banco y su generación; 0 no es una ficha válida. lib/srvloop/
 * implementa estas funciones sobre seL4; test/host/, en falso.
 */
typedef uint64_t gen_token_t;

/*
 * Guarda al llamador de la petición en curso en una ranura libre del banco
 * del servidor. Devuelve la ficha, o 0 si el banco está lleno (el manejador
 * responde QUOTA_EXCEEDED sin diferir).
 */
gen_token_t gen_defer_save(const struct gen_caller *caller);

/* 1 si el manejador en curso difirió su respuesta (y lo olvida), 0 si no. */
int gen_defer_taken(void);

/*
 * Responde rep al llamador guardado en la ficha y libera la ranura. Una
 * ficha vencida es un error interno que se registra.
 */
void gen_defer_reply(gen_token_t token, const struct gen_msg *rep);

/*
 * Spec ST (precisión de D-200): libera la ranura de la ficha sin responder
 * (borra la cap guardada) y sube su generación. Una ficha vieja o una
 * ranura vacía no tienen efecto: es idempotente.
 */
void gen_defer_drop(gen_token_t token);
"""
    guest = """\
/*
 * Acceso a la memoria del invitado (Spec S2, "Interfaces"; D-18, D-52).
 * Las tres funciones devuelven 0 si el rango está mapeado (y es escribible,
 * si se pide) y distinto de 0 si no.
 */

int gen_guest_read(uint32_t addr, void *buf, uint32_t n);
int gen_guest_write(uint32_t addr, const void *buf, uint32_t n);
int gen_guest_check(uint32_t addr, uint32_t n, int write);
"""
    errores = "/* Códigos de error que usa el código generado (api/errors.toml). */\n\n"
    errores += "\n".join(f"#define {e.nombre} {e.valor}u" for e in m.errores) + "\n"
    ruta = f"""\
/*
 * Enrutamiento por handle (D-123). lib/objclient/ implementa la caché; la
 * llamada enrutada es código generado (client/gen_route.c).
 */

/*
 * Servidor dueño (id de servers.toml) y handle completo del índice, de la
 * caché o de objects.query. Devuelve OS_OK o el estado que impide enrutar.
 */
enum os_status objclient_route(uint32_t index, uint32_t *server, os_handle_t *h);

/* Borra de la caché la entrada del índice. */
void objclient_forget(uint32_t index);

/* gen_call_route con el servidor dueño de la caché. */
#define {RUTA_DUENO} 0u

/*
 * Completa la palabra req->w[word] con el handle del índice y llama a server
 * (o al dueño, con {RUTA_DUENO}). Ante INVALID_HANDLE del servidor borra la
 * entrada, consulta de nuevo y reintenta una sola vez. Si no puede enrutar,
 * deja en rep un estado de una palabra.
 */
void gen_call_route(uint32_t index, unsigned word, uint32_t server, struct gen_msg *req, struct gen_msg *rep);
"""
    ruta_c = f"""\
{CABECERA}#include "gen_route.h"

void gen_call_route(uint32_t index, unsigned word, uint32_t server, struct gen_msg *req, struct gen_msg *rep)
{{
    unsigned intento;

    for (intento = 0; intento < 2; intento++) {{
        uint32_t dueno = 0;
        os_handle_t h;
        enum os_status st = objclient_route(index, &dueno, &h);

        if (st != OS_OK) {{
            rep->label = req->label;
            rep->nwords = 1;
            rep->nsegs = 0;
            rep->w[0] = (gen_word_t)st;
            return;
        }}
        req->w[word] = (gen_word_t)os_handle_v(h);
        gen_call((enum gen_server)(server == {RUTA_DUENO} ? dueno : server), req, rep);
        if (rep->nwords == 0 || rep->w[0] != (gen_word_t)OS_INVALID_HANDLE)
            return;
        objclient_forget(index);
    }}
}}
"""
    return {
        "include/gen_transport.h": _h("gen_transport.h", transporte, ("<stdint.h>", '"os_tipos.h"')),
        "include/gen_guest.h": _h("gen_guest.h", guest, ("<stdint.h>",)),
        "include/gen_errors.h": _h("gen_errors.h", errores),
        "include/gen_route.h": _h("gen_route.h", ruta, ('"gen_transport.h"',)),
        "client/gen_route.c": ruta_c,
    }


# --- Monitor dispatch (R4; amendment S8) ---------------------------------------------


class _Api:
    """Emits the dispatch function of a remote API."""

    def __init__(self, m, dll, exp):
        self.m = m
        self.dll, self.exp, self.op = dll, exp, exp.op
        self.fn = f"api_{dll.nombre.lower()}_{exp.ordinal}"
        self.idx = {p.nombre: i for i, p in enumerate(exp.params)}
        if isinstance(self.op, AccionMonitor):
            # Spec H7b, R1: no message, so neither segments nor words.
            self.segs, self.win, self.wout = {}, 0, 0
        else:
            self.segs = _segmentos(self.op)
            self.win = _palabras_in(self.op)
            self.wout = _palabras_out(self.op)
        self.omision = {t.estado: t.apiret for t in m.traducciones}
        self.l = []

    def arg(self, nombre):
        return f"a[{self.idx[nombre]}]"

    def ptr_ok(self, p, size):
        """Rules 1 to 3 for ptr p and size; a ptr16 also needs size within its
        segment (d_<p>, the bytes to the end, 0 if the descriptor does not allow
        the access; Spec H6b, section 5). A range of size 0 is not validated
        (D-172), even without a descriptor (D-279, 2)."""
        dirp = self.arg(p.nombre)
        if not p.ancho16:
            return f"gen_ptr_ok({dirp}, {size})"
        return f"gen_ptr16_ok({dirp}, {size}, d_{p.nombre})"

    def leer_marco(self):
        """Spec H6b, R6 (D-274): the arguments of a 16-bit entry, read from the
        frame at args in _Pascal order (the first one at the highest address;
        fuentes.md «Orden de los argumentos _Pascal»); every ptr16 is converted
        to a linear address with gen_monitor_ptr16."""
        exp = self.exp
        self.e(f"    if (gen_guest_read(args, m, {exp.marco}u) != 0)")
        self.e(f"        {self.mala('args')}")
        off = exp.marco
        for p in exp.params:
            off -= p.ancho16
            if p.tipo == "ptr":
                escribe = 1 if p.dir in ("out", "inout") else 0
                self.e(f"    /* {p.nombre}: ptr16 at frame + {off} */")
                self.e(f"    f_{p.nombre} = gen_le_get(m + {off}u, 4u);")
                self.e(f"    d_{p.nombre} = gen_monitor_ptr16(f_{p.nombre}, {escribe}, &{self.arg(p.nombre)});")
                self.e(f"    if (d_{p.nombre} == 0)")
                self.e(f"        {self.arg(p.nombre)} = 0;")
            else:
                self.e(f"    {self.arg(p.nombre)} = gen_le_get(m + {off}u, 2u);   /* {p.nombre}: u16 at frame + {off} */")

    def size(self, p):
        if isinstance(p.size, int):
            return f"{p.size}u"
        # Spec H6, R7 (E4): the size is the value of an inout ptr, read first.
        return f"v_{p.size}" if p.size in self.exp.tamanos_ptr else self.arg(p.size)

    def mala(self, direccion, escribe=False, p=None):
        """Statement that applies on_bad_pointer (D-51). Spec H7b, R2: the
        exception also carries whether the dispatch was writing (escribe) and,
        for a ptr16, the 16:16 value of the frame (f_<p>), so that the monitor
        gives the row of D-302 of its cause; 0 for a flat pointer."""
        if self.exp.on_bad_pointer == "error":
            return f"return {self.exp.bad_pointer_error or 'ERROR_INVALID_ADDRESS'};"
        selofs = f"f_{p.nombre}" if p is not None and p.ancho16 else "0u"
        return (f"return gen_raise_exception({self.dll.id}u, {self.exp.ordinal}u, {direccion}, "
                f"{1 if escribe else 0}u, {selofs});")

    def interno(self, estado):
        return f"return gen_internal_error({self.dll.id}u, {self.exp.ordinal}u, (uint32_t)({estado}));"

    def e(self, texto=""):
        self.l.append(texto)

    # Status translation (D-128).

    def traducir(self, op, sangria):
        """Statements that leave in `ret` the APIRET of rep (of `op`) or return.

        Only what the operation declares counts: a malformed reply, an
        undeclared status or APIRET and INTERNAL go to gen_internal_error, in
        core/ and in os2/ (D-92, D-128; R1 amendment).
        """
        s = " " * sangria
        self.e(f"{s}if (rep.nwords == 0)")
        self.e(f"{s}    {self.interno('OS_INTERNAL')}")
        self.e(f"{s}switch (rep.w[0]) {{")
        if op.neutra:
            self.e(f"{s}case OS_OK: ret = 0; break;")
            for estado in op.estados():
                if estado == "INTERNAL":
                    continue
                apiret = self.exp.status_map.get(estado, self.omision.get(estado))
                self.e(f"{s}case {_estado_c(estado)}: ret = {apiret}; break;")
        else:
            casos = " ".join(f"case {e}:" for e in op.estados())
            self.e(f"{s}case 0: {casos}".rstrip())
            self.e(f"{s}    ret = (uint32_t)rep.w[0];")
            self.e(f"{s}    break;")
        self.e(f"{s}default: {self.interno('rep.w[0]')}")
        self.e(f"{s}}}")

    def emitir_especial(self, esp):
        op = esp.op
        self.e(f"    /* special: {esp.param} = 0x{esp.valor:X} -> {op.nombre_completo} (D-129) */")
        self.e(f"    if ({self.arg(esp.param)} == 0x{esp.valor:X}u) {{")
        if isinstance(op, AccionLocal):
            # Spec ST (D-191): local action of the monitor, without IPC.
            self.e(f"        {op.funcion}();")
            self.e("        return 0;")
            self.e("    }")
            return
        self.e(f"        gen_msg_init(&req, 0x{op.etiqueta:04X}u);")
        self.e(f"        gen_call({_servidor_c(op.servicio.servidor)}, &req, &rep);")
        self.traducir(op, 8)
        self.e("        return ret;")
        self.e("    }")

    def entrada(self, c):
        """Emits the conversion of the parameter towards scalar input `c`; returns the expression."""
        if c.nombre in self.exp.fijos:
            # Spec S12, R4 (D-256): the id of a server, not a guest parameter.
            return f"(gen_word_t){_servidor_c(self.exp.fijos[c.nombre])}"
        if c.nombre in self.exp.valores_fijos:
            # Spec H7, R3 (D-294, 3): a [[constant]] of the map, not a guest parameter.
            nombre, valor = self.exp.valores_fijos[c.nombre]
            return f"(gen_word_t)0x{valor:X}u  /* GEN_{self.dll.nombre.upper()}_{nombre} */"
        tambien = next((q for q in self.exp.params if q.tambien == c.nombre), None)
        if tambien is not None:
            # Spec H7, R3 (D-294): the value as the guest gave it (also_to).
            return f"(gen_word_t){self.arg(tambien.nombre)}"
        for q in self.exp.params:
            # Spec SG, R3: a field of a structure that the call reads.
            f = next((x for x in q.struct.campos if x.hacia == c.nombre), None) if q.struct is not None else None
            if f is not None:
                bajo = f"gen_le_get(s_{q.nombre} + {f.offset}u, 4u)"
                return bajo if f.ancho == 4 else (f"({bajo} | (gen_word_t)gen_le_get(s_{q.nombre} + "
                                                  f"{f.offset + 4}u, 4u) << 32)")
        p = next(q for q in self.exp.params if q.to == c.nombre)
        fuente = f"v_{p.nombre}" if p.tipo == "ptr" else self.arg(p.nombre)
        if p.escala is not None:
            # Spec ST: u32 × scale, which always fits in 64 bits (checked by modelo).
            return f"(gen_word_t){fuente} * {p.escala}u"
        if p.conversion is not None and not p.bits:
            # ST amendment E1: computed once by the monitor, before the call.
            self.e(f"    /* {p.nombre}: convert {p.conversion.nombre} (enmienda E1 de ST, D-215) */")
            self.e(f"    if (!{p.conversion.funcion}({fuente}, &w_{c.nombre}))")
            self.e(f"        {self.interno('OS_INTERNAL')}")
            return f"w_{c.nombre}"
        if p.values:
            self.e(f"    /* {p.nombre}: values ({p.values.source}) */")
            self.e(f"    switch ({fuente}) {{")
            for os2, nucleo in p.values.pares:
                self.e(f"    case 0x{os2:X}u: w_{c.nombre} = 0x{nucleo:X}u; break;")
            if p.values.defecto is not None:
                self.e(f"    default: w_{c.nombre} = 0x{p.values.defecto:X}u; break;")
            else:
                self.e(f"    default: return {p.values.otro};")
            self.e("    }")
            return f"w_{c.nombre}"
        if p.bits:
            mascara = 0
            for b, _ in p.bits.pares:
                mascara |= 1 << b
            self.e(f"    /* {p.nombre}: bits ({p.bits.source}) */")
            self.e(f"    if (({fuente} & ~0x{mascara:X}u) != 0)")
            self.e(f"        return {p.bits.otro};")
            self.e(f"    w_{c.nombre} = 0;")
            for b, n in p.bits.pares:
                self.e(f"    if ({fuente} & (1u << {b}))")
                self.e(f"        w_{c.nombre} |= (gen_word_t)1 << {n};")
            if p.conversion is not None:
                # Spec H7, R1 (D-281): the monitor converts what the table left.
                self.e(f"    /* {p.nombre}: convert {p.conversion.nombre} (Spec H7, R1; D-281) */")
                self.e(f"    if (!{p.conversion.funcion}((uint32_t)w_{c.nombre}, &w_{c.nombre}))")
                self.e(f"        {self.interno('OS_INTERNAL')}")
            return f"w_{c.nombre}"
        if c.tipo == "offset":
            return f"(gen_word_t)(int64_t)(int32_t){fuente}"
        if c.tipo == "i32":
            return f"(gen_word_t){fuente}"
        if c.tipo == "handle":
            return "0 /* lo completa gen_call_route */"
        return f"(gen_word_t){fuente}"

    def comprobar(self, p):
        """Spec S12, R4: a values table without `to` only checks the value."""
        self.e(f"    /* {p.nombre}: values, only checked ({p.values.source}) */")
        self.e(f"    switch ({self.arg(p.nombre)}) {{")
        for os2, _ in p.values.pares:
            self.e(f"    case 0x{os2:X}u: break;")
        self.e(f"    default: return {p.values.otro};")
        self.e("    }")

    def convertir_bytes(self, p):
        """Spec S12, R4: the monitor reads the guest memory at p and converts it into
        the bytes input; every reason has its APIRET in the map (D-129)."""
        conv, campo = p.conversion, self.op.campo_in(p.to)
        s = self.segs[p.to]
        dirp = self.arg(p.nombre)
        pref = _motivo_c(conv, "")
        extra = "".join(f"{self.arg(n)}, " for n in p.con or ())
        if conv.a_ventana:
            # Spec H7, R2 (D-290): the hook writes the whole block into the window of the call.
            buf, limite = "GEN_WINDOW_TASK_PTR(ranura)", f"gen_min({campo.max}u, GEN_WINDOW_BYTES)"
            self.e(f"    /* {p.nombre}: convert {conv.nombre} into the window (Spec H7, R2; D-290) */")
        else:
            buf, limite = f"gen_seg_buf({s})", f"gen_min({campo.max}u, gen_max_bytes())"
            self.e(f"    /* {p.nombre}: convert {conv.nombre} (Spec S12, R4) */")
        self.e(f"    motivo = {conv.funcion}({dirp}, {extra}{buf}, {limite}, &len_{p.nombre});")
        self.e("    switch (motivo) {")
        self.e(f"    case {pref}{conv.motivos[0]}:")
        self.e(f"        if (len_{p.nombre} > {limite})")
        self.e(f"            {self.interno('OS_INTERNAL')}")
        self.e("        break;")
        for m in conv.motivos_con_apiret():
            self.e(f"    case {pref}{m}: return {p.errores_conv[m]};")
        self.e(f"    case {pref}{conv.motivos[-1]}: {self.mala(dirp, False, p)}")
        self.e(f"    default: {self.interno('OS_INTERNAL')}")
        self.e("    }")

    def salida(self, p, campo, valor):
        """Emits the write of scalar output `campo` (word `valor`) into ptr `p`."""
        dirp = self.arg(p.nombre)
        self.e(f"    /* {p.nombre} <- {campo.nombre} ({campo.tipo}) */")
        if p.values:
            self.e(f"    switch ({valor}) {{")
            for os2, nucleo in p.values.pares:
                self.e(f"    case 0x{nucleo:X}u: o_{p.nombre} = 0x{os2:X}u; break;")
            if p.values.otro == INTERNO:
                self.e(f"    default: {self.interno('OS_INTERNAL')}")
            else:
                self.e(f"    default: o_{p.nombre} = 0; if (ret == 0) ret = {p.values.otro}; break;")
            self.e("    }")
        elif p.bits:
            self.e(f"    o_{p.nombre} = 0;  /* bits ({p.bits.source}) */")
            for os2, nucleo in p.bits.pares:
                self.e(f"    if (({valor} >> {nucleo}) & 1u)")
                self.e(f"        o_{p.nombre} |= 1u << {os2};")
        elif p.range_error:
            limite = f"0x{p.range_max:X}u" if p.range_max is not None else "0xFFFFFFFFu"
            if campo.tipo == "offset":
                self.e(f"    if ((int64_t){valor} < 0 || (int64_t){valor} > (int64_t){limite}) {{")
            else:
                self.e(f"    if ({valor} > {limite}) {{")
            if p.range_error == INTERNO:
                self.e(f"        {self.interno('OS_INTERNAL')}")
            else:
                self.e(f"        o_{p.nombre} = 0;")
                self.e("        if (ret == 0)")
                self.e(f"            ret = {p.range_error};")
            self.e("    } else {")
            self.e(f"        o_{p.nombre} = (uint32_t){valor};")
            self.e("    }")
        elif campo.tipo == "handle":
            # Spec S12, R4 (D-124): the HFILE is the index; the generation stays in objects.
            self.e(f"    o_{p.nombre} = os_handle_index(os_handle({valor}));")
        else:
            self.e(f"    o_{p.nombre} = (uint32_t){valor};")
        self.e(f"    if (gen_guest_write({dirp}, &o_{p.nombre}, {ancho_escalar(p)}) != 0) {{")
        self.e(f"        gen_log_late_fault({self.dll.id}u, {self.exp.ordinal}u);")
        self.e(f"        {self.mala(dirp, True, p)}")
        self.e("    }")

    def validar_struct(self, p):
        """Spec H6, R7 (E1, E2): before the request, the bytes that the call will
        write (n_<p>) and, with a length, the value of its field (c_<p>)."""
        st, dirp = p.struct, self.arg(p.nombre)
        lon = st.longitud
        self.e(f"    /* {p.nombre}: struct {st.nombre}, {st.size} bytes ({st.source}) */")
        if lon is None:
            self.e(f"    n_{p.nombre} = {st.size}u;")
        else:
            c = st.campo(lon.campo)
            self.e(f"    /* length {lon.campo}, rule {lon.regla} ({lon.source}) */")
            self.e(f"    if (!{self.ptr_ok(p, f'{c.ancho}u')} || gen_guest_read({dirp}, s_{p.nombre}, {c.ancho}u) != 0)")
            self.e(f"        {self.mala(dirp, False, p)}")
            self.e(f"    l_{p.nombre} = gen_le_get(s_{p.nombre}, {c.ancho}u);")
            if lon.regla == "minimum":
                self.e(f"    if (l_{p.nombre} < {st.size}u)")
                self.e(f"        return {lon.error};")
                self.e(f"    n_{p.nombre} = c_{p.nombre} = {st.size}u;")
            else:
                self.e(f"    if (l_{p.nombre} < {c.ancho}u)")
                self.e(f"        n_{p.nombre} = c_{p.nombre} = 0;   /* nothing is written */")
                self.e(f"    else if (l_{p.nombre} == {c.ancho}u) {{")
                self.e(f"        n_{p.nombre} = {c.ancho}u;   /* only the size */")
                self.e(f"        c_{p.nombre} = {st.size}u;")
                self.e(f"    }} else if (l_{p.nombre} > {st.size}u)")
                self.e(f"        n_{p.nombre} = c_{p.nombre} = {lon.over}u;")
                fines = [f for f in reversed(st.fines()) if f > c.ancho]
                for f in fines:
                    self.e(f"    else if (l_{p.nombre} >= {f}u)")
                    self.e(f"        n_{p.nombre} = c_{p.nombre} = {f}u;")
                self.e("    else")
                self.e(f"        n_{p.nombre} = c_{p.nombre} = {c.ancho}u;")
        self.e(f"    if (!{self.ptr_ok(p, f'n_{p.nombre}')})")
        self.e(f"        {self.mala(dirp, p.dir != 'in', p)}")

    def valor_campo(self, p, c):
        """Statements that leave in `v` the value of field `c` of the structure."""
        if c.valor is not None:
            self.e(f"    v = 0x{c.valor:X}u;   /* {c.nombre} */")
            return
        if c.desde is None:
            self.e(f"    v = c_{p.nombre};   /* {c.nombre}: length */")
            return
        palabra = f"rep.w[{self.wout[c.desde]}]"
        if c.values:
            self.e(f"    switch ({palabra}) {{   /* {c.nombre} <- {c.desde} ({c.values.source}) */")
            for os2, nucleo in c.values.pares:
                self.e(f"    case 0x{nucleo:X}u: v = 0x{os2:X}u; break;")
            if c.values.defecto is not None:
                self.e(f"    default: v = 0x{c.values.defecto:X}u; break;")
            else:
                self.e(f"    default: {self.interno('OS_INTERNAL')}")
            self.e("    }")
            return
        self.e(f"    /* {c.nombre} <- {c.desde} */")
        if c.tipo != "u32":   # a u32 output goes as it is, like a scalar output
            self.e(f"    if ({palabra} > 0x{(1 << (8 * c.ancho)) - 1:X}u)")
            self.e(f"        {self.interno('OS_INTERNAL')}")
        self.e(f"    v = (uint32_t){palabra};")

    def escribir_struct(self, p):
        """Spec H6, R7 (E1 to E3): builds the structure little-endian, as the
        guest reads it, and writes its first n_<p> bytes; with absent and the
        output at 0, only the listed fields."""
        st, dirp = p.struct, self.arg(p.nombre)
        self.e("    {")
        self.e("    uint32_t v, i;")
        self.e("")
        self.e(f"    for (i = 0; i < {st.size}u; i++)")
        self.e(f"        s_{p.nombre}[i] = 0;")
        if p.ausente is not None:
            a = p.ausente
            self.e(f"    if (rep.w[{self.wout[a.cuando]}] == 0) {{   /* absent: {a.cuando} = 0 */")
            for nombre, valor in a.escribe.items():
                c = st.campo(nombre)
                self.e(f"        gen_le_put(s_{p.nombre} + {c.offset}u, 0x{valor:X}u, {c.ancho}u);")
                self.e(f"        if (gen_guest_write({dirp} + {c.offset}u, s_{p.nombre} + {c.offset}u, {c.ancho}u) != 0) {{")
                self.e(f"            gen_log_late_fault({self.dll.id}u, {self.exp.ordinal}u);")
                self.e(f"            {self.mala(dirp, True, p)}")
                self.e("        }")
            self.e("        return ret;")
            self.e("    }")
        for c in st.campos:
            if c.tipo == "u64":   # Spec SG, R2: the 8 bytes of a u64 output
                palabra = f"rep.w[{self.wout[c.desde]}]"
                self.e(f"    /* {c.nombre} <- {c.desde} */")
                self.e(f"    gen_le_put(s_{p.nombre} + {c.offset}u, (uint32_t){palabra}, 4u);")
                self.e(f"    gen_le_put(s_{p.nombre} + {c.offset + 4}u, (uint32_t)({palabra} >> 32), 4u);")
                continue
            self.valor_campo(p, c)
            self.e(f"    gen_le_put(s_{p.nombre} + {c.offset}u, v, {c.ancho}u);")
        self.e(f"    if (n_{p.nombre} != 0 && gen_guest_write({dirp}, s_{p.nombre}, n_{p.nombre}) != 0) {{")
        self.e(f"        gen_log_late_fault({self.dll.id}u, {self.exp.ordinal}u);")
        self.e(f"        {self.mala(dirp, True, p)}")
        self.e("    }")
        self.e("    }")

    def llamada(self, sangria=4):
        """Statement that sends req and receives rep, routed when needed (D-123)."""
        s = " " * sangria
        op = self.op
        h = next((c for c in op.entradas if c.tipo == "handle" and claves_tipo(self.exp, c.nombre) == "u32"), None)
        if h is None:
            self.e(f"{s}gen_call({_servidor_c(op.servicio.servidor)}, &req, &rep);")
            return
        p = next(q for q in self.exp.params if q.to == h.nombre)
        servidor = RUTA_DUENO if op.route == h.nombre else _servidor_c(op.servicio.servidor)
        self.e(f"{s}gen_call_route({self.arg(p.nombre)}, {self.win[h.nombre]}, {servidor}, &req, &rep);")

    def emitir_monitor(self):
        """Spec H7b, R1 (decision 2): an export served by the monitor itself
        (OPS_MONITOR); the hook may replace the vCPU state and not return."""
        exp, op = self.exp, self.op
        n = len(exp.params)
        self.e(f"/* {self.dll.nombre}.{exp.ordinal} {exp.nombre} -> {op.nombre_completo} (acción del monitor, sin IPC) */")
        self.e(f"static uint32_t {self.fn}(uint32_t args)")
        self.e("{")
        self.e(f"    uint32_t a[{n}];")
        self.e()
        self.e("    if (gen_guest_read(args, a, sizeof a) != 0)")
        self.e(f"        {self.mala('args')}")
        argumentos = ", ".join(self.arg(p.nombre) for p in exp.params)
        self.e(f"    return {op.funcion}({argumentos});")
        self.e("}")
        return "\n".join(self.l)

    def emitir(self):
        exp, op = self.exp, self.op
        if isinstance(op, AccionMonitor):
            return self.emitir_monitor()
        # Spec H6, R7: a structure (E1 to E3) has its own validation and writing,
        # and a ptr that gives a size (E4) is read before the others.
        estructuras = [p for p in exp.params if p.struct is not None and not p.struct.entrada]
        leidas = [p for p in exp.params if p.struct is not None and p.struct.entrada]   # Spec SG, R3
        ptrs = [p for p in exp.params if p.tipo == "ptr" and p.struct is None]
        lee = [p for p in ptrs if p.dir in ("in", "inout") and p.nombre not in exp.tamanos_ptr]
        escribe = [p for p in ptrs if p.dir in ("out", "inout")]
        frag = op.suma is not None
        vent = op.ventana
        # Capacity (outputs) or size (inputs) of every ptr with a bytes.
        cap = {p.nombre: f"cap_{p.nombre}" for p in escribe
               if p.desdes is None and op.campo_out(p.desde).tipo == "bytes"}
        tam = {p.nombre: f"len_{p.nombre}" for p in lee if op.campo_in(p.to).tipo == "bytes"}
        val = {p.nombre: f"v_{p.nombre}" for p in lee if op.campo_in(p.to).tipo != "bytes"}
        escalares_out = [p for p in escribe if p.nombre not in cap and p.desdes is None]
        listas_out = [p for p in escribe if p.desdes is not None]   # Spec H7, R2 (D-290, 6)
        enlazado = {q.to: q for q in exp.params if q.to is not None}
        tablas_in = [c for c in op.entradas
                     if c.tipo != "bytes" and c.nombre in enlazado
                     and (enlazado[c.nombre].tabla or enlazado[c.nombre].conversion)]
        # Spec S12, R4: an address that the monitor reads and converts into a bytes input.
        conv_bytes = [q for q in exp.params if q.conversion is not None and q.conversion.a_bytes]
        for q in conv_bytes:
            tam[q.nombre] = f"len_{q.nombre}"

        self.e(f"/* {self.dll.nombre}.{exp.ordinal} {exp.nombre} -> {op.nombre_completo} */")
        # Spec S11 (D-222, D-223): the window slot belongs to the call, never to a
        # global shared by the monitor threads (BUG-004).
        en_error = [p for p in exp.params if p.en_error is not None]
        firma = f"(uint32_t args{', uint32_t ranura' if vent is not None else ''})"
        self.e(f"static uint32_t {self.fn}{'_cuerpo' if en_error else ''}{firma}")
        self.e("{")
        n = len(exp.params)
        if n:
            self.e(f"    uint32_t a[{n}];")
        if exp.marco:
            self.e(f"    uint8_t m[{exp.marco}];")
            for p in exp.params:
                if p.tipo == "ptr":
                    self.e(f"    uint32_t d_{p.nombre}, f_{p.nombre};")
        for v in (list(tam.values()) + list(cap.values()) + list(val.values())
                  + [f"v_{q}" for q in sorted(exp.tamanos_ptr)]):
            self.e(f"    uint32_t {v};")
        for p in leidas:
            self.e(f"    uint8_t s_{p.nombre}[{p.struct.size}];")
        for p in estructuras:
            self.e(f"    uint8_t s_{p.nombre}[{p.struct.size}];")
            self.e(f"    uint32_t n_{p.nombre};")
            if p.struct.longitud:
                self.e(f"    uint32_t l_{p.nombre}, c_{p.nombre};")
        for p in escalares_out:
            self.e(f"    uint32_t o_{p.nombre};")
        for p in listas_out:
            self.e(f"    uint32_t o_{p.nombre}[{len(p.desdes)}];")
        for c in tablas_in:
            self.e(f"    gen_word_t w_{c.nombre};")
        if conv_bytes:
            self.e("    uint32_t motivo;")
        if frag or (vent is not None and not any(q.conversion.a_ventana for q in conv_bytes)):
            self.e("    uint64_t suma;")
        if op.reply or exp.especiales:
            self.e("    uint32_t ret;")
            self.e("    struct gen_msg req, rep;")
        else:
            self.e("    struct gen_msg req;")
        self.e()
        if exp.marco:
            self.leer_marco()
        elif n:
            self.e("    if (gen_guest_read(args, a, sizeof a) != 0)")
            self.e(f"        {self.mala('args')}")
        else:
            self.e("    (void)args;")
        for esp in exp.especiales:
            self.emitir_especial(esp)
        for q in sorted(exp.tamanos_ptr):
            dirq = self.arg(q)
            self.e(f"    /* {q}: inout ptr, its value is a size (Spec H6, R7, E4) */")
            pq = next(x for x in exp.params if x.nombre == q)
            w = ancho_escalar(pq)
            if w != 4:
                self.e(f"    v_{q} = 0;")
            self.e(f"    if (!{self.ptr_ok(pq, w)} || gen_guest_read({dirq}, &v_{q}, {w}) != 0)")
            self.e(f"        {self.mala(dirq, False, pq)}")
        for p in estructuras:
            self.validar_struct(p)
        for p in leidas:
            dirp, size = self.arg(p.nombre), f"{p.struct.size}u"
            self.e(f"    /* {p.nombre}: struct {p.struct.nombre}, {size[:-1]} bytes, read ({p.struct.source}) */")
            self.e(f"    if (!{self.ptr_ok(p, size)} || gen_guest_read({dirp}, s_{p.nombre}, {size}) != 0)")
            self.e(f"        {self.mala(dirp, False, p)}")

        # Rules 1 to 4 of "Validación generada", per ptr in stack order.
        for p in ptrs:
            dirp = self.arg(p.nombre)
            self.e(f"    /* {p.nombre}: ptr {p.dir}, size {p.size} */")
            if p.nombre in tam:
                campo = op.campo_in(p.to)
                limite = "GEN_WINDOW_BYTES" if vent is not None else "gen_max_bytes()"
                self.e(f"    {tam[p.nombre]} = {self.size(p)};")
                if p.recorte is not None and not frag:
                    # Spec H6, R7 (E5): only the first max bytes count.
                    self.e(f"    /* truncate: {p.recorte} */")
                    self.e(f"    {tam[p.nombre]} = gen_min({tam[p.nombre]}, gen_min({campo.max}u, {limite}));")
                self.e(f"    if (!{self.ptr_ok(p, tam[p.nombre])})")
                self.e(f"        {self.mala(dirp, False, p)}")
                if not frag and p.recorte is None:
                    self.e(f"    if ({tam[p.nombre]} > gen_min({campo.max}u, {limite}))")
                    self.e("        return ERROR_INVALID_PARAMETER;")
            if p.nombre in cap:
                campo = op.campo_out(p.desde)
                if campo.window and frag:
                    self.e(f"    {cap[p.nombre]} = {self.size(p)};")   # Spec S11: by window chunks
                else:
                    limite = "GEN_WINDOW_BYTES" if campo.window else "gen_max_bytes()"
                    self.e(f"    {cap[p.nombre]} = gen_min(gen_min({self.size(p)}, {campo.max}u), {limite});")
                self.e(f"    if (!{self.ptr_ok(p, cap[p.nombre])})")
                self.e(f"        {self.mala(dirp, True, p)}")
            if p.nombre not in tam and p.nombre not in cap:
                self.e(f"    if (!{self.ptr_ok(p, self.size(p))})")
                self.e(f"        {self.mala(dirp, p.dir in ('out', 'inout'), p)}")

        # Reading of the inputs. A fragmentable bytes is only checked here and
        # is read by fragments.
        for p in lee:
            dirp = self.arg(p.nombre)
            if p.nombre in val:
                w = ancho_escalar(p)
                if w != 4:
                    self.e(f"    {val[p.nombre]} = 0;")
                self.e(f"    if (gen_guest_read({dirp}, &{val[p.nombre]}, {w}) != 0)")
            elif frag or vent is not None:
                self.e(f"    if (gen_guest_check({dirp}, {tam[p.nombre]}, 0) != 0)")
            else:
                s = self.segs[p.to]
                self.e(f"    if (gen_guest_read({dirp}, gen_seg_buf({s}), {tam[p.nombre]}) != 0)")
            self.e(f"        {self.mala(dirp, False, p)}")
        # Outputs must be writable before producing effects.
        for p in escribe:
            dirp = self.arg(p.nombre)
            self.e(f"    if (gen_guest_check({dirp}, {cap.get(p.nombre, self.size(p))}, 1) != 0)")
            self.e(f"        {self.mala(dirp, True, p)}")
        for p in estructuras:
            dirp = self.arg(p.nombre)
            self.e(f"    if (gen_guest_check({dirp}, n_{p.nombre}, 1) != 0)")
            self.e(f"        {self.mala(dirp, True, p)}")

        # Checked-only values, then input conversions (D-129) and, last, the
        # bytes conversions: ArcaOS rejects the modes of DosOpen (87) before
        # looking at the name (Spec S12, R4).
        for q in exp.params:
            if q.values and q.to is None and q.desde is None:
                self.comprobar(q)
        expr = {c.nombre: self.entrada(c) for c in op.entradas if c.tipo != "bytes"}
        for q in conv_bytes:
            self.convertir_bytes(q)
        g = exp.gancho
        if g is not None and g.antes:
            # Spec H6b, R3: the arguments are readable; nothing is sent yet.
            args = ", ".join(f"(uint32_t)({expr[x]})" for x in g.campos)
            self.e(f"    {g.funcion}({args});  /* hook {g.nombre} */")
        self.e()
        self.e(f"    gen_msg_init(&req, 0x{op.etiqueta:04X}u);")
        for c in op.entradas:
            if c.tipo == "bytes":
                p = next(q for q in exp.params if q.to == c.nombre)
                s = self.segs[c.nombre]
                self.e(f"    req.seg[{s}] = gen_seg_buf({s});")
                self.e(f"    req.seg_len[{s}] = {tam[p.nombre]};")
                self.e(f"    req.nsegs = {s + 1};")
            else:
                self.e(f"    req.w[req.nwords++] = {expr[c.nombre]};")
        if vent is not None:
            self.e("    req.w[req.nwords++] = 0;  /* longitud por la ventana (Spec S11, D-224) */")
        if op.extension:
            self.e(f"    req.w[req.nwords++] = 0;  /* {op.extension[0]}: total de la llamada (Spec S12, D-255) */")
            self.e(f"    req.w[req.nwords++] = 0;  /* {op.extension[1]}: desplazamiento del trozo */")
        for c in op.salidas:
            if c.tipo == "bytes":
                s = self.segs[c.nombre]
                p = next((q for q in exp.params if q.desde == c.nombre), None)
                self.e(f"    req.seg[{s}] = gen_seg_buf({s});")
                self.e(f"    req.seg_len[{s}] = {cap[p.nombre] if p else '0'};")
                self.e(f"    req.nsegs = {s + 1};")

        if not op.reply:
            self.e(f"    gen_send({_servidor_c(op.servicio.servidor)}, &req);")
            self.e("    return 0; /* NO_ERROR: la operación no tiene respuesta */")
            self.e("}")
            return "\n".join(self.l)

        conv_ventana = next((q for q in conv_bytes if q.conversion.a_ventana), None)
        if conv_ventana is not None:
            self.emitir_ventana_convertida(conv_ventana)
        elif vent is not None:
            self.emitir_ventana(tam, cap)
        elif frag:
            self.emitir_fragmentos(lee, tam)
        else:
            self.llamada()
        if exp.apiret is not None:
            self.traducir_apiret(op)
        else:
            self.traducir(op, 4)
        if op.invalida:
            p = next(q for q in exp.params if q.to == op.invalida)
            self.e("    if (ret == 0)")
            self.e(f"        objclient_forget({self.arg(p.nombre)});  /* D-123 */")
        if g is not None and not g.antes:
            # Spec H6b, R3: only with APIRET 0, before the outputs reach the guest.
            ent = {x.nombre for x in op.entradas}
            args = ", ".join(f"(uint32_t)({expr[x]})" if x in ent else f"(uint32_t)rep.w[{self.wout[x]}]"
                             for x in g.campos)
            self.e(f"    if (ret == 0) {{  /* hook {g.nombre} */")
            self.e(f"        if (rep.nwords < {1 + len(self.wout)})")
            self.e(f"            {self.interno('OS_INTERNAL')}")
            self.e(f"        {g.funcion}({args});")
            self.e("    }")

        # Outputs: in core/, only with status OK (D-128: DosWrite does not report
        # partial writes); in os2/, with any APIRET, as in S2.
        if op.neutra and (escribe or estructuras):
            self.e("    if (ret != 0)")
            self.e("        return ret;")
        for p in estructuras:
            self.escribir_struct(p)
        if exp.apiret is not None:
            # Spec H7, R2 (D-291, 4): the bytes output (pObjname) with any APIRET,
            # the scalar ones only with 0 (D-203: no RESULTCODES on an error).
            escribe = ([q for q in escribe if q.nombre in cap] +
                       [None] + [q for q in escribe if q.nombre not in cap])
        for p in escribe:
            if p is None:
                self.e("    if (ret != 0)")
                self.e("        return ret;")
                continue
            dirp = self.arg(p.nombre)
            if p.desdes is not None:
                self.salida_lista(p)
                continue
            campo = op.campo_out(p.desde)
            if campo.tipo == "bytes" and campo.window:
                continue   # copied chunk by chunk (emitir_ventana)
            if campo.tipo == "bytes":
                s = self.segs[campo.nombre]
                self.e(f"    if (rep.seg_len[{s}] < {cap[p.nombre]})")
                self.e(f"        {cap[p.nombre]} = rep.seg_len[{s}];")
                self.e(f"    if (gen_guest_write({dirp}, gen_seg_buf({s}), {cap[p.nombre]}) != 0) {{")
                self.e(f"        gen_log_late_fault({self.dll.id}u, {exp.ordinal}u);")
                self.e(f"        {self.mala(dirp, True, p)}")
                self.e("    }")
            elif (frag and campo.nombre == op.suma) or (vent is not None and campo.nombre == vent.cuenta):
                self.salida(p, campo, "suma")
            else:
                self.salida(p, campo, f"rep.w[{self.wout[campo.nombre]}]")
        self.e("    return ret;")
        self.e("}")
        if en_error:
            self.emitir_en_error(en_error, firma, vent is not None)
        return "\n".join(self.l)

    def emitir_en_error(self, en_error, firma, vent):
        """Spec S12, R5 (precision of D-128): with a listed APIRET, whatever path
        produced it, the fixed value goes to the output and nothing else is
        written (the body writes outputs only with 0)."""
        self.e()
        self.e(f"static uint32_t {self.fn}{firma}")
        self.e("{")
        self.e(f"    uint32_t ret = {self.fn}_cuerpo(args{', ranura' if vent else ''});")
        self.e("    uint32_t dir, valor;")
        self.e()
        for p in en_error:
            self.e(f"    /* {p.nombre}: on_error = 0x{p.en_error.valor:X} (precision of D-128) */")
            self.e("    switch (ret) {")
            self.e(f"    {' '.join(f'case {n}:' for n in p.en_error.nombres)}")
            self.e(f"        if (gen_guest_read(args + {4 * self.idx[p.nombre]}u, &dir, 4) != 0)")
            self.e("            return ret;")
            self.e(f"        valor = 0x{p.en_error.valor:X}u;")
            self.e("        if (gen_guest_write(dir, &valor, 4) != 0) {")
            self.e(f"            gen_log_late_fault({self.dll.id}u, {self.exp.ordinal}u);")
            self.e(f"            {self.mala('dir', True)}")
            self.e("        }")
            self.e("        break;")
            self.e("    default:")
            self.e("        break;")
            self.e("    }")
        self.e("    return ret;")
        self.e("}")

    def emitir_ventana(self, tam, cap):
        """Spec S11 (D-220, D-224): the window field, chunk by chunk of at most the
        window; above the threshold by the window, otherwise in the message. The
        copies are gen_guest_* (one epoch span each, closed before the IPC)."""
        op, exp = self.op, self.exp
        c = op.ventana
        entrada = c in op.entradas
        p = next(q for q in exp.params if (q.to if entrada else q.desde) == c.nombre)
        s = self.segs[c.nombre]
        w = len(self.win)
        total = tam[p.nombre] if entrada else cap[p.nombre]
        nombre_cuenta = op.suma or c.cuenta
        palabra = self.wout[nombre_cuenta] if nombre_cuenta else None
        continua = op.suma is not None
        addr = self.arg(p.nombre)
        self.e("    {")
        self.e("        uint8_t *ven = GEN_WINDOW_TASK_PTR(ranura);")
        self.e("        uint32_t hecho = 0, n;")
        self.e("        uint64_t parte;")
        self.e("        int via;")
        self.e("")
        self.e("        suma = 0;")
        self.e("        do {")
        self.e(f"            n = {total} - hecho < GEN_WINDOW_BYTES ? {total} - hecho : GEN_WINDOW_BYTES;")
        self.e("            via = n > GEN_WINDOW_THRESHOLD;")
        if entrada:
            self.e(f"            if (gen_guest_read({addr} + hecho, via ? ven : gen_seg_buf({s}), n) != 0) {{")
            self.e("                if (hecho == 0)")
            self.e(f"                    {self.mala(addr)}")
            self.e(f"                gen_log_late_fault({self.dll.id}u, {exp.ordinal}u);")
            self.e(f"                {self.mala(addr + ' + hecho')}")
            self.e("            }")
        self.e(f"            req.w[{w}] = via ? n : 0;")
        self.e(f"            req.seg_len[{s}] = via ? 0 : n;")
        self.extension(total)
        self.llamada(12)
        # BUG-005: with OK, every output word must be in the reply (D-128).
        self.e(f"            if (rep.nwords != 0 && rep.w[0] == 0 && rep.nwords < {1 + len(self.wout)})")
        self.e(f"                {self.interno('OS_INTERNAL')}")
        if palabra is None:
            self.e("            parte = n;")
        else:
            self.e(f"            parte = rep.nwords > {palabra} ? rep.w[{palabra}] : 0;")
        if not entrada:
            self.e("            if (rep.nwords != 0 && rep.w[0] == 0) {")
            # BUG-006: in the message, only the bytes the reply carries are copied.
            self.e(f"                if (parte > n || (!via && (rep.nsegs <= {s} || rep.seg_len[{s}] < parte)))")
            self.e(f"                    {self.interno('OS_INTERNAL')}")
            self.e(f"                if (gen_guest_write({addr} + hecho, via ? ven : gen_seg_buf({s}), (uint32_t)parte) != 0) {{")
            self.e(f"                    gen_log_late_fault({self.dll.id}u, {exp.ordinal}u);")
            self.e(f"                    {self.mala(addr + ' + hecho', True)}")
            self.e("                }")
            self.e("            }")
        self.e("            suma += parte;")
        self.e("            hecho += n;")
        cond_palabra = f"rep.nwords > {palabra}" if palabra is not None else "rep.nwords != 0"
        condicion = (f"{cond_palabra} && rep.w[0] == 0 && parte >= n && hecho < {total}"
                     if continua else "0")
        self.e(f"        }} while ({condicion});")
        self.e("    }")

    def emitir_ventana_convertida(self, q):
        """Spec H7, R2 (D-290): the block that the conversion left in the window
        goes in a single chunk: by the window above the threshold, otherwise
        copied into the message. Without fragments: the conversion already
        refused a block larger than the window (LARGO)."""
        c = self.op.ventana
        s = self.segs[c.nombre]
        w = len(self.win)
        self.e("    {")
        self.e("        const uint8_t *ven = GEN_WINDOW_TASK_PTR(ranura);")
        self.e(f"        int via = len_{q.nombre} > GEN_WINDOW_THRESHOLD;")
        self.e("        uint32_t i;")
        self.e("")
        self.e("        if (!via) {")
        self.e(f"            for (i = 0; i < len_{q.nombre}; i++)")
        self.e(f"                gen_seg_buf({s})[i] = ven[i];")
        self.e("        }")
        self.e(f"        req.w[{w}] = via ? len_{q.nombre} : 0;")
        self.e(f"        req.seg_len[{s}] = via ? 0 : len_{q.nombre};")
        self.llamada(8)
        self.e("    }")

    def traducir_apiret(self, op):
        """Spec H7, R2 (D-291, 4): the transport answers OK; the APIRET is the
        output apiret, one of the errors of the operation or 0. Anything else,
        and a malformed reply, is an internal error (D-92)."""
        k = self.wout[self.exp.apiret]
        self.e(f"    if (rep.nwords < {1 + len(self.wout)} || rep.w[0] != 0)")
        self.e(f"        {self.interno('rep.nwords == 0 ? OS_INTERNAL : rep.w[0]')}")
        casos = " ".join(f"case {e}:" for e in op.estados())
        self.e(f"    switch (rep.w[{k}]) {{")
        self.e(f"    case 0: {casos}")
        self.e(f"        ret = (uint32_t)rep.w[{k}];")
        self.e("        break;")
        self.e(f"    default: {self.interno(f'rep.w[{k}]')}")
        self.e("    }")

    def salida_lista(self, p):
        """Spec H7, R2 (D-290, 6): u32 outputs in order, 4 bytes each, into ptr p."""
        dirp = self.arg(p.nombre)
        self.e(f"    /* {p.nombre} <- {', '.join(p.desdes)} (u32) */")
        for i, n in enumerate(p.desdes):
            self.e(f"    o_{p.nombre}[{i}] = (uint32_t)rep.w[{self.wout[n]}];")
        self.e(f"    if (gen_guest_write({dirp}, o_{p.nombre}, {4 * len(p.desdes)}) != 0) {{")
        self.e(f"        gen_log_late_fault({self.dll.id}u, {self.exp.ordinal}u);")
        self.e(f"        {self.mala(dirp, True, p)}")
        self.e("    }")

    def extension(self, total):
        """Spec S12, R1 (D-255, 2): every chunk carries the total of the call and its offset."""
        t = _palabra_total(self.op)
        if t is not None:
            self.e(f"            req.w[{t}] = {total};")
            self.e(f"            req.w[{t + 1}] = hecho;")

    def emitir_fragmentos(self, lee, tam):
        """Fragmentation (D-24): successive calls that add up the `sum` field."""
        op = self.op
        p = next(q for q in lee if q.nombre in tam)
        s = self.segs[p.to]
        total = tam[p.nombre]
        palabra = self.wout[op.suma]
        self.e("    {")
        self.e(f"        uint32_t trozo = gen_min({op.campo_in(p.to).max}u, gen_max_bytes());")
        self.e("        uint32_t hecho = 0, n;")
        self.e("        uint64_t parte;")
        self.e("")
        self.e("        suma = 0;")
        self.e("        do {")
        self.e(f"            n = {total} - hecho < trozo ? {total} - hecho : trozo;")
        self.e(f"            if (gen_guest_read({self.arg(p.nombre)} + hecho, gen_seg_buf({s}), n) != 0) {{")
        self.e("                if (hecho == 0)")
        self.e(f"                    {self.mala(self.arg(p.nombre), False, p)}")
        self.e(f"                gen_log_late_fault({self.dll.id}u, {self.exp.ordinal}u);")
        self.e(f"                {self.mala(self.arg(p.nombre) + ' + hecho', False, p)}")
        self.e("            }")
        self.e(f"            req.seg_len[{s}] = n;")
        self.extension(total)
        self.llamada(12)
        self.e(f"            parte = rep.nwords > {palabra} ? rep.w[{palabra}] : 0;")
        self.e("            suma += parte;")
        self.e("            hecho += n;")
        self.e(f"        }} while (rep.nwords > {palabra} && rep.w[0] == 0 && parte >= n && hecho < {total});")
        self.e("    }")


def _id16(m, remotas):
    """Spec H6b, R6 (D-279, 3): gen_id16, a mask of the DLL ids of the pascal16
    maps in words of 64 bits, and gen_frame16, the frame of each entry."""
    ids = sorted(d.id for d in m.dlls if d.convencion == "pascal16")
    palabras = {}
    for i in ids:
        palabras[i >> 6] = palabras.get(i >> 6, 0) | 1 << (i & 63)
    lineas = ["int gen_id16(uint32_t eax)", "{"]
    if palabras:
        lineas += ["    uint32_t d = eax >> 16;", "", "    switch (d >> 6) {"]
        lineas += [f"    case {k}u: return (int)(0x{v:016X}ull >> (d & 63u) & 1u);" for k, v in sorted(palabras.items())]
        lineas += ["    default:", "        return 0;", "    }"]
    else:
        lineas += ["    (void)eax;", "    return 0;"]
    lineas += ["}", "", "uint32_t gen_frame16(uint32_t eax)", "{", "    switch (eax) {"]
    lineas += [f"    case 0x{(d.id << 16) | e.ordinal:08X}u: return {e.marco}u;" for d, e in remotas if e.marco is not None]
    lineas += ["    default:", "        return 0;", "    }", "}", ""]
    return lineas


def despacho(m):
    # Spec S12, R4: an export whose fixed server is not in this configuration
    # stays out of the table (unknown ordinal, D-23); its hooks are still declared.
    todas = [(d, e) for d in m.dlls for e in d.exports if e.despachada]
    remotas = [(d, e) for d, e in todas if e.sin_servidor is None]
    h = """\
/*
 * Despacho del monitor (Spec S2, R4; enmienda S8; D-22, D-23, D-32, D-51,
 * D-123, D-128, D-129). Recibe EAX = (id de DLL << 16) | ordinal y EDX =
 * bloque de argumentos del invitado, y devuelve el APIRET.
 */

#define GEN_GUEST_LIMIT_DEFAULT 0x40000000u

/* Fija limite_invitado (D-16). */
void gen_set_guest_limit(uint32_t limit);

uint32_t gen_dispatch(const struct gen_caller *caller, uint32_t eax, uint32_t edx);

/*
 * 1 si gen_dispatch despacha eax a una API remota del mapa, 0 si lo trata
 * como ordinal desconocido (enmienda S4; D-23).
 */
int gen_dispatch_known(uint32_t eax);

/* Ganchos que implementa el monitor. */

/* Ordinal ausente del mapa (D-23). */
void gen_log_unknown(uint32_t id_dll, uint32_t ordinal);

/*
 * Nombre de la DLL de id id_dll en el mapa, o 0 si no está (Spec H6, R2): el
 * registro de D-23 identifica el módulo y el ordinal.
 */
const char *gen_dll_name(uint32_t id_dll);

/* Falla al escribir salidas cuando el servidor ya respondió. */
void gen_log_late_fault(uint32_t id_dll, uint32_t ordinal);

/*
 * Acción local monitor.yield (Spec ST, D-191): cede el resto de la porción de
 * tiempo del hilo, sin IPC; el despacho devuelve APIRET 0.
 */
void gen_monitor_yield(void);

/*
 * Conversión monitor.tick_deadline (enmienda E1 de ST, D-215): en *out, el
 * instante del primer tic de la cuadrícula estrictamente posterior a ahora +
 * msec, calculado una sola vez por solicitud con lib/clock, la misma base que
 * time.wait_until (D-190). false si el reloj falla o el cálculo desborda: el
 * despacho lo trata como error interno (gen_internal_error, kind = 5, D-92).
 */
bool gen_monitor_tick_deadline(uint32_t msec, gen_word_t *out);

/*
 * Conversión monitor.sem_deadline (SM, D-218, D-247): ulTimeout de
 * DosRequestMutexSem a instant. 0 -> 0 (SEM_IMMEDIATE_RETURN), 0xFFFFFFFF ->
 * UINT64_MAX (SEM_INDEFINITE_WAIT); otro valor, el plazo finito (R4). false si
 * el valor no se puede convertir: error interno (D-92), como en tick_deadline.
 */
bool gen_monitor_sem_deadline(uint32_t ms, gen_word_t *out);

/*
 * Conversión monitor.open_mode (Spec H7, R1; D-281): fsOpenMode de DosOpen,
 * ya filtrado por su tabla bits, al modo neutral de objref.open (las
 * constantes OPEN_* de gen_objref_const.h). false: error interno.
 */
bool gen_monitor_open_mode(uint32_t fs_open_mode, gen_word_t *out);

/*
 * Conversion monitor.replace_refusal (Spec SG, R3; D-352, 12): ulAttribute of
 * DosOpen to refuse_attrs of objref.open. false: internal error.
 */
bool gen_monitor_replace_refusal(uint32_t attribute, gen_word_t *out);

/*
 * Conversión monitor.dup_target (Spec H7, R3; D-287, 4): el destino de
 * DosDupHandle leído de *pHfile; 0xFFFF y 0xFFFFFFFF piden un handle nuevo
 * (0xFFFFFFFF de objects.dup). false: error interno.
 */
bool gen_monitor_dup_target(uint32_t destino, gen_word_t *out);

/*
 * Conversión monitor.pipe_size (Spec H7, R4; D-295, 5): cb de DosCreatePipe a
 * la capacidad en bytes: sus 16 bits bajos, GEN_DOSCALLS_PIPE_DEFAULT_SIZE si
 * dan 0, y a lo sumo GEN_DOSCALLS_PIPE_MAX_SIZE. false: error interno.
 */
bool gen_monitor_pipe_size(uint32_t cb, gen_word_t *out);

/*
 * Ganchos de la LDT (Spec H6b, R3; D-275, 9; regla A8.2): ldt_alloc tras un
 * DosAllocMem con APIRET 0 (addr, size y flags), ldt_free tras un DosFreeMem
 * con APIRET 0 (addr y size, los bytes con descriptor del objeto liberado) y
 * ldt_exit con la acción de DosExit, leída antes de enviar la petición.
 */
void gen_monitor_ldt_alloc(uint32_t addr, uint32_t size, uint32_t flags);
void gen_monitor_ldt_free(uint32_t addr, uint32_t size);
void gen_monitor_ldt_exit(uint32_t action);

/*
 * Acción del monitor monitor.context (Spec H7b, R1, decisión de
 * implementación 2; D-297, D-299): carga en el vCPU del hilo el
 * CONTEXTRECORD del invitado en pctx, según ContextFlags. Si lo carga, no
 * vuelve al stub: el hilo sigue en el EIP del contexto. Si lo rechaza (un
 * selector inválido o un registro ilegible), el vCPU no cambia y devuelve el
 * APIRET del rechazo.
 */
uint32_t gen_monitor_context(uint32_t pctx);

/*
 * Monitor action monitor.signal_return (Spec H10, H10d, rule 5): loads the
 * CONTEXTRECORD in pctx as monitor.context and only then sends
 * os2proc.signal_return with signal. If it loads it, it does not return to
 * the stub. If it rejects it, the vCPU does not change, os2 is not told, and
 * it returns the APIRET of the rejection.
 */
uint32_t gen_monitor_signal_return(uint32_t pctx, uint32_t signal);

/*
 * on_bad_pointer = "exception"; su valor se devuelve como APIRET. Spec H7b,
 * R2: escribe es 1 si el despacho escribía en la memoria del invitado y
 * selofs, el valor 16:16 del marco de un ptr16 (0 en un puntero plano), para
 * la fila de D-302 de la causa.
 */
uint32_t gen_raise_exception(uint32_t id_dll, uint32_t ordinal, uint32_t addr, uint32_t escribe, uint32_t selofs);

/*
 * Spec H6b, R6 (D-274, D-279): entries of the 16-bit maps (pascal16). For
 * them, gen_dispatch receives in edx the linear address of the frame
 * (SS.base + SP + 4) instead of EDX. gen_id16 is 1 if the DLL id of eax is
 * that of a pascal16 map, a generated mask without system calls (D-279, 3);
 * gen_frame16 gives the bytes of arguments of the entry (n of retf n,
 * D-274, A), 0 if eax is not one of them.
 */
int gen_id16(uint32_t eax);
uint32_t gen_frame16(uint32_t eax);

/*
 * Conversion of a 16:16 pointer selofs (selector << 16 | offset) of a 16-bit
 * entry (Spec H6b, section 5; D-279, 1): leaves in *lineal the linear address
 * and returns the bytes from the offset to the end of the segment, or 0 if
 * the selector has no descriptor that allows the access (escribe for an
 * output). The memory is checked afterwards with gen_guest_*.
 */
uint32_t gen_monitor_ptr16(uint32_t selofs, int escribe, uint32_t *lineal);

/*
 * Error interno (D-92, D-128): estado INTERNAL, estado o APIRET que la
 * operación no declara, respuesta mal formada, o salida fuera de la tabla o
 * del rango con range_error / else = "INTERNAL". El monitor lo informa con
 * os2proc.exception (kind = 5) sin volver al invitado. Su valor se devuelve
 * como APIRET.
 */
uint32_t gen_internal_error(uint32_t id_dll, uint32_t ordinal, uint32_t status);
"""
    # Spec S12, R4: the hook of a bytes conversion is declared only if the map uses it.
    usadas = []
    for d, e in todas:
        for p in e.params:
            if p.conversion is not None and p.conversion.a_bytes and p.conversion not in usadas:
                usadas.append(p.conversion)
    for conv in usadas:
        h += f"""
/*
 * Conversión {conv.nombre} (Spec S12, R4): lee la memoria del invitado en addr
 * y deja en buf, de capacidad cap, los *len bytes de la entrada. Devuelve uno
 * de los motivos; el mapa declara el APIRET de cada uno (convert_errors, D-129)
 * y {_motivo_c(conv, conv.motivos[-1])} aplica on_bad_pointer.
 */
"""
        h += "".join(f"#define {_motivo_c(conv, m)} {i}u\n" for i, m in enumerate(conv.motivos))
        extra = "".join(f"uint32_t addr{i + 2}, " for i in range(conv.extra))
        h += f"uint32_t {conv.funcion}(uint32_t addr, {extra}uint8_t *buf, uint32_t cap, uint32_t *len);\n"
    c = [
        CABECERA,
        '#include "gen_dispatch.h"',
        '#include "gen_errors.h"',
        '#include "gen_guest.h"',
        '#include "gen_route.h"',
        "",
        '#include "gen_cspace.h"',
        "",
        "static uint32_t gen_guest_limit = GEN_GUEST_LIMIT_DEFAULT;",
        "",
        "void gen_set_guest_limit(uint32_t limit)",
        "{",
        "    gen_guest_limit = limit;",
        "}",
        "",
        "static inline uint32_t gen_min(uint32_t a, uint32_t b)",
        "{",
        "    return a < b ? a : b;",
        "}",
        "",
        '/* Reglas 1 a 3 de "Validación generada". */',
        "static inline int gen_ptr_ok(uint32_t p, uint32_t size)",
        "{",
        "    if (size == 0)",
        "        return 1;   /* a range of size 0 is not validated (D-172) */",
        "    if (p == 0)",
        "        return 0;",
        "    if (p < 0x10000u || size > 0xFFFFFFFFu - p)",
        "        return 0;",
        "    return p + size <= gen_guest_limit;",
        "}",
        "",
        *([
            "/* Spec H6b, R6: rules 1 to 3 and the segment of a 16:16 pointer (d bytes to its end). */",
            "static inline int gen_ptr16_ok(uint32_t p, uint32_t size, uint32_t d)",
            "{",
            "    if (size == 0)",
            "        return 1;   /* a range of size 0 is not validated (D-172; D-279, 2) */",
            "    return size <= d && gen_ptr_ok(p, size);",
            "}",
            "",
        ] if any(e.marco for d, e in remotas) else []),
        "static void gen_msg_init(struct gen_msg *m, uint32_t label)",
        "{",
        "    unsigned i;",
        "",
        "    m->label = label;",
        "    m->nwords = 0;",
        "    m->nsegs = 0;",
        "    for (i = 0; i < GEN_MSG_WORDS; i++)",
        "        m->w[i] = 0;",
        "    for (i = 0; i < GEN_MSG_SEGS; i++) {",
        "        m->seg[i] = 0;",
        "        m->seg_len[i] = 0;",
        "    }",
        "}",
        "",
    ]
    if any(p.struct is not None for d, e in remotas for p in e.params) or any(e.marco for d, e in remotas):
        c += [
            "/* Spec H6, R7 (E1, E2): fields of a guest structure, little-endian. */",
            "static inline uint32_t gen_le_get(const uint8_t *b, uint32_t ancho)",
            "{",
            "    uint32_t v = 0;",
            "",
            "    while (ancho-- > 0)",
            "        v = v << 8 | b[ancho];",
            "    return v;",
            "}",
            "",
            "static inline void gen_le_put(uint8_t *b, uint32_t v, uint32_t ancho)",
            "{",
            "    uint32_t i;",
            "",
            "    for (i = 0; i < ancho; i++)",
            "        b[i] = (uint8_t)(v >> (8 * i));",
            "}",
            "",
        ]
    casos = []
    for d, e in remotas:
        api = _Api(m, d, e)
        c.append(api.emitir())
        c.append("")
        ranura = ", caller->tid" if e.op.ventana is not None else ""
        casos.append(f"    case 0x{(d.id << 16) | e.ordinal:08X}u: return {api.fn}(edx{ranura});")
    c += [
        "uint32_t gen_dispatch(const struct gen_caller *caller, uint32_t eax, uint32_t edx)",
        "{",
        *([] if any(e.op.ventana is not None for d, e in remotas) else
          ["    (void)caller; /* el transporte identifica al llamador por el badge (D-13) */"]),
        "    switch (eax) {",
        *casos,
        "    default:",
        "        gen_log_unknown(eax >> 16, eax & 0xFFFFu);",
        "        return ERROR_INVALID_FUNCTION;",
        "    }",
        "}",
        "",
        "int gen_dispatch_known(uint32_t eax)",
        "{",
        "    switch (eax) {",
        *[f"    case 0x{(d.id << 16) | e.ordinal:08X}u:" for d, e in remotas],
        *(["        return 1;"] if remotas else []),
        "    default:",
        "        return 0;",
        "    }",
        "}",
        "",
        *_id16(m, remotas),
        "const char *gen_dll_name(uint32_t id_dll)",
        "{",
        "    switch (id_dll) {",
        *[f'    case {d.id}u: return "{d.nombre}";' for d in m.dlls],
        "    default:",
        "        return 0;",
        "    }",
        "}",
    ]
    return {
        "monitor/gen_dispatch.h": _h("gen_dispatch.h", h, ("<stdbool.h>", '"gen_transport.h"')),
        "monitor/gen_dispatch.c": "\n".join(c) + "\n",
    }


# --- Demultiplexers and client stubs (R5; amendment S8) ------------------------------------


def _nombre_impl(op):
    """Name of the function the server implements for an operation: kal42_ipc_<service>_<op>
    in core/ (Spec SK, R1; D-214), <service>_<op> in os2/."""
    prefijo = "kal42_ipc_" if op.servicio.capa == "core" else ""
    return f"{prefijo}{op.servicio.nombre}_{op.nombre}"


def _prototipo_impl(op):
    """Function the server implements for an operation."""
    args = ["const struct gen_caller *caller"]
    for c in op.entradas:
        if c.tipo == "bytes":
            args += [f"const uint8_t *{c.nombre}", f"uint32_t {c.nombre}_len"]
        else:
            args.append(f"{_ctipo(c.tipo)} {c.nombre}")
    if op.extension:
        args += [f"{_ctipo('size')} {n}" for n in op.extension]   # Spec S12, R1 (D-255, 2)
    for c in op.salidas:
        if c.tipo == "bytes":
            args += [f"uint8_t *{c.nombre}", f"uint32_t {c.nombre}_cap"]
            if not c.window:   # with window the amount is the output named by count (D-224)
                args.append(f"uint32_t *{c.nombre}_len")
        else:
            args.append(f"{_ctipo(c.tipo)} *{c.nombre}")
    return f"{_tipo_ret(op)} {_nombre_impl(op)}({', '.join(args)})"


def _prototipo_cliente(op):
    s = op.servicio
    args = []
    if s.protocolo and not op.route:
        args.append("uint32_t server")
    for c in op.entradas:
        if c.tipo == "bytes":
            args += [f"const void *{c.nombre}", f"uint32_t {c.nombre}_len"]
        elif c.nombre == op.route:
            args.append(f"uint32_t {c.nombre}")  # index; the handle comes from the cache (D-123)
        else:
            args.append(f"{_ctipo(c.tipo)} {c.nombre}")
    for c in op.salidas:
        if c.tipo == "bytes":
            args += [f"void *{c.nombre}", f"uint32_t {c.nombre}_cap"]
            if not c.window:
                args.append(f"uint32_t *{c.nombre}_len")
        else:
            args.append(f"{_ctipo(c.tipo)} *{c.nombre}")
    return f"{_tipo_ret(op)} gen_{s.nombre}_{op.nombre}({', '.join(args) or 'void'})"


def _declarados(s):
    """Function telling whether the operation of the label declares a status (core) or APIRET (os2)."""
    c = ["#ifdef GEN_CHECK_STATUS",
         "static int declarado(uint32_t label, uint32_t st)",
         "{",
         "    if (st == 0)",
         "        return 1;",
         "    switch (label) {"]
    for op in s.operaciones:
        if not op.reply:
            continue
        c.append(f"    case 0x{op.etiqueta:04X}u:")
        if op.errores:
            nombre = _estado_c if op.neutra else (lambda e: e)
            c.append("        return " + " || ".join(f"st == {nombre(e)}" for e in op.errores) + ";")
        else:
            c.append("        return 0;")
    c += ["    }", "    return 0;", "}", "#endif", ""]
    return c


def _cond_callers(op, srv):
    """C condition true if the caller is not one of the servers of callers (Spec S9, D-201)."""
    ids = " || ".join(f"caller->pid == {_servidor_c(n)}" for n in callers_servidores(op, srv))
    return f"!(caller->kind == GEN_KIND_SERVER && caller->tid == 0 && ({ids}))"


def _prototipo_defer(op):
    return f"gen_token_t gen_{op.servicio.nombre}_{op.nombre}_defer(const struct gen_caller *caller)"


def _prototipo_reply(op):
    # Spec S10, R8 (D-209): in idl/os2/ the deferred reply carries an APIRET.
    args = ["gen_token_t token", "enum os_status st" if op.servicio.capa == "core" else "uint32_t st"]
    # Spec H7, R4 (D-296, 2): a bytes output with window (io.read) goes as the
    # bytes the reply carries in the message; the implementer writes the
    # window itself and passes 0 bytes when the request came by the window.
    args += [f"const uint8_t *{c.nombre}, uint32_t {c.nombre}_len" for c in op.salidas if c.tipo == "bytes" and c.window]
    # Spec H7, R2 (D-291, 4): no other bytes (exec_pgm: no objname).
    args += [f"{_ctipo(c.tipo)} {c.nombre}" for c in op.salidas if c.tipo != "bytes"]
    return f"void gen_{op.servicio.nombre}_{op.nombre}_reply({', '.join(args)})"


def _demux(s, servidor, srv):
    nombre_h = f"gen_{s.nombre}_demux.h"
    tipo = "protocolo" if s.protocolo else "servicio"
    h = [f"/*\n * {tipo.capitalize()} {s.nombre} (id {s.id}) en el servidor {servidor} (Spec S2, R5; enmienda S8).\n"
         " * El servidor implementa estas funciones; el demultiplexor las llama con\n"
         " * el llamador del badge (D-13). Los bytes apuntan a los búferes de\n"
         " * segmento del mensaje." + (" Devuelven un estado neutro (D-128)." if s.capa == "core"
                                         else " Devuelven un APIRET (idl/os2/).") + "\n */", ""]
    for op in s.operaciones:
        h.append(f"{_prototipo_impl(op)};")
    # Spec H7, R4 (D-296, 2): also the protocol ops this server defers (servers.toml, defers).
    diferidas = [op for op in s.operaciones if difiere(op, srv.por_nombre(servidor))]
    if diferidas:
        h += [
            "",
            "/*",
            " * Respuesta diferida (Spec S9; D-200). Dentro del manejador, _defer guarda al",
            " * llamador y devuelve la ficha (0: banco lleno, el manejador responde",
            " * OS_QUOTA_EXCEEDED" + ("" if s.capa == "core" else ", o el APIRET que decida su capa") +
            "); el manejador que difiere no responde (su valor de",
            " * retorno se ignora). Después, _reply responde una sola vez con la ficha.",
            " */",
        ]
        for op in diferidas:
            h += [f"{_prototipo_defer(op)};", f"{_prototipo_reply(op)};"]
    h += [
        "",
        "/*",
        " * Desarma la petición, llama a la operación y arma la respuesta en rep.",
        " * Devuelve GEN_DEMUX_REPLY si hay que responder y GEN_DEMUX_NO_REPLY si no.",
        " */",
        f"int gen_{s.nombre}_demux(const struct gen_caller *caller, const struct gen_msg *req, struct gen_msg *rep);",
    ]
    mal = "OS_INVALID_ARGUMENT" if s.capa == "core" else "ERROR_INVALID_PARAMETER"
    desconocida = "OS_NOT_SUPPORTED" if s.capa == "core" else "ERROR_INVALID_FUNCTION"
    c = [
        CABECERA,
        f'#include "{nombre_h}"',
        '#include "gen_errors.h"',
        "",
        "static int responder(const struct gen_msg *req, struct gen_msg *rep, uint32_t st, uint32_t nwords)",
        "{",
        "    unsigned i;",
        "",
        "    rep->label = req->label;",
        "    rep->nwords = nwords;",
        "    rep->w[0] = (gen_word_t)st;",
        "    rep->nsegs = req->nsegs;",
        "    for (i = 0; i < GEN_MSG_SEGS; i++)",
        "        rep->seg[i] = req->seg[i];",
        "    return GEN_DEMUX_REPLY;",
        "}",
        "",
    ]
    if any(op.ventana is not None for op in s.operaciones):
        c += [
            '#include "gen_cspace.h"',
            "",
            "/* Spec S11 (D-222): only an OS/2 thread or a native process, with a slot of its own, has a window. */",
            "static inline int gen_ventana_valida(const struct gen_caller *caller)",
            "{",
            "    return (caller->kind == GEN_KIND_OS2 || caller->kind == GEN_KIND_NATIVE) && caller->pid != 0 &&",
            "           caller->pid < GEN_MAX_TASKS && caller->tid != 0 && caller->tid < GEN_MAX_THREADS;",
            "}",
            "",
        ]
    c += _declarados(s)
    c += [
        f"int gen_{s.nombre}_demux(const struct gen_caller *caller, const struct gen_msg *req, struct gen_msg *rep)",
        "{",
        "    unsigned i;",
        "",
        "    for (i = 0; i < GEN_MSG_SEGS; i++)",
        "        rep->seg_len[i] = 0;",
        "    switch (req->label) {",
    ]
    for op in s.operaciones:
        segs = _segmentos(op)
        wout = _palabras_out(op)
        vent = op.ventana
        nin = sum(x.tipo != "bytes" for x in op.entradas) + (1 if vent is not None else 0)
        nin += 2 if op.extension else 0
        nsegs = len(segs)
        c.append(f"    case 0x{op.etiqueta:04X}u: {{ /* {op.nombre_completo} */")
        if vent is not None:
            c.append(f"        uint8_t *{vent.nombre}_v;")
            c.append(f"        uint32_t {vent.nombre}_n;")
        for x in op.salidas:
            if x.tipo == "bytes" and x.window:
                pass
            elif x.tipo == "bytes":
                c.append(f"        uint32_t {x.nombre}_len = 0;")
                c.append(f"        uint32_t {x.nombre}_cap;")
            elif x.tipo in TIPOS_SEMANTICOS:
                c.append(f"        {_ctipo(x.tipo)} {x.nombre} = {{ 0 }};")
            elif x.tipo == "status":
                c.append(f"        enum os_status {x.nombre} = OS_OK;")
            else:
                c.append(f"        {_ctipo(x.tipo)} {x.nombre} = 0;")
        if op.reply:
            c.append(f"        {_tipo_ret(op)} st;")
        c.append("")
        if op.callers is not None:
            # Spec S9 (D-201): only the servers of callers.
            c.append(f"        if ({_cond_callers(op, srv)})")
            c.append("            " + ("return responder(req, rep, OS_ACCESS_DENIED, 1);"
                                       if op.reply else "return GEN_DEMUX_NO_REPLY;"))
        cond = [f"req->nwords != {nin}", f"req->nsegs != {nsegs}"]
        k = 0
        for x in op.entradas:
            if x.tipo == "bytes":
                i = segs[x.nombre]
                if not x.window:
                    cond.append(f"req->seg_len[{i}] > {x.max}u || req->seg_len[{i}] > gen_max_bytes()")
            else:
                fuera = _fuera(x.tipo, f"req->w[{k}]")
                if fuera:
                    cond.append(fuera)
                k += 1
        if vent is not None:
            i = segs[vent.nombre]
            w = k
            # Spec S11 (D-222, D-224): the window comes from the badge, never from the message.
            cond.append(f"req->w[{w}] > GEN_WINDOW_BYTES")
            cond.append(f"(req->w[{w}] != 0 && (req->seg_len[{i}] != 0 || !gen_ventana_valida(caller)))")
            cond.append(f"(req->w[{w}] == 0 && (req->seg_len[{i}] > {vent.max}u || req->seg_len[{i}] > gen_max_bytes()))")
        t = _palabra_total(op)
        if t is not None:
            # Spec S12, R1 (D-255, 2): the chunk lies inside the call.
            if vent is not None:
                largo = f"(req->w[{k}] != 0 ? req->w[{k}] : (gen_word_t)req->seg_len[{segs[vent.nombre]}])"
            else:
                bytes_in = next(x for x in op.entradas if x.tipo == "bytes")
                largo = f"(gen_word_t)req->seg_len[{segs[bytes_in.nombre]}]"
            cond.append(f"req->w[{t + 1}] > req->w[{t}] || {largo} > req->w[{t}] - req->w[{t + 1}]")
        c.append(f"        if ({' || '.join(cond)})")
        c.append("            " + (f"return responder(req, rep, {mal}, 1);"
                                   if op.reply else "return GEN_DEMUX_NO_REPLY;"))
        if vent is not None:
            i = segs[vent.nombre]
            c.append(f"        {vent.nombre}_v = req->w[{k}] != 0 ? (uint8_t *)GEN_WINDOW_SERVER(caller->pid, caller->tid) : req->seg[{i}];")
            c.append(f"        {vent.nombre}_n = req->w[{k}] != 0 ? (uint32_t)req->w[{k}] : req->seg_len[{i}];")
        args = ["caller"]
        k = 0
        for x in op.entradas:
            if x.tipo == "bytes" and x.window:
                args += [f"{x.nombre}_v", f"{x.nombre}_n"]
            elif x.tipo == "bytes":
                i = segs[x.nombre]
                args += [f"req->seg[{i}]", f"req->seg_len[{i}]"]
            else:
                args.append(_de_palabra(x.tipo, f"req->w[{k}]"))
                k += 1
        if t is not None:
            args += [_de_palabra("size", f"req->w[{t}]"), _de_palabra("size", f"req->w[{t + 1}]")]
        for x in op.salidas:
            if x.tipo == "bytes" and x.window:
                args += [f"{x.nombre}_v", f"{x.nombre}_n"]
            elif x.tipo == "bytes":
                i = segs[x.nombre]
                c.append(f"        {x.nombre}_cap = req->seg_len[{i}] < {x.max}u ? req->seg_len[{i}] : {x.max}u;")
                c.append(f"        if ({x.nombre}_cap > gen_max_bytes())")
                c.append(f"            {x.nombre}_cap = gen_max_bytes();")
                args += [f"req->seg[{i}]", f"{x.nombre}_cap", f"&{x.nombre}_len"]
            else:
                args.append(f"&{x.nombre}")
        llamada = f"{_nombre_impl(op)}({', '.join(args)})"
        if not op.reply:
            c.append(f"        {llamada};")
            c.append("        return GEN_DEMUX_NO_REPLY;")
            c.append("    }")
            continue
        c.append(f"        st = {llamada};")
        if op in diferidas:
            c.append("        if (gen_defer_taken())")
            c.append("            return GEN_DEMUX_NO_REPLY;  /* D-200: responde gen_..._reply */")
        c.append("#ifdef GEN_CHECK_STATUS")
        c.append("        if (!declarado(req->label, (uint32_t)st))")
        c.append("            gen_status_undeclared(req->label, (uint32_t)st);")
        c.append("#endif")
        for x in op.salidas:
            if x.tipo == "bytes" and x.window:
                i = segs[x.nombre]
                cuenta = op.campo_out(x.cuenta)
                valor = _a_palabra(cuenta.tipo, cuenta.nombre)
                c.append(f"        rep->seg_len[{i}] = req->w[{w}] != 0 ? 0 : ({valor} < {x.nombre}_n ? (uint32_t){valor} : {x.nombre}_n);")
            elif x.tipo == "bytes":
                i = segs[x.nombre]
                c.append(f"        rep->seg_len[{i}] = {x.nombre}_len < {x.nombre}_cap ? {x.nombre}_len : {x.nombre}_cap;")
            else:
                c.append(f"        rep->w[{wout[x.nombre]}] = {_a_palabra(x.tipo, x.nombre)};")
        for x in op.entradas:
            if x.tipo == "bytes":
                c.append(f"        rep->seg_len[{segs[x.nombre]}] = 0;")
        c.append(f"        return responder(req, rep, (uint32_t)st, {1 + len(wout)});")
        c.append("    }")
    c += [
        "    default:",
        f"        return responder(req, rep, {desconocida}, 1);",
        "    }",
        "}",
    ]
    for op in diferidas:
        wout = _palabras_out(op)
        c += [
            "",
            _prototipo_defer(op),
            "{",
            "    return gen_defer_save(caller);",
            "}",
            "",
            _prototipo_reply(op),
            "{",
            "    struct gen_msg rep;",
            "    unsigned i;",
            "",
            f"    rep.label = 0x{op.etiqueta:04X}u;",
            f"    rep.nwords = {1 + len(wout)}u;",
            "    rep.nsegs = 0;",
            "    for (i = 0; i < GEN_MSG_WORDS; i++)",
            "        rep.w[i] = 0;",
            "    for (i = 0; i < GEN_MSG_SEGS; i++) {",
            "        rep.seg[i] = 0;",
            "        rep.seg_len[i] = 0;",
            "    }",
            "    rep.w[0] = (gen_word_t)st;",
        ]
        for x in op.salidas:
            if x.tipo != "bytes":
                c.append(f"    rep.w[{wout[x.nombre]}] = {_a_palabra(x.tipo, x.nombre)};")
        bytes_vent = [x for x in op.salidas if x.tipo == "bytes" and x.window]
        if bytes_vent:
            # Spec H7, R4 (D-296, 2): the bytes in the message, as the synchronous reply.
            segs = _segmentos(op)
            x = bytes_vent[0]
            c += [f"    rep.nsegs = {len(segs)}u;",
                  f"    rep.seg[{segs[x.nombre]}] = (uint8_t *){x.nombre};",
                  f"    rep.seg_len[{segs[x.nombre]}] = {x.nombre}_len;"]
        c += ["    gen_defer_reply(token, &rep);", "}"]
    base = f"servers/{servidor}/gen_{s.nombre}_demux"
    return {
        f"{base}.h": _h(nombre_h, "\n".join(h), ('"gen_transport.h"',)),
        f"{base}.c": "\n".join(c) + "\n",
    }


def _cliente(s):
    nombre_h = f"gen_{s.nombre}_client.h"
    usa_ruta = any(op.route or op.invalida for op in s.operaciones)
    if s.protocolo:
        quien = ("Las operaciones con route reciben el índice del handle y llaman al\n"
                 " * dueño que da la caché (D-123); las demás reciben el servidor.")
    else:
        quien = f"Llaman al servidor {s.servidor}."
    h = [f"/*\n * Stubs cliente del {'protocolo' if s.protocolo else 'servicio'} {s.nombre} (Spec S2, R5;"
         " enmienda S8).\n"
         f" * {quien}\n"
         " * Devuelven el estado de la operación ("
         + ("neutro, D-128" if s.capa == "core" else "APIRET") + "); si un bytes no cabe\n"
         " * en un mensaje o la respuesta llega mal formada, "
         + ("OS_INVALID_ARGUMENT u OS_INTERNAL" if s.capa == "core" else "ERROR_INVALID_PARAMETER") + ".\n */", ""]
    # Spec H7, R2 (D-292, 2): no client stub for OP_VENTANA_OS2, which only the
    # monitor calls for an OS/2 thread (the personality rejects other callers).
    ops_cliente = [op for op in s.operaciones if op.nombre_completo != OP_VENTANA_OS2]
    h += [f"{_prototipo_cliente(op)};" for op in ops_cliente]
    c = [
        CABECERA,
        f'#include "{nombre_h}"',
        '#include "gen_errors.h"',
    ]
    if any(op.ventana is not None for op in s.operaciones):
        c.append('#include "gen_cspace.h"')
    if usa_ruta:
        c.append('#include "gen_route.h"')
    con_bytes = any(x.tipo == "bytes" for op in s.operaciones for x in op.entradas + op.salidas)
    c.append("")
    if con_bytes:
        c += [
            "static inline void copiar(void *dst, const void *src, uint32_t n)",
            "{",
            "    uint8_t *d = dst;",
            "    const uint8_t *s = src;",
            "",
            "    if (d == s)",
            "        return;",
            "    while (n--)",
            "        *d++ = *s++;",
            "}",
            "",
        ]
    c += [
        "static void iniciar(struct gen_msg *m, uint32_t label)",
        "{",
        "    unsigned i;",
        "",
        "    m->label = label;",
        "    m->nwords = 0;",
        "    m->nsegs = 0;",
        "    for (i = 0; i < GEN_MSG_WORDS; i++)",
        "        m->w[i] = 0;",
        "    for (i = 0; i < GEN_MSG_SEGS; i++) {",
        "        m->seg[i] = 0;",
        "        m->seg_len[i] = 0;",
        "    }",
        "}",
        "",
    ]
    if con_bytes:
        c += [
            "static inline uint32_t menor(uint32_t a, uint32_t b)",
            "{",
            "    return a < b ? a : b;",
            "}",
            "",
        ]
    for op in ops_cliente:
        if op.ventana is not None:
            c += _cliente_ventana(s, op)
            continue
        segs = _segmentos(op)
        win = _palabras_in(op)
        wout = _palabras_out(op)
        mal = _st(op, "INVALID_ARGUMENT")
        roto = _st(op, "INTERNAL")
        c.append(_prototipo_cliente(op))
        c.append("{")
        c.append("    struct gen_msg req" + (", rep;" if op.reply else ";"))
        for x in op.salidas:
            if x.tipo == "bytes":
                c.append(f"    uint32_t cap_{x.nombre} = menor(menor({x.nombre}_cap, {x.max}u), gen_max_bytes());")
        c.append("")
        for x in op.entradas:
            if x.tipo == "bytes":
                c.append(f"    if ({x.nombre}_len > menor({x.max}u, gen_max_bytes()))")
                c.append("        return" + (f" {mal};" if op.reply else ";"))
        c.append(f"    iniciar(&req, 0x{op.etiqueta:04X}u);")
        for x in op.entradas:
            if x.tipo == "bytes":
                i = segs[x.nombre]
                c.append(f"    req.seg[{i}] = gen_seg_buf({i});")
                c.append(f"    copiar(req.seg[{i}], {x.nombre}, {x.nombre}_len);")
                c.append(f"    req.seg_len[{i}] = {x.nombre}_len;")
            elif x.nombre == op.route:
                c.append(f"    req.w[req.nwords++] = 0;  /* handle de {x.nombre}: lo completa gen_call_route */")
            else:
                c.append(f"    req.w[req.nwords++] = {_a_palabra(x.tipo, x.nombre)};")
        if op.extension:
            # Spec S12, R1 (D-255, 2): a single message is a single chunk.
            bytes_in = next(x for x in op.entradas if x.tipo == "bytes")
            c.append(f"    req.w[req.nwords++] = {bytes_in.nombre}_len;  /* {op.extension[0]} */")
            c.append(f"    req.w[req.nwords++] = 0;  /* {op.extension[1]} */")
        for x in op.salidas:
            if x.tipo == "bytes":
                i = segs[x.nombre]
                c.append(f"    req.seg[{i}] = gen_seg_buf({i});")
                c.append(f"    req.seg_len[{i}] = cap_{x.nombre};")
        if segs:
            c.append(f"    req.nsegs = {len(segs)};")
        if s.protocolo and not op.route:
            destino = "(enum gen_server)server"
        elif s.protocolo:
            destino = None
        else:
            destino = _servidor_c(s.servidor)
        if not op.reply:
            c.append(f"    gen_send({destino}, &req);")
            c.append("}")
            c.append("")
            continue
        if destino is None:
            c.append(f"    gen_call_route({op.route}, {win[op.route]}, {RUTA_DUENO}, &req, &rep);")
        else:
            c.append(f"    gen_call({destino}, &req, &rep);")
        # Malformed reply: no status or, with OK, missing outputs.
        cond = ["rep.nwords == 0"]
        cond.append(f"(rep.w[0] == 0 && rep.nwords < {1 + len(wout)})")
        for x in op.salidas:
            if x.tipo != "bytes":
                fuera = _fuera(x.tipo, f"rep.w[{wout[x.nombre]}]")
                if fuera:
                    cond.append(f"(rep.nwords > {wout[x.nombre]} && {fuera})")
        if op.neutra:
            cond.append("rep.w[0] > 0x7FFFFFFFu")
        else:
            cond.append("rep.w[0] > 0xFFFFFFFFu")
        c.append(f"    if ({' || '.join(cond)})")
        c.append(f"        return {roto};")
        for x in op.salidas:
            if x.tipo == "bytes":
                i = segs[x.nombre]
                c.append(f"    if (rep.seg_len[{i}] < cap_{x.nombre})")
                c.append(f"        cap_{x.nombre} = rep.seg_len[{i}];")
                c.append(f"    copiar({x.nombre}, gen_seg_buf({i}), cap_{x.nombre});")
                c.append(f"    if ({x.nombre}_len)")
                c.append(f"        *{x.nombre}_len = cap_{x.nombre};")
            else:
                c.append(f"    if ({x.nombre})")
                c.append(f"        *{x.nombre} = {_de_palabra(x.tipo, f'rep.w[{wout[x.nombre]}]')};")
        if op.invalida:
            c.append("    if (rep.w[0] == 0)")
            c.append(f"        objclient_forget(os_handle_index({op.invalida}));  /* D-123 */")
        c.append(f"    return ({_tipo_ret(op)})rep.w[0];")
        c.append("}")
        c.append("")
    base = f"client/gen_{s.nombre}_client"
    return {
        f"{base}.h": _h(nombre_h, "\n".join(h), ('"gen_transport.h"',)),
        f"{base}.c": "\n".join(c).rstrip("\n") + "\n",
    }


def _cliente_ventana(s, op):
    """Client stub of an operation with window (Spec S11; D-101, D-224): the same
    chunks as the monitor, on the window of the calling native thread."""
    vent = op.ventana
    entrada = vent in op.entradas
    segs = _segmentos(op)
    win = _palabras_in(op)
    wout = _palabras_out(op)
    i = segs[vent.nombre]
    w = len(win)
    nombre_cuenta = op.suma or vent.cuenta
    palabra = wout[nombre_cuenta] if nombre_cuenta else None
    mal = _st(op, "INVALID_ARGUMENT")
    roto = _st(op, "INTERNAL")
    total = f"{vent.nombre}_len" if entrada else f"{vent.nombre}_cap"
    c = [_prototipo_cliente(op), "{", "    struct gen_msg req, rep;", "    uint8_t *v_ven = gen_client_window();",
         "    uint64_t v_suma = 0, v_parte;", "    uint32_t v_hecho = 0, v_n;", "    int v_via;", ""]
    if not op.suma:
        c += [f"    if ({total} > GEN_WINDOW_BYTES)", f"        return {mal};"]
    c.append(f"    iniciar(&req, 0x{op.etiqueta:04X}u);")
    for x in op.entradas:
        if x.tipo == "bytes":
            continue
        if x.nombre == op.route:
            c.append(f"    req.w[req.nwords++] = 0;  /* handle de {x.nombre}: lo completa gen_call_route */")
        else:
            c.append(f"    req.w[req.nwords++] = {_a_palabra(x.tipo, x.nombre)};")
    c.append(f"    req.w[req.nwords++] = 0;  /* longitud por la ventana (D-224) */")
    t = _palabra_total(op)
    if t is not None:
        c += [f"    req.w[req.nwords++] = {total};  /* {op.extension[0]}: total de la llamada (Spec S12, D-255) */",
              f"    req.w[req.nwords++] = 0;  /* {op.extension[1]}: desplazamiento del trozo */"]
    c += [f"    req.seg[{i}] = gen_seg_buf({i});", f"    req.nsegs = {len(segs)};", "    do {",
          f"        v_n = {total} - v_hecho < GEN_WINDOW_BYTES ? {total} - v_hecho : GEN_WINDOW_BYTES;",
          "        v_via = v_n > GEN_WINDOW_THRESHOLD;", "        if (v_via && v_ven == 0)", f"            return {mal};"]
    if entrada:
        c.append(f"        copiar(v_via ? v_ven : req.seg[{i}], (const uint8_t *){vent.nombre} + v_hecho, v_n);")
    c += [f"        req.w[{w}] = v_via ? v_n : 0;", f"        req.seg_len[{i}] = v_via ? 0 : v_n;"]
    if t is not None:
        c.append(f"        req.w[{t + 1}] = v_hecho;")
    if s.protocolo and not op.route:
        c.append("        gen_call((enum gen_server)server, &req, &rep);")
    elif s.protocolo:
        c.append(f"        gen_call_route({op.route}, {win[op.route]}, {RUTA_DUENO}, &req, &rep);")
    else:
        c.append(f"        gen_call({_servidor_c(s.servidor)}, &req, &rep);")
    # BUG-005: no status or, with OK, missing outputs, as in _cliente (D-128).
    cond = ["rep.nwords == 0", f"(rep.w[0] == 0 && rep.nwords < {1 + len(wout)})"]
    for x in op.salidas:
        if x.tipo != "bytes":
            fuera = _fuera(x.tipo, f"rep.w[{wout[x.nombre]}]")
            if fuera:
                cond.append(f"(rep.nwords > {wout[x.nombre]} && {fuera})")
    c += [f"        if ({' || '.join(cond)})", f"            return {roto};"]
    if palabra is None:
        c.append("        v_parte = v_n;")
    else:
        c.append(f"        v_parte = rep.nwords > {palabra} ? rep.w[{palabra}] : 0;")
    if not entrada:
        # BUG-006: in the message, only the bytes the reply carries are copied.
        c += ["        if (rep.w[0] == 0) {",
              f"            if (v_parte > v_n || (!v_via && (rep.nsegs <= {i} || rep.seg_len[{i}] < v_parte)))",
              f"                return {roto};",
              f"            copiar((uint8_t *){vent.nombre} + v_hecho, v_via ? v_ven : gen_seg_buf({i}), (uint32_t)v_parte);",
              "        }"]
    c += ["        v_suma += v_parte;", "        v_hecho += v_n;"]
    if op.suma:
        cond = f"rep.nwords > {palabra} && rep.w[0] == 0 && v_parte >= v_n && v_hecho < {total}"
    else:
        cond = "0"
    c += [f"    }} while ({cond});"]
    if op.neutra:
        c.append(f"    if (rep.w[0] > 0x7FFFFFFFu)")
    else:
        c.append(f"    if (rep.w[0] > 0xFFFFFFFFu)")
    c.append(f"        return {roto};")
    if op.neutra:
        c += ["    if (rep.w[0] != 0)", f"        return ({_tipo_ret(op)})rep.w[0];"]
    for x in op.salidas:
        if x.tipo == "bytes":
            continue
        c.append(f"    if ({x.nombre})")
        valor = "v_suma" if x.nombre == nombre_cuenta else f"rep.w[{wout[x.nombre]}]"
        c.append(f"        *{x.nombre} = {_de_palabra(x.tipo, valor)};")
    if op.invalida:
        c += ["    if (rep.w[0] == 0)", f"        objclient_forget(os_handle_index({op.invalida}));  /* D-123 */"]
    c += [f"    return ({_tipo_ret(op)})rep.w[0];", "}", ""]
    return c


def servicios(m):
    salida = {}
    for s in m.servicios:
        for servidor in _servicio_impl(m, s):
            salida.update(_demux(s, servidor, m.servidores))
        salida.update(_cliente(s))
        salida.update(_constantes(s))
    return salida


def _constantes(s):
    """Spec H7, R1 (D-281): the named constants of a service, without other headers."""
    if not s.constantes:
        return {}
    nombre_h = f"gen_{s.nombre}_const.h"
    cuerpo = [f"/*\n * Constantes del {'protocolo' if s.protocolo else 'servicio'} {s.nombre} ({s.archivo};"
              " Spec H7, R1; D-281).\n */", ""]
    cuerpo += [f"#define GEN_{s.nombre.upper()}_{n} 0x{v:X}u" for n, v in s.constantes]
    return {f"include/{nombre_h}": _h(nombre_h, "\n".join(cuerpo))}


# --- CSpace layout (amendment S3, E4) ---------------------------------------------


def cspace(m):
    srv = m.servidores
    reg = {n: (p, u) for n, p, u in regiones_cspace(srv)}
    pers = srv.personalidad()
    bits = "\n".join(f"#define GEN_CNODE_BITS_{s.nombre.upper()} {s.cnode_bits}" for s in srv.servidores)
    bancos = "\n".join(f"#define GEN_DEFERRED_SLOTS_{s.nombre.upper()} {s.deferred_slots}" for s in srv.servidores)
    pilas = "\n".join(f"#define GEN_REQUEST_STACKS_{s.nombre.upper()} {s.request_stacks[0]}\n"
                      f"#define GEN_REQUEST_STACK_BYTES_{s.nombre.upper()} {s.request_stacks[1]:#x}ull"
                      for s in srv.servidores if s.request_stacks[0]) or "/* (ningún servidor declara request_stacks) */"
    nombres = {"critical_reserve": "CRITICAL", "space_quota": "QUOTA", "critical_slots": "SLOTS"}
    politica = "\n".join(
        f"#define GEN_POLICY_{nombres[k]}_PERCENT {p.percent}\n"
        f"#define GEN_POLICY_{nombres[k]}_MIN {p.minimo}ull\n"
        f"#define GEN_POLICY_{nombres[k]}_MAX {p.maximo:#x}ull"
        for k, p in srv.memory_policy.items())
    ventanas = ", ".join(str(s.id) for s in srv.con_ventana()) or "0"
    irqs = "\n".join(f"#define GEN_IRQ_IOAPIC_{s.nombre.upper()} {s.irq[0]}\n#define GEN_IRQ_PIN_{s.nombre.upper()} {s.irq[1]}"
                     for s in srv.servidores if s.irq) or "/* (ningún servidor declara irq) */"
    # Maintenance after H8 (pending 5 of its close): one name per range of
    # ioports, from the first port of the range, so that a backend finds its
    # ports by what they are and not by the position of the range.
    puertos = "\n".join(f"#define GEN_SLOT_IOPORT_{s.nombre.upper()}_{p:X} GEN_SLOT_IOPORT_RANGE({k})"
                         for s in srv.servidores for k, (p, _u) in enumerate(s.ioports)) \
        or "/* (ningún servidor declara ioports) */"
    devmem = "\n".join(f"#define GEN_DEVMEM_PADDR_{s.nombre.upper()} {s.device_memory[0]:#x}ull\n"
                       f"#define GEN_DEVMEM_BYTES_{s.nombre.upper()} {s.device_memory[1] + 1 - s.device_memory[0]:#x}ull"
                       for s in srv.servidores if s.device_memory) or "/* (ningún servidor declara device_memory) */"
    h = f"""\
/*
 * Disposición del CSpace de cada tarea y servidor (Spec S2, enmienda S3, E4;
 * D-55, D-56, D-57). CNode de 2^{CNODE_BITS} ranuras en las tareas; un servidor
 * puede tener más (GEN_CNODE_BITS_<SERVIDOR>). Los servidores usan tid = 0.
 */

#define GEN_CNODE_BITS {CNODE_BITS}
#define GEN_CNODE_SLOTS {1 << CNODE_BITS}

/* Límites (servers.toml). */
#define GEN_MAX_TASKS {srv.max_tasks}
#define GEN_MAX_THREADS {srv.max_threads}
#define GEN_TASK_UNTYPED_BITS {srv.task_untyped_bits}
#define GEN_POOL_MAX {POOL_MAX}
#define GEN_MAX_HANDLES {srv.max_handles}  /* enmienda S8: índices 0 .. GEN_MAX_HANDLES - 1 (D-124) */

/* Ranuras fijas. */
#define GEN_SLOT_CNODE {reg["CNODE"][0]}
#define GEN_SLOT_VSPACE {reg["VSPACE"][0]}
#define GEN_SLOT_BOOT {reg["BOOT"][0]}
#define GEN_SLOT_ENDPOINT {reg["ENDPOINT"][0]}
#define GEN_SLOT_IOPORT {reg["IOPORT"][0]}
#define GEN_SLOT_IRQ {reg["IRQ"][0]}  /* Spec ST: servidores con irq */

/* Spec ST: rango i de ioports (0 en GEN_SLOT_IOPORT, los demás en IOPORT_EXTRA). */
#define GEN_IOPORT_MAX {IOPORT_MAX}
#define GEN_SLOT_IOPORT_RANGE(i) ((i) == 0 ? GEN_SLOT_IOPORT : {reg["IOPORT_EXTRA"][0]} + (i) - 1)

/* Ranuras por hilo, por servidor y, en memoria, por proceso y del pool. */
#define GEN_SLOT_FAULT(tid) ({reg["FAULT"][0]} + (tid))
#define GEN_SLOT_SERVER(tid, id) ({reg["SERVER"][0]} + (tid) * 16 + (id))
#define GEN_SLOT_NOTIFY(tid) ({reg["NOTIFY"][0]} + (tid))
#define GEN_SLOT_VCPU(tid) ({reg["VCPU"][0]} + (tid))  /* solo tareas OS/2 (D-95) */
#define GEN_SLOT_GUEST_SPACE(pid) ({reg["PROC"][0]} + (pid) * 2)
#define GEN_SLOT_PROC_VSPACE(pid) ({reg["PROC"][0] + 1} + (pid) * 2)
#define GEN_SLOT_POOL(i) ({reg["POOL"][0]} + (i))

/*
 * Enmienda S5 (D-82, D-83): radix del CNode de cada servidor, ventana de carga
 * y ranura 6 de memoria con el VSpace de la personalidad.
 */
{bits}
#define GEN_LOAD_WINDOW_BITS {srv.load_window_bits}
#define GEN_SLOT_PERSONALITY_VSPACE {reg["PERSONALITY_VSPACE"][0]}
#define GEN_SERVER_PERSONALITY {pers.id if pers else 0}

/*
 * Spec S9 (D-199, D-200): procesos de proc y de la personalidad, y banco de
 * respuestas diferidas de cada servidor, desde la ranura GEN_SLOT_DEFERRED(0).
 */
#define GEN_MAX_PROCS {srv.max_procs}
#define GEN_OS2_MAX_PROCS {srv.os2_max_procs}
#define GEN_OS2_MAX_SEMS {srv.os2_max_sems}
#define GEN_SLOT_DEFERRED(i) ({reg["DEFERRED"][0]} + (i))
/* En proc: notificación de cada servidor dueño, por id, con KAL42_NOTIFY_PROC. */
#define GEN_SLOT_NOTIFY_OWNER(id) ({reg["NOTIFY_OWNER"][0]} + (id))
/* En time: notificación de cada servidor cliente de time.alarm, por id, con KAL42_NOTIFY_ALARM (SM, R1). */
#define GEN_SLOT_NOTIFY_ALARM(id) ({reg["NOTIFY_ALARM"][0]} + (id))
/* In console: notification of every break client server, by id, with KAL42_NOTIFY_BREAK (Spec H10, H10d). */
#define GEN_SLOT_NOTIFY_BREAK(id) ({reg["NOTIFY_BREAK"][0]} + (id))
#define GEN_DEFERRED_MAX {reg["DEFERRED"][1] - reg["DEFERRED"][0] + 1}
{bancos}

/*
 * Spec SR, R1 (D-358): stacks of the requests of a server. Stack i ends at
 * GEN_REQUEST_STACKS + (i + 1) * GEN_REQUEST_STACK_STRIDE; below its bytes the
 * step is not mapped, so an overflow is a fault of the server and not a write in
 * the stack of another request.
 */
#define GEN_REQUEST_STACKS {PILAS_PETICION:#x}ull
#define GEN_REQUEST_STACK_STRIDE {PILA_PETICION_PASO:#x}ull
{pilas}

/*
 * Rango de ioports de cada servidor por nombre (mantenimiento posterior a H8):
 * GEN_SLOT_IOPORT_<SERVIDOR>_<PRIMER PUERTO> es la ranura de ese rango.
 */
{puertos}

/* Spec ST: interrupción de cada servidor con irq (IOAPIC y pin de servers.toml). */
{irqs}

/*
 * Spec H8, R3: memoria de dispositivo de cada servidor con device_memory
 * (rango físico de servers.toml), mapeada por la root task sin caché en
 * KAL42_DEVMEM_BASE de ese servidor.
 */
{devmem}

/*
 * Enmienda E1 de ST (D-215): intervalo del tic OS/2 en décimas de ms, única
 * fuente de QSV_TIMER_INTERVAL y del período de la cuadrícula de tics.
 */
#define GEN_OS2_TIMER_INTERVAL {srv.os2_timer_interval}

/*
 * Spec S11 (D-221, D-222): ventana de transferencia de una ranura de hilo: en la
 * tarea, GEN_WINDOW_TASK(k); en un servidor con window, GEN_WINDOW_SERVER(pid, k).
 * GEN_WINDOW_N servidores con window, sus ids en GEN_WINDOW_SERVERS y su VSpace
 * en memoria en GEN_SLOT_WINDOW_VSPACE(id).
 */
#define GEN_WINDOW_BITS {srv.window_bits}
#define GEN_WINDOW_BYTES (1u << GEN_WINDOW_BITS)
#define GEN_WINDOW_PAGES (GEN_WINDOW_BYTES / 0x1000u)
#define GEN_WINDOW_STEP {VENTANA_PASO:#x}ull
#define GEN_WINDOW_TASK_BASE {VENTANA_TAREA:#x}ull
#define GEN_WINDOW_SERVER_BASE {VENTANA_SERVIDOR:#x}ull
#define GEN_WINDOW_TASK(k) (GEN_WINDOW_TASK_BASE + (uint64_t)(k) * GEN_WINDOW_STEP)
#define GEN_WINDOW_SERVER(pid, k) \\
    (GEN_WINDOW_SERVER_BASE + ((uint64_t)(pid) * GEN_MAX_THREADS + (uint64_t)(k)) * GEN_WINDOW_STEP)
#define GEN_WINDOW_TASK_PTR(k) ((uint8_t *)GEN_WINDOW_TASK(k))
#define GEN_WINDOW_THRESHOLD {srv.window_threshold}u  /* hasta aquí, en el mensaje (D-224) */
#define GEN_FILES_SPACE {srv.files_space}ull  /* bytes de datos del servidor files (Spec S12, D-255) */
#define GEN_PIPES_SPACE {srv.pipes_space}u  /* bytes de los búferes del servidor pipes (Spec H7, R4; D-295, 5) */
#define GEN_PIPES_MAX {srv.pipes_max}u  /* pipes del servidor pipes (Spec H7, R4; D-295, 5) */
#define GEN_OS2_MODULE_SPACE {srv.os2_module_space}u  /* reserva de bytes de módulos de os2 (Spec H10, H10a; D-343) */
#define GEN_WINDOW_N {len(srv.con_ventana())}
#define GEN_WINDOW_SERVERS {{ {ventanas} }}
#define GEN_SLOT_WINDOW_VSPACE(id) ({reg["WINDOW_VSPACE"][0]} + (id))

/*
 * Spec S10, R4 (D-211): presupuestos de [memory_policy] para memoria. Valor
 * efectivo = min(max(base × PERCENT / 100, MIN), MAX); CRITICAL y QUOTA en
 * bytes, SLOTS en ranuras.
 */
{politica}
"""
    return {"include/gen_cspace.h": _h("gen_cspace.h", h)}


# --- Root task boot table (amendment S3, E5) ------------------------------------


def _literal(texto):
    """C string literal of printable ASCII text (validated by modelo)."""
    return '"' + texto.replace("\\", "\\\\").replace('"', '\\"') + '"'


def _mascara(clientes):
    return " | ".join(f"GEN_CLIENT(GEN_KIND_{c.upper()})" for c in clientes) or "0"


def tabla_arranque(m):
    srv = m.servidores
    alarma = clientes_alarma(srv, m.servicios)
    ruptura = clientes_ruptura(srv, m.servicios)
    h = """\
/*
 * Tabla de arranque de la root task (Spec S2, enmienda S3, E5; D-53, D-57).
 * Servidores en orden de arranque y límites. La root task la recorre sin
 * conocer los servidores por nombre. Desde S9 (D-197) crea solo servidores:
 * los procesos de arranque están en la tabla de proc (gen_proc_table.h).
 */

/* Bit de un tipo de llamador en la máscara de clientes. */
#define GEN_CLIENT(kind) (1u << (kind))

struct gen_boot_server {
    const char *name;
    uint32_t id;
    const char *elf;           /* entrada del CPIO */
    uint32_t boot_order;
    uint32_t priority;
    uint32_t clients;          /* máscara de GEN_CLIENT(GEN_KIND_*) */
    uint32_t pool_percent;     /* 0 si no recibe el pool de Untyped */
    uint32_t n_ioports;        /* rangos de E/S, en GEN_SLOT_IOPORT_RANGE(i) (Spec ST) */
    struct {
        uint32_t first, last;
    } ioports[GEN_IOPORT_MAX];
    uint32_t has_irq;          /* Spec ST: IRQ del IOAPIC en GEN_SLOT_IRQ */
    uint32_t irq_ioapic, irq_pin;
    uint32_t has_devmem;       /* Spec H8, R3: memoria de dispositivo en KAL42_DEVMEM_BASE */
    uint64_t devmem_first, devmem_last;   /* rango físico, con el último byte incluido */
    uint32_t clock_writer;     /* Spec ST: escribe la página de hora (servidor time, D-190) */
    uint32_t personality;
    uint32_t alarm_client;     /* SM, R1: puede llamar a time.alarm (D-218); time recibe su aviso */
    uint32_t break_client;     /* Spec H10, H10d: may call text.break_subscribe; console gets its notification */
    uint32_t window;           /* Spec S11: memoria mapea en él las ventanas de sus llamadores (D-222) */
    uint32_t bootfs;
    uint32_t cnode_bits;       /* radix de su CNode (enmienda S5) */
    uint32_t untyped_bits;     /* tamaño de su Untyped propio (enmienda S5) */
    uint32_t request_stacks;   /* Spec SR, R1: pilas de peticiones, desde GEN_REQUEST_STACKS */
    uint32_t request_stack_bytes;
};

/* Root task como servidor de la IDL «root». */
#define GEN_ROOT_ID @ROOT_ID@u
#define GEN_ROOT_CLIENTS (@ROOT_CLIENTS@)

#define GEN_BOOT_NSERVERS @NSRV@u

extern const struct gen_boot_server gen_boot_servers[GEN_BOOT_NSERVERS];

/*
 * Arranque de la personalidad (Spec S6b, R1; D-147, D-152): programas del
 * bootfs que lanza en serie (startup) y cadenas del entorno (startup_env).
 * Las dos listas terminan con 0.
 */
#define GEN_STARTUP_MAX @MAXSTARTUP@u
#define GEN_STARTUP_N @NSTARTUP@u
#define GEN_STARTUP_ENV_N @NENV@u
/* Spec S9 (D-201): 1 si startup se lanza en paralelo, 0 si en serie. */
#define GEN_STARTUP_PARALLEL @PARALELO@u

extern const char *const gen_startup[GEN_STARTUP_N + 1];
extern const char *const gen_startup_env[GEN_STARTUP_ENV_N + 1];

/* Spec H10, H10a (D-343, 7): LIBPATH de la personalidad, raíces «X:\\», terminada en 0. */
#define GEN_LIBPATH_N @NLIBPATH@u
extern const char *const gen_libpath[GEN_LIBPATH_N + 1];

/* Spec H10, H10b (D-288, precision of D-344): the volume of files of each letter, A: first; 0 without one. */
#define GEN_DRIVES 26u
extern const char *const gen_drive_volume[GEN_DRIVES];
"""
    pers = srv.personalidad()
    startup = pers.startup if pers else []
    entorno = pers.startup_env if pers else []
    libpath = pers.libpath if pers else []
    for clave, valor in (("@ROOT_ID@", srv.root.id), ("@ROOT_CLIENTS@", _mascara(srv.root.clientes)),
                         ("@NSRV@", len(srv.servidores)),
                         ("@MAXSTARTUP@", MAX_STARTUP), ("@NSTARTUP@", len(startup)), ("@NENV@", len(entorno)),
                         ("@NLIBPATH@", len(libpath)),
                         ("@PARALELO@", int(pers is not None and pers.startup_mode == "parallel"))):
        h = h.replace(clave, str(valor))
    c = [CABECERA, '#include "gen_boot_table.h"', "", "const struct gen_boot_server gen_boot_servers[GEN_BOOT_NSERVERS] = {"]
    for s in srv.servidores:
        rangos = ", ".join(f"{{ 0x{p:X}, 0x{u:X} }}" for p, u in s.ioports) or "{ 0, 0 }"
        ioapic, pin = s.irq if s.irq else (0, 0)
        c += [
            "    {",
            f'        .name = "{s.nombre}",',
            f"        .id = {s.id},",
            f'        .elf = "{s.elf}",',
            f"        .boot_order = {s.boot_order},",
            f"        .priority = {s.prioridad},",
            f"        .clients = {_mascara(s.clientes)},",
            f"        .pool_percent = {s.pool_percent or 0},",
            f"        .n_ioports = {len(s.ioports)},",
            f"        .ioports = {{ {rangos} }},",
            f"        .has_irq = {1 if s.irq else 0},",
            f"        .irq_ioapic = {ioapic},",
            f"        .irq_pin = {pin},",
            f"        .has_devmem = {1 if s.device_memory else 0},",
            f"        .devmem_first = 0x{(s.device_memory or (0, 0))[0]:X}ull,",
            f"        .devmem_last = 0x{(s.device_memory or (0, 0))[1]:X}ull,",
            f"        .clock_writer = {int(s.nombre == SERVIDOR_TIME)},",
            f"        .personality = {int(s.personality)},",
            f"        .alarm_client = {int(s.nombre in alarma)},",
            f"        .break_client = {int(s.nombre in ruptura)},",
            f"        .window = {int(s.window)},",
            f"        .bootfs = {int(s.bootfs)},",
            f"        .cnode_bits = {s.cnode_bits},",
            f"        .untyped_bits = {s.untyped_bits},",
            f"        .request_stacks = {s.request_stacks[0]},",
            f"        .request_stack_bytes = {s.request_stacks[1]:#x},",
            "    },",
        ]
    c += ["};"]
    c += ["", "const char *const gen_startup[GEN_STARTUP_N + 1] = {"]
    c += [f"    {_literal(n)}," for n in startup]
    c += ["    0,", "};", "", "const char *const gen_startup_env[GEN_STARTUP_ENV_N + 1] = {"]
    c += [f"    {_literal(n)}," for n in entorno]
    c += ["    0,", "};", "", "const char *const gen_libpath[GEN_LIBPATH_N + 1] = {"]
    c += [f"    {_literal(n)}," for n in libpath]
    c += ["    0,", "};"]
    unidades = (pers.drives if pers and pers.drives else DRIVES_D288) if pers else {}
    c += ["", "const char *const gen_drive_volume[GEN_DRIVES] = {"]
    c += [f"    {_literal(unidades[chr(65 + i)]) if chr(65 + i) in unidades else '0'},   /* {chr(65 + i)}: */"
          for i in range(26)]
    c += ["};"]
    return {
        "roottask/gen_boot_table.h": _h("gen_boot_table.h", h, ("<stdint.h>", '"gen_cspace.h"', '"gen_transport.h"')),
        "roottask/gen_boot_table.c": "\n".join(c) + "\n",
    }


# --- Table of the process server (Spec S9) -----------------------------------


def tabla_proc(m):
    """Boot processes and proclife participants of proc (D-197, D-198)."""
    srv = m.servidores
    proc = srv.proc()
    if proc is None:
        return {}
    participantes = sorted((s for s in srv.servidores if s.exit_order is not None), key=lambda s: s.exit_order)
    h = """\
/*
 * Tabla del servidor de procesos (Spec S9; D-197, D-198): procesos de
 * arranque de servers.toml, que proc lanza en orden, sin padre y como su
 * dueño, y participantes de proclife en el orden de exit_order.
 */

struct gen_proc_boot_task {
    const char *name;
    const char *elf;           /* entrada del CPIO */
    uint32_t priority;
};

#define GEN_PROC_NBOOT @NBOOT@u
#define GEN_PROCLIFE_N @NPART@u

/* Termina con name = 0. */
extern const struct gen_proc_boot_task gen_proc_boot_tasks[GEN_PROC_NBOOT + 1];

/* Ids de los servidores que implementan proclife, en orden de exit_order. */
extern const uint32_t gen_proclife_order[GEN_PROCLIFE_N + 1];
"""
    h = h.replace("@NBOOT@", str(len(srv.boot_tasks))).replace("@NPART@", str(len(participantes)))
    c = [CABECERA, '#include "gen_proc_table.h"', "",
         "const struct gen_proc_boot_task gen_proc_boot_tasks[GEN_PROC_NBOOT + 1] = {"]
    c += [f'    {{ "{t.nombre}", "{t.elf}", {t.prioridad} }},' for t in srv.boot_tasks]
    c += ["    { 0, 0, 0 },", "};", "", "/* Termina con 0. */",
          "const uint32_t gen_proclife_order[GEN_PROCLIFE_N + 1] = {"]
    c += [f"    {_servidor_c(s.nombre)},  /* exit_order {s.exit_order} */" for s in participantes]
    c += ["    0,", "};"]
    base = f"servers/{proc.nombre}/gen_proc_table"
    return {
        f"{base}.h": _h("gen_proc_table.h", h, ("<stdint.h>", '"gen_transport.h"')),
        f"{base}.c": "\n".join(c) + "\n",
    }


# --- Constant table (R6) -------------------------------------------------------


def constantes_mapa(m):
    """Spec H7, R3 (D-294, 3): the [[constant]] of every map file, one header per DLL."""
    salida = {}
    for d in m.dlls:
        if not d.constantes:
            continue
        nombre_h = f"gen_{d.nombre.lower()}_const.h"
        cuerpo = [f"/*\n * Constantes de la fachada {d.nombre} ({d.archivo}; Spec H7, R3; D-294).\n */", ""]
        for n, v, fuente in d.constantes:
            cuerpo += [f"/* {fuente} */", f"#define GEN_{d.nombre.upper()}_{n} 0x{v:X}u"]
        salida[f"include/{nombre_h}"] = _h(nombre_h, "\n".join(cuerpo))
    return salida


def constantes(m):
    h = """\
/*
 * Constantes absolutas de las DLL del invitado (Spec S2, R6; D-42). El loader
 * (S6a) las usa para resolver importaciones absolutas.
 */

/*
 * Rango de los ordinales privados (Spec S6b, R1): protocolo entre el servidor
 * OS/2 y el trampolín de DOSCALLS. Ningún módulo puede importarlos.
 */
#define GEN_PRIVATE_ORDINAL_FIRST @PRIVMIN@u
#define GEN_PRIVATE_ORDINAL_LAST @PRIVMAX@u

struct gen_constant {
    uint16_t dll;      /* id de DLL (D-22); 0 termina la tabla */
    uint16_t ordinal;
    uint32_t value;
};

extern const struct gen_constant gen_constants[];

/* Busca (id_dll, ordinal). Devuelve 1 y deja el valor en *value, o 0. */
int gen_constant_lookup(uint32_t id_dll, uint32_t ordinal, uint32_t *value);

/*
 * id de la DLL de nombre name (len bytes, sin terminador, como en la tabla de
 * módulos importados del LX), o 0 si no está en el mapa.
 */
uint32_t gen_dll_id(const char *name, uint32_t len);
"""
    h = h.replace("@PRIVMIN@", f"0x{ORDINAL_PRIVADO_MIN:X}").replace("@PRIVMAX@", f"0x{ORDINAL_PRIVADO_MAX:X}")
    filas = [f"    {{ {d.id}, {e.ordinal}, 0x{e.valor:08X}u }}, /* {d.nombre}.{e.ordinal} {e.nombre} */"
             for d in m.dlls for e in d.exports if e.clase == "const"]
    dlls = [f'    {{ {d.id}, {len(d.nombre)}, "{d.nombre}" }},' for d in m.dlls]
    c = [
        CABECERA,
        '#include "gen_constants.h"',
        "",
        "const struct gen_constant gen_constants[] = {",
        *filas,
        "    { 0, 0, 0 },",
        "};",
        "",
        "static const struct {",
        "    uint32_t id, len;",
        "    const char *name;",
        "} dlls[] = {",
        *dlls,
        "    { 0, 0, 0 },",
        "};",
        "",
        "int gen_constant_lookup(uint32_t id_dll, uint32_t ordinal, uint32_t *value)",
        "{",
        "    const struct gen_constant *c;",
        "",
        "    for (c = gen_constants; c->dll != 0; c++) {",
        "        if (c->dll == id_dll && c->ordinal == ordinal) {",
        "            *value = c->value;",
        "            return 1;",
        "        }",
        "    }",
        "    return 0;",
        "}",
        "",
        "uint32_t gen_dll_id(const char *name, uint32_t len)",
        "{",
        "    unsigned i;",
        "    uint32_t k;",
        "",
        "    for (i = 0; dlls[i].id != 0; i++) {",
        "        if (dlls[i].len != len)",
        "            continue;",
        "        for (k = 0; k < len && dlls[i].name[k] == name[k]; k++)",
        "            ;",
        "        if (k == len)",
        "            return dlls[i].id;",
        "    }",
        "    return 0;",
        "}",
    ]
    return {
        "loader/gen_constants.h": _h("gen_constants.h", h, ("<stdint.h>",)),
        "loader/gen_constants.c": "\n".join(c) + "\n",
    }
