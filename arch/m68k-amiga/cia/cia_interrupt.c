/*
    Copyright (C) 1995-2026, The AROS Development Team. All rights reserved.
*/

#include <exec/libraries.h>
#include <aros/asmcall.h>
#include <proto/cia.h>
#include <hardware/cia.h>

#include "cia_intern.h"

/*
 * Cia_Handler(), the interrupt server of a CIA resource. It runs at level 2
 * or 6, and all lower levels wait for it (a game's copper or serial interrupt
 * at level 1, for one): written in assembly, and only the bits that are set
 * cost time.
 *
 * In: A1 = CiaBase, A6 = SysBase. A handler gets A1 = iv_Data, A5 = iv_Code,
 * A6 = SysBase, A0 = custom chips, and may change D0/D1/A0/A1/A5/A6.
 */
static void __attribute__((used)) Cia_HandlerCode(void)
{
    __asm__ volatile (
        "   .globl  Cia_Handler\n"
        "Cia_Handler:\n"
        "   movem.l %%d2-%%d3/%%a2-%%a6,%%sp@-\n"
        "   move.l  %%a1,%%a2\n"
        /* active_mask |= ICR (reading the ICR clears it) */
        "   move.l  %%a2@(%c[hw]),%%a0\n"
        "   move.b  %%a0@(%c[icr]),%%d0\n"
        "   and.b   #0x1f,%%d0\n"
        "   or.b    %%a2@(%c[active]),%%d0\n"
        "   move.b  %%d0,%%a2@(%c[active])\n"
        /* what is active and enabled is handled now */
        "   move.b  %%a2@(%c[enable]),%%d2\n"
        "   and.b   %%d0,%%d2\n"
        "   beq.s   3f\n"
        "   move.b  %%d2,%%a2@(%c[executing])\n"
        "   eor.b   %%d2,%%d0\n"
        "   move.b  %%d0,%%a2@(%c[active])\n"
        "   move.l  %%a6,%%a4\n"
        "   lea     %%a2@(%c[vectors]),%%a3\n"
        "   moveq   #0,%%d3\n"
        "0: lsr.b   #1,%%d2\n"
        "   bcc.s   2f\n"
        "   move.l  %%a3@(%c[code]),%%d0\n"
        "   beq.s   1f\n"
        "   move.l  %%d0,%%a5\n"
        "   move.l  %%a3@(%c[data]),%%a1\n"
        "   moveq   #0,%%d1\n"
        "   lea     0xdff000,%%a0\n"
        "   move.l  %%a4,%%a6\n"
        "   jsr     %%a5@\n"
        /*
         * Handled: SetICR() shows the bit to its own handler, not to the
         * ones after it in this round (timer.device's e-clock would count
         * its period a second time)
         */
        "1: bclr    %%d3,%%a2@(%c[executing])\n"
        "2: addq.l  #1,%%d3\n"
        "   lea     %%a3@(%c[size]),%%a3\n"
        "   tst.b   %%d2\n"
        "   bne.s   0b\n"
        "3: movem.l %%sp@+,%%d2-%%d3/%%a2-%%a6\n"
        "   moveq   #0,%%d0\n"
        "   rts\n"
        : :
        [hw] "i" (offsetof(struct CIABase, hw)),
        [icr] "i" (offsetof(struct CIA, ciaicr)),
        [enable] "i" (offsetof(struct CIABase, enable_mask)),
        [active] "i" (offsetof(struct CIABase, active_mask)),
        [executing] "i" (offsetof(struct CIABase, executing_mask)),
        [vectors] "i" (offsetof(struct CIABase, Vectors)),
        [code] "i" (offsetof(struct CIAIntVector, iv_Code)),
        [data] "i" (offsetof(struct CIAIntVector, iv_Data)),
        [size] "i" (sizeof(struct CIAIntVector))
    );
}
