"""Generación del código C de frontera (Spec S2, R4 y R5; D-23, D-24, D-32, D-52).

Produce las interfaces (`include/`), el despacho del monitor (`monitor/`), los
demultiplexores de los servidores (`servers/`) y los stubs cliente
(`client/`). Cada función devuelve un dict {ruta relativa: texto}.
"""

from modelo import SERVIDORES

CABECERA = "/* Generado por stubgen a partir de idl/ y api/. No editar. */\n"


def _guarda(nombre):
    return nombre.upper().replace(".", "_").replace("/", "_")


def _h(ruta, cuerpo, incluye=()):
    """Arma un .h con guarda de inclusión."""
    g = _guarda(ruta.rsplit("/", 1)[-1])
    lineas = [CABECERA, f"#ifndef {g}", f"#define {g}", ""]
    lineas += [f"#include {i}" for i in incluye]
    if incluye:
        lineas.append("")
    return "\n".join(lineas) + "\n" + cuerpo.rstrip("\n") + f"\n\n#endif /* {g} */\n"


def _servidor_c(servidor):
    return f"GEN_SERVER_{servidor.upper()}"


def _segmentos(op):
    """Índice de segmento de cada campo bytes: primero las entradas, luego las salidas."""
    campos = [c for c in op.entradas if c.tipo == "bytes"] + [c for c in op.salidas if c.tipo == "bytes"]
    return {c.nombre: i for i, c in enumerate(campos)}


def _palabras_out(op):
    """Índice de palabra de respuesta de cada salida escalar; la palabra 0 es el estado."""
    escalares = [c for c in op.salidas if c.tipo != "bytes"]
    return {c.nombre: 1 + i for i, c in enumerate(escalares)}


# --- Interfaces -------------------------------------------------------------------


