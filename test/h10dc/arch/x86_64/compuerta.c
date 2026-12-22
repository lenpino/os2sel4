/*
 * The gate of H10d in the monitor (compuerta.h). Only thread 1 of the
 * process runs the guest; thread 2 only signals the notification of
 * thread 1 at pseudo-random intervals between 50 and 300 µs, while the run
 * asks for it (MODO_PULSOS and MODO_NEGATIVO).
 *
 * Every notification is one interruption: the window is requested and the
 * exit with reason 7 must come at the same EIP. Its context is compared
 * with esperado.c when it falls at a checked position of a loop, and with
 * the state of the previous exit when the gate itself signalled before an
 * entry (G_ARM and the #DB of TF): then it falls at a known position too.
 */

#include "compuerta.h"

#include "esperado.h"
#include "gen_cspace.h"
#include "gen_guest.h"
#include "gen_time_client.h"
#include "h10dc.h"
#include "kal42_boot.h"
#include "transport_sel4.h"
#include "vmcs.h"

#define RAZON_EXCEPCION 0u
#define RAZON_VENTANA 7u
#define RAZON_CPUID 10u
#define RAZON_VMCALL 18u
#define VENTANA 0x4u               /* interrupt-window exiting, bit 2 of the primary controls */
#define VECTOR_DB 1u
#define VECTOR_PF 14u
#define RF 0x10000u                /* EFLAGS.RF */
#define DIFERENCIAS_IMPRESAS 4u         /* per kind of comparison and phase */
#define PROGRESO 10000u            /* a progress line every so many notifications */

static uint32_t modo = MODO_CONTROL, objetivo[4], alterar_k;
static uint32_t pulsos_activos;      /* read by thread 2 */
static uint32_t cont[C_N];           /* C_PULSOS is written by thread 2 */
static struct cg_estado estado;

static int pendiente;                /* signal before the next entry */
static int tras_vmcall;              /* ARM_TRAS: pendiente after the next VMCALL that is not of the gate */
static uint32_t pend_modo, pend_int; /* ARM mode and interruptibility at the G_ARM exit */
static uint32_t falla_eip, falla_largo;

static int ventana;                  /* window requested, its exit with reason 7 not seen yet */
static uint32_t eip_notif;
static int inst_valida, inst_usar;
static struct cg_ctx inst;           /* state at the entry that the gate signalled */
static uint32_t inst_modo, inst_int;
static uint32_t impresas[3][5];
static uint32_t previa_razon, previa_eip;   /* the last exit that was not a window */
static uint32_t ventana_eip, ventana_eflags, ventanas_seguidas;   /* the window before this one */
static uint32_t esta_eip, esta_eflags;
static uint32_t rf_notif;                   /* RFLAGS of the VMCS at the last NOTIF: D-349 (2a) */
/* The negative control of D-349 (2b) and (2c): armed once the altered capture is past, used once each. */
static int neg_escrito, neg_vmcall;

/*
 * Diagnosis of RF (report of the gate, after attempt 8): a ring of the last
 * events of thread 1, in three layers. VMCS: RFLAGS and interruptibility of
 * each fault exit (from the fault message) and of each NOTIF (read from the
 * VMCS). Monitor: EIP and RFLAGS of the VMCS at each entry, so that a write
 * by the monitor or the gate shows as a change from the event before.
 * Capture: the window exits that compuerta.c compares. Printed when one of
 * the rules of RF of D-349 (2) breaks; it changes no value.
 */
#define TRAZA_N 48u
#define TRAZA_VOLCADOS 6u
struct traza_ev {
    char tipo;             /* 'X' fault exit, 'N' NOTIF, 'E' entry */
    uint8_t quien;         /* X: 1 if compuerta.c handled it, 0 if the monitor did */
    uint16_t razon;
    uint32_t eip, rflags, inter;
};
static struct traza_ev traza[TRAZA_N];
static uint32_t traza_i, traza_volcados, rf_entrada;
static struct traza_ev *traza_x;   /* the last fault exit, to fill in who handled it */

static struct traza_ev *traza_poner(char tipo, uint32_t razon, uint32_t eip, uint32_t rflags, uint32_t inter)
{
    struct traza_ev *t = &traza[traza_i++ % TRAZA_N];

