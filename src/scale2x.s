	.assume	adl=1

	.section	.text._blit_view_2x,"ax",@progbits
	.global	_blit_view_2x
	.extern	_view_sprite
	.extern	_gfx_Wait

; Scale the 128x96 RAM view to 256x192 at (32,0) in the current GraphX buffer.
_blit_view_2x:
	call	_gfx_Wait

	ld	iy, (_view_sprite)
	lea	hl, iy + 2			; src = view_sprite->data

	ld	iy, 0xE30014
	ld	de, (iy)			; dest = current lcd buffer
	ld	bc, 32
	ex	de, hl
	add	hl, bc				; dest += OFFSET_X
	ex	de, hl				; de = dest, hl = src

	ld	b, 96				; VIEW_HEIGHT
.row:
	push	bc
	push	de				; dest row
	ld	b, 32				; 128 / 4 pixels
.col:
	ld	a, (hl)
	inc	hl
	ld	(de), a
	inc	de
	ld	(de), a
	inc	de
	ld	a, (hl)
	inc	hl
	ld	(de), a
	inc	de
	ld	(de), a
	inc	de
	ld	a, (hl)
	inc	hl
	ld	(de), a
	inc	de
	ld	(de), a
	inc	de
	ld	a, (hl)
	inc	hl
	ld	(de), a
	inc	de
	ld	(de), a
	inc	de
	djnz	.col

	pop	de				; dest row
	push	hl				; src next row
	push	de
	ld	hl, 320
	add	hl, de				; dest + LCD width
	ex	de, hl				; de = next lcd row, hl = dest row
	ld	bc, 256
	ldir					; duplicate the doubled row
	pop	de
	ld	hl, 640
	add	hl, de
	ex	de, hl				; dest += 2 lcd rows
	pop	hl				; src
	pop	bc
	djnz	.row
	ret
