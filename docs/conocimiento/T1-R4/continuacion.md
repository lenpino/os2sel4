# T1-R4 · Ensayo retrospectivo S12

La autorización de desbloqueo permitió reconstruir una base limitada al corte `8b742bb` y ensayar S12 hasta su cierre técnico `80fdde2`, acreditado en `7a8e37c`. La base es una reconstrucción retrospectiva de ensayo. El corte histórico carecía de una publicación original de conocimiento. [Diagnóstico inicial](resultado.md) · [Selección y fuentes de S12](traza-s12.json)

## Base acreditada y canal de ensayo

La [base v1](s12/base/knowledge.json) contiene seis disposiciones de D-223, D-224, D-253 y D-254. El [manifiesto](s12/base/manifest.json) fija los cortes, el alcance, las limitaciones y las huellas de sus artefactos. La única fuente de la reconstrucción inicial es la versión del registro de decisiones en `8b742bb`. El esquema v1 y la autoridad de las fuentes originales conservan su vigencia. El catálogo vacío expresa el límite de cobertura. Los expedientes A8.2/D-278 y BUG-001/BUG-008 conservan su estado en T0 y quedan fuera de la reconstrucción anterior a S12.

La [acreditación](s12/aprobacion-base.json) liga identidad de ensayo, raíz Git, cierre y huella del manifiesto. Los actos generados por el ejecutor son recibos de ejecución en el laboratorio bajo la autorización de R4. La cita y el hash identifican cada objeto exacto. El candidato normativo depende además de la aprobación y el cierre históricos de S12. [Recibo del candidato](s12/aprobacion-candidato.json)

Los commits generados usan la fecha técnica fija de R3 para permitir la reproducción por bytes. La fecha y la identidad originales de cada fuente se conservan en sus commits. La pertenencia temporal se verifica por ascendencia y por el corte del manifiesto.

El lector retrospectivo valida fuentes, citas, índices y huellas. Requiere un repositorio bare sin remotos, la habilitación local del identificador y la selección explícita de la acreditación. Los registros de publicación llevan la marca del ensayo. Las consultas y escrituras de ensayo usan `refs/knowledge/trials/s12-r4/current` y reutilizan el cambio atómico de referencia de R3. La modalidad ordinaria conserva la referencia oficial y el arranque T0. Los consumidores ordinarios rechazan un registro marcado como ensayo. La acreditación del canal oficial y sus permisos continúa pendiente.

## Cambios acreditados y recuperación

| Disposición anterior | Ámbito | Antes | Después |
| --- | --- | --- | --- |
| D-254/espacio | Falta de espacio | Vigente | Precisada por D-255/espacio |
| D-254/plan-atomicidad | Atomicidad por trozo | Provisional | Precisada por D-255/atomicidad |

Los otros cinco ámbitos anteriores conservan sus estados. Entre ellos están D-224 para el fallo tardío de copia, el tamaño de ventana de D-253 y el drenaje de D-223. D-255 conserva la evidencia de `ARCHIVOS`, ArcaOS 20.45, cuatro procesadores, los sistemas de archivos y el alcance a archivos regulares. La afirmación sobre falta de espacio registra FAT y el carácter provisional para JFS y HPFS. La inferencia de atomicidad solo cuenta con un caso discriminante con el mismo handle y queda limitada por lo que realmente observaron las marcas de solapamiento. [Síntesis del contraste](s12/contraste.json)

