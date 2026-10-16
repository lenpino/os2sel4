# Contrato de los servicios internos de 64 bits

- Estado: modelo aprobado (15 de octubre de 2026). IDL revisada en el punto 4
  del capítulo (D-122 a D-134); la implementa S8 antes de S6b.
- Decisiones: D-96 a D-98, D-101, D-109 a D-134.

Los servicios internos son el núcleo del sistema. No tienen semántica de
ninguna personalidad (D-97) y tienen dos clientes de prueba: la fachada OS/2
y un cliente nativo de 64 bits (D-101). Su IPC es interno y puede cambiar; lo
estable es el OS Native ABI (D-98) y el ABI de compatibilidad OS/2 (D-99).

![Capas y contratos](../arquitectura/capas-contratos.svg)

## 1. Tipos (D-109)

| Tipo IDL (propuesto) | Significado | Representación |
| --- | --- | --- |
| `vaddr` | Dirección virtual en el espacio de un proceso | 64 bits sin signo |
| `size` | Tamaño de una región o búfer | 64 bits sin signo |
| `offset` | Desplazamiento con signo | 64 bits con signo |
| `objid` | Identidad interna de un objeto (índice + generación) | 64 bits |
| `handle` | Referencia local de un proceso (índice + generación) | 64 bits: índice en 0–31, generación en 32–63 (D-124) |
| `procid` | Identidad de un proceso (índice del PID + generación) | 64 bits: índice en 0–23, generación en 32–63 (D-132) |
| `instant` | Instante del reloj monotónico, en ns | 64 bits sin signo |
| `duration` | Duración en ns | 64 bits sin signo |
| `status` | Estado neutro (sección 2) | 32 bits |

Los tipos no son intercambiables: `stubgen` los genera como estructuras C de
un campo, distintas entre sí (D-127). Cada campo ocupa una palabra de mensaje
de 64 bits (`seL4_Word`). El tiempo civil es un servicio aparte. Las cadenas
son UTF-8 con longitud.

## 2. Estados (D-110)

Espacio propio, sin valores APIRET, en `idl/core/status.toml` (D-128):

| Valor | Estado | Valor | Estado |
| --- | --- | --- | --- |
| 0 | `OK` | 7 | `QUOTA_EXCEEDED` |
| 1 | `NO_MEMORY` | 8 | `BUSY` |
| 2 | `INVALID_ARGUMENT` | 9 | `INTERRUPTED` |
| 3 | `INVALID_ADDRESS` | 10 | `NOT_SUPPORTED` |
| 4 | `ACCESS_DENIED` | 11 | `INTERNAL` |
| 5 | `NOT_FOUND` | 12 | `INVALID_HANDLE` |
| 6 | `ALREADY_EXISTS` | 13 | `IO_ERROR` (precisión de D-128, S8) |

- Cada operación declara los estados que puede devolver.
- La fachada traduce a APIRET por API, con fuente (`api/errors.toml` por
  omisión, redefinible por API); `INTERNAL` se informa como excepción, no como
  APIRET.
- El contexto estructurado (dirección, derecho faltante, recurso) se agrega
  cuando una operación lo necesite.

## 3. Objetos y handles (D-111, D-113, D-117)

| Identidad | Dónde vive | Contiene |
| --- | --- | --- |
| Handle local | Tabla del proceso en el servicio de objetos | Índice + generación |
| Referencia autorizada | Entrada de la tabla | Objeto, servidor dueño, derechos, herencia |
| Objeto | Servidor dueño | Archivo, pipe, semáforo, cola, objeto de memoria |

- El servicio de objetos numera y gestiona el ciclo de vida: cerrar,
  duplicar, heredar y consultar tipo.
- La ruta de datos va directo al servidor dueño, que valida la referencia
  (proceso del badge, handle, generación y derechos).
- Dos procesos pueden tener handles distintos hacia el mismo objeto.
- Los handles 0, 1 y 2 de OS/2 son entradas preestablecidas de la tabla de
  compatibilidad, no una regla del sistema.
- Validación sin salto por operación (D-122): `objects` registra cada
  referencia en el dueño con `objref.add` al instalarla, duplicarla o
  heredarla, y la retira con `objref.drop` o `objref.drop_all`, de forma
  síncrona. El dueño valida con su propia tabla; puede rechazar un `add`.
- Enrutamiento (D-123): el cliente (monitor o `libobj`) mantiene una caché
  índice → (dueño, generación), llenada con `objects.query`; es una pista, no
  autoridad. Ante `INVALID_HANDLE` se consulta de nuevo y se reintenta una vez.
