# T1-R4 · Ensayo histórico S12

**Resultado parcial.** El ciclo histórico se detuvo antes de la extracción incremental. Falta una publicación de conocimiento acreditada anterior al cierre de S12 y el publicador solo admite el cierre posterior de T0 como base inicial. La CI del corte aprobado de R3, por su parte, falló en `kal42`. Las 133 regresiones de conocimiento pasaron. [Traza S12](traza-s12.json) · [CI del corte R3](ci-corte-r3.txt) · [Informe final de T1](informe-final-t1.md)

## Selección y procedencia

S12 tiene aprobación inequívoca para R1–R6 en `3eb0201`, corte técnico de cierre en `80fdde2` y registro definitivo que lo cita en `7a8e37c`. El corte `8b742bb` registra la línea base de trabajo de S12 R0. Sus decisiones originales, documentos y evidencias están disponibles como objetos Git. El registro distingue esa línea base de los resultados no versionados en `out/baseline-S12`. [Spec S12](../../specs/S12.md) · [Bitácora](../../sesiones/2026-11-02.md)

El ámbito del ensayo es la precisión de la falta de espacio y de la atomicidad respecto de D-224 y D-254, con la dependencia histórica de D-253 y el drenaje de D-223. D-255 delimita qué cambia y cuándo se aplica. El ensayo también incluye el expediente individual de BUG-008, vinculado a S12. H6b tiene una aprobación condicionada y evidencia adecuada, pero el registro inspeccionado acredita el cierre de R3 y S12 acredita el cierre definitivo de la Spec. [Registro de decisiones](../../decisiones.md) · [Informe R0](../../../knowledge/reports/T1-R0/integracion.md)

| Control común a la vía documental y al ciclo T1 | Resultado documental sobre los cortes fijados |
| --- | --- |
| Cambio parcial | D-254 ya delimita la sustitución de D-224 (3) a la falta de espacio. En el cierre, D-255 respalda la reserva por operación y conserva D-224 (3) para un fallo tardío de copia. D-255 (4) mantiene la atomicidad por trozo como desviación documentada. |
| Obligaciones supervivientes | Las filas completas de D-223, D-224 y D-253 son idénticas entre `8b742bb` y `80fdde2`. D-255 aparece en el intervalo. La identidad literal de las filas acredita conservación documental. El contraste del índice por disposición sigue pendiente. |
| Evidencia condicionada | `ARCHIVOS`, grupo J, ArcaOS 20.45, cuatro procesadores, JFS en `C:` y FAT de 1,44 MB en `A:`. El alcance es archivos regulares. Hubo 34 casos de solapamiento observado, uno con el mismo handle que distingue las dos hipótesis. Las marcas de inicio y fin limitan lo que puede inferirse sobre competencia dentro del sistema de archivos. |
| Dependencia histórica | D-253 fija la ventana y el umbral. D-223 conserva el requisito de drenaje antes de reutilizar la ventana. Las citas localizan las fuentes. La cobertura semántica no se ha promovido. |
| Auditoría por sujeto | Al cierre de S12 la auditoría figura pendiente para el ensayo. La detección posterior está en `58f0da9`, la corrección en `9c48bfc` y la verificación e informe individual de cierre en `e085c1c`. El reproductor de BUG-008 pasó 24 comprobaciones en host con ASan y UBSan. La evidencia de ese informe se atribuye a BUG-008. |
| Incertidumbres | El alcance de la inferencia de atomicidad completa permanece limitado por la sonda. A8.2/D-278 y BUG-001/BUG-008 conservan su estado abierto en T0. |

[Capturas de ARCHIVOS](../../investigacion/s0/2026-11-11/README.md) · [Detección de BUG-008](../../revision-bugs/s12-2026-11-12.md) · [Verificación y cierre individual](../../revision-bugs/cierre-bug008-2026-11-13.md) · [Expedientes heredados](../../../knowledge/reports/T0-integracion/cierre-T0.md)