R1 inventarió 112 cambios de archivo y 89 observaciones de dependencia. El expediente usa tres archivos y conserva los otros 109 cambios como pendientes de atribución. R2 integró las dos precisiones, la dependencia acotada de D-253 y su evidencia. La auditoría quedó pendiente en el corte del cierre. Las fuentes posteriores de BUG-008 siguen documentadas como detección, corrección, verificación y acto de cierre individual. El lote histórico conserva esa separación temporal. [Expediente R2](s12/expediente.json) · [Auditoría histórica](resultado.md#selección-y-procedencia)

Dos escritores compitieron por el mismo candidato acreditado. Un escritor publicó y el otro obtuvo la misma identidad aceptada. Una consulta que había fijado la base terminó con los mismos resultados de esa base mientras cambiaba la referencia. Se ejercitaron las seis consultas antes, después y tras la recuperación. La recuperación produjo una identidad nueva con el contenido y procedencia de la base, y su reintento devolvió la misma identidad. Los controles negativos rechazaron una base sin acreditación, una fuente posterior, un candidato alterado o sin aprobación, las rutas al canal oficial y los candidatos obsoletos o retirados. [Manifiestos y cadena Git](s12/manifiestos.json) · [Comparación completa comprimida](s12/comparacion.json.gz)

## Procedimiento reproducible

```sh
T1_R4_TMP=$(mktemp -d)
python3 -B docs/conocimiento/T1-R4/ensayar_s12.py \
  --out "$T1_R4_TMP/primera" --lab "$T1_R4_TMP/primera.git"
python3 -B docs/conocimiento/T1-R4/ensayar_s12.py --out "$T1_R4_TMP/segunda"
cmp "$T1_R4_TMP/primera/huellas.json" "$T1_R4_TMP/segunda/huellas.json"
cmp "$T1_R4_TMP/primera/huellas.json" docs/conocimiento/T1-R4/s12/huellas.json
python3 -B -m unittest discover -s knowledge/tests
```

El laboratorio que se conserva queda en el estado recuperado al terminar. El comando `publish.py current` acepta su ruta con `--repo` y la acreditación con `--trial-commit` y `--trial-path acreditacion-retrospectiva.json`. Para recuperar el OID de acreditación consulte `base.record.approval.commit` en `manifiestos.json`. El historial de publicaciones queda disponible con `publish.py show`. [Ejecutor](ensayar_s12.py) · [Huellas de artefactos canónicos](s12/huellas.json) · [Delta comprimido](s12/delta.json.gz) · [Lote comprimido](s12/lote.json.gz)

Las dos ejecuciones produjeron **12 artefactos canónicos idénticos byte a byte**, incluidos los manifiestos de las tres identidades. El laboratorio retenido también pasó `git fsck --connectivity-only` y los comandos públicos de publicación y consulta resolvieron la identidad recuperada. Las huellas corresponden a los bytes originales de JSON. Los tres artefactos comprimidos se pueden recuperar con `gzip -dc`.

## Costos y controles

La medición de máquina usa reloj monótono en dos procesos independientes. La reconstrucción y acreditación preliminares se contabilizan aparte del procesamiento incremental. La validación de publicación vuelve a construir el lote, y su tiempo incluye esa repetición. El costo observado de publicación incluye dos escritores e idempotencia. El tiempo total incluye contrapruebas, restauración y consultas recuperadas. Las mediciones de revisión se limitan al armado del expediente y de los recibos. Los tiempos de revisión humana y tokens no estuvieron disponibles. La referencia documental repite el conjunto de 17 comprobaciones del ámbito normativo y de auditoría descrito en la entrega parcial. Es una referencia de recuperación y comprobación documental. Las dos vías no tienen la misma salida operacional, por lo que no se infiere ahorro porcentual de ciclo completo.

| Medición de máquina | Ejecución 1 | Ejecución 2 |
| --- | ---: | ---: |
| Recuperación, reconstrucción y acreditación de la base | 3,793 s | 4,658 s |
| Extracción incremental | 16,098 s | 13,351 s |
| Integración y validación v1 | 17,015 s | 14,619 s |
| Validación de publicación con reconstrucción | 19,927 s | 22,565 s |
| Publicación con dos escritores | 5,963 s | 6,533 s |
| Procesamiento incremental instrumentado, con revisión mecánica y consultas | 65,703 s | 64,114 s |
| Tiempo total del ensayo y contrapruebas, incluida la base | 161,361 s | 191,436 s |
| Recuperación y comprobaciones de la referencia documental | 2,756 s | 3,690 s |

Los tiempos derivados suman las fases indicadas en los datos de medición. El ensayo compartió el equipo con otros controles. [Mediciones por fase en nanosegundos](mediciones-integrales-s12.json)

El ejemplo de R2 se trasladó a `docs/conocimiento/T1-R2/` en `6ca598e` con identidad Git `cbc74d7acfd3efccf7c43913dd17b34bbc0f03f0` y SHA-256 `80e00795370eb9a7fa3b296f58aab8212cde2ef70ebe8f69b68f7b7f19d8bf41`. La única referencia activa actualizada es la guía de R2, incluido su comando de comparación. La prueba confirmó que la transcripción es admitida y que una infracción deliberada en código sigue siendo rechazada. [Ejemplo trasladado](../T1-R2/ejemplo-expediente.json) · [Pruebas retrospectivas](../../../knowledge/tests/test_t1_r4.py)

Las 133 regresiones T0–R3 pasaron en 558,680 segundos. Las dos pruebas nuevas pasaron en 164,275 segundos y las ocho pruebas de consultas pasaron también en la repetición sobre el código final. El comprobador `kal42` de nombres pasó sobre el árbol de trabajo con las adaptaciones.

La CI funcional `scripts/ci.sh --run` terminó con **`ci: OK`** en una copia autocontenida del corte del traslado `6ca598e`. Pasaron los controles de host, las compilaciones A y B, el análisis estático, las reglas de arquitectura y las 10 suites de QEMU y 23 de VMware Fusion. El primer arranque se detuvo en el paso de host porque el socket de Docker no existía. La corrida completa se inició tras levantar el servicio instalado. Las adaptaciones posteriores se limitan a herramientas de conocimiento y se verifican con sus pruebas y comprobadores. [CI posterior al traslado](ci-despues-traslado.txt)

`s10n` pasó dentro de esa corrida completa, incluida la IRQ requerida por su comprobador. El fallo anterior en la copia diagnóstica permanece registrado con causa indeterminada. Los comprobadores y las pruebas funcionales conservaron sus criterios. [Fallo anterior](ci-diagnostico.txt)

## Puerta de aprobación

El ensayo retrospectivo S12 y el traslado documental quedan presentados para aprobación de R4. La línea base oficial sigue siendo T0. La acreditación de repositorio y permisos del canal oficial y el acto de cierre de T1 corresponden a decisiones separadas.
