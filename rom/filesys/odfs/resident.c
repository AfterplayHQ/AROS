/*
 * Copyright (C) 2026, The AROS Development Team. All rights reserved.
 *
 * Licensed under the AROS PUBLIC LICENSE (APL) Version 1.1
 *
 * Handler entry of the resident ODFileSystem. The standalone entry
 * (source/platform/amiga/aros/start.c) keeps its own SysBase, which a ROM
 * module cannot: a Kickstart ROM has no room for writable data. Use the
 * system's SysBase, like every other module.
 */

#include "handler.h"

LONG odfs_aros_handler(struct ExecBase *sysbase);

LONG odfs_aros_handler(struct ExecBase *sysbase)
{
    (void)sysbase;
    handler_main();
    return RETURN_OK;
}
