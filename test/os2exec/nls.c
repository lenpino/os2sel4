/* NLS.DLL for the host tests until guest/nls exists (Spec S6b, R3). */

unsigned __syscall nls_query_dbcs_env(unsigned cb, void *pcc, char *buf)
{
    (void)pcc;
    if (cb >= 2)
        buf[0] = buf[1] = 0;
    return 0;
}
