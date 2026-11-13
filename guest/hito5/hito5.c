/*
 * HITO5.EXE (Spec H5, H5a; D-139, D-227, D-228): the acceptance program of
 * hito 5. Open Watcom C, without runtime (-zl), with its own entry
 * (h5ini.asm). Four threads write records to HITO5.DAT under a mutex and call
 * HITO5.DLL; thread 1 then writes 441 and 81 920 bytes, reads the whole file
 * back and verifies it. The summary does not depend on the order of the
 * threads. The result is 0, or the fixed code of the first failed check
 * (guest/hito5/README.md).
 *
 * D-259: a thread may end before thread 1 waits for it, and then
 * DosWaitThread gives 309 (D-209). Each thread sets its done flag under the
 * mutex after its last record; thread 1 accepts 309 only if that flag, read
 * under the mutex, is set. The flag means that the thread completed its work,
 * not that it ended.
 */

#include "hito5.h"

/* The informative variant HITO5BM.EXE (D-227): C runtime and _beginthread. */
#ifdef H5_BM
#include <process.h>
#endif

#define CB_LECTURA 131072u
#define CB_ESCRITURA 81920u
#define CB_CHICO 441u
#define CB_REGISTROS (H5_HILOS * H5_REGISTROS * H5_CB_REGISTRO)
#define CB_ARCHIVO (CB_REGISTROS + CB_CHICO + CB_ESCRITURA)
#define CB_RESTO (CB_ARCHIVO - CB_LECTURA)
#define PILA_HILO 16384u
#define PALABRAS (H5_CB_REGISTRO / 4u)

/* Result codes: the table of README.md. */
enum {
    F_ALLOC_LECTURA = 1, F_ALLOC_ESCRITURA, F_CREAR_MUTEX, F_ABRIR, F_CREAR_HILO, F_ESPERAR_HILO,
    F_PEDIR_MUTEX, F_ESCRIBIR_REG, F_CANTIDAD_REG, F_LIBERAR_MUTEX,
    F_ESCRIBIR_CHICO, F_CANTIDAD_CHICO, F_ESCRIBIR_GRANDE, F_CANTIDAD_GRANDE,
    F_POSICIONAR, F_POSICION,
    F_LEER_1, F_CANTIDAD_1, F_LEER_2, F_CANTIDAD_2, F_LEER_3, F_CANTIDAD_3,
    F_REG_HILO, F_REG_ORDEN, F_REG_PATRON, F_REG_CUENTA,
    F_DLL_CUENTA, F_DLL_SUMA, F_CONTENIDO_CHICO, F_CONTENIDO_GRANDE,
    F_CERRAR, F_CONSULTAR_MUTEX, F_MUTEX_CON_DUENO, F_CERRAR_MUTEX,
    F_LIBERAR_LECTURA, F_LIBERAR_ESCRITURA, F_RESUMEN
};

static const char nombre_archivo[] = "HITO5.DAT";
static const char resumen[] = "hito5: hilos=4 registros=4000 bytes=210361 dll=ok\r\n";
/* D-259, 3: the digits after cero= and invalido= are filled in (at most H5_HILOS). */
static char esperas[] = "hito5: esperas cero=0 invalido=0\r\n";
#define ESPERAS_CERO 20u
#define ESPERAS_INVALIDO 31u

static ULONG hmtx;
static ULONG harchivo;
static ULONG fallo[H5_HILOS];
/* Done flags (D-259, 1): written and read only with the mutex held. */
static volatile ULONG hecho[H5_HILOS];

/* What the verification has seen so far. */
static ULONG posicion;
static ULONG vistos[H5_HILOS];
static ULONG sumas[H5_HILOS];

static UCHAR patron_chico(ULONG i)
{
    return (UCHAR)(i * 7u + 0x41u);
}

static UCHAR patron_grande(ULONG i)
{
    return (UCHAR)((i ^ (i >> 8)) * 31u + 3u);
}

/* The 32 bytes of a record: thread, index and a pattern derived from both. */
static void llenar_registro(ULONG hilo, ULONG indice, ULONG *r)
{
    ULONG x = ((hilo + 1u) * 0x01000193u) ^ (indice * 0x9E3779B1u);
    ULONG k;

    r[0] = hilo;
    r[1] = indice;
    for (k = 2; k < PALABRAS; k++) {
        r[k] = x;
        x = x * 33u + k;
    }
}