    t->tipo = tipo;
    t->quien = 0;
    t->razon = (uint16_t)razon;
    t->eip = eip;
    t->rflags = rflags;
    t->inter = inter;
    return t;
}

static int compuerta_salida_2(const struct compuerta_hilo *g, uint32_t razon, uint32_t largo, uint32_t rflags,
                              uint32_t interrumpibilidad, uint32_t info_int, uint32_t eax);
static void campo(const char *nombre, uint32_t v);
static void campo_hex(const char *nombre, uint32_t v);

static void traza_volcar(const char *motivo, uint32_t eip)
{
    uint32_t k;

    if (traza_volcados >= TRAZA_VOLCADOS)
        return;
    traza_volcados++;
    kal42_puts("monitor: compuerta traza inicio motivo=");
    kal42_puts(motivo);
    campo_hex("eip", eip);
    campo("eventos", traza_i);
    kal42_puts("\n");
    for (k = traza_i > TRAZA_N ? traza_i - TRAZA_N : 0; k < traza_i; k++) {
        const struct traza_ev *t = &traza[k % TRAZA_N];
        char tipo[2] = { t->tipo, 0 };

        kal42_puts("monitor: compuerta traza");
        campo("n", k);
        kal42_puts(" tipo=");
        kal42_puts(tipo);
        if (t->tipo == 'X') {
            campo("razon", t->razon);
            kal42_puts(t->quien ? " por=compuerta" : " por=monitor");
        }
        campo_hex("eip", t->eip);
        campo_hex("rflags", t->rflags);
        if (t->tipo != 'E')
            campo_hex("inter", t->inter);
        kal42_puts("\n");
    }
    kal42_puts("monitor: compuerta traza fin\n");
}

/* The REP string instructions of the program (invitado_rep), where RF = 1 is expected (Intel SDM vol. 3B, 19-9). */
static int es_rep(uint32_t eip)
{
    unsigned i;

    for (i = 0; i < H10DC_N_REP; i++)
        if (eip == H10DC_CODIGO + invitado_rep[i])
            return 1;
    return 0;
}

static void campo(const char *nombre, uint32_t v)
{
    kal42_puts(" ");
    kal42_puts(nombre);
    kal42_puts("=");
    kal42_put_dec(v);
}

static void campo_hex(const char *nombre, uint32_t v)
{
    kal42_puts(" ");
    kal42_puts(nombre);
    kal42_puts("=");
    kal42_put_hex(v);
}

static void contexto(const char *nombre, const struct cg_ctx *c)
{
    kal42_puts("monitor: compuerta ");
    kal42_puts(nombre);
    campo_hex("eax", c->eax);
    campo_hex("ebx", c->ebx);
    campo_hex("ecx", c->ecx);
    campo_hex("edx", c->edx);
    campo_hex("esi", c->esi);
    campo_hex("edi", c->edi);
    campo_hex("ebp", c->ebp);
    campo_hex("esp", c->esp);
    campo_hex("eflags", c->eflags);
    campo_hex("eip", c->eip);
    campo_hex("cs", c->cs);
    kal42_puts("\n");
}

static void diferencia(const char *tipo, int fase, uint32_t campos, const struct cg_ctx *c, const struct cg_ctx *e)
{
    uint32_t *n = &impresas[tipo[0] == 'i' ? 1 : tipo[0] == 'r' ? 2 : 0][fase >= 0 && fase < 5 ? fase : 4];

    if (*n >= DIFERENCIAS_IMPRESAS)
        return;
    (*n)++;
    kal42_puts(tipo[0] == 'r' ? "monitor: compuerta solo " : "monitor: compuerta diferencia ");
    kal42_puts(tipo);
    campo("fase", (uint32_t)fase);
    campo_hex("campos", campos);
    campo("previa_razon", previa_razon);
    campo_hex("previa_eip", previa_eip);
    campo_hex("ventana_eip", ventana_eip);
    campo_hex("ventana_eflags", ventana_eflags);
    campo("seguidas", ventanas_seguidas);
    kal42_puts("\n");
    contexto("capturado", c);
    contexto("esperado", e);
}

