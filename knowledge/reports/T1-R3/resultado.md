# T1-R3 · Publicación transaccional y recuperación

**Estado.** Entrega para aprobación arquitectónica sobre R2 `b91b3d0`. Los ensayos usan repositorios Git desechables con fuentes y aprobaciones sintéticas. [Publicador](../../publication/publish.py) · [Almacenamiento](../../publication/publication_store.py) · [Consultas](../../query/context.py) · [Pruebas](../../tests/test_t1_r3.py)

## Identidades e integridad

| Identidad | Qué identifica |
| --- | --- |
| `pub-…` | Un acto de publicación o recuperación, ligado a su predecesora, aprobación, manifiesto y contenido. La identidad se calcula antes de crear el commit. |
| `content-…` | Huellas de los bytes del dossier, las inferencias, las anotaciones y la referencia al catálogo histórico. La recuperación conserva la identidad del contenido restaurado. |
| OID Git | Commit que guarda el registro y todos los artefactos. Sus padres conservan la publicación anterior y las fuentes de aprobación alcanzables. Los cortes Git de la Spec y de sus fuentes se registran aparte. |

La referencia directa `refs/knowledge/current` selecciona el commit. Su ausencia designa el T0 aceptado mediante el acta `da0c55c` y los artefactos que fija el manifiesto de R6. Una referencia presente pero inválida devuelve error. Cada publicación incorpora `publication.json`, `manifest.json` y `approval.json`. El manifiesto candidato registra delta, dossier, inferencias, anotaciones y validación por sus huellas. El dossier y las inferencias conservan el esquema v1.

Las anotaciones se acumulan por delta. Incluyen vigencia, cobertura, evidencia calificada, auditoría, unidades diferidas, fuentes ausentes, cambios pendientes y conflictos. Se copian como parte de la revisión seleccionada. La publicación anterior sigue disponible por la primera línea de padres Git aunque haya sido desplazada por recuperación.

## Puesta en marcha en una copia controlada

Use Python 3.11 o posterior y un Git con `show-ref --exists` y `update-ref --no-deref`. Para simular un único punto de escritura, los lectores y escritores deben compartir el mismo repositorio Git. El ensayo usa una copia bare. Mantenga la referencia protegida frente a escrituras externas al protocolo.

```sh
python3 -B knowledge/publication/publish.py --repo "$T1_STORE" current
python3 -B knowledge/publication/publish.py --repo "$T1_STORE" prepare \
  --delta "$T1_DELTA" --provisional "$T1_PROVISIONAL"
```

`prepare` reconstruye R2 desde el delta y el expediente Git, compara los bytes canónicos, comprueba la base y emite el manifiesto con `candidate_sha256` y `base_publication_id`. El arquitecto debe revisar ese candidato y registrar un acto que cite ambos valores. La selección de la aprobación por commit y ruta, bajo control del operador autorizado, es el ancla de confianza en la autoridad del acto.

La aprobación versionada contiene `version` igual a 1, `operation` igual a `publish`, `base_publication_id`, `target` con la huella del candidato y `authority` con commit, ruta y cita literal del acto. El acto debe descender de la revisión de R2. El publicador verifica la cita, sus objetos Git y la correspondencia con el candidato regenerado antes de escribir objetos.

```sh
python3 -B knowledge/publication/publish.py --repo "$T1_STORE" --timings publish \
  --delta "$T1_DELTA" --provisional "$T1_PROVISIONAL" \
  --approval-commit "$T1_APPROVAL_COMMIT" --approval-path "$T1_APPROVAL_PATH" \
  > /tmp/os2sel4-publicacion.json 2> /tmp/os2sel4-publicacion-ejecucion.log
```

Los blobs, árbol y commit se crean en Git y se vuelven a leer por sus huellas. Un solo `update-ref` cambia la referencia con el OID anterior como valor esperado. El publicador solicita sincronización de objetos sueltos y referencias a Git. El registro de ejecución y sus tiempos se emiten por separado. Los bytes publicados excluyen el reloj de ejecución.

Si dos escritores compiten sobre la misma base, la comparación atómica permite una transición. Un reintento del mismo candidato recupera la publicación aceptada sin crear otra revisión. Si esa publicación fue retirada por recuperación, el historial lo acredita y el reintento se rechaza. Una aprobación técnica sin coincidencia con el acto arquitectónico requerido se rechaza antes de activar.

## Recuperación y consultas

1. Leer `current` e identificar una publicación anterior con `show <id>`. Confirmar sus huellas, procedencia y cortes.
2. Registrar una aprobación con `operation: recover`, la identidad vigente en `base_publication_id` y la identidad anterior en `target`. El acto citado debe identificar ambas.
3. Ejecutar `recover` con las identidades aprobadas. La herramienta valida el destino con v1, verifica el catálogo y crea una publicación nueva que enlaza el contenido restaurado. La predecesora sigue siendo la publicación que se retira.
4. Verificar la identidad nueva en `current`, el origen en `restored_from` y las consultas. Los candidatos sobre la identidad anterior quedan obsoletos aunque la huella de contenido coincida.

