# Núcleo del servidor de archivos (`lib/files/`)

Módulo puro, en C y sin seL4, del servidor `files` (Spec S12, R2; D-140,
D-254 a D-256). Decide la apertura, el modo de compartir, el espacio con su
reserva y las posiciones. Se prueba en el host (`test/files/`) con ASan y
UBSan, y es autónomo: no usa más símbolos externos que `lib/objref`.

- **Archivos:** cadenas de bloques de 4 KB en un depósito que da quien llama.
  El límite cuenta los bytes de datos (la suma de los tamaños) más los
  reservados por las escrituras en curso. El depósito tiene lugar para el
  límite más un bloque parcial por archivo, así que una escritura que el
  límite admite siempre encuentra bloques.
- **Apertura (D-256):** `files_abrir` recibe la referencia (proceso y
  handle) que `objects` reservó y la registra con `lib/objref`. Los
  parámetros usan la disposición de bits de la API observada
  (`docs/fuentes.md`, filas de S12 R0) como codificación neutra. Valida los
  modos antes de buscar el nombre (acceso o compartir inválidos,
  `INVALID_ARGUMENT`; `OPEN_FLAGS_DASD`, `NOT_SUPPORTED`; los bits 3, 7, 8,
  9, 12, 13, 14, 16 y 18 se aceptan sin efecto, fila «Errores de DosOpen»), aplica las acciones y comprueba compartir
  en los dos sentidos contra todos los objetos abiertos del archivo, sean del
  mismo proceso o de otro (D-254, 2). Una apertura fallida no deja objeto ni
  referencia.
- **Escritura (D-255):** con el desplazamiento 0 del trozo, reserva el
  crecimiento de la llamada o responde `OK` con 0 bytes si no cabe. Cada
  trozo se escribe en la posición del handle y la avanza. La reserva se
  libera con el último trozo, con un nuevo desplazamiento 0 de la misma
  ranura, con `files_drenar` y con `files_cerrar_proceso`. Si otro escritor
  movió la posición y el trozo necesita más espacio que el reservado y el
  libre, responde `IO_ERROR` (D-255, 5).
- **Posición:** por objeto abierto. Puede pasar el fin del archivo; una
  escritura allí rellena el hueco con ceros y lo cuenta como crecimiento.
  `files_mover` con un `whence` fuera de 0 a 2 responde `INVALID_REQUEST`,
  que `DosSetFilePtr` traduce a 1, y con una posición resultante negativa,
  `INVALID_ARGUMENT` (precisión de D-128 del 11 de noviembre de 2026).