static void capturar(const struct compuerta_hilo *g, uint32_t rflags, struct cg_ctx *c)
{
    c->eax = (uint32_t)g->regs->eax;
    c->ebx = (uint32_t)g->regs->ebx;
    c->ecx = (uint32_t)g->regs->ecx;
    c->edx = (uint32_t)g->regs->edx;
    c->esi = (uint32_t)g->regs->esi;
    c->edi = (uint32_t)g->regs->edi;
    c->ebp = (uint32_t)g->regs->ebp;
    c->esp = g->leer_vmcs(g->ctx, VMCS_RSP);
    c->eflags = rflags;
    c->eip = *g->eip;
    c->cs = g->leer_vmcs(g->ctx, VMCS_CS_SELECTOR);
}

void compuerta_inicio_hilo(uint32_t tid)
{
    uint32_t x = 0x2545F491u;

    if (tid != 2)
        return;
    for (;;) {
        int activos = (int)__atomic_load_n(&pulsos_activos, __ATOMIC_ACQUIRE);
        uint64_t ns;

        x = x * 1664525u + 1013904223u;
        ns = activos ? 50000u + (x >> 8) % 250000u : 1000000u;
        if (gen_time_wait_for(os_duration(ns)) != OS_OK) {
            kal42_puts("monitor: compuerta time.wait_for falló\n");
            kal42_halt();
        }
        if (__atomic_load_n(&pulsos_activos, __ATOMIC_ACQUIRE)) {
            transport_signal(GEN_SLOT_NOTIFY(1));
            __atomic_add_fetch(&cont[C_PULSOS], 1u, __ATOMIC_RELAXED);
        }
    }
}

void compuerta_entrar(const struct compuerta_hilo *g)
{
    /* D-349 (2b): the RF of the entry equals that of the exit before; nothing in h10dc may write it. */
    if (traza_x != 0 && traza_x->tipo == 'X') {
        uint32_t visto;

        rf_entrada = g->leer_vmcs(g->ctx, VMCS_RFLAGS);
        traza_poner('E', 0, *g->eip, rf_entrada, 0);
        visto = rf_entrada;
        if (neg_escrito == 1) {   /* negative control: the value read is altered on purpose */
            neg_escrito = 2;
            visto ^= RF;
            cont[C_ALTERADAS]++;
        }
        if ((visto ^ traza_x->rflags) & RF) {
            cont[C_RF_ESCRITO]++;
            traza_volcar("rf_escrito", *g->eip);
        }
    }
    traza_x = 0;
    if (!pendiente)
        return;
    pendiente = 0;
    capturar(g, g->leer_vmcs(g->ctx, VMCS_RFLAGS), &inst);
    inst_modo = pend_modo;
    inst_int = pend_int;
    inst_valida = 1;
    transport_signal(GEN_SLOT_NOTIFY(g->tid));
}

void compuerta_notificacion(const struct compuerta_hilo *g)
{
    uint32_t rf = g->leer_vmcs(g->ctx, VMCS_RFLAGS);

    traza_poner('N', 0, *g->eip, rf, g->leer_vmcs(g->ctx, VMCS_INTERRUPTIBILITY));
    /* Counted for I-14: RF = 1 at a NOTIF outside a REP, with RF = 0 at the last entry seen. */
    if ((rf & RF) && !(rf_entrada & RF) && !es_rep(*g->eip))
        cont[C_RF_NOTIF]++;
    rf_entrada = rf;   /* the guest re-enters with this RFLAGS */
    rf_notif = rf;
    *g->ppc |= VENTANA;
    if (ventana) {
        cont[C_NOTIF_EN_VENTANA]++;
        return;
    }
    cont[C_NOTIF]++;
    if (cont[C_NOTIF] % PROGRESO == 0) {
        kal42_puts("monitor: compuerta progreso");
        campo("notif", cont[C_NOTIF]);
        campo("a", cont[C_COMPROBADAS + FASE_A]);
        campo("b", cont[C_COMPROBADAS + FASE_B]);
        campo("c", cont[C_COMPROBADAS + FASE_C]);
        campo("d", cont[C_COMPROBADAS + FASE_D]);
        campo("fuera", cont[C_FUERA]);
        campo("diferencias", cont[C_DIFERENCIAS]);
        campo("rondas_a", estado.rondas[FASE_A]);
        campo("en_ventana", cont[C_NOTIF_EN_VENTANA]);
        campo_hex("eip", *g->eip);
        kal42_puts("\n");
    }
    ventana = 1;
    eip_notif = *g->eip;
    inst_usar = inst_valida && inst.eip == eip_notif;
    inst_valida = 0;
}

