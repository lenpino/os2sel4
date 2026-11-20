# Corrección acotada de s10a

La corrección adapta la prueba al cargo requerido por D-278 (5). El cambio se concentra en la prueba de integración B, su ejecutor y su documentación. Las funciones invocadas por la prueba siguen siendo las originales. [Diagnóstico aprobado](diagnostico-s10a.md) · [Prueba](../../../test/s10a/s10atest.c) · [Ejecutor](../../../scripts/test-s10a.sh) · [Descripción de los casos](../../../test/s10a/README.md)

## Justificación del diff

- **Caso 1.** Tres observaciones alrededor de las llamadas reales exigen 67 frames internos después de crear el espacio y después de reservar la región de LDT. La única llamada de compromiso observada debe ser de 4 KiB de solo lectura y con el atributo interno en `0xFFFF0000`. Después se exigen 68. La cuenta se expresa como 64 del mapa, 2 de épocas, 1 del centinela y 1 de la página inicial de la LDT. Las tres medidas y la cuenta final exigen cero frames de usuario y cero retirados. Si aparece una etapa adicional, cambia la dirección o se cobra otro frame, la prueba falla. [Observación de la secuencia](../../../test/s10a/s10atest.c:221) · [Caso 1](../../../test/s10a/s10atest.c:448)
- **Caso 3.** Al destruir C se comprueba que `space_stats` devuelve `NOT_FOUND` para ese proceso. Los frames usados deben bajar exactamente en la suma del cargo interno y de usuario. También se comprueban el espacio retirado, las tablas activas devueltas y los frames libres más las tablas retenidas. El chequeo final de los contadores de la prueba conserva sus condiciones originales. [Contabilidad de devolución](../../../test/s10a/s10atest.c:373)
- **Caso 4.** La corrida de observación corrigió sólo la composición del caso 1 y registró el detalle del fallo anterior del caso 4. Con un objeto menos, el ejecutor original detectó un aviso `para=región interna`. La personalidad identificó `LDT` en `0xFFFF0000`. Con esta evidencia, la prueba definitiva separa dos intentos. Con un objeto menos exige reserva exitosa de la región LDT y fallo de compromiso en su primera página, con causa de reserva crítica. Con dos objetos menos exige fallo durante la creación del espacio y el aviso específico `para=centinela`. El ejecutor exige exactamente un aviso apropiado por intervalo, con marcadores únicos y en el orden previsto. En ambos intentos se verifica la desaparición del espacio y la restauración exacta de los contadores. [Intentos del caso 4](../../../test/s10a/s10atest.c:559) · [Control de avisos](../../../scripts/test-s10a.sh:66)

La preparación por agotamiento sigue devolviendo las reservas de una página de manera incremental hasta obtener la primera creación exitosa. Los dos intentos de comprobación se hacen una vez cada uno, con un objeto de diferencia entre ellos.

```sh
git diff a9f8bc2 HEAD -- test/s10a/s10atest.c test/s10a/README.md scripts/test-s10a.sh
scripts/build.sh B s10a
scripts/test-s10a.sh B
python3 -B -m unittest discover -s knowledge/tests
scripts/ci.sh --run
```

## Resultado aislado en VMware Fusion

El ejecutor corregido terminó con `S10A OK B`. Pasaron los cinco casos, incluidas las comprobaciones de rollback y el chequeo final de contadores originales. Los avisos de los dos intentos del caso 4 fueron `para=región interna` y `para=centinela`, respectivamente. Los logs de observación y de la prueba aislada se conservan en `out/T0-correccion-s10a/`.

| Medida de C | Antes | Después |
| --- | ---: | ---: |
| Compromiso de la primera página LDT | 67 internos y 0 de usuario | 68 internos y 0 de usuario |
| Destrucción de C, frames globales usados | 72 | 0 |
| Destrucción de C, espacios | 1 | 0 |
| Destrucción de C, tablas activas | 27 | 15 |
| Destrucción de C, libres más retenidas | 96.156 | 96.240 |

En la destrucción, la diferencia de 72 frames corresponde a los 68 internos y los cuatro frames de usuario que C comprometió en el caso 2. Las 12 tablas de C salen del conjunto activo. La suma de libres más retenidas aumenta en `72 + 12 = 84`. La prueba comprueba esa relación y la inexistencia del espacio, incluso si otro entorno entrega distintos totales globales de partida.

Pasaron las 71 pruebas de conocimiento. El JSON documental de R2 coincide byte por byte con `1ba3399`: 5.320.416 bytes y SHA-256 `fe8a96c8c4181206a0e8618a9aa8338e9560f3dd9c866cd667f937f3ce47b4a6`. Los esquemas, datos y pruebas de conocimiento de T0 conservan el estado aprobado.

## Incidencia separada en la primera CI completa

La primera ejecución de `scripts/ci.sh --run` pasó host, portabilidad, kal42, builds A/B, análisis, arquitectura y ejecución A. En B se detuvo en `test-s3.sh B`, antes de llegar a `s10a`. El invitado emitió `S3 OK B` y `S3 COM1 OK`, pero el servicio de tiempo registró `irq temprana descartada` y `irq pin=2 sin interrupción en 100 ms`. El verificador exigía observar la IRQ después de calibrar. Se conserva el resumen y el COM2 original en `out/T0-correccion-s10a/ci-intento1/`.

Se comprobó que la VM de ArcaOS estaba en pausa y se ejecutó una vez `test-s3.sh B` de forma aislada. La interrupción fue observada y el ejecutor pasó, con 60 terminaciones verificadas. El control se conserva en `out/T0-correccion-s10a/test-s3-control.log`. El síntoma fue transitorio entre esas dos corridas. Se repitió el comando de CI completo sobre el mismo árbol y con las comprobaciones originales.

## CI completa

La segunda ejecución terminó con `ci: OK` y código 0. Las compilaciones y ejecuciones usaron una copia aislada de `a9f8bc2` con los tres archivos del diff de `s10a`, cotejados byte por byte con los del árbol principal. Los resúmenes, logs y trazas COM1/COM2 están en `out/T0-correccion-s10a/ci-intento1/` y `out/T0-correccion-s10a/ci-intento2/`.

| Etapa | Primera ejecución | Segunda ejecución |
| --- | --- | --- |
| Host | OK, 99 s | OK, 102 s. Portabilidad, `kal42` y 23 de 23 conjuntos de host con ASan y UBSan. |
| Compilación A | OK, 57 s | OK, 57 s. |
| Compilación B | OK, 170 s | OK, 137 s. |
| Análisis estático | OK, 296 s | OK, 268 s. Cero hallazgos nuevos de `fanalyzer` y `cppcheck`. |
| Arquitectura | OK, 2 s | OK, 3 s. Cero hallazgos nuevos. |
| Ejecución A | OK, 90 s | OK, 90 s. Las 10 suites configuradas. |
| Ejecución B | Fallo de `s3`, 13 s | OK, 508 s. Las 23 suites configuradas. |

En la segunda CI, `s3` observó la IRQ y pasó. `s10a` repitió los cinco casos, el alta `67 → 67 → 68` y las cifras de liberación de la ejecución aislada. Pasaron también las diez suites B posteriores a `s10a`, hasta `h6`. El registro de la primera ejecución conserva el fallo transitorio de `s3` por separado.

El cierre definitivo de T0 queda para decisión arquitectónica. A8.2/D-278 y BUG-001/BUG-008 siguen abiertos. T1 sigue pendiente de autorización.
