/*
 * Host tests of lib/os2term (Spec S13, R1; D-250 and D-251): the list in the
 * reverse order of initialization, the failed initialization of D-250 (7),
 * the hand-out of the routines through term_next and term_done, the failure
 * path of D-251 (7), and a property against a reference model: every routine
 * runs at most once, nothing is released before the end of phase 2 (or a
 * failure), and concurrent starts give a single sequence.
 */

#include <string.h>

#include "os2term.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

/* Module handles of four DLLs with an entry routine, in initialization order. */
static const uint32_t ORDEN[] = { 0x31, 0x22, 0x47, 0x15 };
#define N_ORDEN 4u

/* Hands out every routine and checks that they come in order lista[0..n). */
static void recorrer(struct os2term *t, const uint32_t *lista, uint32_t n)
{
    uint32_t clase, id, hecha = 0, i;

    for (i = 0; i < n; i++) {
        CHECK_EQ(os2term_siguiente(t, hecha, &clase, &id), OS2TERM_OK);
        CHECK_EQ(clase, OS2TERM_TERMINSTANCE);
        CHECK_EQ(id, lista[i]);
        CHECK(!os2term_liberable(t));
        hecha = id;
    }
    CHECK_EQ(os2term_siguiente(t, hecha, &clase, &id), OS2TERM_FIN);
    CHECK_EQ(clase, OS2TERM_NINGUNA);
    CHECK_EQ(id, 0);
    CHECK(!os2term_liberable(t));
}

static void orden_inverso(void)
{
    static const uint32_t esperado[] = { 0x15, 0x47, 0x22, 0x31 };
    struct os2term t;

    os2term_init(&t);
    CHECK(!os2term_activa(&t));
    CHECK(!os2term_liberable(&t));
    CHECK(os2term_iniciar(&t));
    CHECK(os2term_activa(&t));
    CHECK_EQ(t.fase, OS2TERM_INICIO);
    /* After start_done every routine was called. */
    CHECK_EQ(os2term_preparar(&t, ORDEN, N_ORDEN, N_ORDEN), 4);
    CHECK(!os2term_liberable(&t));
    os2term_empezar(&t);
    CHECK_EQ(t.fase, OS2TERM_RUTINAS);
    recorrer(&t, esperado, 4);
    CHECK_EQ(os2term_terminar(&t), OS2TERM_OK);
    CHECK(os2term_liberable(&t));
    CHECK_EQ(os2term_entregadas(&t), 4);
}

/* D-250 (7): the failed one and the ones before it, in reverse order; the rest are left out. */
static void fallo_en_cadena(void)
{
    static const uint32_t esperado[] = { 0x22, 0x31 };
    struct os2term t;

    os2term_init(&t);
    CHECK(os2term_iniciar(&t));
    /* start_fail of the second one: two routines were called. */
    CHECK_EQ(os2term_preparar(&t, ORDEN, N_ORDEN, 2), 2);
    os2term_empezar(&t);
    recorrer(&t, esperado, 2);
    CHECK_EQ(os2term_terminar(&t), OS2TERM_OK);
    CHECK(os2term_liberable(&t));

    /* The first one failed: only it. */
    os2term_init(&t);
    CHECK(os2term_iniciar(&t));
    CHECK_EQ(os2term_preparar(&t, ORDEN, N_ORDEN, 1), 1);
    os2term_empezar(&t);
    recorrer(&t, ORDEN, 1);
    CHECK_EQ(os2term_terminar(&t), OS2TERM_OK);

    /* More calls than routines count as all of them; a handle 0 is never a module. */
    {
        static const uint32_t con_cero[] = { 0x31, 0, 0x47 };
        static const uint32_t sin_cero[] = { 0x47, 0x31 };

        os2term_init(&t);
        CHECK(os2term_iniciar(&t));
        CHECK_EQ(os2term_preparar(&t, con_cero, 3, 9), 2);
        os2term_empezar(&t);
        recorrer(&t, sin_cero, 2);
    }
}

/* Without a routine to run (no DLL with an entry routine, or none called) phase 2 is empty. */
static void lista_vacia(void)
{
    struct os2term t;
    uint32_t clase, id;

    os2term_init(&t);
    CHECK(os2term_iniciar(&t));
    CHECK_EQ(os2term_preparar(&t, ORDEN, N_ORDEN, 0), 0);
    CHECK(!os2term_liberable(&t));
    os2term_empezar(&t);
    CHECK_EQ(t.fase, OS2TERM_LIBERACION);
    CHECK(os2term_liberable(&t));
    CHECK_EQ(os2term_siguiente(&t, 0, &clase, &id), OS2TERM_PROTOCOLO);
    CHECK_EQ(os2term_terminar(&t), OS2TERM_PROTOCOLO);
    CHECK_EQ(os2term_entregadas(&t), 0);
}

