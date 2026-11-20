# Guía del arquitecto para preparar una Spec

Ejecute las consultas desde un clon con el historial de los cortes de T0 y Python 3.11 o posterior. El catálogo normativo comprobado abarca D-205, D-211, D-275, D-277 y D-278. Los nombres `LDT`, `contrato-LDT` y `H6b` son entradas de navegación cuyo resultado se limita al piloto. [Interfaz](../../query/context.py) · [Informe de cobertura](resultado.md)

## Secuencia de trabajo

1. **Localice el contrato.** Use `entidad` para recuperar el identificador, las disposiciones y sus citas. `D-278/limites-descriptores@475fa2b` selecciona como punto de partida una revisión concreta. La consulta puede incorporar sucesores y antecedentes pertinentes.
2. **Revise vigencia y dependencias.** Use `vigencia` para distinguir ámbitos vigentes, provisionales, sustituidos y disputados. Use `dependencias` para ver la dirección y el alcance de los enlaces registrados.
3. **Alcance el cambio propuesto.** Use `impacto` con una disposición o un tema y describa el cambio. El grafo devuelve candidatos relacionados y vistas de Spec, componente o prueba. Revise manualmente los efectos fuera del ámbito.
4. **Prepare el contexto.** Combine varios temas en `preparar` y escriba el objetivo de la Spec. Consulte `incertidumbres` para incluir expedientes, condiciones provisionales y elementos pendientes de revisión.
5. **Revise las fuentes.** Cada obligación remite a una cita por identificador. Busque la cita en `references` y abra el objeto mediante `git show <commit>:<ruta>`. Use la línea y el texto literal para distinguir el alcance. Lea la condición de aplicación, el expediente y la evidencia antes de resolver un conflicto. La decisión arquitectónica corresponde al arquitecto.

```sh
python3 -B knowledge/query/context.py entidad D-278
python3 -B knowledge/query/context.py vigencia D-205/acceso-supervisor
python3 -B knowledge/query/context.py dependencias D-277
python3 -B knowledge/query/context.py impacto D-277 --objetivo 'Cambiar la retirada al terminar un hilo'
python3 -B knowledge/query/context.py preparar retirada medicion --objetivo 'Diseñar una operación sobre descriptores'
python3 -B knowledge/query/context.py incertidumbres LDT BUG-001
```

## Interpretación del paquete

- `coverage.targets` declara el nivel de cobertura de cada objetivo. `pilot_semantic` indica un tema o elemento reconstruido dentro del piloto. `pilot_evidence` identifica evidencia o atribución de bugs. `extracted_uninterpreted` indica material localizado en R2 todavía sin reconstrucción semántica. `inventoried` señala una entrada excluida del extractor y `pending_source` una entrada pendiente de lector. El mensaje de cobertura aplica también a paquetes con listas vacías.
- Una consulta a D-214 devuelve su nivel de extracción y una referencia al registro, con la lista de obligaciones vacía por falta de interpretación en el piloto. Un identificador sin cobertura conocida devuelve error. Si se combinan D-278 y D-214, cada objetivo conserva su nivel y solo D-278 y su contexto LDT aportan obligaciones.
- `focus` señala el resultado principal del modo elegido. `required_context` incluye obligaciones por ámbito, antecedentes, precondiciones, evidencias y enlaces. `related_context` añade vistas de consulta e inferencias pendientes. Los extractos pueden contener texto de varios ámbitos. Aplique el estado de cada ámbito antes de adoptar una frase.
- `references` contiene la procedencia original y la prioridad de presentación. Una fuente puede ser requerida como evidencia de una prueba aunque el recuento estricto de rutas se base en otro conjunto de testigos. En LDTD deben contemplarse las reglas de comparación y diferencias documentadas.
- A8.2/D-278 exige mantener visibles ambos textos sobre la retirada al acabar un hilo. BUG-001/BUG-008 exige distinguir implementación, verificación y cierre. La evidencia individual de verificación y cierre de BUG-001 sigue pendiente.

Para guardar un paquete, use `--output` con un archivo bajo `out/` o un directorio externo existente. Una salida anterior permanece disponible si la consulta, las citas o la validación del paquete fallan.
