# Conocimiento semántico de H8

El lote provisional cubre el cierre de la consola interactiva, de R0 a R6. Se validó sobre una base de ensayo construida con el lote provisional de H7b. La publicación local vigente es H6b. La preparación para publicación de H8 requiere regenerar su expediente sobre la publicación aprobada de H7b. [Expediente de H7 y H7b](../T1-H7/README.md) · [Operación de T1](../T1-cierre/operacion.md)

| Hito documental | Commit |
| --- | --- |
| Aprobación de la Spec | `a0cd483` |
| Revisión de código de la corrida de CI | `2aabb26` |
| Informe de cierre R6 | `b0d9626` |
| Acta definitiva y corte de fuentes | `3450821` |

## Arquitectura y vigencia

- D-306 a D-308 fijan una sesión activa y contratos neutrales de salida y entrada. VGA y PS/2 son backends de `console`. VGA de texto conserva su sombra de celdas y dibuja caracteres, atributos y cursor. La alternativa framebuffer queda condicionada a validar bootinfo y el mapeo en la configuración C, que quedó sin corrida. [Spec de H8](../../specs/H8.md) · [R3](../../investigacion/h8/2026-12-08-r3/README.md)
- D-309 mantiene una sola cola y la semántica común KBD. La extensión `textses_tecla_poner` admite eventos neutros. D-317 amplía en `TEXT32` la tabla que deriva `VKey` a partir de `chScan` para 15 teclas observadas, preserva los shims de 16 bits y exige pruebas de compatibilidad con la entrada serie y las 11 filas anteriores. Queda pendiente la colisión de `chScan` al incorporar el teclado numérico. [Decisiones D-309 y D-317](../../decisiones.md) · [R4](../../investigacion/h8/2026-12-08-r4/README.md)
- D-316 precisa D-310 e introduce una única excepción a la lista cerrada de D-309. Ctrl+c como tecla es provisional en os2sel4. ArcaOS entregó una señal en modo ASCII. El evento usa el estado vigente de modificadores y conmutadores. La observación de Ctrl+c como tecla en modo binario queda pendiente. [R1](../../investigacion/h8/2026-12-07-r1/README.md)
- D-311, D-312 y D-315 fijan backends por imagen y validaciones distintas por configuración. En A se usan QMP y lecturas reales de VGA y cursor. En B se comprueban las teclas por COM2 y se conservan capturas y una demostración manual. R5 y R6 acotan el VNC de pruebas de Fusion a `127.0.0.1`. En VGA, `console.write` contabiliza llamadas y bytes. La entrega visible sigue pendiente. [R5](../../investigacion/h8/2026-12-08-r5/README.md) · [R6](../../investigacion/h8/2026-12-08-r6/README.md)
- D-314 limita las excepciones de arquitectura A3 y A4 al archivo y símbolo concretos de la sonda de R1. Su retirada exige quitar las excepciones en el mismo commit. D-313 deja la incidencia I-2 fuera del alcance de H8. [Registro de decisiones](../../decisiones.md)

## Evidencia y seguimiento

La CI de cierre pasó sobre `2aabb26`. En A se comprobaron 8 casos de VGA y cursor, 39 eventos de teclado y 3 entradas que debían quedar sin evento. El conductor de A reconstruye `KBDKEYINFO` con las reglas del mapa. En B se usó `TEXT32` real en la prueba de `ECO.EXE`. La evidencia de `h8i` corresponde a R5 con los mismos binarios que el cierre, e incluye 41 teclas por VNC y 17 manuales. El contador de tráfico auxiliar quedó en cero. Se conserva la cobertura de host del descarte y queda pendiente probarlo con tráfico real. La comparación de COM1 conserva la diferencia aceptada de `h6s` y la comparación de R4 contra R2 tras la pérdida de las salidas de R3. [Informe de cierre y 18 pendientes](../../investigacion/h8/2026-12-08-r6/README.md)