/* A second start, from any path, is ignored and changes nothing (D-251, 5). */
static void inicios_concurrentes(void)
{
    struct os2term t;
    uint32_t clase, id;

    os2term_init(&t);
    CHECK(os2term_iniciar(&t));
    CHECK(!os2term_iniciar(&t));
    CHECK_EQ(t.fase, OS2TERM_INICIO);
    CHECK_EQ(os2term_preparar(&t, ORDEN, N_ORDEN, N_ORDEN), 4);
    os2term_empezar(&t);
    CHECK_EQ(os2term_siguiente(&t, 0, &clase, &id), OS2TERM_OK);
    CHECK(!os2term_iniciar(&t));
    CHECK_EQ(t.fase, OS2TERM_RUTINAS);
    /* preparar and empezar outside INICIO do nothing: the list is not rebuilt. */
    CHECK_EQ(os2term_preparar(&t, ORDEN, N_ORDEN, 1), 0);
    os2term_empezar(&t);
    CHECK_EQ(t.n, 4);
    CHECK_EQ(t.fase, OS2TERM_RUTINAS);
    CHECK_EQ(os2term_entregadas(&t), 1);
}

/* term_next and term_done that do not match the server's copy: protocol errors that change nothing (D-92). */
static void protocolo(void)
{
    struct os2term t;
    uint32_t clase, id;

    os2term_init(&t);
    /* Outside RUTINAS. */
    CHECK_EQ(os2term_siguiente(&t, 0, &clase, &id), OS2TERM_PROTOCOLO);
    CHECK_EQ(os2term_interrumpida(&t), OS2TERM_PROTOCOLO);
    CHECK_EQ(os2term_terminar(&t), OS2TERM_PROTOCOLO);
    CHECK(os2term_iniciar(&t));
    CHECK_EQ(os2term_siguiente(&t, 0, &clase, &id), OS2TERM_PROTOCOLO);
    CHECK_EQ(os2term_preparar(&t, ORDEN, N_ORDEN, N_ORDEN), 4);
    os2term_empezar(&t);
    /* First call with a handle although none was handed out. */
    CHECK_EQ(os2term_siguiente(&t, 0x15, &clase, &id), OS2TERM_PROTOCOLO);
    CHECK_EQ(os2term_entregadas(&t), 0);
    CHECK_EQ(os2term_siguiente(&t, 0, &clase, &id), OS2TERM_OK);
    CHECK_EQ(id, 0x15);
    /* A foreign handle, 0 and a later routine while 0x15 is in progress. */
    CHECK_EQ(os2term_siguiente(&t, 0x99, &clase, &id), OS2TERM_PROTOCOLO);
    CHECK_EQ(os2term_siguiente(&t, 0, &clase, &id), OS2TERM_PROTOCOLO);
    CHECK_EQ(os2term_siguiente(&t, 0x47, &clase, &id), OS2TERM_PROTOCOLO);
    CHECK_EQ(os2term_entregadas(&t), 1);
    /* term_done too early: one in progress, then routines left. */
    CHECK_EQ(os2term_terminar(&t), OS2TERM_PROTOCOLO);
    CHECK_EQ(os2term_siguiente(&t, 0x15, &clase, &id), OS2TERM_OK);
    CHECK_EQ(id, 0x47);
    CHECK_EQ(os2term_siguiente(&t, 0x47, &clase, &id), OS2TERM_OK);
    CHECK_EQ(os2term_terminar(&t), OS2TERM_PROTOCOLO);
    CHECK(!os2term_liberable(&t));
    /* The same handle twice: the second report finds nothing in progress. */
    CHECK_EQ(os2term_siguiente(&t, 0x22, &clase, &id), OS2TERM_OK);
    CHECK_EQ(id, 0x31);
    CHECK_EQ(os2term_siguiente(&t, 0x22, &clase, &id), OS2TERM_PROTOCOLO);
    CHECK_EQ(os2term_siguiente(&t, 0x31, &clase, &id), OS2TERM_FIN);
    CHECK_EQ(os2term_siguiente(&t, 0x31, &clase, &id), OS2TERM_PROTOCOLO);
    CHECK_EQ(os2term_siguiente(&t, 0, &clase, &id), OS2TERM_FIN);
    CHECK_EQ(os2term_terminar(&t), OS2TERM_OK);
    CHECK_EQ(os2term_terminar(&t), OS2TERM_PROTOCOLO);
    CHECK(os2term_liberable(&t));
}

