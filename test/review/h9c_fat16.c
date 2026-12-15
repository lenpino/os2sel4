/* Reuse the FAT16 fixture and block simulator from the host suite. */
#define main suite_fat16_escritura
#include "../files/test_fat16_escritura.c"
#undef main

static void fin_de_raiz(void)
{
    preparar();
    CHECK_EQ(dir(4, 0)[0], 0);
    memcpy(dir(5, 0), "RESIDUO TXT", 11);
    dir(5, 11)[0] = 0x20;

    CHECK_EQ(abrir(0, "/disk/RESIDUO.TXT", ABRE, R), OS_NOT_FOUND);
    CHECK_EQ(abrir(0, "/disk/NUEVO.TXT", NUEVO, RW), OS_OK);
    cerrar(0);
    montar_en(FAT16_MODO_ESCRITURA);
    CHECK_EQ(abrir(0, "/disk/NUEVO.TXT", ABRE, R), OS_OK);
    cerrar(0);
    CHECK_EQ(abrir(0, "/disk/RESIDUO.TXT", ABRE, R), OS_NOT_FOUND);
}

static enum blq_resultado leer_con_falla(void *ctx, uint64_t lba, uint32_t n,
                                         uint8_t *buf, struct blq_diagnostico *diag)
{
    if (lba == FAT1) {
        blq_diagnosticar(diag, BLQ_ERROR_DISPOSITIVO, BLQ_OP_LEER, lba, n,
                         BLQ_FASE_DISPOSITIVO, 0x51, 0x10, 1);
        return BLQ_ERROR_DISPOSITIVO;
    }
    return ram_leer(ctx, lba, n, buf, diag);
}

static void lectura_de_espacio(void)
{
    static const struct blq_dispositivo disco_con_falla = {
        &ram, ram_info, leer_con_falla, ram_escribir, ram_vaciar
    };
    const uint8_t dato = 0x41;
    uint64_t escritos = 0;

    preparar();
    CHECK_EQ(abrir(0, "/disk/NUEVO.TXT", NUEVO, RW), OS_OK);
    CHECK_EQ(files_escribir(&fs, 1, 0, hd(0), &dato, 1, 1, 0, &escritos), OS_OK);
    CHECK_EQ(escritos, 1);
    cerrar(0);

    preparar();
    CHECK_EQ(abrir(0, "/disk/NUEVO.TXT", NUEVO, RW), OS_OK);
    part.disco = &disco_con_falla;
    ram.escrituras = 0;
    CHECK_EQ(files_escribir(&fs, 1, 0, hd(0), &dato, 1, 1, 0, &escritos), OS_IO_ERROR);
    CHECK_EQ(escritos, 0);
    CHECK_EQ(ram.escrituras, 0);
    CHECK(fat.fallas != 0);
    CHECK_EQ(abrir_p(P1, 1, "/disk/CONSIZE.TXT", NUEVO, RW, 1, NULL), OS_IO_ERROR);
    CHECK_EQ(ram.escrituras, 0);
}

static void subdirectorio_sin_puntos(void)
{
    reiniciar();
    memcpy(dir(4, 0), "SUBDIR     ", 11);
    dir(4, 11)[0] = 0x10;
    poner16(RAIZ, 4 * 32 + 26, 17);
    fat_ambas(17, 0xFFFF);
    memset(cluster(17), 0, BC);
    memcpy(cluster(17), ".          ", 11);
    cluster(17)[11] = 0x10;
    cluster(17)[26] = 17;
    memcpy(cluster(17) + 32, "..         ", 11);
    cluster(17)[32 + 11] = 0x10;
    CHECK_EQ(comprobar(), 0);

    memset(cluster(17), 0, BC);
    comprobar();
    CHECK(inf.cuenta[COMP_ENTRADA] != 0);
}

int main(void)
{
    leer_plantilla();
    puts("BUG-021: marcador de fin de raíz");
    fin_de_raiz();
    puts("BUG-022: lectura de la FAT al calcular espacio libre");
    lectura_de_espacio();
    puts("BUG-023: subdirectorio sin . y ..");
    subdirectorio_sin_puntos();
    free(plantilla);
    free(ram.d);
    return PRUEBA_FIN();
}
