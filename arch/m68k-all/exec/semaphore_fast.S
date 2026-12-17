/*
    Copyright (C) 2026, The AROS Development Team. All rights reserved.

    Desc: Fast common paths for Permit() and the signal semaphore calls on
          a uniprocessor 68000.
*/

/*
 * Permit(), ObtainSemaphore(), ObtainSemaphoreShared() and
 * ReleaseSemaphore() preserve all registers, as on AmigaOS.
 *
 * Permit() tests the nesting counts and the pending switch flag first, as
 * AmigaOS does, and enters C (Exec_PermitResched, rom/exec/permit.c) only
 * when a task switch may be due.
 *
 * The semaphore calls handle the common cases themselves, with the same
 * effect as the C in rom/exec: a free semaphore, one this task (or, for a
 * shared lock, any task in shared mode) already holds, and a release that
 * leaves the semaphore held or wakes nobody. Everything else - a semaphore
 * held by another task, a release with waiters, a corrupt count, a call in
 * supervisor mode, or any CPU but the 68000 once the kernel is up (where
 * reading SR is privileged) - goes to the C (Exec_*Slow) unchanged.
 * Interrupt code never touches semaphores, so under Forbid() the fields
 * can be tested and changed without Disable().
 */

#include "aros/m68k/asm.h"

        .text
        .balign 4
        .globl  AROS_SLIB_ENTRY(Permit,Exec,23)
        .globl  AROS_SLIB_ENTRY(ObtainSemaphore,Exec,94)
        .globl  AROS_SLIB_ENTRY(ObtainSemaphoreShared,Exec,113)
        .globl  AROS_SLIB_ENTRY(ReleaseSemaphore,Exec,95)

        .func AROS_SLIB_ENTRY(Permit,Exec,23)
AROS_SLIB_ENTRY(Permit,Exec,23):
        subq.b  #1,TDNestCnt(%a6)
        bge.s   1f
        tst.b   IDNestCnt(%a6)
        bge.s   1f
        /* SFF_AttnSwitch is bit 15 of SysFlags */
        tst.w   SysFlags(%a6)
        bmi.s   2f
1:      rts
2:      movem.l %d0-%d1/%a0-%a1,%sp@-
        move.l  %a6,%sp@-
        jsr     Exec_PermitResched
        addq.l  #4,%sp
        movem.l %sp@+,%d0-%d1/%a0-%a1
        rts
        .endfunc

/*
 * Common entry of the semaphore calls (a0 = semaphore, a6 = SysBase):
 * saves d0 and a1, loads ThisTask into a1. Returns at once (as the C
 * does) with no ThisTask (exec's pre-init) or a task being removed;
 * goes to \slow in supervisor mode or when SR cannot be read in user
 * mode.
 */
        .macro  SEMENTRY slow, out
        move.l  %d0,%sp@-
        move.l  %a1,%sp@-
        move.l  ThisTask(%a6),%a1
        move.l  %a1,%d0
        beq.s   \out
        cmp.b   #TS_REMOVED,tc_State(%a1)
        beq.s   \out
        tst.l   eb_KernelBase(%a6)
        beq.s   9f
        btst    #AFB_68010,AttnFlags+1(%a6)
        bne.s   \slow
        move.w  %sr,%d0
        btst    #13,%d0
        bne.s   \slow
9:
        .endm

/* Call the C for the rest: Exec_xxxSlow(sigSem, SysBase), d0/a1 on stack */
        .macro  SEMSLOW cfunc
        move.l  %sp@+,%a1
        move.l  %sp@+,%d0
        movem.l %d0-%d1/%a0-%a1,%sp@-
        move.l  %a6,%sp@-
        move.l  %a0,%sp@-
        jsr     \cfunc
        addq.l  #8,%sp
        movem.l %sp@+,%d0-%d1/%a0-%a1
        rts
        .endm

        .func AROS_SLIB_ENTRY(ObtainSemaphore,Exec,94)
AROS_SLIB_ENTRY(ObtainSemaphore,Exec,94):
        SEMENTRY .Lo_slow, .Lo_out
        addq.b  #1,TDNestCnt(%a6)
        addq.w  #1,ss_QueueCount(%a0)
        bne.s   .Lo_held
        move.l  %a1,ss_Owner(%a0)
.Lo_nest:
        addq.w  #1,ss_NestCount(%a0)
        move.l  %sp@+,%a1
        move.l  %sp@+,%d0
        bra     AROS_SLIB_ENTRY(Permit,Exec,23)
.Lo_held:
        cmp.l   ss_Owner(%a0),%a1
        beq.s   .Lo_nest
        /* Another task holds it: undo, and wait in the C */
        subq.w  #1,ss_QueueCount(%a0)
        subq.b  #1,TDNestCnt(%a6)
.Lo_slow:
        SEMSLOW Exec_ObtainSemaphoreSlow
.Lo_out:
        move.l  %sp@+,%a1
        move.l  %sp@+,%d0
        rts
        .endfunc

        .func AROS_SLIB_ENTRY(ObtainSemaphoreShared,Exec,113)
AROS_SLIB_ENTRY(ObtainSemaphoreShared,Exec,113):
        SEMENTRY .Ls_slow, .Ls_out
        addq.b  #1,TDNestCnt(%a6)
        addq.w  #1,ss_QueueCount(%a0)
        bne.s   .Ls_held
        clr.l   ss_Owner(%a0)
.Ls_nest:
        addq.w  #1,ss_NestCount(%a0)
        move.l  %sp@+,%a1
        move.l  %sp@+,%d0
        bra     AROS_SLIB_ENTRY(Permit,Exec,23)
.Ls_held:
        /* Held in shared mode (no owner) or by this task: nest */
        tst.l   ss_Owner(%a0)
        beq.s   .Ls_nest
        cmp.l   ss_Owner(%a0),%a1
        beq.s   .Ls_nest
        subq.w  #1,ss_QueueCount(%a0)
        subq.b  #1,TDNestCnt(%a6)
.Ls_slow:
        SEMSLOW Exec_ObtainSemaphoreSharedSlow
.Ls_out:
        move.l  %sp@+,%a1
        move.l  %sp@+,%d0
        rts
        .endfunc

        .func AROS_SLIB_ENTRY(ReleaseSemaphore,Exec,95)
AROS_SLIB_ENTRY(ReleaseSemaphore,Exec,95):
        SEMENTRY .Lr_slow, .Lr_out
        addq.b  #1,TDNestCnt(%a6)
        move.w  ss_NestCount(%a0),%d0
        subq.w  #1,%d0
        bgt.s   .Lr_nested
        /* Nest count below 0: corrupt, the C alerts */
        bne.s   .Lr_undo
        /* The last release. A queue count above 0 means others queued */
        tst.w   ss_QueueCount(%a0)
        bgt.s   .Lr_undo
        clr.w   ss_NestCount(%a0)
        clr.l   ss_Owner(%a0)
        move.w  #-1,ss_QueueCount(%a0)
        bra.s   .Lr_permit
.Lr_nested:
        move.w  %d0,ss_NestCount(%a0)
        subq.w  #1,ss_QueueCount(%a0)
.Lr_permit:
        move.l  %sp@+,%a1
        move.l  %sp@+,%d0
        bra     AROS_SLIB_ENTRY(Permit,Exec,23)
.Lr_undo:
        subq.b  #1,TDNestCnt(%a6)
.Lr_slow:
        SEMSLOW Exec_ReleaseSemaphoreSlow
.Lr_out:
        move.l  %sp@+,%a1
        move.l  %sp@+,%d0
        rts
        .endfunc
