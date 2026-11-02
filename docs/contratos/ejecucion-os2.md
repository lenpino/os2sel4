# Contrato de ejecución OS/2

- Estado: esqueleto aprobado (15 de octubre de 2026). Las secciones marcadas
  «pendiente» se completan con fuente antes de la spec que las implementa.
  Actualizado el 2 de noviembre de 2026 con las decisiones de S10 (D-193,
  D-205, D-206, D-208 a D-210 y D-237).
- Decisiones: D-99, D-100, D-103 a D-108; reúne D-15 a D-22, D-37 a D-42,
  D-51 y D-75 a D-95.

Este documento define el ABI de compatibilidad OS/2 por comportamiento
observable (D-99). Describe lo que una aplicación OS/2 de 32 bits puede
observar, no cómo se implementa. Cada dato cita su fila en `docs/fuentes.md`.

![Capas y contratos](../arquitectura/capas-contratos.svg)

## 1. Referencia y alcance (D-103)

- Referencia: OS/2 Warp 4 según la documentación IBM. ArcaOS observado en S0
  es evidencia y desempate, no especificación sustituta.
- Implementación actual: VT-x en x86-64 Intel (D-100). Nada de este documento
  depende de VT-x.
- **No es contrato:** la instrucción `VMCALL` de los stubs de DOSCALLS (D-22),
  la EPT, la ventana host, la ventana de carga, la ubicación de la GDT
  (D-104), el IPC interno y la división local/remota de cada API (D-43).

## 2. Nivel máquina

### 2.1 Modo y segmentación

| Dato | Valor | Decisión | Fuente |
| --- | --- | --- | --- |
| Modo | Protegido de 32 bits, anillo 3 | D-08, D-75 | — |
| CS código plano | `0x5B`, base 0, límite 4 GB | D-17 | Debugging Handbook, Tabla 164 |
| DS, ES, SS datos planos | `0x53`, base 0, límite 4 GB | D-17 | Ídem; registro de trap fpc-pascal |
| FS | `0x150B`, base en el bloque TIB, límite `0x30` | D-17, D-40 | Debugging Handbook §3.5.8 |
| `0x63`, `0x6B`, `0x80` | No presentes en el MVP; su carga se registra | D-21 | Debugging Handbook, Tabla 164 |
| LDT | Selectores de LDT producen `#GP` en el MVP | D-76, D-02 | — |
| Estado inicial de registros | EAX–EDI y EBP en 0; EFLAGS `0x202` | D-37, D-87 | Especificación LX §2.3 (registros); EFLAGS sin fuente IBM |

### 2.2 Perfil de CPU (D-108)

| Perfil | Contenido | Estado |
| --- | --- | --- |
| `OS2-X86-BASE-v1` | i686, x87; sin SSE ni AVX; MMX según pruebas; `CPUID` estable y sin bits de hipervisor ni VMX | `CR4` ya conforme (D-87); `CPUID` filtrado pendiente (hoy D-91) |
| `OS2-X86-EXT-v1` | Base + SSE y SSE2 | Pendiente |

Pendiente: lista exacta de hojas y bits de `CPUID` por perfil, estado inicial
de la FPU (palabra de control), política de TSC y perfil por omisión de cada
proceso. Las instrucciones no anunciadas que el backend no puede bloquear
tienen comportamiento indefinido.

## 3. Nivel proceso

### 3.1 Espacio lineal (D-16, D-80)

| Rango | Contrato |
| --- | --- |
| `0x0000_0000`–`0x0000_FFFF` | Sin mapear; todo acceso es excepción |
| `0x0001_0000`–`0x1FFF_FFFF` | Región tiled: arena privada (hacia arriba) y compartida (hacia abajo); reservas de 64 KB alineadas, compromiso por páginas de 4 KB, páginas nuevas en cero |
| `0x1BC0_0000` | Memoria local de hilo: la misma dirección en todos los hilos y procesos, con contenido propio de cada hilo; bloques desde `+0x30` (D-193, D-206) |
| Memoria alta | No existe todavía; `DosQueryMem` en `0x2000_0000` da 487 (desviación, D-237) |
| Región de sistema | Lectura y escritura: excepción, como en ArcaOS (D-205; elimina la desviación de D-104) |

