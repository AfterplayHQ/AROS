/*
    Copyright (C) 2026, The AROS Development Team. All rights reserved.

    Desc: blit_copybox()'s common case in 68000 code.

    LONG BLITFAST_NAME(struct BitMap *src, struct BitMap *dst,
                           LONG srcx, LONG srcy, LONG w, LONG h,
                           LONG dstx, LONG dsty, ULONG minterm, ULONG mask,
                           struct GfxBase *GfxBase)

    Copies a rectangle between two different plain planar BitMaps with the
    blitter, exactly as blit_copybox() does for them, and returns the number
    of planes written (selected by the mask, not NULL or -1). Returns
    -1, having touched nothing, when the blit is not the common case:
    the same BitMap on both sides (overlap), depths that differ or are 0,
    a plane outside the first 2 MB (blit_copybox() asks TypeOfMem()), a
    negative coordinate, a BytesPerRow of 32K or more, more than 64 words or
    1024 rows (BLTSIZE), or a blit wider than a destination row (done row
    by row). The caller then takes its C path.

    w and h are at least 1; minterm is the BLTCON0 minterm byte (the draw
    mode's, with /AC). Games draw with hundreds of small blits a frame (for
    example 1-pixel columns of a 3D view), where the C version's setup cost
    more than the blits.

    graphics.library includes this file for BltBitMap() of plain BitMaps
    (arch/m68k-amiga/graphics/planarblit.S), the driver for its own blits.
*/

#ifndef BLITFAST_NAME
#define BLITFAST_NAME blit_copybox_fast
#endif

        .text
        .balign 4
        .globl  BLITFAST_NAME

        /* arguments after the saved d2-d7/a2-a6 and the return address */
        .set    ARG, 4 + 11 * 4
        .set    A_SRC, ARG + 0
        .set    A_DST, ARG + 4
        .set    A_SRCX, ARG + 8 + 2
        .set    A_SRCY, ARG + 12 + 2
        .set    A_W, ARG + 16 + 2
        .set    A_H, ARG + 20 + 2
        .set    A_DSTX, ARG + 24 + 2
        .set    A_DSTY, ARG + 28 + 2
        .set    A_MINTERM, ARG + 32 + 3
        .set    A_MASK, ARG + 36 + 3
        .set    A_GFX, ARG + 40

        .set    LVOOwnBlitter, -456
        .set    LVODisownBlitter, -462

        .set    BLTCON0, 0x40
        .set    BLTCON1, 0x42
        .set    BLTAFWM, 0x44
        .set    BLTALWM, 0x46
        .set    BLTCPT, 0x48
        .set    BLTBPT, 0x4c
        .set    BLTDPT, 0x54
        .set    BLTSIZE, 0x58
        .set    BLTCMOD, 0x60
        .set    BLTBMOD, 0x62
        .set    BLTDMOD, 0x66
        .set    BLTBDAT, 0x72
        .set    BLTADAT, 0x74

        /* Wait until the blitter is done. The first read is a dummy: an
           old Agnus may report BBUSY late right after a blit starts. */
        .macro  WAITBLIT
        tst.b   0xdff002
1:      btst    #6,0xdff002
        bne.s   1b
        .endm

BLITFAST_NAME:
        movem.l %d2-%d7/%a2-%a6,-(%sp)
        move.l  A_SRC(%sp),%a0
        move.l  A_DST(%sp),%a1
        cmpa.l  %a0,%a1
        beq     fail

        /* same depth, 1..8 */
        moveq   #0,%d0
        move.b  5(%a0),%d0
        cmp.b   5(%a1),%d0
        bne     fail
        subq.w  #1,%d0
        bmi     fail
        cmp.w   #7,%d0
        bhi     fail

        /* every plane in the first 2 MB, or NULL or -1 (-1 wraps to 0) */
        move.w  %d0,%d1
        lea     8(%a0),%a2
        lea     8(%a1),%a3
        move.l  #0x200000,%d3
