/*
    Copyright (C) 2026, The AROS Development Team. All rights reserved.

    Desc: Text()'s template for glyphs up to 8 pixels wide, in 68000 code.

    ULONG internal_TextTemplate(UBYTE *raster, ULONG bpr, CONST_STRPTR text,
                                ULONG len, struct TextFont *tf, WORD *px,
                                ULONG rows, LONG txspacing)

    ORs the glyphs of text into the cleared single-plane raster (bpr bytes a
    row, rows rows), exactly as BltTemplateBasedText()'s C loop does for a
    glyph up to 8 pixels wide without bold or italic: the glyph's kerning
    is added to the pen (*px), its rows are ORed in at the pen, and the pen
    advances by its space (or tf_XSize) and txspacing. Returns the number
    of characters done, with *px updated. It stops, leaving that character
    and *px as they were, at a glyph wider than 8 pixels or one whose pen
    (after kerning) is negative: the caller does that one in C.

    Each glyph takes one of nine row loops: one or two source bytes (a word
    read when it is aligned), one or two raster bytes (a word when even).
    The glyph's bits are masked in the source and rotated into place, which
    is the C version's shift / mask / shift: the masked bits never wrap.
*/

        .text
        .balign 4
        .globl  internal_TextTemplate

        /* arguments after the saved d2-d7/a2-a6 and the return address */
        .set    ARG, 4 + 11 * 4
        .set    A_RASTER, ARG + 0
        .set    A_BPR, ARG + 4
        .set    A_TEXT, ARG + 8
        .set    A_LEN, ARG + 12
        .set    A_TF, ARG + 16
        .set    A_PX, ARG + 20
        .set    A_ROWS, ARG + 24
        .set    A_SPACING, ARG + 28 + 2

        /* struct TextFont */
        .set    tf_XSize, 24
        .set    tf_LoChar, 32
        .set    tf_HiChar, 33
        .set    tf_CharData, 34
        .set    tf_Modulo, 38
        .set    tf_CharLoc, 40
        .set    tf_CharSpace, 44
        .set    tf_CharKern, 48

        /* d1 = modulo, d2 = raster bytes per row, d5 = rows - 1 */
        .macro  LOADK
        moveq   #0,%d1
        move.w  tf_Modulo(%a3),%d1
        move.l  A_BPR(%sp),%d2
        move.l  A_ROWS(%sp),%d5
        subq.w  #1,%d5
        .endm

        /* A row loop: a0 = source, a1 = raster, d3 = mask, d4 = rotation.
           ld: how a source row gets into d0; st: how d0 is ORed in. */
        .macro  ROWS ld, st
        LOADK
1:      \ld
        and.w   %d3,%d0
        rol.w   %d4,%d0
        \st
        adda.l  %d1,%a0
        adda.l  %d2,%a1
        dbf     %d5,1b
        bra     .Ladvance
        .endm

        .macro  LDBYTE
        move.b  (%a0),%d0
        .endm
        .macro  LDWORD
        move.w  (%a0),%d0
        .endm
        .macro  LDPAIR
        move.b  (%a0),%d0
        lsl.w   #8,%d0
        move.b  1(%a0),%d0
        .endm
        .macro  STBYTE
        or.b    %d0,(%a1)
        .endm
        .macro  STWORD
        or.w    %d0,(%a1)
        .endm
        .macro  STPAIR
        or.b    %d0,1(%a1)
        lsr.w   #8,%d0
        or.b    %d0,(%a1)
        .endm

internal_TextTemplate:
        movem.l %d2-%d7/%a2-%a6,-(%sp)
        move.l  A_TEXT(%sp),%a2
        move.l  A_LEN(%sp),%d7
        beq     .Lstop
        move.l  A_TF(%sp),%a3
        move.l  tf_CharLoc(%a3),%a5
        move.l  A_PX(%sp),%a0
        move.w  (%a0),%d6
        move.l  A_RASTER(%sp),%a6

.Lchar:
        /* idx: the character's, or the default glyph's */
        moveq   #0,%d0
        move.b  (%a2),%d0
        cmp.b   tf_LoChar(%a3),%d0
        bcs.s   .Ldef
        cmp.b   tf_HiChar(%a3),%d0
        bhi.s   .Ldef
        sub.b   tf_LoChar(%a3),%d0
        bra.s   .Lidx
.Ldef:  moveq   #0,%d0
        move.b  tf_HiChar(%a3),%d0
        moveq   #0,%d1
        move.b  tf_LoChar(%a3),%d1
        sub.w   %d1,%d0
        addq.w  #1,%d0
