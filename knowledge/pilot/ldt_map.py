"""Curated boundaries and documentary scope for the five-decision LDT pilot.

A boundary is an original literal. Keys describe the subject independently of
the source position. Optional amendments only occur in the later row versions.
"""

# key, left boundary, scopes, retrieval topics
LAYOUT = {
    "D-205": [
        ("presentacion", "Paginación del invitado", "antecedentes", ""),
        ("paginacion-hilo", "(1) La paginación", "mapeo-ldt politica-ept tablas-hilo", "paginacion"),
        ("invitado-sin-cpl0", "(2) En el invitado", "sin-cpl0", "paginacion"),
        ("acceso-supervisor", "«supervisor» solo habilita", "acceso-supervisor", "paginacion"),
        ("acceso-host", "El monitor, la personalidad y memoria acceden", "acceso-host", "paginacion"),
        ("atributo-internal", "(3) Atributo neutral", "internal", ""),
        ("inmutabilidad", "(4) Invariante", "inmutabilidad", "paginacion"),
        ("ept-tablas", "Modificación provisional", "tablas-hilo", "paginacion"),
    ],
    "D-211": [
        ("politica", "Reservas y cuotas", "politica arranque", "reserva"),
        ("infraestructura", "(1) reserva de infraestructura", "proteccion-reserva minimo-ldt contabilidad-critica", "reserva"),
        ("cuota", "(2) cuota por espacio", "cuota", "reserva"),
        ("resto", "(3) resto compartido", "resto", "reserva"),
        ("agotamiento", "Exceder la cuota", "agotamiento", "reserva"),
        ("configuracion-inicial", "Los valores iniciales", "configuracion-experimental", ""),
        ("centinela", "Precisión del 28 de octubre de 2026 (R4 de S10): el frame", "contabilidad-critica cuota", "reserva"),
        ("contadores", "Precisión del 28 de octubre de 2026 (R4 de S10): (a)", "contadores resto", "reserva"),
        ("ranuras", "(b) Cada objeto", "ranuras", "reserva"),
        ("porcentajes", "(c) Los porcentajes", "porcentajes", ""),
        ("minimo", "(d) El mínimo absoluto", "minimo-ldt minimo-configurado", "reserva"),
    ],
    "D-275": [
        ("ldt-proceso", "LDT tiled del proceso", "titular", "selector retirada"),
        ("tiles-comprometidos", "(1) Un descriptor", "existencia", "limites"),
        ("limite-tile", "(2) Límite:", "entorno anonimos modulos tamano-tile", "limites"),
        ("atributos", "(3) Atributos:", "atributos-ejecucion bits-dbg", "limites"),
        ("tile-cero", "(4) El selector", "tile-cero", "selector"),
        ("bit-accedido", "(5) El bit A", "bit-accedido", "medicion"),
        ("selectores-validos", "(6) Criterio:", "selectores-validos", "selector"),
        ("compromiso-parcial", "(7) Compromiso parcial:", "compromiso-parcial", "limites"),
        ("medicion-tiles", "(8) ", "condicion-ldt2", "limites"),
        ("notificacion", "(9) La spec H6b", "notificacion", "retirada"),
        ("alternativas", "Opciones descartadas:", "alternativas", ""),
    ],
    "D-277": [
        ("enmienda", "Escritor de la LDT", "enmienda-reglas", "retirada"),
        ("puntero", "(1) A8.1:", "puntero", "retirada"),
        ("escritores", "(2) A8.2:", "retirada-hilo publicacion", "retirada"),
        ("serializacion", "(3) Los escritores", "cerrojo", "retirada medicion"),
        ("alineacion", "(4) Relacionado", "alineacion-lx", ""),
        ("alternativas", "Opciones descartadas:", "alternativas", ""),
    ],
    "D-278": [
        ("resultados", "Resultados de la sonda dual", "antecedentes", ""),
        ("limites-descriptores", "(1) Límite", "entorno anonimos modulos bytes-free", "limites"),
        ("selector-ldt", "(2) Selector", "selector-gdt condicion-sldt", "selector"),
        ("reserva-tib", "(3) D-277:", "retirada-hilo bloque-arranque reserva-tib", "retirada"),
        ("paginacion-ldt", "(4) D-205:", "mapeo-ldt acceso-supervisor", "paginacion"),
        ("reserva-critica", "(5) D-211:", "minimo-ldt cargo-demanda", "reserva"),
        ("medicion-cerrojo", "(6) Medido:", "primera-corrida", "medicion selector"),
    ],
}

