# T1 · Candidato del cierre de H6b

**Estado.** Propuesta para revisión y aprobación arquitectónica. La base local es T0. Los recibos de entrada documentan el alcance y la integración propuestos.

## Cortes

| Elemento | Referencia |
| --- | --- |
| Inicio del delta | `f7276d6`, corte de avance de T0 |
| Fin del delta | `8e94740`, cierre técnico de H6b |
| Acta | `f5345bd`, cierre de H6b y del hito 6 en B |
| Corte de fuentes | `04594c8`, con la precisión del alcance de la prueba de BUG-012 |

La etapa 1 de H6 cerró en `3466734`, antes del corte de avance de T0. El delta incorpora la etapa 2 cerrada el 23 de noviembre. La aprobación condicionada y la acreditación de sus cinco condiciones se fijan en el alcance propuesto. El borrador posterior de SF y las correcciones posteriores al cierre quedan fuera del rango técnico. La ficha de auditoría conserva su propio corte y las referencias Git de los cuatro arreglos. [Alcance propuesto](alcance-propuesto.json) · [Spec y resultado](../../specs/H6b.md) · [Acta](../../sesiones/2026-11-02.md) · [Auditoría](../../revision-bugs/componentes/consola-texto-h6.md)

Para revisar las condiciones de aprobación, el resultado de R3 de la Spec registra 28,8 µs al publicar y 10,9 µs al retirar un objeto de 32 MB en esa corrida. D-278 (1) documenta en ArcaOS los límites `0x0FFF` para 4096 bytes y `0x1FFF` para 5000 bytes comprometidos en `0x2000`. Se conservan las exclusiones de la comparación LDTD y el desvío de `DosQueryMem` sobre el entorno. [R3 de la Spec](../../specs/H6b.md) · [D-278](../../decisiones.md)

## Revisión solicitada

- La clasificación propuesta del delta incluye 95 rutas de H6b, dos de documentación relacionada y 61 de T0/T1 ajenas al cierre funcional.
- La integración propone cuatro disposiciones de D-279. El lector de la LDT y el escritor usan accesos atómicos compatibles. La precisión solo afecta al ámbito de serialización de D-277. Los otros 72 ámbitos de la base conservan su vigencia. La protección posterior del objeto conserva el límite de D-278 y la excepción ante puntero inválido sigue siendo provisional.
- El criterio 6 queda aceptado con la desviación de `wtouch`. Las sondas `h6ba` y `VIOKBD` dual acreditan la ruta de 16 bits dentro de sus condiciones. El caso N4 conserva sus propios límites.
- D-274 queda localizado en la fuente primaria. La traducción de la relación a sus disposiciones históricas sigue pendiente. A8.2/D-278 y BUG-001/BUG-008 conservan sus expedientes.
- La ficha de BUG-009 a BUG-012 distingue hallazgo, arreglo, verificación documentada y cierre. Para BUG-012, la prueba de host acredita el cálculo y la ficha reserva el cableado a la integración. Las salidas bajo `out/` citadas por los informes carecen de resguardo en los commits.

[Integración propuesta](revision-propuesta.json) · [Resultado de N4](../../revisiones/hito6b-utilidad.md)

## Candidato validado

La huella del manifiesto es `1589673e2b5d42e550670302f5626c2793c5735d30fc54bf857373fd66fa0ac6`. Su predecesora es `pub-442ced245743dcb2cd10f5b1d0194dfc7c62785ae00ca3ee8862dd2e31c6e6ce`. El publicador verificó en modo `prepare` la vigencia de esa base, la procedencia y la reproducción canónica del lote. La activación local requiere el acto del arquitecto sobre esa huella y predecesora. [Manifiesto del candidato](manifiesto-candidato.json)

Desde la raíz del repositorio, reproducir los artefactos en un directorio temporal y cotejar el manifiesto.

```sh
set -e
H6B_T1_DIR=$(mktemp -d)
python3 -B knowledge/extraction/incremental.py --repo . \
  --authorization-commit ba8887207d5a23e40cb5c5da19b092951ae310ce \
  --authorization-path docs/conocimiento/T1-H6b/alcance-propuesto.json \
  > "$H6B_T1_DIR/delta.json"
python3 -B knowledge/integration/semantic.py --repo . --delta "$H6B_T1_DIR/delta.json" \
  --review-commit 7c7489a5782276ffa1b6d829fed527082eaf17cb \
  --review-path docs/conocimiento/T1-H6b/revision-propuesta.json \
  > "$H6B_T1_DIR/lote.json"
python3 -B knowledge/publication/publish.py --repo . prepare \
  --delta "$H6B_T1_DIR/delta.json" --provisional "$H6B_T1_DIR/lote.json" \
  > "$H6B_T1_DIR/candidato.json"
cmp "$H6B_T1_DIR/candidato.json" docs/conocimiento/T1-H6b/manifiesto-candidato.json
```
