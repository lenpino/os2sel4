/*
 * DosSetSignalExceptionFocus (DOSCALLS.378; Spec H7b, R4; D-301, D-304). Open
 * Watcom C, without runtime (-zl). The count of the process lives in the OS/2
 * server (os2proc.signal_focus, through the private stub DOS_SIGNAL_FOCUS);
 * this part only orders the state before the pointer:
 *   - an error (300, 1 or 650) returns without touching pulTimes, even a null
 *     one [OBS SENALES; PNULO0 with 300];
 *   - with 0, the count is stored through pulTimes: a pointer that cannot be
 *     written is an access violation of that store, a write at the address
 *     [OBS PNULO1: info0 2, info1 0]. The count already changed then [PROV:
 *     whether ArcaOS counts the call is DESC, D-304].
 * The address of that exception is the store, inside DOSCALLS; in ArcaOS it is
 * the return address of the call [OBS PNULO1]. Difference recorded, not
 * reproduced.
 */

typedef unsigned long ULONG;

ULONG __syscall DOS_SIGNAL_FOCUS(ULONG flag, ULONG *times);

ULONG __syscall dos_set_signal_exception_focus(ULONG flag, ULONG *pulTimes)
{
    ULONG veces = 0, rc = DOS_SIGNAL_FOCUS(flag, &veces);

    if (rc == 0)
        *pulTimes = veces;
    return rc;
}
