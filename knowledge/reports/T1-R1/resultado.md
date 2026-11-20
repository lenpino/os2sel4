# T1-R1 · Detección y extracción de cambios

**Estado.** Entrega para aprobación arquitectónica sobre la línea base R0 `a39e9da`. La implementación produce un delta documental sobre un cierre acreditado. [Contrato aprobado en R0](../T1-R0/contrato.md) · [Extractor](../../extraction/incremental.py) · [Controles de acreditación](../../extraction/t1_authorization.py) · [Pruebas](../../tests/test_t1_r1.py)

## Ejecución desde una sesión limpia

Desde un clon con los objetos Git de la base, el cierre, las fuentes y la autorización, ejecutar con Python 3.11 o posterior.

```sh
python3 -B knowledge/extraction/incremental.py \
  --repo . \
  --authorization-commit "$T1_AUTH_COMMIT" \
  --authorization-path "$T1_AUTH_PATH" > /tmp/os2sel4-t1-delta.json
```

El operador autorizado selecciona por OID completo y ruta el registro revisado por el arquitecto. Este registro fija la interpretación de los documentos originales y la atribución de cada ruta al ámbito. La selección del registro constituye el ancla de confianza. El extractor comprueba objetos, citas literales, huellas, correspondencia del ámbito y ascendencia. La competencia de quien aprobó y el sentido de sus declaraciones quedan acreditados por la revisión humana de las fuentes. Con una entrada inválida devuelve código 1 y un diagnóstico, con la salida estándar vacía. Si se conserva un delta anterior, capturar la ejecución nueva en otro archivo hasta verificar el resultado.

### Registro de autorización

Usar como referencia el [ejemplo completo](ejemplo-autorizacion.json) del ensayo sintético. El manifiesto candidato de R0 requiere los artefactos que producirán las rondas siguientes. El registro de entrada de R1 conserva únicamente las entradas revisadas y su procedencia.

| Campo | Contenido |
| --- | --- |
| `version` | Versión 1 del registro de entrada. |
| `base` | Identidad de publicación, corte de avance, corte de fuentes y ruta y SHA-256 del manifiesto en el commit de publicación. Para T0 se verifica la combinación fijada en R0. Para una publicación ordinaria o de seguimiento se cotejan sus cortes declarados con el manifiesto de esa publicación aceptada. |
| `source_cut` | Corte que contiene las citas. La autorización se fija en ese corte o en un descendiente. |
| `spec` | Identidad, ámbito, fuente de la versión aprobada y actos de aprobación y cierre vinculados a la misma Spec y ámbito. La aprobación es `unconditional` o `conditional`. Un cierre se acepta como `definitive`. |
| `spec.conditions` | Condiciones literales acreditadas con resultado `fulfilled` o `authorized_exception` y su evidencia. Si la aprobación fue condicionada, declarar al menos una y acreditar todas las identificadas en la revisión humana del acto. |
| `audit` | `pending` con alcance y motivo o `recorded` con alcance, informe versionado y corte revisado. |
| `missing_sources` | Fuentes que el revisor declara faltantes, con alcance, motivo y criticidad. |
| `scope` | Pares exactos de rutas antigua y nueva con categoría y justificación. En un alta o retirada una ruta es nula. La atribución cubre la diferencia completa del par. Un archivo con cambios mezclados queda ambiguo hasta que se acredite el ámbito. |

Cada cita identifica `commit`, `path` y `quote`. El corte técnico del cierre debe descender del corte de avance y ser posterior en la historia. El acta puede estar en ese corte o en uno posterior que lo identifique inequívocamente mediante su OID o un prefijo único de commit alcanzable. La aprobación y la versión aprobada quedan a más tardar en el corte técnico. El registro conserva por separado los dos extremos del delta y el corte de fuentes.

### Evidencia del repositorio

- **S12.** La versión histórica en `80fdde2` documenta la aprobación para implementar R1–R6. La bitácora en `7a8e37c` documenta el cierre de S12 y cita `42e46bb` y `80fdde2`. La prueba verifica ambas citas y la relación de ascendencia. S12 precede al corte de avance vigente de T0 y sirve como caso de acreditación documental. [Spec S12](../../../docs/specs/S12.md) · [Bitácora](../../../docs/sesiones/2026-11-02.md)
- **H6b.** La aprobación condicionada, la incorporación de sus condiciones y el cierre de R3 son actos de ámbitos distintos. R1 rechaza un cierre de ronda presentado como cierre definitivo. [Informe de integración R0](../T1-R0/integracion.md)
- **Arranque sobre T0.** Una prueba crea un cierre sintético sobre una copia del corte `da0c55c`, verifica el manifiesto de integración y usa `f7276d6` como inicio. El acta de T0 cae dentro del rango y aparece como ambigua salvo que su atribución se acredite. La prueba del cierre multicommit usa además una publicación sintética en una rama separada. [Acta T0](../T0-integracion/cierre-T0.md) · [Pruebas](../../tests/test_t1_r1.py)

## Formato del delta y cobertura

El delta v1 es JSON UTF-8 con claves ordenadas. Incluye el registro de autorización por commit, ruta y huella, la base, los tres cortes, la auditoría y las fuentes faltantes. Cada cambio Git lleva un ID estable para el mismo rango y par de rutas. Sus extremos identifican commit, ruta, modo y objeto. Una similitud de Git de al menos 50 % permite emparejar un traslado. La comparación de contenido usa los objetos Git, incluso si el árbol de trabajo tiene cambios locales.