def interfaces(m):
    servidores = ",\n".join(f"    {_servidor_c(s)} = {i}" for i, s in enumerate(SERVIDORES, 1))
    transporte = f"""\
/*
 * Interfaz de transporte (Spec S2, "Interfaces"; D-24, D-52). S4 la implementa
 * sobre seL4; test/host/ la implementa en falso.
 */

#define GEN_MSG_WORDS 8
#define GEN_MSG_SEGS 2

/* Valor de retorno de los demultiplexores. */
#define GEN_DEMUX_NO_REPLY 0
#define GEN_DEMUX_REPLY 1

enum gen_server {{
{servidores}
}};

/* Llamador, según el badge del endpoint (D-13). */
struct gen_caller {{
    uint32_t pid, tid;
}};

/*
 * Mensaje: etiqueta (id_servicio << 8) | id_op, hasta 8 palabras y hasta 2
 * segmentos de bytes. Los segmentos son los búferes de gen_seg_buf(i). En la
 * petición, seg_len es la longitud de un bytes de entrada o la capacidad de
 * uno de salida; en la respuesta, la longitud real de cada bytes de salida.
 * En la respuesta, w[0] es el estado (APIRET) y siguen las salidas escalares.
 */
struct gen_msg {{
    uint32_t label;
    uint32_t nwords;
    uint32_t w[GEN_MSG_WORDS];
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
 * Búfer del hilo actual para el segmento i (0 o 1), de gen_max_bytes() bytes.
 * Los dos están disponibles a la vez. El contenido es válido hasta la
 * siguiente gen_call o gen_send del mismo hilo; la respuesta llega en el
 * mismo búfer.
 */
uint8_t *gen_seg_buf(unsigned i);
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
    return {
        "include/gen_transport.h": _h("gen_transport.h", transporte, ("<stdint.h>",)),
        "include/gen_guest.h": _h("gen_guest.h", guest, ("<stdint.h>",)),
        "include/gen_errors.h": _h("gen_errors.h", errores),
    }


# --- Despacho del monitor (R4) ------------------------------------------------------


class _Api:
    """Emite la función de despacho de una API remota."""

    def __init__(self, dll, exp):
        self.dll, self.exp, self.op = dll, exp, exp.op
        self.fn = f"api_{dll.nombre.lower()}_{exp.ordinal}"
        self.idx = {p.nombre: i for i, p in enumerate(exp.params)}
        self.segs = _segmentos(self.op)
        self.wout = _palabras_out(self.op)
        self.l = []

    def arg(self, nombre):
        return f"a[{self.idx[nombre]}]"

    def size(self, p):
        return f"{p.size}u" if isinstance(p.size, int) else self.arg(p.size)

    def mala(self, direccion):
        """Sentencia que aplica on_bad_pointer (D-51)."""
        if self.exp.on_bad_pointer == "error":
            return "return ERROR_INVALID_ADDRESS;"
        return f"return gen_raise_exception({self.dll.id}u, {self.exp.ordinal}u, {direccion});"

    def e(self, texto=""):
        self.l.append(texto)

    def emitir(self):
        exp, op = self.exp, self.op
        ptrs = [p for p in exp.params if p.tipo == "ptr"]
        lee = [p for p in ptrs if p.dir in ("in", "inout")]
        escribe = [p for p in ptrs if p.dir in ("out", "inout")]
        frag = op.suma is not None
        # Capacidad (salidas) o tamaño (entradas) de cada ptr con un bytes.
        cap = {p.nombre: f"cap_{p.nombre}" for p in escribe if op.campo_out(p.desde).tipo == "bytes"}
        tam = {p.nombre: f"len_{p.nombre}" for p in lee if op.campo_in(p.to).tipo == "bytes"}
        val = {p.nombre: f"v_{p.nombre}" for p in lee if op.campo_in(p.to).tipo != "bytes"}

        self.e(f"/* {self.dll.nombre}.{exp.ordinal} {exp.nombre} -> {op.nombre_completo} */")
        self.e(f"static uint32_t {self.fn}(uint32_t args)")
        self.e("{")
        n = len(exp.params)
        self.e(f"    uint32_t a[{max(n, 1)}];")
        for v in list(tam.values()) + list(cap.values()) + list(val.values()):
            self.e(f"    uint32_t {v};")
        self.e("    struct gen_msg req, rep;" if op.reply else "    struct gen_msg req;")
        self.e()
        if n:
            self.e("    if (gen_guest_read(args, a, sizeof a) != 0)")
            self.e(f"        {self.mala('args')}")
        else:
            self.e("    (void)args;")
            self.e("    a[0] = 0;")

        # Reglas 1 a 4 de "Validación generada", por ptr en el orden de la pila.
        for p in ptrs:
            dirp = self.arg(p.nombre)
            self.e(f"    /* {p.nombre}: ptr {p.dir}, size {p.size} */")
            if p.nombre in tam:
                campo = op.campo_in(p.to)
                self.e(f"    {tam[p.nombre]} = {self.size(p)};")
                self.e(f"    if (!gen_ptr_ok({dirp}, {tam[p.nombre]}))")
                self.e(f"        {self.mala(dirp)}")
                if not frag:
                    self.e(f"    if ({tam[p.nombre]} > gen_min({campo.max}u, gen_max_bytes()))")
                    self.e("        return ERROR_INVALID_PARAMETER;")
            if p.nombre in cap:
                campo = op.campo_out(p.desde)
                self.e(f"    {cap[p.nombre]} = gen_min(gen_min({self.size(p)}, {campo.max}u), gen_max_bytes());")
                self.e(f"    if (!gen_ptr_ok({dirp}, {cap[p.nombre]}))")
                self.e(f"        {self.mala(dirp)}")
            if p.nombre not in tam and p.nombre not in cap:
                self.e(f"    if (!gen_ptr_ok({dirp}, {self.size(p)}))")
                self.e(f"        {self.mala(dirp)}")

        # Lectura de las entradas. Un bytes fragmentable solo se comprueba aquí
        # y se lee por fragmentos.
        for p in lee:
            dirp = self.arg(p.nombre)
            if p.nombre in val:
                self.e(f"    if (gen_guest_read({dirp}, &{val[p.nombre]}, 4) != 0)")
            elif frag:
                self.e(f"    if (gen_guest_check({dirp}, {tam[p.nombre]}, 0) != 0)")
            else:
                s = self.segs[p.to]
                self.e(f"    if (gen_guest_read({dirp}, gen_seg_buf({s}), {tam[p.nombre]}) != 0)")
            self.e(f"        {self.mala(dirp)}")
        # Las salidas deben poder escribirse antes de producir efectos.
        for p in escribe:
            dirp = self.arg(p.nombre)
            self.e(f"    if (gen_guest_check({dirp}, {cap.get(p.nombre, self.size(p))}, 1) != 0)")
            self.e(f"        {self.mala(dirp)}")

        # Petición.
        self.e()
        self.e(f"    gen_msg_init(&req, 0x{op.etiqueta:04X}u);")
        for c in op.entradas:
            p = next(q for q in exp.params if q.to == c.nombre)
            if c.tipo == "bytes":
                s = self.segs[c.nombre]
                self.e(f"    req.seg[{s}] = gen_seg_buf({s});")
                self.e(f"    req.seg_len[{s}] = {tam[p.nombre]};")
                self.e(f"    req.nsegs = {s + 1};")
            else:
                fuente = val.get(p.nombre, self.arg(p.nombre))
                self.e(f"    req.w[req.nwords++] = {fuente};")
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

        if frag:
            self.emitir_fragmentos(lee, tam)
        else:
            self.e(f"    gen_call({_servidor_c(op.servicio.servidor)}, &req, &rep);")

        # Salidas: solo con respuesta del servidor, sea cual sea el APIRET.
        for p in escribe:
            dirp = self.arg(p.nombre)
            campo = op.campo_out(p.desde)
            if campo.tipo == "bytes":
                s = self.segs[campo.nombre]
                self.e(f"    if (rep.seg_len[{s}] < {cap[p.nombre]})")
                self.e(f"        {cap[p.nombre]} = rep.seg_len[{s}];")
                self.e(f"    if (gen_guest_write({dirp}, gen_seg_buf({s}), {cap[p.nombre]}) != 0) {{")
            elif frag and campo.nombre == op.suma:
                self.e(f"    if (gen_guest_write({dirp}, &suma, 4) != 0) {{")
            else:
                self.e(f"    if (gen_guest_write({dirp}, &rep.w[{self.wout[campo.nombre]}], 4) != 0) {{")
            self.e(f"        gen_log_late_fault({self.dll.id}u, {exp.ordinal}u);")
            self.e(f"        {self.mala(dirp)}")
            self.e("    }")
        self.e("    return rep.w[0];")
        self.e("}")
        return "\n".join(self.l)

    def emitir_fragmentos(self, lee, tam):
        """Fragmentación (D-24): llamadas sucesivas que suman el campo `sum`."""
        op = self.op
        p = next(q for q in lee if q.nombre in tam)
        s = self.segs[p.to]
        total = tam[p.nombre]
        palabra = self.wout[op.suma]
        srv = _servidor_c(op.servicio.servidor)
        self.e("    {")
        self.e("        uint32_t trozo = gen_min(" f"{op.campo_in(p.to).max}u, gen_max_bytes());")
        self.e("        uint32_t hecho = 0, parte, n;")
        self.e("        suma = 0;")
        self.e("        do {")
        self.e(f"            n = {total} - hecho < trozo ? {total} - hecho : trozo;")
        self.e(f"            if (gen_guest_read({self.arg(p.nombre)} + hecho, gen_seg_buf({s}), n) != 0) {{")
        self.e("                if (hecho == 0)")
        self.e(f"                    {self.mala(self.arg(p.nombre))}")
        self.e(f"                gen_log_late_fault({self.dll.id}u, {self.exp.ordinal}u);")
        self.e(f"                {self.mala(self.arg(p.nombre) + ' + hecho')}")
        self.e("            }")
        self.e(f"            req.seg_len[{s}] = n;")
        self.e(f"            gen_call({srv}, &req, &rep);")
        self.e(f"            parte = rep.w[{palabra}];")
        self.e("            suma += parte;")
        self.e("            hecho += n;")
        self.e("        } while (rep.w[0] == 0 && parte >= n && hecho < " f"{total});")
        self.e("    }")
        # `suma` se declara al inicio de la función.
        i = self.l.index("    struct gen_msg req, rep;")  # noqa: SIM
        self.l.insert(i, "    uint32_t suma;")


def despacho(m):
    remotas = [(d, e) for d in m.dlls for e in d.exports if e.clase == "remote"]
    h = """\