Pendiente (S0): orden de las direcciones devueltas por `DosAllocMem`.

### 3.2 Carga y arranque

- Formato LX de 32 bits (D-69 a D-72); orígenes de 16 bits rechazados (D-02).
- Inicialización de DLL y salto a la entrada del EXE por el trampolín (D-28).
- Pila de entrada del EXE (D-37) y bloque de entorno (D-38).
- Bloque por hilo TIB + TIB2 en la arena privada (D-40, D-41).
- Constantes absolutas de DOSCALLS (D-42).

## 4. Nivel API

- Ordinales y firmas según `api/*.toml`, con fuente por entrada.
- Resultado en APIRET; los valores de error citan su fuente.
- Puntero inválido: acción declarada por API (D-51), según lo observado en
  S0: excepción o código de error, distinto en cada API (D-172, D-208,
  D-209, D-237).

## 5. Excepciones (D-105)

- La aplicación observa códigos `XCPT_*` entregados por la cadena de
  `fs:[0]`, nunca vectores x86 ni violaciones de EPT.
- Las violaciones de EPT internas (paginación por demanda, protección,
  seguimiento) no son observables.
- La cadena la recorre un despachador en DOSCALLS. El monitor valida la pila
  de destino y construye los registros de excepción y contexto; si la pila no
  lo permite, el proceso termina.
- MVP: rige D-90 (el hilo no vuelve al invitado y la personalidad termina el
  proceso).
- Pendiente (fuente IBM): tabla de correspondencia entre causa y código
  `XCPT_*`, formato de `EXCEPTIONREPORTRECORD` y `CONTEXTRECORD`, código de
  terminación cuando no hay manejador o la pila es inválida.

## 6. Eventos asíncronos (D-106)

- Preempción: una señal en la notificación del TCB hace salir al invitado.
- Entrega: diferida con Must Complete activo (D-41); `ERROR_INTERRUPT` si el
  hilo está bloqueado en una llamada; si no, en la siguiente salida de VM.
- Sin latencia contractual.
- Pendiente (fuente IBM): qué eventos existen (señales al hilo 1,
  `DosKillThread`, `DosKillProcess`), a qué hilo se entregan y reglas de
  diferimiento.

## 7. Hilos y concurrencia (D-107)

- Los hilos de un proceso comparten el espacio lineal (D-11).
- Liberación concurrente: la API afectada devuelve `ERROR_INVALID_ADDRESS` o
  produce una excepción según D-51. Nunca hay acceso a memoria de otro
  proceso o de un servidor.
- Ese requisito de `DosCreateThread` (D-27) se cumple con las épocas de
  S10 (D-207, D-213).
- TID: el menor libre ≥ 2. `DosExit(EXIT_THREAD)` del hilo 1 termina el
  proceso, aunque haya otros hilos vivos (D-208, D-210).

## 8. Desviaciones conocidas

| Desviación | Decisión | Hasta |
| --- | --- | --- |
| `PAG_GUARD` rechazado con 87 | D-81 | Después del MVP |
| Compromiso inmediato en vez de por demanda | D-81 | Pager (D-19) |
| Pila de hilo comprometida entera, sin página de guarda | D-208 | Compromiso por demanda (D-105) |
| Sin memoria alta (`DosQueryMem` da 487 en `0x2000_0000`) | D-237 | Memoria alta |
| Sin `ERROR_INTERRUPT` | D-25, D-106 | Eventos asíncronos |
| Sin cadena de excepciones | D-90, D-105 | Despachador de DOSCALLS |
| `CPUID` del anfitrión filtrado solo en hipervisor y VMX | D-91, D-108 | Spec del perfil de CPU |
