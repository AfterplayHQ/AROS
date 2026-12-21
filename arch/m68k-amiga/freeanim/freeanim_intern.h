/*
 * Copyright (C) 2013, The AROS Development Team
 * All right reserved.
 *
 * Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
 */

#ifndef FREEANIM_H
#define FREEANIM_H

#include <exec/libraries.h>
#include <dos/bptr.h>

struct AllocMemStub;

struct FreeAnimBase {
    struct Library  fa_Library;
    BPTR    fa_SegList;
    struct AllocMemStub *fa_Stub;   /* AllocMem() as the CD32 starts up */
    APTR    fa_AnimMem;             /* free once the program has started */
};

#endif /* FREEANIM_H */