1:      move.l  (%a2)+,%d2
        addq.l  #1,%d2
        cmp.l   %d3,%d2
        bhi     fail
        move.l  (%a3)+,%d2
        addq.l  #1,%d2
        cmp.l   %d3,%d2
        bhi     fail
        dbf     %d1,1b

        /* coordinates, all >= 0; d4 srcx, d5 srcy, d6 dstx, d7 dsty */
        moveq   #0,%d4
        move.w  A_SRCX(%sp),%d4
        bmi     fail
        moveq   #0,%d5
        move.w  A_SRCY(%sp),%d5
        bmi     fail
        moveq   #0,%d6
        move.w  A_DSTX(%sp),%d6
        bmi     fail
        moveq   #0,%d7
        move.w  A_DSTY(%sp),%d7
        bmi     fail

        /* both rows fit a WORD modulo */
        move.w  (%a0),%d0
        bmi     fail
        move.w  (%a1),%d1
        bmi     fail

        /* a2 = srcoffset = srcy * BytesPerRow + (srcx / 16) * 2 */
        mulu.w  %d0,%d5
        move.w  %d4,%d2
        lsr.w   #4,%d2
        add.w   %d2,%d2
        ext.l   %d2
        add.l   %d2,%d5
        move.l  %d5,%a2
        /* a3 = dstoffset */
        mulu.w  %d1,%d7
        move.w  %d6,%d2
        lsr.w   #4,%d2
        add.w   %d2,%d2
        ext.l   %d2
        add.l   %d2,%d7
        move.l  %d7,%a3

        /* d5 = srcx2, d7 = dstx2 (x + w - 1) */
        moveq   #0,%d2
        move.w  A_W(%sp),%d2
        subq.l  #1,%d2
        move.l  %d4,%d5
        add.l   %d2,%d5
        move.l  %d6,%d7
        add.l   %d2,%d7

        /* d2 = srcwidth, d3 = dstwidth (words) */
        move.l  %d5,%d2
        lsr.l   #4,%d2
        move.l  %d4,%d0
        lsr.l   #4,%d0
        sub.l   %d0,%d2
        addq.l  #1,%d2
        move.l  %d7,%d3
        lsr.l   #4,%d3
        move.l  %d6,%d0
        lsr.l   #4,%d0
        sub.l   %d0,%d3
        addq.l  #1,%d3

        moveq   #15,%d0
        and.w   %d0,%d4
        and.w   %d0,%d5
        and.w   %d0,%d6
        and.w   %d0,%d7

        /* d1 = shift << 12, shift = |(dstx & 15) - (srcx & 15)|;
           a4 = BLTCON1's direction bit: descending if the shift is left */
        sub.l   %a4,%a4
        move.w  %d6,%d1
        sub.w   %d4,%d1
        bge.s   1f
        neg.w   %d1
        addq.w  #2,%a4
1:      ror.w   #4,%d1

        /* the wider side gives the width and the edge masks; d0 = shifta */
        moveq   #0,%d0
        cmp.l   %d2,%d3
        bge.s   1f
        move.l  %d2,%d3
        move.w  %d1,%d0
        move.w  %d4,%d6
        move.w  %d5,%d7
1:      /* d3 width, d6/d7 first/last bit. Checks: width <= 64 words,
           h <= 1024, not wider than a destination row if h > 1. */
        moveq   #64,%d2
        cmp.l   %d2,%d3
        bhi     fail
        moveq   #0,%d5
        move.w  A_H(%sp),%d5
        cmp.w   #1024,%d5
        bhi     fail
        move.w  %d3,%d2
        add.w   %d2,%d2                 /* d2 = width * 2 */
        cmp.w   #1,%d5
        beq.s   1f
        cmp.w   (%a1),%d2
        bhi     fail
