# Conocimiento semántico de H7 y H7b

Los dos lotes son provisionales. H7 se prepara sobre la publicación local de H6b. H7b usa los artefactos de ese candidato de H7 como base de ensayo. Su expediente deberá regenerarse sobre la identidad de publicación de H7 cuando exista un acto de aprobación. [Operación de T1](../T1-cierre/operacion.md)

| Etapa | Cierre técnico | Acta y fuentes | Ejecución de CI citada |
| --- | --- | --- | --- |
| H7 | `159788d` | `8b666c2` | `7bf435b` |
| H7b | `07973d1` | `07973d1` | `1963605` |

## H7 · Volúmenes, procesos, handles y pipes

- D-280 a D-283 provienen de SF y dan la base de archivos que el acta incorpora a H7. D-288 asigna `C:` a RAM y `D:` al bootfs de solo lectura en os2sel4. La letra concreta es una decisión propia. El cargador transitorio y `DosOpen` leen los mismos bytes del CPIO. D-289 sitúa las retenciones en la identidad del archivo abierto. [SF](../../specs/SF.md) · [Cierre](../../specs/H7.md#resultado-de-la-etapa-1-r6-1-de-diciembre-de-2026)
- D-286 conserva el árbol padre–hijo y los `RESULTCODES` en la personalidad `os2`. `EXEC_SYNC` y `DosWaitChild` difieren la respuesta. D-291 sustituye la referencia al PIB de D-290 (2) por la dirección que entrega `thread_start`, y la sonda HIJOS acredita la lectura del contenido vigente del entorno. D-292 acota la exención de `xfer` y `proclife` a `os2proc.exec_pgm` mientras sea su única operación con ventana. [Decisiones de R2](../../specs/H7.md#decisiones-de-implementación-r2-aceptadas-el-25-de-noviembre-de-2026-con-d-291-y-d-292)
- D-287 conserva los índices y las referencias de handles heredables con instalación todo o nada. D-294 añade atributos de 32 bits opacos para `objects`. La redirección de 0 a 2 tiene evidencia dual. El recorte a 16 bits del destino de `DosDupHandle`, el crecimiento de la tabla y ciertas salidas con error conservan sus salvedades. [Herencia](../../specs/H7.md#r3-herencia-de-handles-y-dosduphandle-hecho)
- D-285, D-295 y D-296 asignan a `pipes` los extremos y búferes, y a `objects` la identidad y los handles. La creación del par es atómica y las operaciones pueden esperar mediante respuestas diferidas. Al cerrar el último lector, `PEER_CLOSED` (18) se traduce a 109 en la escritura. La evidencia de atomicidad vale en las condiciones de la sonda. El rango de capacidad de 65514 a 65533 queda pendiente. [Pipes](../../specs/H7.md#r4-pipes-anónimos-hecho)
- D-293 exige CI completa en verde, comparación y huellas versionadas. Se conserva el alcance de las cinco sondas duales y la evidencia de limpieza de recursos, con las exclusiones del cierre. P0 corrigió A8.2 conforme a D-278 (3). La corrección es documental y el expediente semántico histórico de A8.2/D-278 conserva su estado. [Evidencia final de H7](../../investigacion/h7/2026-12-01-r5/README.md) · [Regla A8.2](../../specs/H7.md#p0-enmienda-del-texto-de-a82-hecha)

## H7b · Excepciones y señales síncronas

- D-297 asigna a `os2` la traducción por causa y la decisión de entregar o terminar. El monitor conserva la validación, construcción del marco y restauración del contexto. D-298, D-299 y D-305 documentan las APIs, la cadena `fs:[0]`, el ABI del manejador y las validaciones. El resultado de una cadena fuera de orden se observó con `DosRaiseException`. Su extensión a fallas de hardware es provisional. [Modelo y clasificación](../../specs/H7b.md#modelo)
- D-302 precisa solo D-279 (2), la entrega por causa ante un puntero inválido en entradas de 16 bits. Conserva su calificación provisional y la evidencia puntual de `VIOKBDP`. La restauración con selectores LDT y la continuación en código de 16 bits quedan pendientes. [Fallas por causa](../../specs/H7b.md#6-fallas-por-causa-d-302)
- D-303 determina el aviso y desenrollado en el hilo que sale y exige conservar los `RESULTCODES` de la primera causa. El alcance incluye `EXIT_THREAD`, el retorno de la función del hilo y el retorno de la entrada del EXE. Los 16 bits bajos de `codeResult` siguen siendo una inferencia. Los demás hilos terminan sin aviso asíncrono en os2sel4. [Terminación](../../specs/H7b.md#4-terminación-y-xcpt_process_terminate-d-300-d-303)
- D-304 precisa el subconjunto síncrono de los ordinales 378 y 418. En `PNULO1`, la escritura de una salida inválida produce una excepción. Queda por comprobar el contador en ArcaOS y se conserva la desviación de `ExceptionAddress`. La entrega asíncrona, `DosSendSignalException` y `DosExitList` quedan fuera. [Señales y salvedades](../../specs/H7b.md#decisiones-de-implementación-de-r4-aprobadas-con-el-cierre-de-r4)
- El cierre preserva las exclusiones de la comparación dual y las salvedades de constantes copiadas y pruebas negativas. La ausencia de ciclos de IPC se revisó manualmente en `1963605`. Falta una prueba de inyección del error de seL4 al informar la falla. El informe conserva los 18 pendientes y las incidencias abiertas I-1 e I-2. [Informe de cierre de H7b](../../investigacion/h7b/2026-12-03-r5/README.md)

## Artefactos T1

| Etapa | R1 | R2 | Preparación |
| --- | --- | --- | --- |
| H7 | [Alcance](alcance-propuesto.json) · [Delta](delta.json.gz) | [Revisión](revision-propuesta.json) · [Lote](lote-provisional.json.gz) | [Manifiesto](manifiesto-candidato.json) |
| H7b | [Alcance](../T1-H7b/alcance-propuesto.json) · [Delta](../T1-H7b/delta.json.gz) | [Revisión](../T1-H7b/revision-propuesta.json) · [Lote](../T1-H7b/lote-provisional.json.gz) | Base provisional de H7 |

H7 incorpora 42 disposiciones y conserva 78 ámbitos anteriores. H7b añade 22 disposiciones y conserva 119 ámbitos de la base de ensayo. En H7b, el único cambio de vigencia sobre un ámbito anterior es la precisión de D-279 (2). D-302 conserva su estado provisional. A8.2/D-278 y BUG-001/BUG-008 siguen abiertos en ambos lotes.

La clasificación de R1 conserva tres rutas mixtas de H7 como ambiguas. Las remisiones históricas localizadas por R1 quedan disponibles para consulta y su sola localización no acredita una disposición.

La auditoría T1 sigue pendiente en los lotes de cierre. El informe posterior del 10 de diciembre documenta BUG-013 y BUG-014 abiertos, con pruebas dirigidas en host. Acota las afirmaciones del cierre sobre la reversión de referencias y la conservación de la primera causa. Su incorporación a T1 requiere fijar el informe en Git y usar el corte de seguimiento de auditoría. [Revisión del 10 de diciembre](../../revision-bugs/h7-h7b-2026-12-10.md)

Huellas SHA-256 de los JSON descomprimidos.

| Etapa | Delta | Lote provisional |
| --- | --- | --- |
| H7 | `ad8caf93b28e695db3d6d439566b834f8d093b8302adcc2802a896bd2011893d` | `e56d808040410e03e28404040dbdc37efa494b1040ce06c73ed97d9e74db8c66` |
| H7b | `d5bf5a44970e99c87aef7842eb92c16b8716c77cf854959bbf6b950696d346de` | `4de861dec41f82449343aeca539039b4e16c9e1322671375b095d1d896b8d155` |

## Reproducción local

El [bundle de revisión](objetos-provisionales.bundle) transporta los commits de los dos expedientes y el árbol provisional que H7b usa como base. Se necesita un repositorio que contenga las fuentes y la publicación local de H6b en `d70ff1d25996761c07ff830a29ee6e0cda9a694d`. Los comandos se ejecutan desde la raíz del repositorio y usan un clon bare temporal.

```sh
set -e
T1_H7_RUTA=docs/conocimiento/T1-H7
T1_H7_TMP=$(mktemp -d)
T1_H7_REPO="$T1_H7_TMP/repo.git"
git clone --bare --shared . "$T1_H7_REPO"
git -C "$T1_H7_REPO" fetch "$PWD/$T1_H7_RUTA/objetos-provisionales.bundle" \
  'refs/heads/borrador-t1-*:refs/heads/borrador-t1-*'
git -C "$T1_H7_REPO" update-ref refs/knowledge/current \
  d70ff1d25996761c07ff830a29ee6e0cda9a694d

for T1_H7_SPEC in H7 H7b; do
  T1_H7_EXPEDIENTE="docs/conocimiento/T1-$T1_H7_SPEC"
  T1_H7_REF="refs/heads/borrador-t1-$(printf '%s' "$T1_H7_SPEC" | tr '[:upper:]' '[:lower:]')"
  T1_H7_REVISION=$(git -C "$T1_H7_REPO" rev-parse "$T1_H7_REF")
  T1_H7_ALCANCE=$(git -C "$T1_H7_REPO" rev-parse "$T1_H7_REF^")
  python3 -B knowledge/extraction/incremental.py --repo "$T1_H7_REPO" \
    --authorization-commit "$T1_H7_ALCANCE" \
    --authorization-path "$T1_H7_EXPEDIENTE/alcance-propuesto.json" \
    > "$T1_H7_TMP/$T1_H7_SPEC-delta.json"
  python3 -B knowledge/integration/semantic.py --repo "$T1_H7_REPO" \
    --delta "$T1_H7_TMP/$T1_H7_SPEC-delta.json" --review-commit "$T1_H7_REVISION" \
    --review-path "$T1_H7_EXPEDIENTE/revision-propuesta.json" \
    > "$T1_H7_TMP/$T1_H7_SPEC-lote.json"
  gzip -dc "$T1_H7_EXPEDIENTE/delta.json.gz" > "$T1_H7_TMP/delta-publicado.json"
  gzip -dc "$T1_H7_EXPEDIENTE/lote-provisional.json.gz" > "$T1_H7_TMP/lote-publicado.json"
  cmp "$T1_H7_TMP/$T1_H7_SPEC-delta.json" "$T1_H7_TMP/delta-publicado.json"
  cmp "$T1_H7_TMP/$T1_H7_SPEC-lote.json" "$T1_H7_TMP/lote-publicado.json"
done

python3 -B knowledge/publication/publish.py --repo "$T1_H7_REPO" prepare \
  --delta "$T1_H7_TMP/H7-delta.json" --provisional "$T1_H7_TMP/H7-lote.json" \
  > "$T1_H7_TMP/H7-manifiesto.json"
cmp "$T1_H7_TMP/H7-manifiesto.json" "$T1_H7_RUTA/manifiesto-candidato.json"
```

La reproducción en un clon temporal obtuvo los mismos bytes de ambos deltas, ambos lotes y el manifiesto de H7. Pasaron las 23 pruebas de T1-R2. Una prueba histórica de consultas espera que el ámbito `cerrojo` de D-277 esté vigente. Se comprobó que pasa sobre T0 y falla sobre H6b, cuya publicación ya registra el ámbito como precisado por D-279.