static void __syscall hilo_escritor(ULONG hilo)
{
    ULONG r[PALABRAS], i, n;
    int f;

    for (i = 0; i < H5_REGISTROS; i++) {
        llenar_registro(hilo, i, r);
        if (DosRequestMutexSem(hmtx, SEM_INDEFINITE_WAIT) != 0) {
            fallo[hilo] = F_PEDIR_MUTEX;
            return;
        }
        f = 0;
        n = 0;
        if (DosWrite(harchivo, r, H5_CB_REGISTRO, &n) != 0)
            f = F_ESCRIBIR_REG;
        else if (n != H5_CB_REGISTRO)
            f = F_CANTIDAD_REG;
        else
            H5Registro(hilo, (const UCHAR *)r, H5_CB_REGISTRO);
        if (f == 0 && i == H5_REGISTROS - 1u)
            hecho[hilo] = 1;
        if (DosReleaseMutexSem(hmtx) != 0 && f == 0)
            f = F_LIBERAR_MUTEX;
        if (f != 0) {
            fallo[hilo] = (ULONG)f;
            return;
        }
    }
}

#ifdef H5_BM
static void hilo_bm(void *hilo)
{
    hilo_escritor((ULONG)hilo);
}

static APIRET crear_hilo(ULONG *ptid, ULONG hilo)
{
    int tid = _beginthread(hilo_bm, 0, PILA_HILO, (void *)hilo);

    *ptid = (ULONG)tid;
    return tid == -1;
}
#else
static APIRET crear_hilo(ULONG *ptid, ULONG hilo)
{
    return DosCreateThread(ptid, hilo_escritor, hilo, CREATE_READY | STACK_COMMITTED, PILA_HILO);
}
#endif

/* 1 if the done flag of the thread is set, read with the mutex held (D-259, 2). */
static int marca_puesta(ULONG hilo)
{
    ULONG puesta;

    if (DosRequestMutexSem(hmtx, SEM_INDEFINITE_WAIT) != 0)
        return 0;
    puesta = hecho[hilo];
    if (DosReleaseMutexSem(hmtx) != 0)
        return 0;
    return puesta != 0;
}

static int verificar_registro(const ULONG *r)
{
    ULONG esperado[PALABRAS], hilo = r[0], k;
    const UCHAR *b = (const UCHAR *)r;

    if (hilo >= H5_HILOS)
        return F_REG_HILO;
    if (r[1] != vistos[hilo])
        return F_REG_ORDEN;
    llenar_registro(hilo, r[1], esperado);
    for (k = 2; k < PALABRAS; k++)
        if (r[k] != esperado[k])
            return F_REG_PATRON;
    for (k = 0; k < H5_CB_REGISTRO; k++)
        sumas[hilo] = H5_SUMA(sumas[hilo], b[k]);
    vistos[hilo]++;
    return 0;
}

/* Verifies the next cb bytes of the file; records never cross the first read. */
static int verificar(const UCHAR *p, ULONG cb)
{
    ULONG i = 0;
    int f;

    while (i < cb && posicion < CB_REGISTROS) {
        f = verificar_registro((const ULONG *)(p + i));
        if (f != 0)
            return f;
        i += H5_CB_REGISTRO;
        posicion += H5_CB_REGISTRO;
    }
    for (; i < cb; i++, posicion++) {
        if (posicion < CB_REGISTROS + CB_CHICO) {
            if (p[i] != patron_chico(posicion - CB_REGISTROS))
                return F_CONTENIDO_CHICO;
        } else if (p[i] != patron_grande(posicion - CB_REGISTROS - CB_CHICO)) {
            return F_CONTENIDO_GRANDE;
        }
    }
    return 0;
}

static int escribir_grandes(UCHAR *esc)
{
    ULONG i, n;

    for (i = 0; i < CB_CHICO; i++)
        esc[i] = patron_chico(i);
    if (DosWrite(harchivo, esc, CB_CHICO, &n) != 0)
        return F_ESCRIBIR_CHICO;
    if (n != CB_CHICO)
        return F_CANTIDAD_CHICO;
    for (i = 0; i < CB_ESCRITURA; i++)
        esc[i] = patron_grande(i);
    if (DosWrite(harchivo, esc, CB_ESCRITURA, &n) != 0)
        return F_ESCRIBIR_GRANDE;
    if (n != CB_ESCRITURA)
        return F_CANTIDAD_GRANDE;
    return 0;
}

