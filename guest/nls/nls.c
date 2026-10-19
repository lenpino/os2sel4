/*
 * NLS.DLL of the guest (Spec S6b, «NLS.DLL»; D-46, D-47, D-166):
 * DosQueryDBCSEnv (NLS.6) is local, without VMCALL. Open Watcom C, without
 * runtime (-zl).
 *
 * With code page 0 (the current one, 437), 437 or 850 and country 0 or 1
 * there are no DBCS ranges: it fills the whole buffer (cb bytes) with zeros
 * and returns NO_ERROR. With another code page or another country it returns
 * 398 ERROR_NLS_NO_CTRY_CODE and writes the terminator 0,0 if two bytes fit
 * (D-166; Control Program API, pp. 211-212; observed in ArcaOS 5.0.8, CODEPAGE
 * probe, docs/fuentes.md). os2sel4 supports no DBCS code page.
 *
 * COUNTRYCODE: countrycode and codepage, ULONG each, 8 bytes; 0 in either
 * means the one of the calling process (Control Program API, «National
 * Language Structures», pp. 213-214; docs/fuentes.md). No entry routine: the
 * DLL is linked without INITINSTANCE (D-148).
 */

#define NO_ERROR 0u
#define ERROR_NLS_NO_CTRY_CODE 398u

typedef struct {
    unsigned long countrycode;   /* offset 0 */
    unsigned long codepage;      /* offset 4 */
} COUNTRYCODE;

unsigned long __syscall nls_query_dbcs_env(unsigned long cb, COUNTRYCODE *pcc, char *pBuf)
{
    unsigned long cp = pcc->codepage;
    unsigned long pais = pcc->countrycode;
    unsigned long i;

    if ((cp != 0 && cp != 437 && cp != 850) || (pais != 0 && pais != 1)) {
        if (cb >= 2) {
            pBuf[0] = 0;
            pBuf[1] = 0;
        }
        return ERROR_NLS_NO_CTRY_CODE;
    }
    for (i = 0; i < cb; i++)
        pBuf[i] = 0;
    return NO_ERROR;
}