/* The exit with reason 7 of a requested window, compared with the state the gate kept. */
static void con_instantanea(const struct cg_ctx *c, uint32_t delta)
{
    struct cg_ctx e = inst;
    uint32_t d;

    cont[C_INST]++;
    if (inst_modo == ARM_MOVSS || inst_modo == ARM_POPSS) {
        cont[inst_modo == ARM_MOVSS ? C_MOVSS_DELTA : C_POPSS_DELTA] = delta;
        cont[inst_modo == ARM_MOVSS ? C_MOVSS_INT : C_POPSS_INT] = inst_int;
        if (delta == 3) {   /* the instruction that the processor holds the window for: lea ecx, [ecx+1] */
            e.eip += 3;
            e.ecx += 1;
        } else if (delta != 0) {
            cont[C_EIP_DISTINTOS]++;
        }
    } else {
        if (inst_modo == ARM_NORMAL && delta > cont[C_NORMAL_DELTA])
            cont[C_NORMAL_DELTA] = delta;
        if (delta != 0)
            cont[C_EIP_DISTINTOS]++;
        if (inst_modo == ARM_TRAS)
            cont[C_TRAS_EAX] = c->eax;
    }
    if (c->eflags & 0x100u)
        cont[C_TF_VENTANAS]++;
    if (c->eflags & RF)
        cont[C_RF + 4]++;
    {
        struct cg_ctx sin_rf = *c;   /* D-349 (1): RF apart; (2a) checked by the caller */

        sin_rf.eflags &= ~RF;
        e.eflags &= ~RF;
        d = cg_diferencias(&sin_rf, &e);
    }
    if (d != 0) {
        cont[C_INST_DIF]++;
        cont[C_CAMPOS_OR] |= d;
        diferencia("instantanea", (int)inst_modo, d, c, &e);
    }
}

static int ventana_salida(const struct compuerta_hilo *g, uint32_t rflags)
{
    struct cg_ctx c, e, sin_rf;
    uint32_t delta, medio = 0, d, estricta;
    int fase;

    cont[C_SALIDAS7]++;
    if (*g->ppc & VENTANA)
        cont[C_PPC7]++;
    *g->ppc &= ~(seL4_Word)VENTANA;
    if (!ventana) {
        cont[C_SIN_PEDIR]++;
        return 1;
    }
    ventana = 0;
    capturar(g, rflags, &c);
    fase = cg_esperado(&c, &estado, &e, &medio);
    /*
     * The negative control: the k-th checked capture of phase A gets one bit
     * of ESI and RF altered on purpose; D-349 (2b) and (2c) are armed for
     * the next entry and the next VMCALL.
     */
    if (modo == MODO_NEGATIVO && !inst_usar && fase == FASE_A && cont[C_COMPROBADAS + FASE_A] + 1u == alterar_k) {
        c.esi ^= 1u;
        c.eflags ^= RF;
        cont[C_ALTERADAS] += 2u;
        neg_escrito = neg_vmcall = 1;
    }
    ventanas_seguidas++;
    ventana_eip = esta_eip;
    ventana_eflags = esta_eflags;
    esta_eip = c.eip;
    esta_eflags = c.eflags;
    /* D-349 (2a): the window does not change RF, in every capture. */
    if ((c.eflags ^ rf_notif) & RF) {
        cont[C_RF_VENTANA]++;
        traza_volcar("rf_ventana", c.eip);
    }
    if (c.eflags & RF)
        cont[es_rep(c.eip) ? C_RF_DENTRO : C_RF_FUERA]++;
    delta = c.eip - eip_notif;
    if (inst_usar) {
        inst_usar = 0;
        con_instantanea(&c, delta);
        return 1;
    }
    if (delta != 0) {
        cont[C_EIP_DISTINTOS]++;
        kal42_puts("monitor: compuerta eip distinto");
        campo_hex("notificacion", eip_notif);
        campo_hex("ventana", c.eip);
        kal42_puts("\n");
    }
    if (c.cs != H10DC_CS_PLANO)
        cont[C_D16]++;
    if (fase == CG_FUERA) {
        cont[C_FUERA]++;
        return 1;
    }
    cont[C_COMPROBADAS + fase]++;
    if (c.eflags & RF)
        cont[C_RF + fase]++;
    if (medio)
        cont[fase == FASE_B ? C_MEDIO_B : C_MEDIO_C]++;
    /* D-349 (1): exact in every field and in EFLAGS but RF (d); every bit, RF included, only counted (estricta). */
    estricta = cg_diferencias(&c, &e);
    sin_rf = c;
    sin_rf.eflags &= ~RF;
    d = cg_diferencias(&sin_rf, &e);
    if (estricta != 0) {
        cont[C_ESTRICTAS]++;
        cont[C_CAMPOS_ESTRICTOS] |= estricta;
    }
    if (d != 0) {
        cont[C_DIFERENCIAS]++;
        cont[C_DIF_FASE + fase]++;
        cont[C_CAMPOS_OR] |= d;
        if (cont[C_CAMPOS] == 0)
            cont[C_CAMPOS] = d;
        diferencia("esperado", fase, d, &c, &e);
    }
    return 1;
}

