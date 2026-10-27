# Imagen nativa S10 (A y B)

Prueba de la Spec S10 sin VT-x: los servidores de producción, `s10ntest` como
personalidad y sus procesos nativos. `scripts/build.sh <config> s10n` arma la
imagen y `scripts/test-s10n.sh A|B` la corre; `s10ntest` imprime
«S10N caso <n> <nombre> OK» por caso y «S10N OK <config>».

| Caso | Programa | Requisito | Qué se comprueba |
| --- | --- | --- | --- |
| 1 `libera` | `s10nlibera` | R1 (D-107) | En tres vueltas, lee una página después de `vm.release`: `VMFault` en esa dirección; sin fugas en `vmctl.stats` ni `task.stats` entre la primera y la última vuelta |

El caso 1 prueba el camino nativo: desmapear en el VSpace del host
(`unmapPage`) invalida la TLB del host, sin centinela. No prueba D-212, que es
solo de los espacios de invitado (`test/s10/README.md`).
