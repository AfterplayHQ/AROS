
#ifndef _AMIGABLITTER_H
#define _AMIGABLITTER_H

#define USE_BLITTER 1

BOOL blit_fillrect(struct amigavideo_staticdata*, struct BitMap* ,WORD,WORD,WORD,WORD,HIDDT_Pixel,HIDDT_DrawMode,UBYTE);
BOOL blit_copybox(struct amigavideo_staticdata*, struct BitMap*, struct BitMap*, WORD, WORD, UWORD, UWORD, WORD, WORD, HIDDT_DrawMode, UBYTE);
/* amigavideo_blitfast.S: blit_copybox()'s common case; -1 = not handled */
LONG blit_copybox_fast(struct BitMap *src, struct BitMap *dst, LONG srcx, LONG srcy,
    LONG w, LONG h, LONG dstx, LONG dsty, ULONG minterm, ULONG mask, struct GfxBase *GfxBase);
BOOL blit_copybox_mask(struct amigavideo_staticdata*, struct BitMap*, struct BitMap*, WORD, WORD, UWORD, UWORD, WORD, WORD, HIDDT_DrawMode, APTR);
BOOL blit_puttemplate(struct amigavideo_staticdata*, struct BitMap*, struct pHidd_BitMap_PutTemplate*);
BOOL blit_putpattern(struct amigavideo_staticdata*, struct BitMap*, struct pHidd_BitMap_PutPattern*);

#endif