static void fin(void)
{
    static const char *const nombres[C_N] = {
        "notif", "salidas7", "sin_pedir", "ventana_activa", "eip_distintos", "notif_en_ventana",
        "otra_con_ventana", "comprobadas_a", "comprobadas_b", "comprobadas_c", "comprobadas_d", "diferencias",
        "campos", "fuera", "medio_b", "medio_c", "inst", "inst_dif", "db", "cpuid", "falla", "movss_delta",
        "movss_int", "popss_delta", "popss_int", "pulsos", "rondas_a", "rondas_b", "rondas_c", "rondas_d",
        "tras_eax", "ppc7", "normal_delta", "tf_ventanas", "d16", "alteradas", "dif_a", "dif_b", "dif_c", "dif_d",
        "campos_or", "rf_a", "rf_b", "rf_c", "rf_d", "rf_inst", "estrictas", "campos_estrictos",
        "rf_ventana", "rf_escrito", "rf_vmcall", "rf_dentro", "rf_fuera", "rf_notif",
    };
    unsigned i;

    __atomic_store_n(&pulsos_activos, 0u, __ATOMIC_RELEASE);
    cont[C_PULSOS] = __atomic_load_n(&cont[C_PULSOS], __ATOMIC_RELAXED);
    kal42_puts("monitor: compuerta fin");
    campo("modo", modo);
    for (i = 0; i < C_N; i++)
        campo(nombres[i], cont[i]);
    kal42_puts("\n");
    if (gen_guest_write(H10DC_CONTADORES, cont, sizeof cont) != 0)
        kal42_puts("monitor: compuerta no pudo escribir los contadores\n");
}

/* The gate VMCALLs of h10dc.h; the result in EAX and EIP + 3, as any VMCALL. */
static void llamada(const struct compuerta_hilo *g, uint32_t id, uint32_t interrumpibilidad)
{
    seL4_VCPUContext *r = g->regs;
    uint32_t m, f, cfg[6];

    switch (id) {
    case G_BEGIN:
        if (gen_guest_read((uint32_t)r->edx, cfg, sizeof cfg) != 0) {
            kal42_puts("monitor: compuerta no pudo leer la configuración\n");
            kal42_halt();
        }
        modo = cfg[0];
        objetivo[0] = cfg[1];
        objetivo[1] = cfg[2];
        objetivo[2] = cfg[3];
        objetivo[3] = cfg[4];
        alterar_k = cfg[5];
        __atomic_store_n(&pulsos_activos, modo != MODO_CONTROL ? 1u : 0u, __ATOMIC_RELEASE);
        kal42_puts("monitor: compuerta inicio");
        campo("modo", modo);
        kal42_puts("\n");
        r->eax = 0;
        break;
    case G_ARM:
        m = (uint32_t)r->ebx & 0xFFu;
        r->eax = r->ecx;
        if (m == ARM_FALLA) {
            falla_eip = *g->eip + 3u;
            falla_largo = (uint32_t)r->ebx >> 8 & 0xFFu;
        }
        if (modo == MODO_CONTROL)
            break;
        if (m == ARM_TRAS) {
            tras_vmcall = 1;
        } else {
            pendiente = 1;
            pend_modo = m;
            pend_int = interrumpibilidad;
        }
        break;
    case G_ROUND:
        f = (uint32_t)r->edx & 3u;
        estado.rondas[f]++;
        cont[C_RONDAS + f] = estado.rondas[f];
        r->eax = modo == MODO_CONTROL ? estado.rondas[f] < objetivo[f] : cont[C_COMPROBADAS + f] < objetivo[f];
        break;
    case G_FIN:
        fin();
        r->eax = 0;
        break;
    default:
        kal42_puts("monitor: compuerta VMCALL desconocida\n");
        kal42_halt();
    }
    *g->eip += 3u;
    g->escribir_registros(g->ctx);
}

