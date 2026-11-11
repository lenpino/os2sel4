# Imagen S12 (solo B)

Imagen de la Spec S12: los servidores de producción con el servidor de
archivos `files` (`servers/files/`; D-140, D-254 a D-256), en el orden de
`idl/servers.toml`. `objects` abre los archivos con `objref.open` de `files`
(D-256).

En R2 la imagen solo se compila, para que `files` entre en el análisis de N1.
Los programas del invitado, la prueba de terminación y la medición de
lecturas llegan en R5.

- Construcción: `scripts/build.sh B s12`.
