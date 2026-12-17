/*
    Copyright (C) 1995-2015, The AROS Development Team. All rights reserved.

    Desc: Lock a semaphore.
*/

#include <exec/semaphores.h>
#include <aros/atomic.h>

#include "exec_intern.h"
#include "exec_util.h"
#include "semaphores.h"

/*****************************************************************************/
#undef  Exec
#ifdef UseExecstubs
#    define Exec _Exec
#endif

/*    NAME */
        #include <proto/exec.h>

#if defined(__mc68000)
/*
 * On m68k, ObtainSemaphore() is arch/m68k-all/exec/semaphore_fast.S: it takes the
 * common cases itself and calls this for the rest.
 */
void Exec_ObtainSemaphoreSlow(struct SignalSemaphore *sigSem, struct ExecBase *SysBase)
#else
        AROS_LH1(void, ObtainSemaphore,

/*    SYNOPSIS */
        AROS_LHA(struct SignalSemaphore *, sigSem, A0),

/*    LOCATION */
        struct ExecBase *, SysBase, 94, Exec)
#endif

/*    FUNCTION
        Obtain an exclusive lock on a semaphore. If the semaphore is already
        in use by another task this function will wait until the semaphore
        becomes free.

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
#undef  Exec

#if !defined(__mc68000)
    AROS_LIBFUNC_INIT
#endif

    struct TraceLocation tp = CURRENT_LOCATION("ObtainSemaphore");
    struct Task *ThisTask = GET_THIS_TASK;

    InternalObtainSemaphore(sigSem, ThisTask, &tp, SysBase);

#if !defined(__mc68000)
    AROS_LIBFUNC_EXIT
#endif
} /* ObtainSemaphore */
