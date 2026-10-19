# HTYPE (grupo B)

Observa `DosQueryHType` sobre los handles 0, 1 y 2: APIRET, tipo y palabra
de atributos (D-60, D-126, D-168). El argumento es el handle por el que
escribe la sonda; `S0.CMD` la corre dos veces con redirección cruzada:
`HTYPE-OUT` (`HTYPE 1 >archivo`, 2 en consola) y `HTYPE-ERR`
(`HTYPE 2 2>archivo`, 0 y 1 en consola).

- **Dual:** sí, en la consola.
- **Importaciones:** `DosWrite` (282), `DosQuerySysInfo` (348), `DosExit`
  (234) y `DosQueryHType` (224).
- **Excluido de la comparación:** el handle redirigido a archivo (`h1.*` en
  `OUT`, `h2.*` en `ERR`).
