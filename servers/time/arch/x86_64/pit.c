/*
 * Time server on x86_64 (Spec ST, R2; D-189). See ../../arch.h.
 *
 * Programmable interval timer (8254) at 1 193 182 Hz through the I/O port
 * caps of servers.toml: range 0 (ports 0x40 to 0x43, in
 * GEN_SLOT_IOPORT_RANGE(0)) and range 1 (port 0x61, in
 * GEN_SLOT_IOPORT_RANGE(1)).
 *   - Calibration: channel 2 in mode 0 with its gate (bit 0 of port 0x61)
 *     open and the speaker (bit 1) off; the end of the count is bit 5 of port
 *     0x61. Window of 50 ms, three times; the median is kept.
 *   - Timer: channel 0 in mode 0. Its output rises at the end of the count:
 *     IRQ 0 of the PIT, edge-triggered (pin of servers.toml in the IOAPIC).
 *   - Invariant TSC: CPUID 80000007h, EDX bit 8.
 */

#include <sel4/sel4.h>

#include "arch.h"
#include "clock.h"
#include "gen_cspace.h"

#define PIT_HZ 1193182ull
#define NS_PER_S 1000000000ull

#define CAP_PIT GEN_SLOT_IOPORT_RANGE(0)
#define CAP_GATE GEN_SLOT_IOPORT_RANGE(1)

#define PORT_CH0 0x40
#define PORT_CH2 0x42
#define PORT_MODE 0x43
#define PORT_GATE 0x61

#define MODE_CH0_ONESHOT 0x30u   /* channel 0, low then high byte, mode 0, binary */
#define MODE_CH2_ONESHOT 0xB0u   /* channel 2, low then high byte, mode 0, binary */
#define GATE_CH2 0x01u
#define GATE_SPEAKER 0x02u
#define GATE_OUT2 0x20u

#define WINDOW_TICKS 59659u      /* 50 ms of the PIT */
#define ROUNDS 3
#define MAX_TICKS 64431u         /* 54 ms of the PIT (Spec ST: min(deadline − now, 54 ms)) */

static seL4_Error out8(seL4_CPtr cap, uint16_t port, uint8_t v)
{
    return seL4_X86_IOPort_Out8(cap, port, v);
}

static seL4_Error in8(seL4_CPtr cap, uint16_t port, uint8_t *v)
{
    seL4_X86_IOPort_In8_t r = seL4_X86_IOPort_In8(cap, port);

    /* seL4 leaves result unset when the call fails. */
    if (r.error == seL4_NoError)
        *v = r.result;
    return r.error;
}

/* Loads count into a channel already set to mode 0 (low byte, then high). */
static seL4_Error cargar(uint16_t port, uint32_t count)
{
    seL4_Error err = out8(CAP_PIT, port, (uint8_t)count);

    return err != seL4_NoError ? err : out8(CAP_PIT, port, (uint8_t)(count >> 8));
}

/* TSC cycles of one window of channel 2. */
static seL4_Error ventana(uint64_t *ciclos)
{
    uint64_t t0, t1;
    uint8_t g;
    seL4_Error err;

    if ((err = in8(CAP_GATE, PORT_GATE, &g)) != seL4_NoError ||
        (err = out8(CAP_GATE, PORT_GATE, (uint8_t)((g & ~GATE_SPEAKER) | GATE_CH2))) != seL4_NoError ||
        (err = out8(CAP_PIT, PORT_MODE, MODE_CH2_ONESHOT)) != seL4_NoError ||
        (err = cargar(PORT_CH2, WINDOW_TICKS)) != seL4_NoError)
        return err;
    t0 = clock_arch_counter();
    do {
        if ((err = in8(CAP_GATE, PORT_GATE, &g)) != seL4_NoError)
            return err;
    } while (!(g & GATE_OUT2));
    t1 = clock_arch_counter();
    *ciclos = t1 - t0;
    return seL4_NoError;
}

seL4_Error arch_counter_calibrate(uint64_t *hz)
{
    uint64_t c[ROUNDS], x;
    seL4_Error err;
    int i, j;

    for (i = 0; i < ROUNDS; i++) {
        if ((err = ventana(&c[i])) != seL4_NoError)
            return err;
    }
    for (i = 1; i < ROUNDS; i++) {
        for (j = i; j > 0 && c[j - 1] > c[j]; j--) {
            x = c[j];
            c[j] = c[j - 1];
            c[j - 1] = x;
        }
    }
    *hz = c[ROUNDS / 2] * PIT_HZ / WINDOW_TICKS;
    return seL4_NoError;
}

static void cpuid(uint32_t hoja, uint32_t r[4])
{
    __asm__ volatile("cpuid" : "=a"(r[0]), "=b"(r[1]), "=c"(r[2]), "=d"(r[3]) : "a"(hoja), "c"(0));
}

int arch_counter_invariant(void)
{
    uint32_t r[4];

    cpuid(0x80000000u, r);
    if (r[0] < 0x80000007u)
        return 0;
    cpuid(0x80000007u, r);
    return (r[3] >> 8) & 1u;
}

uint32_t arch_clock_source(void)
{
    return TIME_SOURCE_TSC_PIT;
}

uint64_t arch_timer_resolution_ns(void)
{
    return (NS_PER_S + PIT_HZ - 1) / PIT_HZ;
}

uint64_t arch_timer_max_ns(void)
{
    return MAX_TICKS * NS_PER_S / PIT_HZ;
}

uint32_t arch_timer_count(uint64_t ns)
{
    uint64_t ticks = (ns * PIT_HZ + NS_PER_S - 1) / NS_PER_S;

    if (ns > arch_timer_max_ns() || ticks > MAX_TICKS)
        ticks = MAX_TICKS;
    if (ticks == 0)
        ticks = 1;
    return (uint32_t)ticks;
}

uint64_t arch_timer_count_ns(uint32_t count)
{
    return (uint64_t)count * NS_PER_S / PIT_HZ;
}

seL4_Error arch_timer_arm(uint64_t ns)
{
    seL4_Error err;

    if ((err = out8(CAP_PIT, PORT_MODE, MODE_CH0_ONESHOT)) != seL4_NoError)
        return err;
    return cargar(PORT_CH0, arch_timer_count(ns));
}

seL4_Error arch_timer_disarm(void)
{
    /* In mode 0 the count does not start until it is loaded. */
    return out8(CAP_PIT, PORT_MODE, MODE_CH0_ONESHOT);
}