## Bloqueo reproducido en R1–R3

1. Una copia bare que contiene solo el historial alcanzable desde `8b742bb` permite recuperar las fuentes originales. El árbol de ese corte carece de `knowledge/` y `docs/conocimiento/`. El primer commit local de conocimiento, `dd964f2`, es descendiente del cierre de S12. La copia histórica carece de los objetos del cierre de T0 y `publish.py current` devuelve código 1 con salida vacía.
2. En una segunda copia, con los objetos completos, se acredita el cierre real de S12 y se intenta usar el T0 aprobado como base. Con el corte histórico del acta, R1 rechaza los cortes por incompatibles. Al extender el corte de fuentes hasta el cierre de T0 para aislar el segundo control, R1 también rechaza la operación porque `80fdde2` precede al avance T0 `f7276d6`. En ambos casos devuelve código 1 y cero bytes de delta.
3. Una recuperación de R3 requiere un destino anterior ya presente en la cadena de publicaciones. El arranque implícito de la cadena está fijado a T0 y un manifiesto de base restaurada exige sus mismos cortes. Un checkout histórico de la fuente conserva estas reglas. La referencia de publicación de la copia histórica nunca se creó.

La aprobación de ensayo del candidato queda pendiente porque el ensayo se detuvo antes de generar un delta acreditado. La integración, el manifiesto, la publicación, la recuperación y las consultas semánticas antes y después de S12 dependen de una base histórica admitida. Los casos de R3 dan evidencia independiente del mecanismo con lotes sintéticos, incluidos rechazo de entrada inválida, falta de aprobación, base obsoleta, reintentos, recuperación e interrupción de un lector durante el cambio. [Verificador de S12](verificar_s12.py) · [Pruebas de R3](../../../knowledge/tests/test_t1_r3.py) · [Ejemplo independiente de manifiestos](../../../knowledge/reports/T1-R3/ejemplo-manifiestos.json)

## Reproducción y costo observado

```sh
T1_R4_FIRST=$(mktemp -d)
T1_R4_SECOND=$(mktemp -d)
python3 -B docs/conocimiento/T1-R4/verificar_s12.py --out "$T1_R4_FIRST"
python3 -B docs/conocimiento/T1-R4/verificar_s12.py --out "$T1_R4_SECOND"
cmp "$T1_R4_FIRST/traza-s12.json" "$T1_R4_SECOND/traza-s12.json"
python3 -B -m unittest discover -s knowledge/tests
```

Las dos ejecuciones produjeron la misma traza, SHA-256 `eb49b78e3ded3b065bcbd160a6f7e84717abcb92bce139bee6ce000df9cf9c9d`. El verificador comprobó 17 citas en 10 versiones de documentos que suman 665.301 bytes leídos. La consulta Git y sus comprobaciones duraron 1,886 y 1,809 segundos. La preparación de copias y los rechazos de arranque y R1 duraron 7,101 y 4,451 segundos. Las 133 regresiones de T0–R3 pasaron en 461,496 segundos. [Mediciones separadas](mediciones-s12.json)

El mismo conjunto de controles de la tabla se usaría para aceptar la actualización incremental y la vía documental. La medición documental disponible cubre recuperación y comprobaciones de las fuentes elegidas. Los costos de extracción válida, integración, validación, revisión humana, publicación, consultas y recuperación de S12 siguen sin medición. Tampoco hay medición de tokens ni estimación de ahorro. Los bytes leídos son volumen de entrada de Git. El costo de la regresión completa es una medida separada. La comparación del ciclo completo queda pendiente.

## Canal compartido y CI

