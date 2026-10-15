# Contrato de los servicios internos de 64 bits

- Estado: modelo aprobado (15 de octubre de 2026). La IDL se adapta en el
  punto 4 del capítulo (revisión de D-50 y de `idl/`).
- Decisiones: D-96 a D-98, D-101, D-109 a D-121.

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
| `handle` | Referencia local de un proceso (índice + generación) | 64 bits |
| `instant` | Instante del reloj monotónico, en ns | 64 bits sin signo |
| `duration` | Duración en ns | 64 bits sin signo |
| `status` | Estado neutro (sección 2) | 32 bits |

Los tipos no son intercambiables: `stubgen` los genera como tipos C
distintos. El tiempo civil es un servicio aparte. Las cadenas son UTF-8 con
longitud.

## 2. Estados (D-110)

Espacio propio, sin valores APIRET. Lista inicial: `OK`, `NO_MEMORY`,
`INVALID_ARGUMENT`, `INVALID_ADDRESS`, `ACCESS_DENIED`, `NOT_FOUND`,
`ALREADY_EXISTS`, `QUOTA_EXCEEDED`, `BUSY`, `INTERRUPTED`, `NOT_SUPPORTED`,
`INTERNAL`. Cuando el fallo lo requiere, la respuesta agrega contexto
(dirección, derecho faltante, recurso). Valores numéricos y archivo de la IDL:
punto 4. La fachada traduce a APIRET por API, con fuente.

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
- Abierto (punto 4): cómo valida el servidor dueño sin un salto al servicio
  de objetos en cada operación; ubicación del servicio (servidor propio).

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

## 8. Distancia con lo implementado (entrada del punto 4)

| Hoy | Contrato | Decisión |
| --- | --- | --- |
| `mem` y `memctl` con direcciones y tamaños `u32` | `vaddr` y `size` | D-109 |
| `memctl`, `task` y `mem` devuelven valores APIRET | `status` neutro | D-110 |
| Arenas OS/2 dentro del servidor de memoria | Arenas en la fachada; memoria reserva con restricciones | D-115 |
| `handle` (tabla de handles) en el servidor OS/2 | Servicio de objetos + servidor dueño | D-111 |
| `handle.seek` con `i32` y `method` OS/2 | `offset` y método neutro | D-109 |
| `process`, `handle` y `sysinfo` junto a los servicios internos en `idl/` | Separar `idl/core/` de `idl/os2/` | D-97 |
| `task.fault_info` y `task.stats` con pares `lo`/`hi` | Tipos de 64 bits en `stubgen` | D-109 |
| Terminación orquestada por el servidor OS/2 | Servidor de procesos | D-112 |
