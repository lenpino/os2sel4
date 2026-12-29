# Revisiones de bugs

En cada revisión de bugs, sigue el procedimiento «Cómo continuar» del
[registro de revisiones](docs/revision-bugs/README.md). Documenta la pasada
antes de responder y entrega el enlace al informe.

# Verificación previa de CI

`scripts/ci.sh` no empieza, y sale con código 3, si no se cumplen las
condiciones de `scripts/preflight.toml`. Sigue los pasos que imprime y repite
la orden. Las reglas están en `CLAUDE.md`, «Convenciones», «Verificación
previa».