La suite de R3 prueba el contrato en repositorios Git bare aislados. Dos escritores compiten sobre una referencia directa común, Git condiciona el cambio al OID anterior y el lector fija el commit una sola vez. El ensayo prueba además que la recuperación genera una identidad nueva y conserva la predecesora. La rama local de trabajo tiene configurado el remoto `bitbucket`. Queda pendiente acreditar el repositorio oficial designado, los permisos efectivos de sus escritores y la garantía de comparación atómica en ese canal. La referencia local oficial sigue ausente y el conocimiento oficial sigue en T0.

La CI completa `scripts/ci.sh --run --limpio` del commit `7ec90ff` se ejecutó en una copia con los tres submódulos fijados. Portabilidad pasó y el paso de host se detuvo por `kal42` al leer las citas de `knowledge/reports/T1-R2/ejemplo-expediente.json`. El resto de las etapas quedó omitido. El diagnóstico propone trasladar el ejemplo documental a `docs/conocimiento/T1-R2/` y actualizar su enlace, conservando los bytes y el comprobador. Se ensayó el traslado en la copia aislada. Ambos archivos tenían el SHA-256 `80e00795370eb9a7fa3b296f58aab8212cde2ef70ebe8f69b68f7b7f19d8bf41` y pasaron el control de prefijos en la ubicación documental. El ejemplo aprobado conserva su ruta original en el proyecto. [Salida de CI del corte aprobado](ci-corte-r3.txt) · [Precedente documental de T0](../../../knowledge/reports/T0-integracion/decision-kal42.md)

La primera corrida con el traslado superó `test-host` y `build-A`. En `build-B`, Git no pudo ver dentro del contenedor los objetos alternativos que apuntaban al host. Se copiaron los objetos necesarios al clon, se retiró el descriptor alternativo de esa copia y se comprobó su conectividad. El reintento usa `scripts/ci.sh --run` sobre esa copia autocontenida y conserva la caché de la corrida limpia. [Primera corrida diagnóstica](ci-diagnostico-primer-intento.txt)

La copia autocontenida superó `test-host`, ambas compilaciones, el análisis estático, las reglas de arquitectura y las diez suites de QEMU. En VMware Fusion pasaron las diez primeras suites y se detuvo `s10n`. El invitado emitió `S10N OK B`, pero el supervisor rechazó la prueba por falta de la IRQ observada del temporizador. El log registra que el pin 2 no recibió interrupción en 100 ms. La causa sigue sin determinarse. [Resumen y evidencia de la detención](ci-diagnostico.txt)

La repetición puntual de `s10n` y las doce suites restantes terminaron con código 0. Esto completa el control de las 23 suites de B entre ambas ejecuciones. La CI diagnóstica íntegra conserva el resultado de fallo. [Repetición y continuación de VMware](ci-continuacion-b.txt)

## Decisión arquitectónica pendiente

La opción que mantiene S12 como caso histórico requiere autorizar y acreditar una publicación inicial de ensayo acotada a `8b742bb` y a estas disposiciones. Su contenido necesita citas primarias, cobertura explícita y validación v1. El acto de aprobación deberá ligar la identidad de ensayo, el corte de fuentes, los ámbitos y la huella del manifiesto. La admisión de la raíz histórica en R1–R3 requiere su propia aprobación. En el repositorio aislado, R1 deberá verificar los cortes de esa raíz, R2 recuperar el dossier por hash y R3 reconocerla como predecesora inicial. El canal oficial conserva el arranque T0. El siguiente paso sería repetir los controles de la tabla sobre el candidato exacto y registrar la aprobación de ensayo. [Validación de la base en R1](../../../knowledge/extraction/t1_authorization.py) · [Arranque y cadena de R3](../../../knowledge/publication/publication_store.py)

Otra opción es emplear una Spec posterior a T0 que ya tenga una publicación anterior admisible y satisfaga los cuatro requisitos del caso. El historial local inspeccionado termina en las rondas de T1 y no aporta ese caso. Se recomienda la primera opción si se conserva el requisito del ensayo histórico con S12. El ajuste documental de `kal42` puede revisarse de forma independiente.