/* D-250 (6): an exception inside a routine counts it as run; the next one follows. */
static void rutina_interrumpida(void)
{
    static const uint32_t resto[] = { 0x22, 0x31 };
    struct os2term t;
    uint32_t clase, id;

    os2term_init(&t);
    CHECK(os2term_iniciar(&t));
    os2term_preparar(&t, ORDEN, N_ORDEN, N_ORDEN);
    os2term_empezar(&t);
    CHECK_EQ(os2term_siguiente(&t, 0, &clase, &id), OS2TERM_OK);
    CHECK_EQ(os2term_siguiente(&t, 0x15, &clase, &id), OS2TERM_OK);
    CHECK_EQ(id, 0x47);
    CHECK_EQ(os2term_interrumpida(&t), OS2TERM_OK);
    CHECK_EQ(os2term_interrumpida(&t), OS2TERM_PROTOCOLO);
    /* The restarted trampoline reports none: 0x47 is not handed out again. */
    CHECK_EQ(os2term_siguiente(&t, 0x47, &clase, &id), OS2TERM_PROTOCOLO);
    recorrer(&t, resto, 2);
    CHECK_EQ(os2term_terminar(&t), OS2TERM_OK);
    CHECK_EQ(os2term_entregadas(&t), 4);
}

/* D-251 (7): a failure goes to phase 3 with no more routines, from INICIO and from RUTINAS. */
static void ruta_de_fallo(void)
{
    struct os2term t;
    uint32_t clase, id;

    /* The transition of phase 1 failed: no routine at all. */
    os2term_init(&t);
    os2term_fallo(&t);
    CHECK_EQ(t.fase, OS2TERM_NORMAL);   /* nothing to fail before the start */
    CHECK(os2term_iniciar(&t));
    os2term_preparar(&t, ORDEN, N_ORDEN, N_ORDEN);
    os2term_fallo(&t);
    CHECK(os2term_liberable(&t));
    os2term_empezar(&t);
    CHECK_EQ(t.fase, OS2TERM_LIBERACION);
    CHECK_EQ(os2term_siguiente(&t, 0, &clase, &id), OS2TERM_PROTOCOLO);
    CHECK_EQ(os2term_entregadas(&t), 0);
    CHECK(!os2term_iniciar(&t));

    /* A protocol error in phase 2: the routine in progress and the rest are not handed out. */
    os2term_init(&t);
    CHECK(os2term_iniciar(&t));
    os2term_preparar(&t, ORDEN, N_ORDEN, N_ORDEN);
    os2term_empezar(&t);
    CHECK_EQ(os2term_siguiente(&t, 0, &clase, &id), OS2TERM_OK);
    os2term_fallo(&t);
    CHECK(os2term_liberable(&t));
    CHECK_EQ(os2term_siguiente(&t, 0x15, &clase, &id), OS2TERM_PROTOCOLO);
    CHECK_EQ(os2term_interrumpida(&t), OS2TERM_PROTOCOLO);
    CHECK_EQ(os2term_terminar(&t), OS2TERM_PROTOCOLO);
    CHECK_EQ(os2term_entregadas(&t), 1);
    CHECK(os2term_liberable(&t));
}

/* --- Property against a reference model -------------------------------------------------- */

static uint64_t semilla = 0x9E3779B97F4A7C15ull;

static uint32_t azar(uint32_t n)
{
    semilla ^= semilla << 13;
    semilla ^= semilla >> 7;
    semilla ^= semilla << 17;
    return (uint32_t)(semilla % n);
}

/*
 * The reference: a list of what must run, written independently of
 * os2term.c, and what was handed out. Phases: 0 normal, 1 start, 2 routines,
 * 3 release.
 */
struct modelo {
    int fase;
    uint32_t debe[OS2TERM_MAX_RUTINAS], n_debe;
    uint32_t dado[OS2TERM_MAX_RUTINAS], n_dado;
    int en_curso;
    int fallo;
    int terminado;
};

/* How many sequences reached phase 3 through term_done and through a failure: the property must exercise both. */
static uint32_t por_terminar, por_fallo, con_rutinas;

