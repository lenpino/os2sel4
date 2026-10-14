# Capítulo 3: entrada del EXE, bloque de entorno, TIB/TIB2 y división cliente/servidor

Notas de investigación que respaldan D-37 a D-45. Las decisiones vigentes
están en `../decisiones.md`; las fuentes, en `../fuentes.md`.

## Orden de trabajo de las specs

S1 → S2 y S6a en paralelo → S3 → S7 → S5 → S4 → S6b → aceptación con
`hello.exe`. S0 queda fuera del camino crítico.

Hitos de verificación:
1. Host: pruebas generadas de S2 y parser LX en verde.
2. Configuración A: proceso nativo imprime por puerto serie (S3 + S7).
3. Configuración B: código invitado mínimo ejecuta un VMCALL y recibe
   `ERROR_INVALID_FUNCTION` (S4 + S5, sin loader).
4. Configuración B: `hello.exe` imprime y termina.

## Pila de entrada del EXE (D-37)

| Posición al entrar | Contenido |
| --- | --- |
| `[ESP]` | Dirección de retorno a una rutina que llama a `DosExit(1, EAX)` |
| `[ESP+4]` | Handle del módulo EXE |
| `[ESP+8]` | Reservado (0) |
| `[ESP+0Ch]` | Dirección del objeto de entorno |
| `[ESP+10h]` | Dirección lineal de la línea de comandos, dentro del objeto de entorno |

Registros: EIP = entrada del programa; ESP = tope de pila; CS = código plano;
DS = ES = SS = datos planos; FS = selector del TIB; GS = 0; EAX, EBX, ECX, EDX,
ESI, EDI y EBP en 0. Fuente: especificación LX de IBM, §2.3.

Entrada de DLL (misma sección): `[ESP+4]` handle del módulo, `[ESP+8]` 0 al
inicializar y 1 al terminar; retorno al sistema con el código en EAX; usa la
pila del programa.

## Bloque de entorno (D-38)

`variables\0...\0\0` + `ruta completa del EXE\0` + `argv0\0argumentos\0\0`.
El runtime de Open Watcom obtiene el nombre del programa recorriendo la
memoria hacia atrás desde `cmd - 2`, de modo que el bloque debe ser contiguo.

## Bloque por hilo TIB/TIB2 (D-40, D-41)

| Offset | Campo | Escritor |
| --- | --- | --- |
| 0x00 | `tib_pexchain` (leído en `fs:[0]`) | Invitado |
| 0x04 | `tib_pstack` (leído en `fs:[4]` por `stackavail`) | Servidor OS/2 |
| 0x08 | `tib_pstacklimit` | Servidor OS/2 |
| 0x0C | `tib_ptib2` (leído en `fs:[0Ch]`) → +0x18 | Servidor OS/2 |
| 0x10 | `tib_version` = 20 | Servidor OS/2 |
| 0x14 | `tib_ordinal`, único en todo el sistema | Servidor OS/2 |
| 0x18 | `tib2_ultid` | Servidor OS/2 |
| 0x1C | `tib2_ulpri` (palabra alta en 0) | Servidor OS/2 |
| 0x20 | `tib2_version` = 20 | Servidor OS/2 |
| 0x24 | `tib2_usMCCount`, `tib2_fMCForceFlag` | DOSCALLS y servidor |
| 0x28–0x30 | Reservado, en cero, dentro del límite de FS | — |
| 0x31–0x3F | Relleno, fuera de FS | — |

FS = `0x150B`, límite 0x30 inclusivo. Bloques cada 0x40 bytes para que el
límite no alcance al hilo vecino. Todo el bloque es de lectura y escritura
para el invitado: sus campos son no confiables.

## División cliente/servidor de IBM (D-43)

| Función | Dónde la ubica IBM |
| --- | --- |
| Colas, semáforos RAM, mensajes, subasignación de memoria | Solo biblioteca cliente |
| E/S de archivos | Servidor de archivos; `DosOpen` también usa el servidor OS/2 para handles |
| Vio, Kbd, Mou | Biblioteca OS2CHAR |
| Semáforos de sistema, timers, tareas, hilos, prioridades, lista de salida | Servidor OS/2 |
| Excepciones, traza y errores | Compartidas |
| Loader de programas, política de memoria | Servidor OS/2 |

## Preguntas abiertas (S0)

- Contigüidad real de TIB y TIB2 en IBM y contenido de 0x28 a 0x30.
- Ubicación de la memoria local de hilo (`DosAllocThreadLocalMemory`).
