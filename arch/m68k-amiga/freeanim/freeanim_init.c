/*
    Copyright (C) 2026, The AROS Development Team. All rights reserved.

    Desc: Memory placement while the CD32 starts up.

    On a CD32 all memory is chip RAM. While the original start-up animation
    runs, AllocMem() works as if MEMF_REVERSE was always given (seen from
    outside, on Kickstart 40.60): what the system allocates for good goes to
    the top of the memory, and the program on the CD finds the rest in one
    block. Games rely on that; they take the largest block for themselves.

    It ends when the program opens freeanim.library.

    The memory of the animation itself (about 60 KB near the top, in two
    pieces) is free from then on. What the program opens next, such as
    libraries from the CD, goes there, and not below its first screens.

    There is no animation here, but the memory is laid out the same way.
*/

#include <aros/debug.h>
#include <aros/libcall.h>
#include <aros/symbolsets.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <proto/exec.h>

#include LC_LIBDEFS_FILE

#define AKIKO_ID_ADDR       (*(volatile UWORD *)0x00b80002)
#define AKIKO_ID_MAGIC      0xcafe

#define LVOAllocMem         33

/* In place of the animation's memory. Not enough for a 320x256 screen with
   five bitplanes (51200 bytes): that would take the place of what stays. */
#define ANIM_MEM_SIZE       (48 * 1024)

/* A ROM module cannot have a variable for the old vector: the few
   instructions that need it are made in RAM. */
struct AllocMemStub
{
    UWORD ori;                  /* or.l  #MEMF_REVERSE,d1 */
    ULONG flags;
    UWORD jmp;                  /* jmp   old vector */
    APTR  old;
} __attribute__((packed));

static int FreeAnim_Init(struct FreeAnimBase *FreeAnimBase)
{
    struct AllocMemStub *stub;

    FreeAnimBase->fa_Stub = NULL;
    FreeAnimBase->fa_AnimMem = NULL;

    if (AKIKO_ID_ADDR != AKIKO_ID_MAGIC)
        return TRUE;

    stub = AllocMem(sizeof(*stub), MEMF_PUBLIC | MEMF_REVERSE);
    if (stub == NULL)
        return TRUE;

    FreeAnimBase->fa_AnimMem = AllocMem(ANIM_MEM_SIZE,
        MEMF_PUBLIC | MEMF_REVERSE);

    stub->ori = 0x0081;
    stub->flags = MEMF_REVERSE;
    stub->jmp = 0x4ef9;

    Forbid();
    stub->old = SetFunction(&SysBase->LibNode, -LVOAllocMem * LIB_VECTSIZE,
        stub);
    CacheClearU();
    FreeAnimBase->fa_Stub = stub;
    Permit();

    return TRUE;
}

/* Called again at every later open, and then has nothing left to do. */
static int FreeAnim_End(struct FreeAnimBase *FreeAnimBase)
{
    struct AllocMemStub *stub;
    APTR current;

    Forbid();
    stub = FreeAnimBase->fa_Stub;
    if (stub != NULL)
    {
        FreeAnimBase->fa_Stub = NULL;

        current = SetFunction(&SysBase->LibNode, -LVOAllocMem * LIB_VECTSIZE,
            stub->old);
        if (current != (APTR)stub)
        {
            /* Patched by someone else since: leave that in place. */
            SetFunction(&SysBase->LibNode, -LVOAllocMem * LIB_VECTSIZE,
                current);
        }

        /* The stub is not freed, as a task may be in it, or the other patch
           may call it. It no longer changes anything. */
        stub->flags = 0;
        CacheClearU();
    }
    if (FreeAnimBase->fa_AnimMem != NULL)
    {
        FreeMem(FreeAnimBase->fa_AnimMem, ANIM_MEM_SIZE);
        FreeAnimBase->fa_AnimMem = NULL;
    }
    Permit();

    return TRUE;
}

ADD2INITLIB(FreeAnim_Init, 0)
ADD2OPENLIB(FreeAnim_End, 0)
ADD2EXPUNGELIB(FreeAnim_End, 0)