- Ubicación (D-124): servidor propio `objects`. Asignación de índices neutral
  (menor libre o exacto); el HFILE de OS/2 es el índice.
- Protocolos (D-125): `io` y `objref` los implementan los servidores dueños,
  declarados con `implements` en `servers.toml`.

## 4. Procesos e hilos (D-112, D-113, D-121)

- Servidor de procesos propio; la root task sigue mínima (D-12).
- Coordina creación y terminación; cada servidor registrado libera sus
  objetos. Ninguna terminación parcial deja recursos huérfanos permanentes.
- Todo proceso tiene un modelo de ejecución (nativo o invitado x86-32) y como
  máximo una personalidad. Sus hilos son del mismo modelo.
- Identificadores internos con índice y generación; externos opacos. El badge
  (D-55) solo despacha.
- El servicio `process` actual pasa a la fachada como `os2proc`.

## 5. Memoria (D-107, D-114, D-115)

| Parte | Responsabilidad |
| --- | --- |
| Regiones | Reservar, comprometer, proteger y liberar rangos de un espacio |
| Objetos de memoria | Frames compartibles con conteo de referencias |
| Backend | VSpace (nativo) o EPT (invitado); materializa traducciones |
| Política OS/2 | Arenas, tiled, 64 KB, misma dirección en la arena compartida: fachada |

- La reserva acepta restricciones (rango, alineación, dirección exacta); no
  decide políticas de personalidad.
- Liberación con recuperación por épocas (D-107).
- Un objeto de memoria puede mapearse en direcciones distintas en cada
  proceso (D-121).
- Interfaz (D-131): `vmctl` (la personalidad, sobre el espacio de un proceso)
  y `vm` (un proceso nativo, sobre su propio espacio). Las arenas, la regla de
  64 KB y `PAG_*` están en la fachada, que también reserva la región de la GDT.

## 6. Nombres (D-116)

- Espacio jerárquico único; nombre canónico en UTF-8.
- Regla de comparación por dominio.
- Traducción OS/2 en la fachada: letras de unidad, `\SEM32\`, `\QUEUES\`,
  `\SHAREMEM\`, `\PIPE\`, páginas de códigos e insensibilidad a mayúsculas,
  con reglas y fuente.
- Implementación después del hito 4.

## 7. Contratos transversales

| Contrato | Regla | Decisión |
| --- | --- | --- |
| C1 Autoridad | Cada servicio declara quién crea, usa, modifica y delega cada tipo de objeto | D-117 |
| C2 Ciclo de vida | Toda creación tiene destrucción; toda terminación tiene limpieza probada | D-118 |
| C3 Concurrencia | Cada servicio documenta orden, atomicidad, cancelación y carreras | D-119 |
| C4 Portabilidad | Solo la capa de ejecución depende de x86, VMX o EPT; verificado en el build | D-120 |

## 8. Distancia con lo implementado

Resuelta en el punto 4 del capítulo (D-122 a D-134). La columna «Cuándo»
indica la spec que cierra cada fila.

| Hoy | Contrato | Decisión | Cuándo |
| --- | --- | --- | --- |
| `mem` y `memctl` con direcciones y tamaños `u32` | `vm` y `vmctl` con `vaddr` y `size` | D-109, D-131 | S8 |
| `memctl`, `task` y `mem` devuelven valores APIRET | `status` neutro | D-110, D-128 | S8 |
| Arenas OS/2 dentro del servidor de memoria | Arenas en la fachada (`os2mem`); memoria reserva con restricciones | D-115, D-131 | S8 |
| `handle` (tabla de handles) en el servidor OS/2 | `objects` + validación en el dueño (`objref`) + caché del cliente | D-111, D-122 a D-126 | S8 |
| `handle.seek` con `i32` y `method` OS/2 | `io.seek` con `offset` y `whence` neutro | D-109, D-129 | S8 |
| `process`, `handle` y `sysinfo` junto a los servicios internos en `idl/` | `idl/core/` e `idl/os2/` | D-97, D-130 | S8 |
| `task.fault_info` y `task.stats` con pares `lo`/`hi` | Palabras de 64 bits | D-109, D-127 | S8 |
| PID sin generación | `procid` | D-113, D-132 | S8 |
| Terminación orquestada por el servidor OS/2 | Servidor de procesos | D-112, D-133 | Antes del hito 5 |
| `dup`, herencia y nombres | `objects` completo y espacio de nombres | D-116, D-124 | Después del hito 4 |
| Frames con conteo de referencias fijo en 1 | Objetos de memoria compartibles y épocas | D-107, D-114 | Antes de `DosCreateThread` |
