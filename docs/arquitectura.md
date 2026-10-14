# Arquitectura (estado al 14 de octubre de 2026)

Vista resumida de las decisiones D-01 a D-48. La fuente de verdad sigue siendo
`docs/decisiones.md`; si este documento la contradice, prevalece el registro.

## Ejecución del MVP

![Arquitectura de ejecución del MVP](arquitectura/ejecucion-mvp.svg)

- Un proceso OS/2 es una tarea seL4; cada hilo es un TCB con vCPU que alterna
  entre invitado y monitor, y los hilos comparten la EPT (D-08, D-11).
- El invitado ejecuta código LX de 32 bits sin kernel invitado: `hello.exe`,
  `DOSCALLS.DLL` (stubs y trampolín, D-28) y `NLS.DLL` (D-46). Usa la GDT y la
  LDT del monitor y el TIB en `0x150B` (D-17, D-20, D-40).
- El monitor VT-x, uno por proceso, traduce cada `VMCALL` a IPC de seL4. El
  badge del endpoint identifica PID y TID (D-13, D-18, D-22).
- Los servidores son tareas nativas en C: OS/2 (loader LX y `DosExecPgm`,
  D-14, D-26), memoria (EPT, arenas, ventana de 64 KB, D-16, D-24) y consola
  sobre puerto serie (D-36).
- La root task es un gestor de tareas neutral, dueña del Untyped, para ambas
  personalidades (D-09, D-12). Los procesos nativos de 64 bits llegan después
  del MVP (D-08).
- Base: seL4 x86_64 con VT-x sobre VMware Fusion con VT-x y EPT virtualizados;
  QEMU sirve para pruebas sin VT-x (D-06).

### Recorrido de una llamada

1. `hello.exe` llama a `DosWrite` en `DOSCALLS.DLL`.
2. El stub ejecuta `VMCALL` con EAX = (id de DLL << 16) | ordinal y EDX con el
   puntero a los argumentos (D-22).
3. El monitor lee los argumentos sin copias y envía IPC al servidor de consola.
4. La respuesta vuelve en EAX.

Excepción: las APIs locales se resuelven en la DLL del invitado sin `VMCALL`,
como `DosQueryDBCSEnv` en `NLS.DLL` (D-43 enmendada, D-46).

## Generación de código en build (S2)

![Generación de código con stubgen](arquitectura/generacion-stubs.svg)

`stubgen` (Python, solo build) lee la IDL de servicios internos y el mapa de
la API OS/2, ambos en TOML (D-30, D-31). Genera los stubs del invitado, la
tabla de despacho del monitor (D-23), los stubs cliente y demultiplexores con
validación de punteros obligatoria (D-32) y las pruebas en el host.

## Estado

| Componente | Estado |
| --- | --- |
| Entorno de build, seL4 en Fusion y QEMU, root task de humo con sonda VT-x, `hello.exe` | Implementado (S1) |
| `stubgen`, DOSCALLS, NLS | Spec S2 pendiente |
| Root task completa, monitor, memoria, servidor OS/2, consola | Specs S3 a S7 pendientes |