static void una_secuencia(void)
{
    uint32_t orden[OS2TERM_MAX_RUTINAS], n = 1 + azar(OS2TERM_MAX_RUTINAS), llamadas = azar(n + 2), i, j, paso;
    struct os2term t;
    struct modelo m = { 0 };
    uint32_t vistas[OS2TERM_MAX_RUTINAS] = { 0 };
    uint32_t inicios = 0;

    for (i = 0; i < n; i++)
        orden[i] = 0x100 + i * 7 + azar(5) * 0x1000;   /* distinct, never 0 */
    os2term_init(&t);
    for (paso = 0; paso < 64; paso++) {
        uint32_t op = azar(8), clase = 77, id = 77, r;

        switch (op) {
        case 0: {
            /* A start from any path (EXIT_PROCESS, exit of thread 1, exception, start_fail). */
            bool nuevo = os2term_iniciar(&t);

            CHECK_EQ(nuevo, m.fase == 0);
            if (nuevo) {
                inicios++;
                m.fase = 1;
                /* The list of D-250 (7): orden[min(llamadas, n) - 1] down to orden[0]. */
                m.n_debe = 0;
                for (j = (llamadas < n ? llamadas : n); j > 0; j--)
                    m.debe[m.n_debe++] = orden[j - 1];
                CHECK_EQ(os2term_preparar(&t, orden, n, llamadas), m.n_debe);
            }
            break;
        }
        case 1:
            os2term_empezar(&t);
            if (m.fase == 1)
                m.fase = m.n_debe > 0 ? 2 : 3;
            break;
        case 2:
            if (azar(4) == 0) {   /* failures are rarer than the steps of the protocol */
                os2term_fallo(&t);
                if (m.fase == 1 || m.fase == 2) {
                    m.fase = 3;
                    m.fallo = 1;
                    m.en_curso = 0;
                }
            }
            break;
        case 3:
        case 4: {
            /* term_next with the right report, with 0, or with a wrong one. */
            uint32_t elige = azar(3), hecha;
            int valida;

            hecha = elige == 0 ? (m.en_curso ? m.dado[m.n_dado - 1] : 0)
                  : elige == 1 ? 0
                               : orden[azar(n)];
            valida = m.fase == 2 && (m.en_curso ? hecha == m.dado[m.n_dado - 1] : hecha == 0);
            r = os2term_siguiente(&t, hecha, &clase, &id);
            if (!valida) {
                CHECK_EQ(r, OS2TERM_PROTOCOLO);
                break;
            }
            m.en_curso = 0;
            if (m.n_dado == m.n_debe) {
                CHECK_EQ(r, OS2TERM_FIN);
                CHECK_EQ(id, 0);
                break;
            }
            CHECK_EQ(r, OS2TERM_OK);
            CHECK_EQ(clase, OS2TERM_TERMINSTANCE);
            CHECK_EQ(id, m.debe[m.n_dado]);
            m.dado[m.n_dado++] = id;
            m.en_curso = 1;
            break;
        }
        case 5:
            r = os2term_interrumpida(&t);
            CHECK_EQ(r, m.fase == 2 && m.en_curso ? OS2TERM_OK : OS2TERM_PROTOCOLO);
            if (r == OS2TERM_OK)
                m.en_curso = 0;
            break;
        case 6:
            r = os2term_terminar(&t);
            CHECK_EQ(r, m.fase == 2 && !m.en_curso && m.n_dado == m.n_debe ? OS2TERM_OK : OS2TERM_PROTOCOLO);
            if (r == OS2TERM_OK) {
                m.fase = 3;
                m.terminado = 1;
            }
            break;
        default:
            /* preparar again: in INICIO it rebuilds the same list; elsewhere it does nothing. */
            CHECK_EQ(os2term_preparar(&t, orden, n, llamadas), m.fase == 1 ? m.n_debe : 0);
            break;
        }
        /* Invariants. */
        CHECK_EQ(os2term_liberable(&t), m.fase == 3);
        CHECK_EQ(os2term_activa(&t), m.fase != 0);
        CHECK_EQ(os2term_entregadas(&t), m.n_dado);
        /* No release before the end of phase 2, unless a failure (D-251, 7). */
        if (os2term_liberable(&t))
            CHECK(m.fallo || (m.terminado && m.n_dado == m.n_debe && !m.en_curso) || m.n_debe == 0);
        /* Every routine at most once. */
        if (clase == OS2TERM_TERMINSTANCE) {
            for (j = 0; j < n; j++) {
                if (orden[j] == id)
                    vistas[j]++;
                CHECK(vistas[j] <= 1);
            }
        }
    }
    /* A single sequence, however many starts were attempted. */
    CHECK(inicios <= 1);
    por_terminar += m.terminado;
    por_fallo += m.fallo;
    con_rutinas += m.terminado && m.n_dado > 1;
}

static void propiedad(void)
{
    int k;

    for (k = 0; k < 20000; k++)
        una_secuencia();
    CHECK(por_terminar > 1000);
    CHECK(por_fallo > 1000);
    CHECK(con_rutinas > 500);
}

int main(void)
{
    PRUEBA(orden_inverso);
    PRUEBA(fallo_en_cadena);
    PRUEBA(lista_vacia);
    PRUEBA(inicios_concurrentes);
    PRUEBA(protocolo);
    PRUEBA(rutina_interrumpida);
    PRUEBA(ruta_de_fallo);
    PRUEBA(propiedad);
    return PRUEBA_FIN();
}