En el corte de H8 seguían abiertas I-1 a I-4 y la fase automática de `h8i` quedaba fuera de `run-B`. El mantenimiento posterior cerró I-3, incorporó la fase automática de `h8i` a `run-B`, introdujo nombres de rangos de E/S y documentó los contadores VGA. Esos resultados corresponden al seguimiento posterior al corte. [Mantenimiento pos-H8](../../investigacion/h8/2026-12-09-mantenimiento/README.md)

La revisión del 10 de diciembre documenta BUG-015 y BUG-016 abiertos sobre el guion de `h8i` y el estado que devuelve `KbdGetStatus` con PS/2. El informe está en el árbol de trabajo y la auditoría T1 queda pendiente en el lote de cierre. [Revisión funcional de H8](../../revision-bugs/h8-2026-12-10.md)

## Artefactos y reproducción

El lote incorpora 30 disposiciones y 14 vínculos de evidencia calificada. La validación de vigencia conserva los 145 ámbitos de la base de ensayo.

- R1 incluye el [alcance](alcance-propuesto.json) y el [delta](delta.json.gz).
- R2 incluye la [revisión propuesta](revision-propuesta.json) y el [lote provisional](lote-provisional.json.gz).
- El [bundle de H8](objetos-provisionales.bundle) contiene el expediente Git y su base de ensayo. Para reproducirlo se carga primero el [bundle de H7 y H7b](../T1-H7/objetos-provisionales.bundle).

| JSON descomprimido | SHA-256 |
| --- | --- |
| Delta | `84e8367a1ef533b6defbd883c588b86f1cf7da954ca81ef89f6861b51cf3d01e` |
| Lote provisional | `47b111c3517e03522f29b1a7bf471c5f57480a015e9e4c02829556bca56f3521` |

Desde la raíz del repositorio, con el historial de las Specs disponible.

```sh
set -e
T1_H8_RUTA=docs/conocimiento/T1-H8
T1_H8_TMP=$(mktemp -d)
T1_H8_REPO="$T1_H8_TMP/repo.git"
git clone --bare --shared . "$T1_H8_REPO"
git -C "$T1_H8_REPO" fetch "$PWD/docs/conocimiento/T1-H7/objetos-provisionales.bundle" \
  'refs/heads/borrador-t1-*:refs/heads/borrador-t1-*'
git -C "$T1_H8_REPO" fetch "$PWD/$T1_H8_RUTA/objetos-provisionales.bundle" \
  'refs/heads/borrador-t1-*:refs/heads/borrador-t1-*'
T1_H8_REVISION=$(git -C "$T1_H8_REPO" rev-parse refs/heads/borrador-t1-h8)
T1_H8_ALCANCE=$(git -C "$T1_H8_REPO" rev-parse 'refs/heads/borrador-t1-h8^')

python3 -B knowledge/extraction/incremental.py --repo "$T1_H8_REPO" \
  --authorization-commit "$T1_H8_ALCANCE" \
  --authorization-path "$T1_H8_RUTA/alcance-propuesto.json" \
  > "$T1_H8_TMP/delta.json"
python3 -B knowledge/integration/semantic.py --repo "$T1_H8_REPO" \
  --delta "$T1_H8_TMP/delta.json" --review-commit "$T1_H8_REVISION" \
  --review-path "$T1_H8_RUTA/revision-propuesta.json" \
  > "$T1_H8_TMP/lote-provisional.json"
for T1_H8_ARTEFACTO in delta lote-provisional; do
  gzip -dc "$T1_H8_RUTA/$T1_H8_ARTEFACTO.json.gz" > "$T1_H8_TMP/archivado.json"
  cmp "$T1_H8_TMP/$T1_H8_ARTEFACTO.json" "$T1_H8_TMP/archivado.json"
done
```

La reproducción desde ambos bundles en un clon temporal obtuvo los mismos bytes del delta y del lote provisional.