int compuerta_salida(const struct compuerta_hilo *g, uint32_t razon, uint32_t largo, uint32_t rflags,
                     uint32_t interrumpibilidad, uint32_t info_int)
{
    uint32_t eax = (uint32_t)g->regs->eax;
    int r;

    traza_x = traza_poner('X', razon, *g->eip, rflags, interrumpibilidad);
    /* D-349 (2c): an exit for VMCALL or CPUID saves RF = 0 (Intel SDM vol. 3C, 28.3.3, pp. 28-24 and 28-25). */
    if (razon == RAZON_VMCALL || razon == RAZON_CPUID) {
        uint32_t visto = rflags;

        if (neg_vmcall == 1) {   /* negative control: the value seen is altered on purpose */
            neg_vmcall = 2;
            visto ^= RF;
            cont[C_ALTERADAS]++;
        }
        if (visto & RF) {
            cont[C_RF_VMCALL]++;
            traza_volcar("rf_vmcall", *g->eip);
        }
    }
    rf_entrada = rflags;
    r = compuerta_salida_2(g, razon, largo, rflags, interrumpibilidad, info_int, eax);
    traza_x->quien = (uint8_t)r;
    return r;
}

static int compuerta_salida_2(const struct compuerta_hilo *g, uint32_t razon, uint32_t largo, uint32_t rflags,
                              uint32_t interrumpibilidad, uint32_t info_int, uint32_t eax)
{
    if (razon == RAZON_VENTANA)
        return ventana_salida(g, rflags);
    /* Point 3: the window control is off at every other exit, unless a window is still requested. */
    if (*g->ppc & VENTANA)
        cont[ventana ? C_OTRA_CON_VENTANA : C_VENTANA_ACTIVA]++;
    inst_valida = 0;
    previa_razon = razon;
    previa_eip = *g->eip;
    ventanas_seguidas = 0;
    switch (razon) {
    case RAZON_VMCALL:
        if (largo == 3 && eax >> 16 == G_ALTO) {
            llamada(g, eax, interrumpibilidad);
            return 1;
        }
        if (tras_vmcall) {   /* E1: signalled once the monitor dispatched it, with its APIRET in EAX */
            tras_vmcall = 0;
            pendiente = 1;
            pend_modo = ARM_TRAS;
            pend_int = interrumpibilidad;
        }
        return 0;
    case RAZON_CPUID:
        cont[C_CPUID]++;
        return 0;
    case RAZON_EXCEPCION:
        if ((info_int & 0xFFu) == VECTOR_DB) {   /* E5: TF; every third #DB, one more interruption */
            cont[C_DB]++;
            if (modo != MODO_CONTROL && cont[C_DB] % 3u == 0) {
                pendiente = 1;
                pend_modo = ARM_NORMAL;
                pend_int = interrumpibilidad;
            }
            return 1;
        }
        if ((info_int & 0xFFu) == VECTOR_PF && falla_eip != 0 && *g->eip == falla_eip) {   /* E4 */
            cont[C_FALLA]++;
            *g->eip += falla_largo;
            falla_eip = 0;
            return 1;
        }
        return 0;
    default:
        return 0;
    }
}
