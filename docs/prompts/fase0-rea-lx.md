# Prompt: fase 0 del plan de incógnitas (REA frente a LX)

Sesión de **análisis**, no de implementación (D-04, D-05). Ejecutar en Claude
Code dentro de `~/os2sel4`, con el skill de REA cargado.

```text
Fase 0 del plan de incógnitas: comprobar si REA lee binarios LX de OS/2.
Esta sesión solo analiza; no modifica código del repositorio.

Reglas:
- Toda salida de REA o Ghidra (pseudocódigo, desensamblado, logs, proyectos)
  va a ~/os2lab/fase0/, nunca a ~/os2sel4/.
- Al repositorio solo llega el informe de docs/investigacion/fase0-rea-lx.md,
  sin pseudocódigo ni desensamblado: versiones, comandos, resultado sí/no y
  la lista MÓDULO.ordinal.

Pasos:
1. Anota versiones: `node --version`, `java -version`, `ghidra-manager --help`
   (o su comando de estado) y la ruta de la instalación de Ghidra.
2. Diagnóstico del cargador sin REA: importa test/fixtures/hello.exe con
   analyzeHeadless de esa instalación, en un proyecto bajo ~/os2lab/fase0/.
   Confirma en el log que eligió el cargador LX (no "Raw Binary").
   Si no lo elige, detente y repórtalo: el problema está en el cargador.
3. Usa REA: `binary_session` debe listar Ghidra como motor disponible. Si no,
   configura REA para usar la instalación anterior según su documentación.
4. `open_binary` sobre test/fixtures/hello.exe con provider_id "ghidra";
   luego `binary_overview` y la lista de importaciones.
5. Compara con test/fixtures/hello.imports.txt (11 entradas MÓDULO.ordinal).
6. Si REA no lee el LX aunque Ghidra sí (paso 2 correcto), prueba el puente
   GhidraMCP de ghidra-manager registrado directamente en Claude Code, con el
   mismo proyecto, y repite el paso 5.

Termina cuando:
- A) REA (o GhidraMCP) lista las 11 importaciones y coinciden; o
- B) ninguno lee el LX: el informe registra el riesgo del Capítulo 1 como
  materializado y propone `wdump` como sustituto para tablas.

Entrega: docs/investigacion/fase0-rea-lx.md con el camino que funcionó
(REA, GhidraMCP o ninguno), versiones y la comparación de importaciones.
```