1:
        /* nothing fails from here on */
        /* d4 = BLTCON0 = USEB|USEC|USED | minterm | shifta */
        move.w  %d0,%d4
        or.w    #0x0700,%d4
        or.b    A_MINTERM(%sp),%d4
        /* d1 = BLTCON1 with the B shift */
        move.w  %a4,%d0
        or.w    %d0,%d1

        /* d6 = afwm, d7 = alwm */
        moveq   #-1,%d0
        lsr.w   %d6,%d0
        move.w  %d0,%d6
        moveq   #15,%d0
        sub.w   %d7,%d0
        moveq   #-1,%d7
        lsl.w   %d0,%d7

        /* descending: swap the masks, start at the last word of the last row */
        cmp.w   #0,%a4
        beq.s   1f
        exg     %d6,%d7
        moveq   #-2,%d0
        add.w   %d2,%d0                 /* (width - 1) * 2 */
        ext.l   %d0
        add.l   %d0,%a2
        add.l   %d0,%a3
        move.w  %d5,%d0
        subq.w  #1,%d0
        mulu.w  (%a0),%d0
        add.l   %d0,%a2
        move.w  %d5,%d0
        subq.w  #1,%d0
        mulu.w  (%a1),%d0
        add.l   %d0,%a3
1:
        /* d5 = BLTSIZE (64 words and 1024 rows encode as 0) */
        lsl.w   #6,%d5
        moveq   #63,%d0
        and.w   %d3,%d0
        or.w    %d0,%d5
        /* d0 = srcmod, d3 = dstmod */
        move.w  (%a0),%d0
        sub.w   %d2,%d0
        move.w  (%a1),%d3
        sub.w   %d2,%d3

        movem.l %d0/%d3/%d6/%d7,-(%sp)
        move.l  %d1,%d3
        move.l  %a4,%d2
        move.l  A_GFX+16(%sp),%a6
        jsr     LVOOwnBlitter(%a6)
        lea     0xdff000,%a4
        WAITBLIT
        movem.l (%sp)+,%d0/%d1/%d6/%d7
        move.w  %d6,BLTAFWM(%a4)
        move.w  %d7,BLTALWM(%a4)
        move.w  %d0,BLTBMOD(%a4)
        move.w  %d1,BLTCMOD(%a4)
        move.w  %d1,BLTDMOD(%a4)
        move.w  #0xffff,BLTADAT(%a4)

        /*
         * d2 BLTCON1 (direction only), d3 BLTCON1 with the B shift,
         * d4 BLTCON0, d5 BLTSIZE, a2 srcoffset, a3 dstoffset,
         * d6 the write mask, d7 the plane counter.
         */
        move.l  A_SRC(%sp),%a0
        move.l  A_DST(%sp),%a1
        moveq   #0,%d7
        move.b  5(%a1),%d7
        subq.w  #1,%d7
        move.b  A_MASK(%sp),%d6
        lea     8(%a0),%a0
        lea     8(%a1),%a1
nextpl: move.l  (%a0)+,%d0              /* source plane */
        move.l  (%a1)+,%d1              /* destination plane */
        lsr.b   #1,%d6
        bcc.s   skip
        move.l  %d1,%a5
        addq.l  #1,%d1
        lsr.l   #1,%d1
        beq.s   skip                    /* NULL or -1: a constant */
        add.l   %a3,%a5
        WAITBLIT
        move.l  %d0,%d1
        addq.l  #1,%d1
        lsr.l   #1,%d1
        beq.s   1f
        add.l   %a2,%d0
        move.w  %d3,BLTCON1(%a4)
        move.l  %d0,BLTBPT(%a4)
        move.w  %d4,BLTCON0(%a4)
        bra.s   2f
1:      /* NULL or -1 source: B off, BLTBDAT 0 or $FFFF, no shift */
        move.w  %d2,BLTCON1(%a4)
        move.w  %d0,BLTBDAT(%a4)
        move.w  %d4,%d1
        and.w   #0xfbff,%d1
        move.w  %d1,BLTCON0(%a4)
2:      move.l  %a5,BLTCPT(%a4)
        move.l  %a5,BLTDPT(%a4)
        move.w  %d5,BLTSIZE(%a4)
        add.l   #0x10000,%d7            /* count it */
skip:   dbf     %d7,nextpl

        WAITBLIT
        jsr     LVODisownBlitter(%a6)
        clr.w   %d7
        swap    %d7
        move.l  %d7,%d0
        movem.l (%sp)+,%d2-%d7/%a2-%a6
        rts

fail:   moveq   #-1,%d0
        movem.l (%sp)+,%d2-%d7/%a2-%a6
        rts
