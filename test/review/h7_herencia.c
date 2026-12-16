#define main original_objects_tests_main
#include "../../test/objects/test_objects.c"
#undef main

static void herencia(void)
{
    preparar();
    add_falla_en = 2;
    /* The client cannot determine whether an invalid reply followed registration. */
    add_falla = OS_INTERNAL;
    CHECK_EQ(kal42_ipc_objects_inherit(&personalidad, P, hijo_de(1), 0, 0), OS_INTERNAL);
    printf("add=%u drop=%u\n", ult.n_add, ult.n_drop);
    CHECK_EQ(ult.n_add, 2);
    CHECK_EQ(ult.n_drop, 2);
}

static void duplicacion(void)
{
    os_handle_t destino;

    preparar();
    add_falla_en = 1;
    add_falla = OS_INTERNAL;
    CHECK_EQ(kal42_ipc_objects_dup(&proceso, 0, UINT32_MAX, 0, &destino), OS_INTERNAL);
    printf("dup add=%u drop=%u\n", ult.n_add, ult.n_drop);
    CHECK_EQ(ult.n_add, 1);
    CHECK_EQ(ult.n_drop, 1);
}

int main(void)
{
    herencia();
    duplicacion();
    return PRUEBA_FIN();
}
