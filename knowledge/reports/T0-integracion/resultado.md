# Integración de T0 con kal42

La intervención aprobada trasladó la transcripción de R2 a la ubicación documental reconocida por SK. La nueva ruta canónica contiene los 5.320.416 bytes del archivo original. Conserva el blob Git `a39669cd947edfa4653777934f2f527ca125b691` y el SHA-256 `fe8a96c8c4181206a0e8618a9aa8338e9560f3dd9c866cd667f937f3ce47b4a6`. [Publicación R2](../../../docs/conocimiento/T0-R2/extraction.json) · [Propuesta aprobada](decision-kal42.md) · [Manifiesto](manifiesto.json)

La prueba de publicación R2 lee el archivo trasladado y compara la regeneración en un temporal tanto con la publicación actual como con el original histórico. El generador LDT, la consulta de cobertura y las auditorías conservan sus referencias al objeto fijado por commit. Los informes históricos y los 55 artefactos del manifiesto R6 siguen recuperables en `7930927`. [Guía de recuperación](../../../docs/conocimiento/README.md)

## Controles de la intervención

- **Identidad literal.** `cmp`, SHA-256 e identidad de blob coinciden con el archivo de `59e1374` en su ruta original. El traslado se hizo como movimiento de archivo.
- **Control de nombres.** La transcripción real pasa en su ruta documental. El verificador original rechaza los mismos bytes en la ruta antigua y una declaración C con un identificador obsoleto. Los negativos se ejecutan en un directorio temporal y comprueban la ruta denunciada. [Prueba de integración](../../tests/test_kal42_integration.py) · [Verificador original](../../../scripts/check_kal42.py)
- **Reproducibilidad.** Una nueva ejecución con otra semilla de hash reprodujo el lote LDT de R4C y las mediciones completas de las siete consultas R6 byte a byte. Se verificó el manifiesto histórico contra sus objetos Git. Se cotejaron también los siete paquetes y los otros cinco modos de consulta contra una copia recuperada de `60334d6`. Las 12 salidas coincidieron byte a byte. [Lote R4C](../../records/T0-R4C/ldt.json) · [Mediciones R6](../T0-R6/mediciones.json)
- **Regresión y publicación transaccional.** Pasaron 71 pruebas de conocimiento, incluidas las 70 anteriores y el control de integración nuevo. Las regresiones de R2, del lote LDT y de los paquetes locales verificaron que se conserva la última publicación válida ante entradas inválidas o errores de aceptación.

## Reproducción

```sh
git show 59e1374:knowledge/records/T0-R2/extraction.json | cmp - docs/conocimiento/T0-R2/extraction.json
git hash-object docs/conocimiento/T0-R2/extraction.json
shasum -a 256 docs/conocimiento/T0-R2/extraction.json
python3 -B -m unittest discover -s knowledge/tests
python3 -B knowledge/reports/T0-R4/auditar.py --kal42
python3 -B knowledge/pilot/ldt.py build --output /tmp/t0-integracion-ldt.json
cmp /tmp/t0-integracion-ldt.json knowledge/records/T0-R4C/ldt.json
python3 -B knowledge/query/evaluate.py --tokenizador /ruta/temporal/package > /tmp/t0-integracion-r6.json
cmp /tmp/t0-integracion-r6.json knowledge/reports/T0-R6/mediciones.json
scripts/ci.sh --run
```

La comparación de tokens utiliza el paquete y la versión documentados en R6. Para la CI completa use una copia aislada con los submódulos en sus commits fijados y acceso al entorno Docker, QEMU y VMware Fusion del proyecto. [Medición y entorno de R6](../T0-R6/resultado.md) · [Convenciones del proyecto](../../../CLAUDE.md)

## Resultado de la CI general

Se ejecutó `scripts/ci.sh --run` en una copia aislada de `60334d6` con el traslado y sus pruebas, usando los tres submódulos en los commits fijados. La corrida conserva su resumen y sus logs en `out/T0-integracion/ci/`.

| Etapa | Resultado | Duración |
| --- | --- | ---: |
| `test-host` | Pasó. Incluye portabilidad, kal42 y los 23 conjuntos con ASan y UBSan. | 136 s |
| `build-A` | Pasó la matriz de compilación A. | 159 s |
| `build-B` | Pasó la matriz de compilación B. | 380 s |
| `analisis` | Pasó. Cero hallazgos nuevos, seis excepciones de fanalyzer y tres de cppcheck. | 260 s |
| `arquitectura` | Pasó. Cero hallazgos nuevos y 16 excepciones registradas. | 3 s |
| `run-A` | Pasó la matriz de QEMU. | 94 s |
| `run-B` | Falló en `test-s10a.sh B`, caso 1. | 185 s |

En VMware Fusion, el caso 1 de `s10a` midió **68 frames internos (0x44)** para el proceso C. La aserción espera **67** para el mapa, las épocas y el centinela. El ejecutor se detuvo en ese caso. Quedaron sin ejecutar en esa corrida `s10w`, `sm`, `s13`, `s11`, `s11n`, `s12`, `s12n`, `h5`, `h6s` y `h6`. [Aserción de s10a](../../../test/s10a/s10atest.c:343) · [Contrato de prueba](../../../test/s10a/README.md)

Se compiló `B s10a` desde una copia limpia de `60334d6`, anterior al traslado, y se repitió `scripts/test-s10a.sh B` en el mismo host con VMware Fusion 1.17.0. El corte anterior produjo la misma discrepancia de 68 frente a 67 en el mismo caso. Los logs del control están en `out/T0-integracion/build-s10a.log` y `out/T0-integracion/test-s10a.log`. D-278 (5) y H6b documentan una página inicial de LDT financiada por la reserva crítica, lo que orienta la investigación de la diferencia de un frame. La corrida identifica el total y la aserción fallida. La identificación contable del frame adicional queda pendiente de evaluación funcional. [H6b, reserva crítica](../../../docs/specs/H6b.md:337)

**Dictamen.** La transcripción documental superó kal42 y conserva su identidad y procedencia. La CI general requiere resolver el fallo preexistente de `s10a` y volver a ejecutar la matriz completa antes de satisfacer el criterio de cierre de T0. Se solicita revisión arquitectónica del resultado y del tratamiento de ese fallo. A8.2/D-278 y BUG-001/BUG-008 permanecen abiertos. T1 requiere autorización expresa.
