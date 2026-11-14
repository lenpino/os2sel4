"""Generation of the guest code (Spec S2, R3; D-22, D-43).

Produces, per DLL, the stubs of the remote, private and provisional APIs in
Open Watcom syntax (`guest/<dll>_stubs.asm`) and the wlink EXPORT directives
by ordinal (`guest/<dll>_exports.lnk`), for the remote, local and provisional
APIs. The private ones (Spec S6b) are not exported: only the DOSCALLS
trampoline calls them. A provisional one (Spec H6, R2) has the same stub as a
remote one, but the monitor does not dispatch it (D-23).
"""

CABECERA = "Generado por stubgen a partir de api/. No editar."


def stubs(dll):
    """`_System` stub of every remote, private or provisional API: EDX = arguments, EAX = (dll << 16) | ordinal."""
    lineas = [
        f"; {CABECERA}",
        f"; Stubs de {dll.nombre} (Spec S2, R3). Convención _System: el llamador",
        "; limpia la pila; el monitor solo modifica EAX (APIRET) y avanza EIP (D-22).",
        "; wasm no conoce el mnemónico vmcall: se emiten sus bytes, 0F 01 C1.",
        "",
        ".386p",
        ".model flat",
        "",
        "_TEXT segment dword public use32 'CODE'",
    ]
    for e in dll.exports:
        if not e.con_stub:
            continue
        destino = "provisional: sin despacho (D-23)" if e.op is None else e.op.nombre_completo
        lineas += [
            "",
            f"; {dll.nombre}.{e.ordinal} -> {destino}"
            + (" (privada: no se exporta)" if e.clase == "private" else ""),
            f"public {e.nombre}",
            f"{e.nombre} proc near",
            "    lea edx,[esp+4]",
            f"    mov eax,0{(dll.id << 16) | e.ordinal:08X}h",
            "    db 0Fh, 01h, 0C1h ; vmcall",
            "    ret",
            f"{e.nombre} endp",
        ]
    lineas += ["", "_TEXT ends", "end"]
    return "\n".join(lineas) + "\n"


def exports(dll):
    """EXPORT by ordinal: the remote and provisional ones point to their stub; the local one, to its `impl`.

    The private ones are left out (Spec S6b, R1).
    """
    lineas = [f"# {CABECERA}", f"# Exportaciones de {dll.nombre} por ordinal (Spec S2, R3)."]
    for e in dll.exports:
        if e.clase in ("remote", "provisional"):
            lineas.append(f"export {e.nombre}.{e.ordinal}")
        elif e.clase == "local":
            lineas.append(f"export {e.nombre}.{e.ordinal}={e.impl}")
    return "\n".join(lineas) + "\n"


def invitado(m):
    salida = {}
    for d in m.dlls:
        base = f"guest/{d.nombre.lower()}"
        if any(e.con_stub for e in d.exports):
            salida[f"{base}_stubs.asm"] = stubs(d)
        if any(e.clase in ("remote", "local", "provisional") for e in d.exports):
            salida[f"{base}_exports.lnk"] = exports(d)
    return salida
