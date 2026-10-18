"""Generation of the guest code (Spec S2, R3; D-22, D-43).

Produces, per DLL, the stubs of the remote and private APIs in Open Watcom
syntax (`guest/<dll>_stubs.asm`) and the wlink EXPORT directives by ordinal
(`guest/<dll>_exports.lnk`), for the remote and local APIs. The private ones
(Spec S6b) are not exported: only the DOSCALLS trampoline calls them.
"""

CABECERA = "Generado por stubgen a partir de api/. No editar."


def stubs(dll):
    """`_System` stub of every remote or private API: EDX = arguments, EAX = (dll << 16) | ordinal."""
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
        if not e.despachada:
            continue
        lineas += [
            "",
            f"; {dll.nombre}.{e.ordinal} -> {e.op.nombre_completo}"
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
    """EXPORT by ordinal: the remote one points to its stub; the local one, to its `impl`.

    The private ones are left out (Spec S6b, R1).
    """
    lineas = [f"# {CABECERA}", f"# Exportaciones de {dll.nombre} por ordinal (Spec S2, R3)."]
    for e in dll.exports:
        if e.clase == "remote":
            lineas.append(f"export {e.nombre}.{e.ordinal}")
        elif e.clase == "local":
            lineas.append(f"export {e.nombre}.{e.ordinal}={e.impl}")
    return "\n".join(lineas) + "\n"


def invitado(m):
    salida = {}
    for d in m.dlls:
        base = f"guest/{d.nombre.lower()}"
        if any(e.despachada for e in d.exports):
            salida[f"{base}_stubs.asm"] = stubs(d)
        if any(e.clase in ("remote", "local") for e in d.exports):
            salida[f"{base}_exports.lnk"] = exports(d)
    return salida
