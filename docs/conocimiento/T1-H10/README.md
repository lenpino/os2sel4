# Conocimiento semántico de H10

H10 cerró el 26 de diciembre de 2026 con un intérprete OS/2 interactivo, ejecución desde disco, redirecciones, pipes y Ctrl+C. Este lote provisional cubre R1 y H10a a H10e, incluidos los mantenimientos de la Spec. Incorpora las detecciones posteriores de BUG-025 a BUG-027 con su propio corte de auditoría. [Spec H10](../../specs/H10.md) · [Informe de cierre](../../investigacion/h10/2026-12-25-h10e-e2/README.md) · [Revisión del 28 de diciembre](../../revision-bugs/h10-2026-12-28.md)

| Hito | Commit |
| --- | --- |
| Diseño aprobado | `e528d63` |
| Autorización de R1 tras el mantenimiento de H9 | `0878421` |
| Cierre definitivo de H10 | `a8f3eda` |
| Informe de auditoría y precisión de su cobertura | `08ef722` |

La base de ensayo deriva del [lote provisional de H8](../T1-H8/README.md), con corte de avance `3450821`. H9 es un prerrequisito técnico cerrado en `60df37b`, con mantenimiento en `da3ed80` y `0878421`. El expediente tiene un salto de cobertura semántica entre H8 y H10, que incluye H9 y sus mantenimientos. El alcance R1 conserva las rutas mixtas como ambiguas. La revisión R2 cita cláusulas concretas de H10 del registro de decisiones y recupera únicamente el apartado histórico D-254 (4). La publicación local vigente es H6b. Una publicación de H10 requiere regenerar el expediente contra la predecesora aprobada y obtener la aprobación del candidato exacto. [Spec H9](../../specs/H9.md) · [Operación T1](../T1-cierre/operacion.md)

## Arquitectura y vigencia

| Etapa | Regla aplicable y cobertura |
| --- | --- |
| R1 | D-328, D-336 a D-341. El intérprete es una aplicación LX32 de Open Watcom con APIs públicas. Cambia su propio `PATH` y lo entrega a los hijos. `LIBPATH` viene de la imagen. Cada lado de un pipe es un programa externo. Fusion es la referencia de LX32 y A cubre los servicios neutrales con clientes nativos. [Inventario y contraste de R1](../../investigacion/h10/2026-12-17-r1/README.md) |
| H10a | D-343. `os2` lee módulos completos mediante `files`, incluido bootfs. El hijo existe antes de tomar sus retenciones, y todavía carece de hilos en ejecución. `START_FAILED` conduce a su liberación. La lectura bloquea el bucle de `os2`. El ensayo midió unos 19 ms por EXE pequeño desde `E:` y 1,6 ms desde bootfs. La ruta por ventana de transferencia tiene pruebas de host. [Cierre de H10a](../../investigacion/h10/2026-12-18-h10a/README.md) |
| H10b | D-339 y D-344. La personalidad resuelve rutas usando la unidad y el directorio de cada unidad del proceso. El hijo hereda una copia. D-339 sustituye D-254 (4). D-288 admite mapas por imagen y conserva el mapa por defecto. `files` enumera por cursor, `os2` conserva los handles de búsqueda y FAT16 otorga identidades por directorio y entrada. La creación en subdirectorios llenos falla sin modificar el disco como límite provisional. [Cierre de H10b](../../investigacion/h10/2026-12-20-h10b/README.md) |
| H10c | D-347. `console` edita y retiene el resto de líneas, con respuesta diferida y arbitraje con KBD sobre la misma entrada. El tope de 437 bytes, Ctrl+Z después de datos y el tratamiento de otros controles son provisionales. En B se comprobó la cancelación por término del proceso. El fin de un solo hilo con lectura pendiente se comprobó en host. [Cierre de H10c](../../investigacion/h10/2026-12-21-h10c/README.md) |
| H10d | D-346, D-348 y D-349. La personalidad elige el receptor y el monitor entrega y restaura el contexto. Con `os2` suscrito, Ctrl+C es `XCPT_SIGNAL` en esa sesión. D-310 conserva el carácter `0x03` sin suscriptor y Ctrl+Break sigue fuera de H10. D-128 acota a `DosRead` con error 95 la escritura de cero en `pcbActual`. Las pruebas conservan los límites F1 y P2 y las exclusiones del contraste de tiempos. [Cierre de H10d](../../investigacion/h10/2026-12-24-h10d-d3/README.md) |
| Mantenimientos | D-203 recoge las salidas observadas de carga fallida y conserva la calificación provisional de 21 fuera del fallo de dispositivo observado. D-334 (16) resuelve la escritura que cabe en el último clúster de un volumen lleno. El LFS reserva unidades y el PFS de FAT16 conserva la autoridad sobre ellas. [Mantenimiento tras H10c](../../investigacion/h10/2026-12-22-mant-h10c/README.md) · [Mantenimiento antes de H10e](../../investigacion/h10/2026-12-24-mant-h10d/README.md) |
| H10e | D-350 fija `H10SH.EXE` 0.1 y las imágenes `h10t` para el contraste automático y `h10` para el uso interactivo, ambas en B. Sustituye las imágenes de D-336 (5). `h10bn`, `h10cn` y `h10dn` cubren los servicios neutrales en A y B, con la salvedad de la lectura de módulos mediante retenciones. Tras `EXIT`, queda la consola sin prompt y sigue abierta la responsabilidad de reiniciar el intérprete. [Cierre de e2](../../investigacion/h10/2026-12-25-h10e-e2/README.md) |

