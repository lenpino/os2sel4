# T1-R2 · Integración semántica provisional

**Estado.** Entrega para aprobación arquitectónica sobre R1 `b7e8c18`. El resultado es un dossier candidato que conserva el esquema de conocimiento v1. [Integrador](../../integration/semantic.py) · [Procedencia](../../integration/provenance.py) · [Pruebas](../../tests/test_t1_r2.py) · [Contrato T1-R0](../T1-R0/contrato.md)

## Construcción desde una sesión limpia

El arquitecto revisa la normalización de alcance y fuentes en un expediente Git. El operador selecciona ese expediente por commit completo y ruta. La selección constituye el ancla de confianza, igual que en R1. La aprobación de la fuente original y la revisión del expediente se acreditan por separado. Las inferencias permanecen pendientes.

```sh
python3 -B knowledge/integration/semantic.py \
  --repo . \
  --delta /tmp/os2sel4-t1-delta.json \
  --review-commit "$T1_REVIEW_COMMIT" \
  --review-path "$T1_REVIEW_PATH" > /tmp/os2sel4-t1-lote-provisional.json
```

R2 vuelve a ejecutar el extractor a partir de la autorización fijada en el delta. Rechaza cualquier diferencia canónica y comprueba que el expediente, que debe descender de esa autorización, declare el SHA-256 del resultado. Recupera el dossier base y las inferencias por sus hashes. Para T0 usa los artefactos registrados por R6. Valida el lote base con v1 y comprueba sus índices antes de integrar. Una entrada rechazada termina con código 1, diagnóstico y salida estándar vacía. Los comandos consumen objetos Git y emiten JSON.

### Expediente revisado

El objeto contiene `version`, `delta_sha256` y `units`. Cada unidad tiene un ID estable y declara lo siguiente. El [ejemplo sintético](../../../docs/conocimiento/T1-R2/ejemplo-expediente.json) incluye un cambio parcial, una recuperación histórica acotada, una unidad diferida y una auditoría documentada. El blob original se conserva en `b91b3d0:knowledge/reports/T1-R2/ejemplo-expediente.json`.

| Campo | Control |
| --- | --- |
| `changes` | IDs de R1 atribuidos a la Spec o documentación relacionada. La fuente de un cambio de vigencia tiene que corresponder a un cambio propio. Un enlace a un archivo de atribución ambigua conserva su carácter documental y no acredita ese archivo para integrar. |
| `records`, `candidates` | Altas en las cinco colecciones de v1 e inferencias separadas. Se rechazan sustituciones de registros con ID existente, citas fuera del ámbito y nuevos expedientes ya resueltos. |
| `impacts` | Conjunto de pares disposición anterior y ámbito cuyo índice puede cambiar, junto con el estado esperado. Se contrasta con la diferencia completa de índices. El lote muestra aparte las diferencias que el detector justifica como conflicto. |
| `dependencies` | Destino detectado por R1, ámbitos puntuales, estado, fuente primaria cuando corresponde y motivo. La cita debe coincidir con la fuente histórica localizada. |
| `requires` | Fuentes críticas ausentes que afectan a la unidad. Toda fuente crítica declarada en R1 debe quedar asignada. |
| `evidence` | Relación de evidencia, ámbitos, IDs de citas de precondiciones y excepciones, y datos de ejecución acreditados. |
| `audit_events` | Actos individuales por bug. El alcance y el informe general vienen del delta acreditado. |

Las unidades con una fuente indispensable ausente, una dependencia sin resolver o un alcance normativo histórico pendiente se difieren. Conservan sus motivos y localizadores. Las unidades independientes se pueden integrar en el mismo candidato. Una solicitud inválida, por ejemplo sustituir una disposición por fuera de sus ámbitos, impide emitir el candidato.

## Vigencia y cobertura

La integración conserva todos los registros de la base y añade disposiciones con revisión y literal propios. Las relaciones explícitas `refines` y `supersedes` aplican al conjunto de ámbitos acreditado. El validador v1 calcula los índices y exige, para una sustitución de decisión completa, una declaración expresa y cobertura total. El integrador compara cada ámbito de la base, incluidos sucesores e incertidumbres, con la nueva revisión. Una diferencia fuera de la revisión acreditada se rechaza.

En el ensayo sobre el T0 real, una fuente **sintética** precisa una cláusula de D-278 solo para el entorno. El índice pasa el ámbito `entorno` de vigente a precisado y agrega la nueva redacción vigente. Los ámbitos de comparación, el desvío de os2mem y las demás obligaciones del piloto conservan su estado. Una contraprueba ensaya la sustitución de ese mismo ámbito. Las precondiciones del escritor final y la igualdad de prioridad, y las condiciones de comparación LDTD conservadas por T0, siguen disponibles en sus registros originales.

La muestra con auditoría modificó un ámbito preexistente y conservó otros 72. El informe de vigencia muestra los estados anterior y posterior y la unidad revisada que respalda el cambio.

Una referencia a D-214 permite recuperar del registro primario una disposición y revisar solo `criterio-citado`. El lote registra cobertura por par disposición y ámbito. `source_located` acredita localización. `reviewed_provision` identifica el ámbito revisado con respaldo puntual. El resumen conserva las referencias de R1, incluidas las que quedan pendientes de reconstrucción. El ensayo difiere una unidad por una fuente crítica ausente y por D-999, cuya fuente sigue sin localizarse.