static int leer_y_verificar(UCHAR *lee)
{
    ULONG n, pos = 0xEEEEEEEEu, h, cuenta, suma;
    int f;

    if (DosSetFilePtr(harchivo, 0, FILE_BEGIN, &pos) != 0)
        return F_POSICIONAR;
    if (pos != 0)
        return F_POSICION;
    if (DosRead(harchivo, lee, CB_LECTURA, &n) != 0)
        return F_LEER_1;
    if (n != CB_LECTURA)
        return F_CANTIDAD_1;
    f = verificar(lee, n);
    if (f != 0)
        return f;
    if (DosRead(harchivo, lee, CB_LECTURA, &n) != 0)
        return F_LEER_2;
    if (n != CB_RESTO)
        return F_CANTIDAD_2;
    f = verificar(lee, n);
    if (f != 0)
        return f;
    n = 0xEEEEEEEEu;
    if (DosRead(harchivo, lee, CB_LECTURA, &n) != 0)
        return F_LEER_3;
    if (n != 0)
        return F_CANTIDAD_3;
    for (h = 0; h < H5_HILOS; h++) {
        if (vistos[h] != H5_REGISTROS)
            return F_REG_CUENTA;
        H5Consulta(h, &cuenta, &suma);
        if (cuenta != vistos[h])
            return F_DLL_CUENTA;
        if (suma != sumas[h])
            return F_DLL_SUMA;
    }
    return 0;
}

ULONG __syscall h5_main(void)
{
    void *lee, *esc;
    ULONG tid[H5_HILOS], i, accion, pid, id, conteo, n, rc, cero = 0, invalido = 0;
    int f;

    if (DosAllocMem(&lee, CB_LECTURA, PAG_READ | PAG_WRITE | PAG_COMMIT) != 0)
        return F_ALLOC_LECTURA;
    if (DosAllocMem(&esc, CB_ESCRITURA, PAG_READ | PAG_WRITE | PAG_COMMIT) != 0)
        return F_ALLOC_ESCRITURA;
    if (DosCreateMutexSem(0, &hmtx, 0, 0) != 0)
        return F_CREAR_MUTEX;
    if (DosOpen(nombre_archivo, &harchivo, &accion, 0, FILE_NORMAL,
                OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0) != 0)
        return F_ABRIR;
    for (i = 0; i < H5_HILOS; i++) {
        hecho[i] = 0;
        if (crear_hilo(&tid[i], i) != 0)
            return F_CREAR_HILO;
    }
    for (i = 0; i < H5_HILOS; i++) {
        rc = DosWaitThread(&tid[i], DCWW_WAIT);
        if (rc == 0)
            cero++;
        else if (rc == ERROR_INVALID_THREADID && marca_puesta(i))
            invalido++;
        else
            return F_ESPERAR_HILO;
    }
    for (i = 0; i < H5_HILOS; i++)
        if (fallo[i] != 0)
            return fallo[i];
    f = escribir_grandes((UCHAR *)esc);
    if (f != 0)
        return (ULONG)f;
    f = leer_y_verificar((UCHAR *)lee);
    if (f != 0)
        return (ULONG)f;
    if (DosClose(harchivo) != 0)
        return F_CERRAR;
    /* A free mutex: Query writes the count, not the PID nor the TID (D-246). */
    conteo = 0xEEEEEEEEu;
    if (DosQueryMutexSem(hmtx, &pid, &id, &conteo) != 0)
        return F_CONSULTAR_MUTEX;
    if (conteo != 0)
        return F_MUTEX_CON_DUENO;
    if (DosCloseMutexSem(hmtx) != 0)
        return F_CERRAR_MUTEX;
    if (DosFreeMem(lee) != 0)
        return F_LIBERAR_LECTURA;
    if (DosFreeMem(esc) != 0)
        return F_LIBERAR_ESCRITURA;
    esperas[ESPERAS_CERO] = (char)('0' + cero);
    esperas[ESPERAS_INVALIDO] = (char)('0' + invalido);
    if (DosWrite(1, esperas, sizeof esperas - 1, &n) != 0 || n != sizeof esperas - 1)
        return F_RESUMEN;
    if (DosWrite(1, resumen, sizeof resumen - 1, &n) != 0 || n != sizeof resumen - 1)
        return F_RESUMEN;
    return 0;
}

#ifdef H5_BM
int main(void)
{
    return (int)h5_main();
}
#endif
