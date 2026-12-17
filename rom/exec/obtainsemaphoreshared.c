/*
    Copyright (C) 1995-2011, The AROS Development Team. All rights reserved.

    Desc: Get a shared lock on a semaphore.
*/

#include <exec/semaphores.h>
#include <aros/atomic.h>

#include "exec_intern.h"
#include "exec_util.h"
#include "semaphores.h"

#define CHECK_INITSEM 1

/*****************************************************************************/
#undef  Exec
#ifdef UseExecstubs
#    define Exec _Exec
#endif

/*  NAME */
        #include <proto/exec.h>

#if defined(__mc68000)
/*
 * On m68k, ObtainSemaphoreShared() is arch/m68k-all/exec/semaphore_fast.S: it takes the
 * common cases itself and calls this for the rest.
 */
void Exec_ObtainSemaphoreSharedSlow(struct SignalSemaphore *sigSem, struct ExecBase *SysBase)
#else
        AROS_LH1(void, ObtainSemaphoreShared,

/*  SYNOPSIS */
        AROS_LHA(struct SignalSemaphore *, sigSem, A0),

/*  LOCATION */
        struct ExecBase *, SysBase, 113, Exec)
#endif

/*  FUNCTION
        Get a shared lock on a semaphore. If the lock cannot be obtained
        immediately this function waits. There may be more than one shared
        locks at the same time but only one exclusive one. An exclusive
        lock prevents shared locks. Shared locks are released with
        ReleaseSemaphore().

    INPUTS
        sigSem - Pointer to semaphore structure

    RESULT

    NOTES
        This function preserves all registers.

    EXAMPLE

    BUGS

    SEE ALSO
        ReleaseSemaphore()

    INTERNALS

*****************************************************************************/
{
#undef Exec

#if !defined(__mc68000)
    AROS_LIBFUNC_INIT
#endif

    struct TraceLocation tp = CURRENT_LOCATION("ObtainSemaphoreShared");

    InternalObtainSemaphore(sigSem, NULL, &tp, SysBase);

#if !defined(__mc68000)
    AROS_LIBFUNC_EXIT
#endif
} /* ObtainSemaphoreShared */