| Sección | Interpretación |
| --- | --- |
| `files[].facts` | Líneas de los dos extremos, objetos de evidencia y elementos potencialmente afectados. Se reutilizan identidades de T0 cuando existe un lector. En D-278 se separan claves de disposición y texto literal. `identical_dispositions` registra igualdad textual, sin inferir vigencia. Si el lado opuesto tiene un problema de lectura, la ausencia de una entidad en ese lado se presenta como `unconfirmed`. |
| `files[].documentary` | Menciones, vínculos y relaciones declaradas o derivadas por reglas documentales de T0. Conserva el lado de la observación y el localizador exacto. El traslado de un archivo vuelve a evaluar los enlaces relativos antes y después. |
| `files[].scope`, `pending_changes` | Clasificación acreditada como propia de la Spec, documental relacionada, ya publicada, de otra Spec, independiente o ambigua. Los pares sin atribución se registran como ambiguos. Los asuntos ajenos, independientes y ambiguos quedan enumerados para seguimiento. |
| `dependencies`, `coverage` | Referencias históricas o sin resolver, ocurrencias, resultado de localización y contadores de cambios y lectores. `source_located` acredita acceso a una fuente. `pilot_semantic` identifica las cinco decisiones del piloto T0 dentro de su cobertura ya aprobada. `at_source: null` indica ausencia de resolución en el corte de la ocurrencia. |
| `hypotheses` | Sección reservada para hipótesis semánticas. R1 la deja vacía. |

El [extracto del delta sintético](ejemplo-delta.json) muestra el cambio de una cláusula de D-278 y las cinco claves con texto idéntico. También muestra un enlace relativo que apuntaba a una fuente antes de un traslado y queda sin resolver en la nueva ruta. El caso incluye un contrato IDL modificado, una evidencia binaria detectada, una fuente crítica ausente y cambios ajenos.

### Límites e incertidumbres

- El rango muestra el cambio neto entre cortes. La acreditación de aportes de varias Specs dentro del mismo archivo requiere desambiguación del arquitecto. Los archivos ambiguos conservan evidencia literal para la revisión.
- La identificación de cláusulas numeradas reusa el lector aprobado de D-278. Otras decisiones conservan su fila y referencias. Los encabezados de Specs y contratos identifican secciones potenciales. La coincidencia de títulos, los formatos anómalos y los lectores ausentes quedan como restricciones de cobertura.
- Los binarios, archivos de código y entradas Git especiales quedan en el inventario con objeto y ruta. Los lectores semánticos para estos artefactos quedan fuera de R1. Las rutas del delta se representan en UTF-8. La resolución de identificadores se limita a fuentes primarias reconocidas y a caminos Git acotados. Los resultados vacíos conservan su incertidumbre.
- El arranque de una revisión de recuperación requiere el registro de publicación que se definirá en R3. El extractor de R1 acepta cierres ordinarios. Los datos de una auditoría disponible se preservan como insumo documental.
- A8.2/D-278 y BUG-001/BUG-008 conservan su estado abierto. Los formatos de conocimiento v1 y los artefactos históricos permanecen intactos.

## Reproducción y verificaciones

Pasaron 92 pruebas en la suite de conocimiento, las 71 regresiones de T0 y 21 casos de R1. El delta sintético completo produjo el SHA-256 `4f030560a9fc191a64ae4796a07a4f13fc76ed128e9f796d8a0251e6f244c240`. La CI funcional completa corresponde a la puerta de cierre de T1.

```sh
python3 -B -m unittest discover -s knowledge/tests
PYTHONPATH=knowledge/tests python3 -B - <<'PY'
import hashlib
import json
import tempfile
from pathlib import Path
from test_t1_r1 import cli, fixture

report = Path("knowledge/reports/T1-R1")
with tempfile.TemporaryDirectory() as directory:
    repo = Path(directory)
    _, revision = fixture(repo)
    result = cli(repo, revision)
    assert result.returncode == 0, result.stderr
    expected = json.loads((report / "ejemplo-delta.json").read_bytes())
    assert hashlib.sha256(result.stdout).hexdigest() == expected["full_delta_sha256"]
    assert (repo / "authorization.json").read_bytes() == (report / "ejemplo-autorizacion.json").read_bytes()
    print(expected["full_delta_sha256"])
PY
```

La prueba de reproducibilidad compara bytes entre dos procesos y un clon independiente. Incluye una modificación local ajena al corte para comprobar que la extracción se mantiene anclada a objetos Git. Las pruebas negativas comprueban rechazo sin delta para aprobaciones, cierres, rangos y ámbitos inválidos. El conjunto contrasta cada localizador literal de la muestra con Git y verifica que una cláusula de formato desconocido quede sin confirmar.

## Plan acotado de R2

1. Usar los artefactos de R1 como entrada provisional. Revisar ámbito, procedencia, dependencias y fuentes críticas antes de integrar.
2. Resolver las dependencias históricas necesarias con sus fuentes. Aplicar cambios acreditados por disposición sobre una revisión candidata v1. Conservar ámbitos supervivientes, precondiciones, evidencia y expedientes abiertos.
3. Integrar estados documentados de auditoría, con la cadena de corrección, verificación y cierre por sujeto. Someter inferencias y promociones de cobertura al arquitecto.
4. Ejecutar validaciones v1, comparación con la base y regresiones de consulta. Presentar lote provisional, conflictos y contrapruebas. La publicación transaccional corresponde a R3.