/*
 * Despacho del monitor (Spec S2, R4; D-22, D-23, D-32, D-51). Recibe EAX =
 * (id de DLL << 16) | ordinal y EDX = bloque de argumentos del invitado, y
 * devuelve el APIRET.
 */

#define GEN_GUEST_LIMIT_DEFAULT 0x40000000u

/* Fija limite_invitado (D-16). */
void gen_set_guest_limit(uint32_t limit);

uint32_t gen_dispatch(const struct gen_caller *caller, uint32_t eax, uint32_t edx);

/* Ganchos que implementa S4. */

/* Ordinal ausente del mapa (D-23). */
void gen_log_unknown(uint32_t id_dll, uint32_t ordinal);

/* Falla al escribir salidas cuando el servidor ya respondió. */
void gen_log_late_fault(uint32_t id_dll, uint32_t ordinal);

/* on_bad_pointer = "exception"; su valor se devuelve como APIRET. */
uint32_t gen_raise_exception(uint32_t id_dll, uint32_t ordinal, uint32_t addr);
"""
    c = [
        CABECERA,
        '#include "gen_dispatch.h"',
        '#include "gen_errors.h"',
        '#include "gen_guest.h"',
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
        "    if (p == 0)",
        "        return 0;",
        "    if (p < 0x10000u || size > 0xFFFFFFFFu - p)",
        "        return 0;",
        "    return p + size <= gen_guest_limit;",
        "}",
        "",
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
    casos = []
    for d, e in remotas:
        api = _Api(d, e)
        c.append(api.emitir())
        c.append("")
        casos.append(f"    case 0x{(d.id << 16) | e.ordinal:08X}u: return {api.fn}(edx);")
    c += [
        "uint32_t gen_dispatch(const struct gen_caller *caller, uint32_t eax, uint32_t edx)",
        "{",
        "    (void)caller; /* el transporte identifica al llamador por el badge (D-13) */",
        "    switch (eax) {",
        *casos,
        "    default:",
        "        gen_log_unknown(eax >> 16, eax & 0xFFFFu);",
        "        return ERROR_INVALID_FUNCTION;",
        "    }",
        "}",
    ]
    return {
        "monitor/gen_dispatch.h": _h("gen_dispatch.h", h, ('"gen_transport.h"',)),
        "monitor/gen_dispatch.c": "\n".join(c) + "\n",
    }


# --- Demultiplexores y stubs cliente (R5) -----------------------------------------------


def _ctipo(c):
    return "int32_t" if c.tipo == "i32" else "uint32_t"


def _prototipo_impl(op):
    """Función que implementa el servidor para una operación."""
    args = ["const struct gen_caller *caller"]
    for c in op.entradas:
        if c.tipo == "bytes":
            args += [f"const uint8_t *{c.nombre}", f"uint32_t {c.nombre}_len"]
        else:
            args.append(f"{_ctipo(c)} {c.nombre}")
    for c in op.salidas:
        if c.tipo == "bytes":
            args += [f"uint8_t *{c.nombre}", f"uint32_t {c.nombre}_cap", f"uint32_t *{c.nombre}_len"]
        else:
            args.append(f"uint32_t *{c.nombre}")
    ret = "uint32_t" if op.reply else "void"
    return f"{ret} {op.servicio.nombre}_{op.nombre}({', '.join(args)})"


def _prototipo_cliente(op):
    args = []
    for c in op.entradas:
        if c.tipo == "bytes":
            args += [f"const void *{c.nombre}", f"uint32_t {c.nombre}_len"]
        else:
            args.append(f"{_ctipo(c)} {c.nombre}")
    for c in op.salidas:
        if c.tipo == "bytes":
            args += [f"void *{c.nombre}", f"uint32_t {c.nombre}_cap", f"uint32_t *{c.nombre}_len"]
        else:
            args.append(f"uint32_t *{c.nombre}")
    ret = "uint32_t" if op.reply else "void"
    return f"{ret} gen_{op.servicio.nombre}_{op.nombre}({', '.join(args) or 'void'})"


def _demux(s):
    nombre_h = f"gen_{s.nombre}_demux.h"
    h = [f"/*\n * Servicio {s.nombre} (id {s.id}) del servidor {s.servidor} (Spec S2, R5).\n"
         " * El servidor implementa estas funciones; el demultiplexor las llama con\n"
         " * el llamador del badge (D-13). Los bytes apuntan a los búferes de\n"
         " * segmento del mensaje.\n */", ""]
    for op in s.operaciones:
        h.append(f"{_prototipo_impl(op)};")
    h += [
        "",
        "/*",
        " * Desarma la petición, llama a la operación y arma la respuesta en rep.",
        " * Devuelve GEN_DEMUX_REPLY si hay que responder y GEN_DEMUX_NO_REPLY si no.",
        " */",
        f"int gen_{s.nombre}_demux(const struct gen_caller *caller, const struct gen_msg *req, struct gen_msg *rep);",
    ]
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
        "    rep->w[0] = st;",
        "    rep->nsegs = req->nsegs;",
        "    for (i = 0; i < GEN_MSG_SEGS; i++)",
        "        rep->seg[i] = req->seg[i];",
        "    return GEN_DEMUX_REPLY;",
        "}",
        "",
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
        nin = sum(x.tipo != "bytes" for x in op.entradas)
        nsegs = len(segs)
        c.append(f"    case 0x{op.etiqueta:04X}u: {{ /* {op.nombre_completo} */")
        for x in op.salidas:
            if x.tipo == "bytes":
                c.append(f"        uint32_t {x.nombre}_len = 0;")
                c.append(f"        uint32_t {x.nombre}_cap;")
            else:
                c.append(f"        uint32_t {x.nombre} = 0;")
        if op.reply:
            c.append("        uint32_t st;")
        c.append("")
        cond = [f"req->nwords != {nin}", f"req->nsegs != {nsegs}"]
        for x in op.entradas:
            if x.tipo == "bytes":
                i = segs[x.nombre]
                cond.append(f"req->seg_len[{i}] > {x.max}u || req->seg_len[{i}] > gen_max_bytes()")
        c.append(f"        if ({' || '.join(cond)})")
        c.append("            " + ("return responder(req, rep, ERROR_INVALID_PARAMETER, 1);"
                                   if op.reply else "return GEN_DEMUX_NO_REPLY;"))
        args = ["caller"]
        k = 0
        for x in op.entradas:
            if x.tipo == "bytes":
                i = segs[x.nombre]
                args += [f"req->seg[{i}]", f"req->seg_len[{i}]"]
            else:
                args.append(f"(int32_t)req->w[{k}]" if x.tipo == "i32" else f"req->w[{k}]")
                k += 1
        for x in op.salidas:
            if x.tipo == "bytes":
                i = segs[x.nombre]
                c.append(f"        {x.nombre}_cap = req->seg_len[{i}] < {x.max}u ? req->seg_len[{i}] : {x.max}u;")
                c.append(f"        if ({x.nombre}_cap > gen_max_bytes())")
                c.append(f"            {x.nombre}_cap = gen_max_bytes();")
                args += [f"req->seg[{i}]", f"{x.nombre}_cap", f"&{x.nombre}_len"]
            else:
                args.append(f"&{x.nombre}")
        llamada = f"{op.servicio.nombre}_{op.nombre}({', '.join(args)})"
        if not op.reply:
            c.append(f"        {llamada};")
            c.append("        return GEN_DEMUX_NO_REPLY;")
            c.append("    }")
            continue
        c.append(f"        st = {llamada};")
        for x in op.salidas:
            if x.tipo == "bytes":
                i = segs[x.nombre]
                c.append(f"        rep->seg_len[{i}] = {x.nombre}_len < {x.nombre}_cap ? {x.nombre}_len : {x.nombre}_cap;")
            else:
                c.append(f"        rep->w[{wout[x.nombre]}] = {x.nombre};")
        for x in op.entradas:
            if x.tipo == "bytes":
                c.append(f"        rep->seg_len[{segs[x.nombre]}] = 0;")
        c.append(f"        return responder(req, rep, st, {1 + len(wout)});")
        c.append("    }")
    c += [
        "    default:",
        "        return responder(req, rep, ERROR_INVALID_FUNCTION, 1);",
        "    }",
        "}",
    ]
    base = f"servers/{s.servidor}/gen_{s.nombre}_demux"
    return {
        f"{base}.h": _h(nombre_h, "\n".join(h), ('"gen_transport.h"',)),
        f"{base}.c": "\n".join(c) + "\n",
    }


def _cliente(s):
    nombre_h = f"gen_{s.nombre}_client.h"
    h = [f"/*\n * Stubs cliente del servicio {s.nombre} (Spec S2, R5): llamadas desde otros\n"
         " * servidores o procesos nativos. Devuelven el estado de la operación, o\n"
         " * ERROR_INVALID_PARAMETER si un bytes no cabe en un mensaje.\n */", ""]
    h += [f"{_prototipo_cliente(op)};" for op in s.operaciones]
    c = [
        CABECERA,
        f'#include "{nombre_h}"',
        '#include "gen_errors.h"',
        "",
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
        "static inline uint32_t menor(uint32_t a, uint32_t b)",
        "{",
        "    return a < b ? a : b;",
        "}",
        "",
    ]
    for op in s.operaciones:
        segs = _segmentos(op)
        wout = _palabras_out(op)
        srv = _servidor_c(s.servidor)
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
                c.append("        return" + (" ERROR_INVALID_PARAMETER;" if op.reply else ";"))
        c.append(f"    iniciar(&req, 0x{op.etiqueta:04X}u);")
        for x in op.entradas:
            if x.tipo == "bytes":
                i = segs[x.nombre]
                c.append(f"    req.seg[{i}] = gen_seg_buf({i});")
                c.append(f"    copiar(req.seg[{i}], {x.nombre}, {x.nombre}_len);")
                c.append(f"    req.seg_len[{i}] = {x.nombre}_len;")
            else:
                c.append(f"    req.w[req.nwords++] = (uint32_t){x.nombre};")
        for x in op.salidas:
            if x.tipo == "bytes":
                i = segs[x.nombre]
                c.append(f"    req.seg[{i}] = gen_seg_buf({i});")
                c.append(f"    req.seg_len[{i}] = cap_{x.nombre};")
        if segs:
            c.append(f"    req.nsegs = {len(segs)};")
        if not op.reply:
            c.append(f"    gen_send({srv}, &req);")
            c.append("}")
            c.append("")
            continue
        c.append(f"    gen_call({srv}, &req, &rep);")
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
                c.append(f"        *{x.nombre} = rep.w[{wout[x.nombre]}];")
        c.append("    return rep.w[0];")
        c.append("}")
        c.append("")
    base = f"client/gen_{s.nombre}_client"
    return {
        f"{base}.h": _h(nombre_h, "\n".join(h), ('"gen_transport.h"',)),
        f"{base}.c": "\n".join(c).rstrip("\n") + "\n",
    }


def servicios(m):
    salida = {}
    for s in m.servicios:
        salida.update(_demux(s))
        salida.update(_cliente(s))
    return salida


# --- Tabla de constantes (R6) -------------------------------------------------------


def constantes(m):
    h = """\
/*
 * Constantes absolutas de las DLL del invitado (Spec S2, R6; D-42). El loader
 * (S6a) las usa para resolver importaciones absolutas.
 */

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