```sh
python3 -B knowledge/publication/publish.py --repo "$T1_STORE" show "$T1_RESTORE_FROM"
python3 -B knowledge/publication/publish.py --repo "$T1_STORE" recover \
  --base "$T1_CURRENT_ID" --target "$T1_RESTORE_FROM" \
  --approval-commit "$T1_RECOVERY_COMMIT" --approval-path "$T1_RECOVERY_PATH"
python3 -B knowledge/query/context.py --repo "$T1_STORE" --with-publication vigencia D-278
```

Cada consulta lee la referencia una vez y abre todos los artefactos del mismo commit. Una consulta en curso termina con su revisión aunque ocurra una recuperación. La interfaz normal conserva el paquete v1. La opción `--with-publication` añade un sobre con las tres identidades y el origen de recuperación. Las condiciones de evidencia se aplican por ámbito y la cobertura histórica revisada se muestra por disposición. El catálogo de extracción histórica se mantiene por procedencia en el registro activo. El dossier semántico se selecciona desde la publicación.

Las anotaciones completas se pueden recuperar con `git show <oid>:annotations.json` y comprobar contra la huella que registra el manifiesto. Los archivos originales de T0 y sus expedientes A8.2/D-278 y BUG-001/BUG-008 siguen recuperables.

## Ensayo de integridad

El [ejemplo](ejemplo-manifiestos.json) contiene los manifiestos y las identidades de la base T0, de una publicación sintética y de una recuperación de T0. La suite comprueba el caso de dos candidatos concurrentes sobre la misma base, interrupciones reales de proceso antes y después del cambio Git, fallos de validación y de huella, reintentos, coherencia de lectura y recuperación. En el caso de lectura concurrente se pausa una consulta tras leer el dossier, se completa una recuperación y luego se reanuda para leer los otros artefactos.

El manifiesto candidato del ejemplo superó la validación con JSON Schema 2020-12 y el esquema aprobado en R0. La prueba de reproducción compara los artefactos, la identidad de publicación y el OID Git obtenidos en dos repositorios bare. El ejemplo se regeneró byte a byte y un espejo sin almacenes de objetos alternativos recuperó las tres publicaciones. La comprobación `git fsck --connectivity-only` del espejo terminó correctamente.

Pasaron **133 pruebas** de conocimiento, incluidas 115 regresiones de T0–R2 y 18 casos de R3. Las seis operaciones de consulta se probaron además sobre T0, la publicación sintética y la recuperación. Los paquetes recuperados coincidieron con los de T0 al comparar su contenido semántico. La referencia oficial `refs/knowledge/current` permanece ausente y la base oficial sigue en T0.

```sh
python3 -B -m unittest discover -s knowledge/tests
```

### Límites y riesgos pendientes

- El control de concurrencia requiere una sola referencia en un repositorio compartido. Las copias con referencias locales independientes necesitan un canal común. La ubicación y los permisos de escritura del canal oficial quedan pendientes de acreditación.
- El ensayo verifica interrupciones de proceso y errores de Git. Quedan fuera del ensayo los fallos físicos de almacenamiento y las intervenciones administrativas directas sobre la referencia. Evite la poda inmediata de objetos sin referencia durante una publicación.
- La aprobación técnica cubre el lote reconstruido y sus artefactos. La atribución de la autoridad se acredita en el acto elegido por el operador. El caso de seguimiento de auditoría requiere un delta acreditado y un lote provisional de ese tipo en R1 y R2. R3 conserva la auditoría pendiente y las unidades que hayan quedado diferidas.
- El comando de consulta comprueba las huellas antes de usar los artefactos. El costo de esa comprobación y del ciclo completo se medirá en R4. La publicación y recuperación probadas aquí se ejecutaron en copias controladas.
- La base sin referencia configurada es el cierre de T0. Un ensayo que deba comenzar desde una publicación anterior requiere acreditar e identificar esa base de ensayo.

## Plan acotado para R4

1. Obtener autorización del ensayo y seleccionar una Spec histórica con cambio parcial, condiciones, dependencia histórica y auditoría acreditada o expresamente pendiente.
2. Recuperar una copia anterior y reconstruir el ciclo desde cierre y delta hasta aprobación, publicación, consultas y recuperación. Comparar vigencia y evidencia por ámbito.
3. Repetir en una sesión limpia, comprobar las huellas y medir el ciclo completo frente a una vía documental equivalente. Registrar métricas ausentes y contrapruebas.
4. Ejecutar la CI completa o documentar la excepción arquitectónica. Presentar el informe integral y la guía operativa en la puerta de cierre de T1.
