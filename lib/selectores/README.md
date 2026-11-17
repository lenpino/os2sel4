Selectores planos de la GDT de cada hilo OS/2 (D-17, D-88), definidos una sola vez.

`selectores.h` es solo una cabecera: `SEL_CODIGO` (0x5B) y `SEL_DATOS`
(0x53). La incluyen el monitor, que escribe la GDT (`monitor/gdt.h`), y el
cargador de la personalidad (`lib/os2exec`), que escribe el selector de un
fixup 06h, de 16:32 (Spec H6b, R2; D-273).