## Evidencia, Codex e incertidumbres

Las relaciones de evidencia nueva registran las condiciones y exclusiones mediante IDs de citas. Los ámbitos de una observación quedan contenidos en la disposición a la que se vincula. Los datos de ejecución especifican el programa, entorno, configuración, revisión y resultado que estén respaldados. Las condiciones del piloto permanecen adjuntas al dossier base. El informe de evidencia conserva la unidad que realizó el vínculo.

Una auditoría pendiente conserva motivo y alcance. Los actos se incorporan cuando existe un informe acreditado y sus extractos identifican un solo bug. La detección abre una ficha, la corrección exige su commit, la verificación enlaza esa corrección y exige un commit que la contenga, y el cierre exige su verificación y un acto de autoridad para el mismo sujeto. Los aplazamientos también citan el acto correspondiente. El programa, entorno y resultado de la verificación auditada quedan vinculados a citas. El historial v1 de BUG-001 y BUG-008 se contrasta como regresión. Las pruebas intentan usar evidencia de BUG-008 como verificación de BUG-001 y confirman el rechazo.

Un expediente explícito de contradicción puede vincular disposiciones de decisiones diferentes. El detector añade expedientes abiertos ante solapamientos estructurales sin precedencia acreditada y sucesores incompatibles. V1 mantiene esos ámbitos en conflicto y conserva las fuentes. Detectar contradicciones semánticas generales requiere interpretación de los textos y revisión humana. A8.2/D-278 y BUG-001/BUG-008 se conservan abiertos sin cambios.

## Artefactos y reproducción

El resultado consta de `knowledge` con el lote e índices v1 y las anotaciones del dossier base, `candidates` v1, y un sobre provisional independiente. Ese sobre incluye identidad de base, huellas del delta y del expediente, `vigency`, `scope_coverage`, `units`, `evidence`, `audit`, asuntos pendientes e incertidumbres. El estado general es `provisional`. [Extracto del lote de ejemplo](ejemplo-lote.json)

Pasaron las **115 pruebas** de conocimiento, que incluyen 71 regresiones de T0, 21 casos de R1 y 23 de R2. Dos ejecuciones independientes y un clon limpio produjeron los mismos bytes. La muestra con auditoría se regeneró con el SHA-256 `d5ca6539e00e99b0ac4dc1096e12a1bc8945a990c416a5acccb97bcfad46d9fe`. La CI funcional completa corresponde al cierre de T1.

```sh
python3 -B -m unittest discover -s knowledge/tests
PYTHONPATH=knowledge/tests python3 -B - <<'PY'
import json
import tempfile
from pathlib import Path
from test_t1_r2 import REVIEW, cli, fixture
from provenance import digest, json_bytes

report = Path("knowledge/reports/T1-R2")
with tempfile.TemporaryDirectory() as root:
    directory = Path(root)
    repo = directory / "fixture"
    delta, plan, revision = fixture(repo, recorded=True)
    request = directory / "delta.json"
    request.write_bytes(json_bytes(delta))
    result = cli(repo, request, revision)
    assert result.returncode == 0, result.stderr
    example = json.loads((report / "ejemplo-lote.json").read_bytes())
    assert digest(result.stdout) == example["full_candidate_sha256"]
    archived = Path("docs/conocimiento/T1-R2/ejemplo-expediente.json")
    assert (repo / REVIEW).read_bytes() == archived.read_bytes()
    print(example["full_candidate_sha256"])
PY
```

### Límites y decisiones pendientes

- La relación semántica entre las citas, el alcance y la autoridad se revisa en el expediente. Los controles mecánicos acreditan procedencia, atribución, estructura y efectos de la integración.
- R2 integra redacciones respaldadas por el delta entre extremos. Revisiones intermedias que requieran vigencia independiente necesitan su propia acreditación. El soporte histórico se limita a dependencias de R1 con una fuente primaria localizada.
- La validación v1 recorre el lote para localizar regresiones. La lectura de fuentes adicionales se limita a las unidades seleccionadas. El costo de ciclo completo corresponde al ensayo de R4.
- Las consultas existentes de T0 siguen usando su base aprobada. El contrato para leer las calificaciones del nuevo sobre, la activación y el arranque desde una recuperación corresponden a R3.

## Plan acotado para R3

1. Revisar la forma de persistir el dossier v1, las inferencias y los informes de vigencia, cobertura y auditoría en una revisión candidata íntegra. Fijar sus huellas y vincular el acto de aprobación al candidato exacto.
2. Acreditar la autoridad sobre la referencia de publicación y realizar el cambio atómico condicionado a la revisión predecesora. Mantener las revisiones anteriores recuperables.
3. Reproducir la recuperación con identidad nueva, la publicación concurrente, el fallo antes y después del cambio visible y el reintento con el mismo candidato.
4. Integrar la selección de una revisión única en las consultas y comprobar los ámbitos, la evidencia condicionada y los expedientes antes y después del cambio. Presentar el resultado en la puerta arquitectónica de R3.
