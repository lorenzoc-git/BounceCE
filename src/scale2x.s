	.assume	adl=1

BUFFER_WIDTH = 204
VIEW_WIDTH = 160
LCD_WIDTH = 320

	.section	.bss._blit_state,"aw",@nobits
blit_src:
	.ds	3
blit_left:
	.ds	3
blit_entry1:
	.ds	3
blit_entry2:
	.ds	3

	.section	.text._blit_view_2x,"ax",@progbits
	.global	_blit_view_2x
	.extern	_gfx_Wait

; void blit_view_2x(const uint8_t *src, unsigned left, uint8_t rows, uint8_t *dst)
; src is the first row of the BUFFER_WIDTH-wide ring cache. Each row shows
; VIEW_WIDTH pixels from column left, wrapping at BUFFER_WIDTH. The pixels are
; doubled into one LCD row, and that row is then copied to the one below.
_blit_view_2x:
	call	_gfx_Wait

	ld	iy, 0
	add	iy, sp
	ld	hl, (iy + 3)
	ld	(blit_src), hl
	ld	hl, (iy + 6)
	ld	(blit_left), hl

	; Pixels past the wrap: skip = max(0, left + VIEW_WIDTH - BUFFER_WIDTH).
	ld	de, BUFFER_WIDTH - VIEW_WIDTH
	or	a, a
	sbc	hl, de
	jr	nc, .skip_ok
	or	a, a
	sbc	hl, hl
.skip_ok:
	add	hl, hl
	push	hl
	pop	de
	add	hl, hl
	add	hl, de				; skip * 6 bytes of unrolled code
	push	hl
	ld	de, expand
	add	hl, de
	ld	(blit_entry1), hl		; first run: VIEW_WIDTH - skip pixels
	pop	de
	ld	hl, expand_end
	or	a, a
	sbc	hl, de
	ld	(blit_entry2), hl		; second run: skip pixels from column 0

	ld	b, (iy + 9)
	ld	de, (iy + 12)
.row:
	push	bc
	push	de

	ld	hl, (blit_src)
	ld	bc, (blit_left)
	add	hl, bc
	ld	iy, (blit_entry1)
	call	.jp_iy
	ld	hl, (blit_src)
	ld	iy, (blit_entry2)
	call	.jp_iy

	pop	hl
	ld	bc, LCD_WIDTH
	ldir

	ld	hl, (blit_src)
	ld	bc, BUFFER_WIDTH
	add	hl, bc
	ld	(blit_src), hl
	pop	bc
	djnz	.row
	ret

.jp_iy:
	jp	(iy)

expand:
	.rept	VIEW_WIDTH
	ld	a, (hl)
	inc	hl
	ld	(de), a
	inc	de
	ld	(de), a
	inc	de
	.endr
expand_end:
	ret
