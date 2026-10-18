/*
 * NLS.DLL of the guest (Spec S6b, «NLS.DLL»; D-46, D-47): DosQueryDBCSEnv
 * (NLS.6) is local, without VMCALL. Open Watcom C, without runtime (-zl).
 *
 * With code page 0 (the current one, 437), 437 or 850 there are no DBCS
 * ranges: it writes only the terminator 0,0 if two bytes fit and returns
 * NO_ERROR. With another code page it returns 476 ERROR_CODE_PAGE_NOT_FOUND
 * (Control Program API, pp. 211-212; which error applies is confirmed in
 * S0: provisional, docs/fuentes.md, row of DosQueryDBCSEnv).
 *
 * COUNTRYCODE: countrycode and codepage, ULONG each, 8 bytes; 0 in either
 * means the one of the calling process (Control Program API, «National
 * Language Structures», pp. 213-214; docs/fuentes.md). The country code is
 * ignored because a single country is configured: provisional until S0,
 * which observes it in the CODEPAGE probe (Spec S6b, implementation decision
 * 10). No entry routine: the DLL is linked without INITINSTANCE (D-148).
 */

#define NO_ERROR 0u
#define ERROR_CODE_PAGE_NOT_FOUND 476u

typedef struct {
    unsigned long countrycode;   /* ignored (provisional until S0) */
    unsigned long codepage;      /* offset 4 */
} COUNTRYCODE;

unsigned long __syscall nls_query_dbcs_env(unsigned long cb, COUNTRYCODE *pcc, char *pBuf)
{
    unsigned long cp = pcc->codepage;

    if (cp != 0 && cp != 437 && cp != 850)
        return ERROR_CODE_PAGE_NOT_FOUND;
    if (cb >= 2) {
        pBuf[0] = 0;
        pBuf[1] = 0;
    }
    return NO_ERROR;
}