.Lidx:  move.w  %d0,%a4
        add.w   %d0,%d0
        add.w   %d0,%d0
        move.l  0(%a5,%d0.w),%d1        /* charloc: position, width */
        cmp.w   #8,%d1
        bhi     .Lstop
        move.w  %d6,%d2                 /* wx: the pen after kerning */
        move.l  tf_CharKern(%a3),%d0
        beq.s   1f
        move.l  %d0,%a0
        move.w  %a4,%d0
        add.w   %d0,%d0
        add.w   0(%a0,%d0.w),%d2
1:      tst.w   %d2
        bmi     .Lstop
        move.w  %d2,%d6
        tst.w   %d1
        beq     .Ladvance               /* an empty glyph draws nothing */

        /* a0 = the glyph's first source byte, d3 = s = its bit in it */
        move.l  %d1,%d0
        swap    %d0
        moveq   #7,%d3
        and.w   %d0,%d3
        lsr.w   #3,%d0
        moveq   #0,%d5
        move.w  %d0,%d5
        move.l  tf_CharData(%a3),%a0
        adda.l  %d5,%a0
        /* a1 = the raster byte at the pen, d4 = d = the pen's bit in it */
        moveq   #7,%d4
        and.w   %d2,%d4
        moveq   #0,%d5
        move.w  %d2,%d5
        lsr.w   #3,%d5
        lea     0(%a6,%d5.l),%a1
        /* d0 = the glyph's bits in a source word, d5 = s + w,
           d1 = d + w, d3 = s - d */
        move.w  %d3,%d5
        add.w   %d1,%d5
        move.w  #0xff00,%d0
        moveq   #8,%d2
        sub.w   %d1,%d2
        lsl.w   %d2,%d0
        lsr.w   %d3,%d0
        add.w   %d4,%d1
        sub.w   %d4,%d3
        cmp.w   #8,%d5
        bhi     .Ltwosrc

        /* one source byte (in the low byte of d0) */
        lsr.w   #8,%d0
        cmp.w   #8,%d1
        bhi.s   .Lc

        /* and one raster byte: rotation (s - d) & 7 in a byte */
        moveq   #7,%d4
        and.w   %d3,%d4
        move.w  %d0,%d3
        LOADK
1:      move.b  (%a0),%d0
        and.b   %d3,%d0
        rol.b   %d4,%d0
        or.b    %d0,(%a1)
        adda.l  %d1,%a0
        adda.l  %d2,%a1
        dbf     %d5,1b
        bra     .Ladvance

        /* and two raster bytes: rotation (8 + s - d) & 15 */
.Lc:    moveq   #8,%d4
        add.w   %d3,%d4
        and.w   #15,%d4
        move.w  %d0,%d3
        move.w  %a1,%d0
        btst    #0,%d0
        bne.s   .Lc2
        ROWS    LDBYTE, STWORD
.Lc2:   ROWS    LDBYTE, STPAIR

.Ltwosrc:
        /* two source bytes; d2 = 1 if they are not a word */
        move.w  %a0,%d2
        or.w    tf_Modulo(%a3),%d2
        and.w   #1,%d2
        cmp.w   #8,%d1
        bhi.s   .Ld

        /* and one raster byte: rotation (s - d + 8) & 15 puts the bits in
           the low byte */
        moveq   #8,%d4
        add.w   %d3,%d4
        and.w   #15,%d4
        move.w  %d0,%d3
        tst.w   %d2
        bne.s   .Lb2
        ROWS    LDWORD, STBYTE
.Lb2:   ROWS    LDPAIR, STBYTE

        /* and two raster bytes: rotation (s - d) & 15 */
.Ld:    moveq   #15,%d4
        and.w   %d3,%d4
        move.w  %d0,%d3
        move.w  %a1,%d0
        btst    #0,%d0
        bne.s   .Ld1
        tst.w   %d2
        bne.s   .Ld2
        ROWS    LDWORD, STWORD
.Ld2:   ROWS    LDPAIR, STWORD
.Ld1:   tst.w   %d2
        bne.s   .Ld3
        ROWS    LDWORD, STPAIR
.Ld3:   ROWS    LDPAIR, STPAIR

.Ladvance:
        move.l  tf_CharSpace(%a3),%d0
        beq.s   1f
        move.l  %d0,%a0
        move.w  %a4,%d0
        add.w   %d0,%d0
        add.w   0(%a0,%d0.w),%d6
        bra.s   2f
1:      add.w   tf_XSize(%a3),%d6
2:      add.w   A_SPACING(%sp),%d6
        addq.l  #1,%a2
        subq.l  #1,%d7
        bne     .Lchar

.Lstop:
        move.l  A_PX(%sp),%a0
        move.w  %d6,(%a0)
        move.l  A_LEN(%sp),%d0
        sub.l   %d7,%d0
        movem.l (%sp)+,%d2-%d7/%a2-%a6
        rts
