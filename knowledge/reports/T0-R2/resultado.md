# T0-R2 · Extracción determinista

La extracción usa como corte `28c3608688ddc9df467828ae3b99958f97ef2553`. Antes de iniciarla, se comprobó que HEAD coincidía con ese commit, que el árbol estaba limpio y que el commit se podía recuperar con `git archive`. El diff desde el corte de R0 contenía únicamente el contrato T0 y los archivos de T0-R0 y R1.

## Resultado y formato

El archivo publicado reúne el inventario, las redacciones del registro, las declaraciones explícitas, las referencias textuales, los expedientes pendientes y el lote v1 validado con sus índices. Los localizadores de extracción incluyen commit, ruta, línea, columna y texto literal. Las citas v1 usan un extracto único dentro del blob del commit. Cuando se repite una clave TOML, se amplía el extracto alrededor de la línea que seleccionó el lector del TOML. [Extracción de R2](../../records/T0-R2/extraction.json)

- `inventory` clasifica cada entrada de `git ls-tree -r` por estado y motivo. Los Markdown y los archivos TOML, JSON y lock de texto pasan por el reconocimiento léxico. Los lectores estructurales abarcan las fuentes enumeradas abajo. Los archivos de evidencia cruda quedan pendientes cuando carecen de lector R2. El código, los submódulos, los resultados generados y el propio directorio T0 tienen motivos de exclusión.
- `decision_history` y `decision_rows` conservan las altas, alteraciones y bajas de filas del registro en los commits de primer padre que lo cambian. Una etiqueta como «enmienda» conserva su fila. El estado se extrae literalmente. El primer padre fija la historia integrada que observaría el lector de la rama.
- `batch` conserva decisiones, Specs, rondas, bugs definidos por encabezado de ficha, reglas y servidores TOML, contratos de documentos, servicios y operaciones IDL, y DLL y ordinales API. Los encabezados de requisitos y las etiquetas de etapa o enmienda fijan la identidad de ronda. La relación `belongs_to` se deriva mediante `round-parent.v1`. Las 12 disposiciones de D-278 se identifican por clave lógica y revisión. El mapa de claves usa la enumeración escrita de los seis puntos. Los demás IDs de decisión tienen redacciones extraídas y un expediente de segmentación pendiente.
- `declarations` conserva el verbo escrito y sus destinos para las formas reconocidas de «precisa», «modifica», «sustituye» y «deja sin efecto». También conserva los IDs de Spec en las líneas encabezadas por «Depende de» y el contenido del campo `calls` de servidores TOML. Estos datos documentan la declaración original. Un enlace normativo v1 de evolución requeriría además identificar y respaldar las disposiciones y el ámbito afectado.
- `references` conserva ocurrencias léxicas de IDs de decisión, bug y regla, enlaces relativos simples, rutas de proyecto entre comillas de código y referencias hexadecimales entre comillas de código. El conjunto de commits alcanzables desde el corte fija la resolución de abreviaturas. Las rutas se comprueban en el árbol del commit de la cita. Los enlaces se comprueban al nivel de ruta. El valor `target: null` registra cada ocurrencia no resuelta. Las referencias en rangos se recogen por extremo literal.
- `exceptions` registra, entre otros, requisitos encontrados fuera de encabezados reconocidos y las dos discrepancias arquitectónicas pendientes. `bug_claims` conserva los actos expresamente declarados de verificación y cierre de BUG-008 en su informe. El expediente de atribución de BUG-001 queda abierto. A8.2/D-278 sigue siendo un posible conflicto normativo. Ambos expedientes apuntan a la revisión de R0 y a sus fuentes. [Decisión de revisión de R0](../T0-R0/E0.6-riesgos.md)

El reconocimiento léxico tiene alcance definido por sus patrones. Las anclas, referencias Markdown complejas, citas en prosa libre, capítulos de documentos históricos distintos al registro y el contenido de evidencia binaria quedan fuera de la extracción estructural. La vigencia de las disposiciones de D-278 figura como indeterminada en el índice v1. La cobertura de R2 mide clasificación, extracción con esas reglas y procedencia verificable.

## Reproducción y criterio de publicación

Desde la raíz del repositorio, se puede reconstruir la extracción en otro archivo y comparar todos sus bytes. Python 3.11 o posterior y Git bastan para ejecutar el extractor. El proceso lee blobs de Git, valida los localizadores y aplica el validador v1 antes de sustituir atómicamente la salida. [Extractor](../../extraction/extract.py) · [Pruebas sobre casos reales](../../tests/test_r2.py)

```sh
python3 -B knowledge/extraction/extract.py --output /tmp/os2-t0-r2-verificacion.json
cmp /tmp/os2-t0-r2-verificacion.json knowledge/records/T0-R2/extraction.json
python3 -B -m unittest discover -s knowledge/tests -v
```

## Cobertura, integridad y excepciones verificadas

| Medida | Resultado |
| --- | ---: |
| Entradas del árbol clasificadas | 1.224 de 1.224 (100 %) |
| Procesadas por los lectores descritos | 298 |
| Pendientes de lector para evidencia cruda | 335 |
| Excluidas con motivo | 591 |
| Commits de primer padre leídos para el registro | 97 |
| Redacciones de filas de decisión conservadas | 382 |
| Entidades v1 | 699 |
| Citas v1 verificadas contra Git | 711 |
| Disposiciones con revisión propia | 12 |
| Relaciones v1 con ambos extremos resueltos | 196 de 196 (100 %) |
| Declaraciones de fuente con destino identificado | 196 de 196 (100 %) |
| Referencias textuales con destino identificado | 10.489 de 11.016 (95,2 %) |
| Referencias textuales no resueltas | 527 |
| Expedientes adicionales | 293 |

Las 196 declaraciones corresponden a 112 declaraciones de decisiones, 69 dependencias textuales de Specs y 15 entradas TOML de llamadas. El destino H5b de la dependencia de H6 se conserva como variante de H5. Las 527 referencias no resueltas incluyen 505 rutas, 12 abreviaturas de commit y 10 apariciones de identificador. De las 505 rutas, 384 apuntan a `out/`. El inventario usa el árbol Git fijado y el resultado local de una prueba bajo `out/` queda fuera de ese árbol. Los 293 expedientes adicionales contienen 277 decisiones pendientes de segmentación, 14 declaraciones de ronda fuera de encabezados reconocidos y los dos casos retenidos para revisión del arquitecto.

La aceptación usa 45 pruebas, incluidas seis sobre el repositorio real. Comprueban igualdad entre inventario y árbol Git, redacciones y disposiciones de D-278, los R0 de H5a y H5b, la separación entre menciones y declaraciones, y los casos A8.2 y BUG-001/BUG-008. Una ejecución reconstruye el archivo publicado byte por byte. Una extracción contra un commit inexistente devuelve error y preserva la salida anterior. El SHA-256 del JSON es `fe8a96c8c4181206a0e8618a9aa8338e9560f3dd9c866cd667f937f3ce47b4a6`.

La puerta de revisión corresponde al arquitecto. La segmentación restante y la reconstrucción semántica quedan pendientes de la siguiente autorización.