## Evidencia y asuntos abiertos

- El cierre acredita los once criterios. `h10ds` obtuvo 111 de 111 con los mismos binarios del contraste. La CI pasó y 116 de los 122 archivos comparados coincidieron. Las seis diferencias pertenecen a categorías conocidas. El inventario registró las 28 importaciones de `H10SH.EXE` en `api/`, todas con estado definitivo. [Criterios y corrida de cierre](../../investigacion/h10/2026-12-25-h10e-e2/README.md#10-criteria-of-h10)
- D-350 (3) cambió el criterio 5. Se conserva la lectura tras reiniciar y se exige el verificador de host en cada imagen escrita por H10e. ArcaOS comprobó cinco imágenes anteriores de H9c y H10b. Quedan fuera de ese contraste los volúmenes escritos por el intérprete o después de `1c1554f`. El acuerdo prevé reabrir la decisión si cambia el binario, el guion o los bytes escritos por FAT16, o si aparece un hallazgo nuevo o una diferencia sin explicar. [Criterio 5 y condiciones de reapertura](../../specs/H10.md#8-why-no-new-session-of-arcaos)
- La demostración aprobada aporta evidencia de pantalla y teclado para Ctrl+C y de la pantalla tras `EXIT`. Los pasos 3, 6 y 8 tienen confirmación del promotor, y el paso 2 se acredita con `VER` del paso 13. BUG-027 acota la confianza en el detector automático de fin de la demostración. [Demostración](../../investigacion/h10/2026-12-25-h10e-e2/README.md#14-the-demonstration-by-hand) · [BUG-027](../../revision-bugs/componentes/validacion-h10e.md)
- I-8 sigue abierta y los tres defectos de I-15 siguen como inferencias de lectura. El análisis estático de cierre excluyó las compilaciones de Open Watcom. BUG-025, BUG-026 y BUG-027 son detecciones abiertas con reproducciones en host. La revisión posterior dejó sin completar el recorrido extendido de H10d y sus mutantes. [Límites de la Spec](../../specs/H10.md#closing-of-round-e2-and-of-h10-26-december-2026-approved-by-the-promoter) · [Auditoría de H10](../../revision-bugs/h10-2026-12-28.md)

## Artefactos y reproducción

- R1 contiene el [alcance](alcance-propuesto.json) y el [delta](delta.json.gz).
- R2 contiene la [revisión](revision-propuesta.json) y el [lote provisional](lote-provisional.json.gz).
- El [bundle](objetos-provisionales.bundle) lleva los commits de R1 y R2 y el árbol de la base de ensayo H8. Requiere el historial de las fuentes hasta `08ef722`.

Desde la raíz del repositorio, los siguientes comandos reproducen los JSON en un clon bare temporal.

```sh
set -e
T1_H10_RUTA=docs/conocimiento/T1-H10
T1_H10_TMP=$(mktemp -d)
T1_H10_REPO="$T1_H10_TMP/repo.git"
git clone --bare --shared . "$T1_H10_REPO"
git -C "$T1_H10_REPO" fetch "$PWD/$T1_H10_RUTA/objetos-provisionales.bundle" \
  'refs/heads/borrador-t1-*:refs/heads/borrador-t1-*'
T1_H10_REVISION=$(git -C "$T1_H10_REPO" rev-parse refs/heads/borrador-t1-h10)
T1_H10_ALCANCE=$(git -C "$T1_H10_REPO" rev-parse refs/heads/borrador-t1-alcance-h10)

python3 -B knowledge/extraction/incremental.py --repo "$T1_H10_REPO" \
  --authorization-commit "$T1_H10_ALCANCE" \
  --authorization-path alcance-propuesto.json > "$T1_H10_TMP/delta.json"
python3 -B knowledge/integration/semantic.py --repo "$T1_H10_REPO" \
  --delta "$T1_H10_TMP/delta.json" --review-commit "$T1_H10_REVISION" \
  --review-path revision-propuesta.json > "$T1_H10_TMP/lote-provisional.json"
for T1_H10_ARTEFACTO in delta lote-provisional; do
  gzip -dc "$T1_H10_RUTA/$T1_H10_ARTEFACTO.json.gz" > "$T1_H10_TMP/archivado.json"
  cmp "$T1_H10_TMP/$T1_H10_ARTEFACTO.json" "$T1_H10_TMP/archivado.json"
done
```
