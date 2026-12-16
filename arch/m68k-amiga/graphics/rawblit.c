/* Copyright (C) 2026, The AROS Development Team. All rights reserved. */

#include <proto/oop.h>
#include "graphics_intern.h"
#include "gfxfuncsupport.h"
#include "amigagfx_intern.h"
#include <hidd/amigavideo.h>

/*
 * The interface ID lookup hashes and compares the ID string. BltBitMap() of
 * plain planar BitMaps comes here on every call (a game drawing 1-pixel
 * columns makes hundreds per frame), so keep the result once it is known.
 */
OOP_MethodID gfx_AmigaGfxBase(struct GfxBase *GfxBase)
{
    OOP_MethodID mid = PrivGBase(GfxBase)->HiddAmigaGfxBase;

    if (!mid)
    {
        mid = OOP_GetMethodID(IID_Hidd_AmigaGfx, 0);
        if (mid != (OOP_MethodID)-1)
            PrivGBase(GfxBase)->HiddAmigaGfxBase = mid;
    }
    return mid;
}

BOOL internal_TryRawBlit(struct gfxdisplay_data *driver,
    struct BitMap *src, struct BitMap *dst, WORD sx, WORD sy, WORD dx, WORD dy,
    WORD width, WORD height, ULONG minterm, UBYTE mask, struct GfxBase *GfxBase)
{
    struct GfxBase_intern *priv = PrivGBase(GfxBase);
    OOP_Object *obj = driver->display_gfxhidd;
    struct pHidd_AmigaGfx_CopyBitMap msg;

    if ((driver->display_flags & (DF_ExternalPlanar | DF_SoftCursor)) != DF_ExternalPlanar ||
        !src->Depth || src->Depth > 8 || src->Depth != dst->Depth)
        return FALSE;

    /* Every plain BitMap blit comes here: call the method function itself,
       found once per driver object, instead of dispatching each time. */
    if (priv->RawBlitObj != obj)
    {
        OOP_MethodID mid = gfx_AmigaGfxBase(GfxBase);
        OOP_Class *cl;
        OOP_MethodFunc func;

        if (mid == (OOP_MethodID)-1)
            return FALSE;
        func = (OOP_MethodFunc)OOP_GetMethod(obj, mid + moHidd_AmigaGfx_CopyBitMap, &cl);
        if (!func)
            return FALSE;
        priv->RawBlitClass = cl;
        priv->RawBlitFunc = func;
        priv->RawBlitObj = obj;
    }

    msg.mID    = priv->HiddAmigaGfxBase + moHidd_AmigaGfx_CopyBitMap;
    msg.src    = src;
    msg.dest   = dst;
    msg.sx     = sx;
    msg.sy     = sy;
    msg.dx     = dx;
    msg.dy     = dy;
    msg.width  = width;
    msg.height = height;
    msg.mode   = MINTERM_TO_GCDRMD(minterm);
    msg.mask   = mask;
    return (BOOL)priv->RawBlitFunc(priv->RawBlitClass, obj, (OOP_Msg)&msg);
}
