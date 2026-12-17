#ifndef _TIMER_INTERN_H
#define _TIMER_INTERN_H

/*
    Copyright © 1995-2018, The AROS Development Team. All rights reserved.
    $Id$

    Desc: Internal information about the timer.device and HIDD's
    Lang: english
*/

#ifndef EXEC_TYPES_H
#include <exec/types.h>
#endif
#ifndef EXEC_LISTS_H
#include <exec/lists.h>
#endif
#ifndef EXEC_INTERRUPTS_H
#include <exec/interrupts.h>
#endif
#ifndef EXEC_IO_H
#include <exec/io.h>
#endif
#ifndef EXEC_DEVICES_H
#include <exec/devices.h>
#endif
#ifndef DEVICES_TIMER_H
#include <devices/timer.h>
#endif

#define NUM_LISTS	2

#define ECLOCK_BASE 0x10000

struct TimerBase
{
    /* Required by the system */
    struct Device tb_Device;

    struct timeval tb_CurrentTime;	/* system time: the seconds, and in tv_micro the
                                           fraction TR_SETSYSTIME set, added to the
                                           e-clock's (GetSysTime()) */
    struct timeval tb_Elapsed;
    struct timeval tb_lastsystime;	/* the last readings (ClockRead()): the */
    struct timeval tb_lastuptime;	/* seconds and the e-clock ticks into them */
    struct EClockVal tb_lasteclock;	/* the last ReadEClock() */

    struct MinList tb_Lists[NUM_LISTS];

    struct Resource *tb_cia[2];

    struct Resource *tb_eclock_res;
    volatile struct CIA *tb_eclock_cia;
    volatile UBYTE *tb_eclock_cr, *tb_eclock_lo, *tb_eclock_hi;
    struct Interrupt tb_ciaint_eclock;
    UWORD tb_eclock_intbit;
    struct EClockVal tb_eclock;
    ULONG tb_eclock_rate;
    ULONG tb_eclock_to_usec;

    struct Resource *tb_micro_res;
    volatile struct CIA *tb_micro_cia;
    volatile UBYTE *tb_micro_cr, *tb_micro_lo, *tb_micro_hi;
    struct Interrupt tb_ciaint_timer;
    UWORD tb_micro_intbit;
    ULONG tb_micro_started;
    struct timeval tb_micro_count;
    ULONG tb_micro_micros;
    BOOL tb_micro_on;

    struct Interrupt tb_vbint;
    struct timeval tb_vb_count;
    UWORD tb_vblank_rate;
    UWORD tb_vblank_micros;
    BOOL tb_vblank_on;

    ULONG tb_eclock_micro_mult;
    UWORD tb_micro_eclock_mult;
};

ULONG GetEClock(struct TimerBase *TimerBase);
void ClockRead(struct TimerBase *TimerBase, ULONG secs, struct timeval *now, struct timeval *last, BOOL unique);
ULONG ClockMicros(struct TimerBase *TimerBase, ULONG ticks);
void CheckTimer(struct TimerBase *TimerBase, UWORD unitnum);
void addmicro(struct TimerBase *TimerBase, struct timeval *tv);
/* The 64-bit timeval helpers are inline: BeginIO() and the VBlank and CIA
   interrupts use them on every request, and a call cost more than the work. */
// dst++
static inline __attribute__((always_inline)) void inc64(struct timeval *dst)
{
        dst->tv_micro++;
        if (dst->tv_micro == 0)
                dst->tv_secs++;
}
// dst += src
static inline __attribute__((always_inline)) void add64(struct timeval *dst, struct timeval *src)
{
        ULONG old = dst->tv_micro;
        dst->tv_micro += src->tv_micro;
        if (old > dst->tv_micro)
                dst->tv_secs++;
        dst->tv_secs += src->tv_secs;
}
// true if tv1 == tv2
static inline __attribute__((always_inline)) BOOL equ64(struct timeval *tv1, struct timeval *tv2)
{
        return tv1->tv_secs == tv2->tv_secs && tv1->tv_micro == tv2->tv_micro;
}
// return true if tv1 >= tv2
static inline __attribute__((always_inline)) BOOL cmp64(struct timeval *tv1, struct timeval *tv2)
{
        if (tv1->tv_secs > tv2->tv_secs)
                return TRUE;
        if (tv1->tv_secs == tv2->tv_secs && tv1->tv_micro >= tv2->tv_micro)
                return TRUE;
        return FALSE;
}
// return (larger - smaller) or 0xffffffff if result does not fit in ULONG
// larger >= smaller
static inline __attribute__((always_inline)) ULONG sub64(struct timeval *larger, struct timeval *smaller)
{
        if (larger->tv_secs == smaller->tv_secs)
                return larger->tv_micro - smaller->tv_micro;
        if (larger->tv_secs == smaller->tv_secs + 1) {
                if (larger->tv_micro > smaller->tv_micro)
                        return 0xffffffff;
                return (~smaller->tv_micro) + larger->tv_micro + 1;
        }
        return 0xffffffff;
}

void convertunits(struct TimerBase *TimerBase, struct timeval *tr, int unit);

#endif /* _TIMER_INTERN_H */
