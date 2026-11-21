# Publicaciones documentales de T0

**T0 está cerrada y aprobada sobre `f7276d6`.** El acta reúne el resultado de integración, la cobertura del piloto LDT y el traspaso para una futura decisión sobre T1. [Cierre y traspaso de T0](../../knowledge/reports/T0-integracion/cierre-T0.md)

La transcripción literal de R2 se publica en [T0-R2/extraction.json](T0-R2/extraction.json). Su corte documental es `28c3608`. El artefacto original de `59e1374` conserva su ruta histórica y sigue disponible en Git.

```sh
git show 59e1374:knowledge/records/T0-R2/extraction.json | cmp - docs/conocimiento/T0-R2/extraction.json
shasum -a 256 docs/conocimiento/T0-R2/extraction.json
```

El SHA-256 esperado es `fe8a96c8c4181206a0e8618a9aa8338e9560f3dd9c866cd667f937f3ce47b4a6`. Para regenerar una copia de verificación, use el extractor con salida temporal y compare el resultado con la publicación.

```sh
python3 -B knowledge/extraction/extract.py --revision 28c3608688ddc9df467828ae3b99958f97ef2553 --output /tmp/os2-t0-r2-verificacion.json
cmp /tmp/os2-t0-r2-verificacion.json docs/conocimiento/T0-R2/extraction.json
```

Los informes y manifiestos aprobados describen sus cortes originales. Abra esos cortes para seguir sus rutas. El manifiesto de R6 se verifica en `7930927`. [Decisión de integración](../../knowledge/reports/T0-integracion/decision-kal42.md)

## Expediente de T1

D-T1-CIERRE aprobó el cierre técnico de T1 en `a8ce24e`. La habilitación del canal oficial y la primera publicación quedan pendientes de decisiones expresas. T0 sigue siendo la publicación oficial vigente. [Expediente de cierre](T1-cierre/expediente.md) · [Guía para futuras Specs](T1-cierre/operacion.md) · [Propuesta del canal oficial](T1-cierre/canal-oficial.md)

D-T1-CANAL autorizó un ensayo independiente. El laboratorio comprobó la publicación y recuperación en Git bare. Los permisos y las políticas del canal oficial siguen pendientes de acreditación. [Acta del ensayo](T1-cierre/acta-canal.md)
