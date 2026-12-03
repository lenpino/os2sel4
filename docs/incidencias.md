# Incidencias abiertas de infraestructura y robustez

Fallos intermitentes que no pertenecen a una spec en curso. Una corrida en
verde no cierra ninguna. Cada aparición se agrega aquí con su registro, y su
corrección es una tarea aparte. Ninguna tiene una causa demostrada.

## I-1. Sonda de la IRQ del temporizador (`time`)

- **Síntoma:** `time: irq pin=2 sin interrupción en 100 ms` durante el arranque.
- **Apariciones:** primer intento de `ci.sh --run` de H7b R1 (`test-h7`, en B)
  y tercero de H7b R2 (`test-s11n`, en B). Las rutas de los registros están en
  `servers/time/README.md`.
- **Estado:** abierta. Hay una hipótesis sin verificar y una corrección acotada
  de la sonda (`8413ce3`). No ha vuelto a aparecer desde entonces.
- **Qué mirar:** si aparece `time: irq temprana descartada us=<n>`, y el valor.

## I-2. Espera del transmisor agotada (`console`)

- **Síntoma:** `consola: espera del transmisor agotada en text.write_cells`. La
  consola esperó LSR.THRE más de 10 ms (`ESPERA_TX_MAX_NS`) y la operación
  respondió `IO_ERROR`.
- **Apariciones:** los intentos 1 y 2 de `ci.sh --run` de H7b R4, el 3 de
  diciembre de 2026, en `test-h6s` (QEMU, configuración A), en los dos después
  de «H6S carga linea listo»
  (`docs/investigacion/h7b/2026-12-03-r4/os2sel4/ci-intento1.txt` y
  `ci-intento2.txt`, con la carga del Mac).
- **Verificado:**
  - el kernel y la root task de esa imagen eran idénticos a los de `2694bfd`,
    que había pasado `ci.sh --run`. H7b R4 no es la causa;
  - la misma imagen pasó 6 de 6 repeticiones después
    (`h6s-diagnostico.txt`, en la misma carpeta);
  - en una corrida normal de `test-h6s` en A, THRE está listo en la primera
    lectura: con el límite reducido a 0 en una copia temporal, la prueba pasó.
    Agotar 10 ms no es una variación del tiempo habitual;
  - pausar 0,5 s repetidas veces el puente que lee COM1
    (`scripts/h6s_puente.py`) no lo reprodujo, en un solo ensayo.
- **Estado:** abierta, sin causa conocida. Los dos fallos coincidieron con una
  carga alta del Mac, pero eso no demuestra que la carga sea la causa.
- **Qué mirar:** desde el 3 de diciembre de 2026, la línea termina con
  `us=<n>`, los µs entre la primera y la última lectura del reloj de esa espera.
  El límite y el mecanismo no cambiaron; su revisión es una tarea posterior.
