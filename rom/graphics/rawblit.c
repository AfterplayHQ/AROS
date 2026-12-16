/* Copyright (C) 2026, The AROS Development Team. All rights reserved. */

#include "graphics_intern.h"

BOOL internal_TryRawBlit(struct gfxdisplay_data *driver,
    struct BitMap *src, struct BitMap *dst, WORD sx, WORD sy, WORD dx, WORD dy,
    WORD width, WORD height, ULONG minterm, UBYTE mask, struct GfxBase *GfxBase)
{
    return FALSE;
}

LONG internal_PlanarBlit(struct BitMap *src, struct BitMap *dst,
    LONG sx, LONG sy, LONG width, LONG height, LONG dx, LONG dy,
    ULONG minterm, ULONG mask, struct GfxBase *GfxBase)
{
    return -1;
}

ULONG internal_TextTemplate(UBYTE *raster, ULONG bpr, CONST_STRPTR text,
    ULONG len, struct TextFont *tf, WORD *px, ULONG rows, LONG txspacing)
{
    return 0;
}