# A later row repeats other obligations verbatim or restates them within
# the same numbered point. Only the following scopes change or are added.
CHANGED = {
    ("D-275", "atributos", "5828ac6"): "atributos-ejecucion lx-sin-medir",
    ("D-278", "limites-descriptores", "475fa2b"): "entorno comparacion-entorno desvio-os2mem",
    ("D-278", "medicion-cerrojo", "475fa2b"): "segunda-corrida condicion-sldt",
}

# Endpoints name the revision which introduces the distinct text. The
# evidence is the successor text, except where a separate clause is named.
EDGES = [
    ("D-205/ept-tablas", "D-205/paginacion-hilo", "supersedes", "tablas-hilo"),
    ("D-211/centinela", "D-211/infraestructura", "refines", "contabilidad-critica"),
    ("D-211/centinela", "D-211/cuota", "refines", "cuota"),
    ("D-211/contadores", "D-211/resto", "refines", "resto"),
    ("D-211/minimo", "D-211/infraestructura", "refines", "minimo-ldt"),
    ("D-275/atributos@5828ac6", "D-275/atributos@526e282", "supersedes", "atributos-ejecucion"),
    ("D-275/medicion-tiles@5828ac6", "D-275/medicion-tiles@526e282", "refines", "condicion-ldt2"),
    ("D-278/limites-descriptores@92caa81", "D-275/limite-tile", "supersedes", "anonimos entorno"),
    ("D-278/limites-descriptores@92caa81", "D-275/limite-tile", "refines", "modulos"),
    ("D-278/limites-descriptores@475fa2b", "D-278/limites-descriptores@92caa81", "supersedes", "entorno"),
    ("D-278/reserva-tib", "D-277/escritores", "supersedes", "retirada-hilo"),
    ("D-278/paginacion-ldt", "D-205/paginacion-hilo", "refines", "mapeo-ldt"),
    ("D-278/paginacion-ldt", "D-205/acceso-supervisor", "supersedes", "acceso-supervisor"),
    ("D-278/reserva-critica", "D-211/minimo", "refines", "minimo-ldt"),
    ("D-278/medicion-cerrojo@475fa2b", "D-278/selector-ldt", "refines", "condicion-sldt"),
]

# Documentary qualifications which cannot be expressed by current/refined alone.
# They accompany the exact quote and never introduce a new normative edge.
QUALIFICATIONS = {
    ("D-205/ept-tablas", "e5db0d2"): "Permiso EPT provisional de directorio y tabla. Sigue pendiente caracterizar la configuración C.",
    ("D-275/atributos", "5828ac6"): "El caso de objeto LX ejecutable sin indicador de lectura quedó sin medir.",
    ("D-275/compromiso-parcial", "526e282"): "La decisión exige medir antes de implementar DosSetMem.",
    ("D-275/medicion-tiles", "5828ac6"): "La corrida LDT2 cumple la condición del punto (8) y ajusta el punto (3).",
    ("D-277/alineacion", "655ec24"): "Limitación declarada del cargador. La fila deja abierta su revisión ante un programa desalineado.",
    ("D-278/limites-descriptores", "92caa81"): "La inclusión del entorno entre los objetos redondeados es histórica. Siguen los criterios para módulo, pila, reserva TIB, DosAllocMem y los bytes de os2mem.free.",
    ("D-278/limites-descriptores", "475fa2b"): "El entorno tiene límite exacto. La divergencia de DosQueryMem en os2sel4 queda pendiente fuera de H6b.",
    ("D-278/selector-ldt", "92caa81"): "La condición de repetición tiene resultado en el punto (6) de la segunda redacción.",
    ("D-278/medicion-cerrojo", "475fa2b"): "La condición sobre SLDT se cumplió en las ejecuciones observadas. Ambas parejas de tiempos son mediciones en VM.",
}
