# lib/epoch

Protocolo de épocas v1 (Spec S10, R5; D-207, D-213), común al monitor y al
servidor de memoria. Es C11 neutro: toda operación sobre la página es una
atómica con `memory_order_seq_cst`, sin bloqueos y sin `arch/`. La
corrección se apoya en el orden total de seq_cst (D-213), no en barreras
sueltas.

| Archivo | Contenido |
| --- | --- |
| `epoch.h` | Páginas de épocas (desde R5b, dos: `struct epoch_global` con `G` y `struct epoch_slots` con 512 ranuras `S[k]`) y operaciones. |
| `epoch.c` | `epoch_init`, `epoch_enter`, `epoch_exit`, `epoch_clear`, `epoch_retire` y `epoch_reclaimable`. |

## Páginas

- **`G`, la época global, en su propia página:** la escribe solo el
  recolector (memoria), con `fetch_add`, y no da la vuelta. En la tarea está
  en solo lectura. Empieza en `EPOCH_INITIAL` = 1, para que una ranura activa
  nunca valga 0. `epoch_retire` devuelve el valor posterior al incremento, el
  `t` de D-213.
- **`S[k]`, una ranura por participante, 512 en una página:** `k` es el índice del TCB en la
  tarea, no el TID de OS/2 (D-213, B1). La escribe solo su dueño. La
  excepción es el dueño del espacio, que la pone en 0 (`epoch_clear`)
  después de suspender el TCB de forma definitiva (D-213, B2).
- **Estados de una ranura:** `QUIESCENT` (0) o `ACTIVE(e)`, con e ≥ 1.

## Operaciones

- **Lector `k`:** `e = epoch_enter(p, k)` lee `G` y lo publica en `S[k]`.
  Después resuelve de nuevo el destino completo: la traducción de la memoria
  local, el mapa de páginas y la dirección host. No conserva punteros host
  ni traducciones de un tramo anterior. Luego accede y llama
  `epoch_exit(p, k)`. Entre la entrada y la salida no hay IPC ni bloqueos
  (D-207).
- **Retiro (memoria):** escribe la entrada del mapa como inválida, desmapea
  de la EPT e invalida con el centinela (D-212), y `t = epoch_retire(p)`.
  El frame queda `RETIRED(t)`.
- **Recuperación (E):** un frame `RETIRED(t)` pasa a `RECLAIMED` si
  `epoch_reclaimable(p, t)` es verdadero, es decir, si cada una de las
  `EPOCH_SLOTS` ranuras vale 0 o es ≥ `t`. No se bloquea. Evalúa la página
  entera y no las ranuras de los hilos vivos. Un hilo que ya no se cuenta
  como vivo puede seguir dentro de un tramo hasta que su TCB se suspende de
  forma definitiva y su ranura se limpia (B2). Así la condición no depende de
  ningún estado de la vida de los hilos. Un hilo cuyo índice de TCB sea
  ≥ `EPOCH_SLOTS` no tiene ranura, y su creación falla con 8 (R7).
- **Índice fuera de la página:** con `k` ≥ `EPOCH_SLOTS`, `epoch_enter`
  devuelve 0, que nunca es una época, y `epoch_exit` y `epoch_clear`
  devuelven `false`. Ninguna toca la página. El monitor lo trata como error
  interno (`kind` 5, D-92).

## Supuesto de confianza (D-207)

Desde R5b, `G` está en una página de solo lectura para la tarea, así que un
monitor no puede escribirla. Memoria sigue confiando en que el monitor de
cada espacio escribe solo su propia ranura: la página de ranuras es de
lectura y escritura en la tarea, y un monitor defectuoso que escribiera la
suya o la de otro TCB podría hacer que memoria recupere un frame que un hilo
de ese proceso todavía usa, y ese frame podría entregarse a otro espacio.

## Pruebas

- **Modelo exhaustivo:** `test/host/test_epocas.py` recorre todas las
  intercalaciones bajo consistencia secuencial de dos lectores, un
  recolector y el dueño del espacio. Incluye dos retiros del mismo frame
  físico, `stop_thread` y la reutilización de una ranura. Comprueba también
  que seis mutantes del protocolo rompen la invariante.
- **`test/epoch/`, en `scripts/test-host.sh`:**
  - pruebas unitarias con ASan y UBSan;
  - estrés con pthreads, compilado con ThreadSanitizer y aparte con ASan y
    UBSan;
  - autonomía de `epoch.c` (`nm -u` vacío).
