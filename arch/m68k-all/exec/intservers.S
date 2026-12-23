/*
    Copyright (C) 2026, The AROS Development Team. All rights reserved.

    Desc: IntServer(), the interrupt server chain, for m68k
    Lang: english
*/

/* Replaces rom/exec/intservers.c. It runs on every interrupt of the
 * vertical blank, CIA-A and CIA-B levels, and all lower levels wait for
 * it, so it keeps its own share of that time small.
 *
 * As in the C version all servers of the chain are called, whatever they
 * return. In: %d1 = interrupt mask, %a0 = custom chips, %a1 = list,
 * %a6 = SysBase. Each server gets the same, with its own data in %a1 and
 * its code in %a5; it may change %d0/%d1/%a0/%a1/%a5/%a6.
 */

#include "aros/m68k/asm.h"

        .text
        .balign 4
        .globl  IntServer

        .func IntServer
IntServer:
        movem.l %d2/%a2-%a5,%sp@-
        move.l  %d1,%d2
        move.l  %a6,%a3
        move.l  %a0,%a4
        move.l  %a1@,%a2                /* lh_Head */
        bra.s   1f
0:
        move.l  %d2,%d1
        move.l  %a4,%a0
        move.l  %a3,%a6
        move.l  %a2@(14),%a1            /* is_Data */
        move.l  %a2@(18),%a5            /* is_Code */
        jsr     %a5@
        move.l  %a2@,%a2                /* ln_Succ */
1:
        tst.l   %a2@
        bne.s   0b

        move.l  %a3,%a6
        movem.l %sp@+,%d2/%a2-%a5
        moveq   #0,%d0
        rts
        .endfunc
