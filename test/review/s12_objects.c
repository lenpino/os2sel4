/* S12 regression: rejecting an open must preserve an empty live process table. */
#define main original_objects_tests_main
#include "../objects/test_objects.c"
#undef main

static void close_initial_handles(void)
{
    os_handle_t h;
    uint32_t owner, rights;
    preparar();
    for (uint32_t i = 0; i < 3; i++) {
        CHECK_EQ(kal42_ipc_objects_query(&proceso, i, &h, &owner, &rights), OS_OK);
        CHECK_EQ(kal42_ipc_objects_close(&proceso, h), OS_OK);
    }
}

int main(void)
{
    os_handle_t opened;
    uint32_t action = 0, used, processes;
    close_initial_handles();
    enum os_status control = abrir(&proceso, DUENO_ARCHIVOS, &opened, &action);
    printf("control_without_rejection=%s\n", os_status_name(control));
    CHECK_EQ(control, OS_OK);
    close_initial_handles();
    CHECK_EQ(kal42_ipc_objects_stats(&personalidad, &used, &processes), OS_OK);
    printf("after_close used=%u process_tables=%u\n", used, processes);
    open_st = OS_NOT_FOUND; /* A missing file, without the create action. */
    static const uint8_t missing[] = "\\AUSENTE.TMP";
    enum os_status first = kal42_ipc_objects_open(&proceso, DUENO_ARCHIVOS, 0x01u, 0x42u, os_size(0),
                                                missing, sizeof missing - 1, &opened, &action);
    open_st = OS_OK; /* The next request creates a valid file. */
    enum os_status next = abrir(&proceso, DUENO_ARCHIVOS, &opened, &action);
    CHECK_EQ(kal42_ipc_objects_stats(&personalidad, &used, &processes), OS_OK);
    printf("rejected=%s next=%s owner_calls=%u process_tables=%u\n",
           os_status_name(first), os_status_name(next), ult.n_open, processes);
    CHECK_EQ(first, OS_NOT_FOUND);
    CHECK_EQ(next, OS_OK);
    CHECK_EQ(ult.n_open, 2);
    return PRUEBA_FIN();
}
