;=========================================================================
; at286.inc - what an IBM PC/AT's BIOS does that an 8088 board's does not,
;	for Oriel's 286 (86Box board oriel286, MACHINE_ORIEL286):
;	- going on after the processor was reset to leave protected mode
;	  (CMOS shutdown byte 0Fh: 05h, 09h, 0Ah, 0Bh, 0Ch), only when the
;	  keyboard controller's system flag says it was not a power on
;	- the second DMA controller (channels 4 - 7)
;	- INT 15h functions 86h (wait), 87h (move a block of extended memory)
;	  and 88h (extended memory size)
;	- extended memory in the POST summary, A20 off, IRQ13 for an 80287
;-------------------------------------------------------------------------
;
; Added to Sergey Kiselev's 8088 BIOS for Oriel DOS, 2026.
;
; This program is free software: you can redistribute it and/or modify
; it under the terms of the GNU General Public License as published by
; the Free Software Foundation, either version 3 of the License, or
; (at your option) any later version.
;
; This program is distributed in the hope that it will be useful,
; but WITHOUT ANY WARRANTY; without even the implied warranty of
; MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
; GNU General Public License for more details.
;
; You should have received a copy of the GNU General Public License
; along with this program.  If not, see <http://www.gnu.org/licenses/>.
;
;=========================================================================

cmos_shutdown	equ	0Fh	; why the processor was reset
cmos_ext_lo	equ	30h	; extended memory in KiB - low byte
cmos_ext_hi	equ	31h	; extended memory in KiB - high byte
reset_vector	equ	67h	; dword in the BIOS data area: where to go
				; (or SP and SS) after a reset

dmac2_command	equ	0D0h	; second DMA controller: command register
dmac2_mask	equ	0D4h	; single channel mask register
dmac2_mode	equ	0D6h	; mode register
dmac2_clear	equ	0DAh	; master clear

a20_on		equ	0DFh	; KBC output port: A20 on, no reset
a20_off		equ	0DDh	; KBC output port: A20 off, no reset
kbc_stat_sys	equ	04h	; KBC status: system flag, set by the BIOS,
				; clear after a power on
move_faulted	equ	0E9h	; shutdown byte while INT 15h 87h moves: still
				; there after a reset means the move faulted

;=========================================================================
; at_reset_check - right after a reset: a program that reset the processor
;	to leave protected mode set the CMOS shutdown byte; go where it asks.
;	Anything else, or a power on, is a cold start. There is no stack yet.
;-------------------------------------------------------------------------
at_reset_check:
	cli
%ifdef AT_386
	cpu	386
	mov	eax,cr0			; any reset turns a 486's cache off
	and	eax,~60000000h		; (CR0 CD, NW): on again, after a return
	mov	cr0,eax			; from protected mode too (reserved bits
	cpu	8086			; on a 386)
%endif ; AT_386
	in	al,kbc_status_reg
	test	al,kbc_stat_sys
	jz	.power_on		; the CMOS may hold a byte from before
	mov	al,cmos_shutdown | 80h	; NMI stays off
	out	rtc_addr_reg,al
	jmp	$+2
	in	al,rtc_data_reg
	mov	ah,al
	mov	al,cmos_shutdown | 80h
	out	rtc_addr_reg,al
	jmp	$+2
	xor	al,al
	out	rtc_data_reg,al		; the next reset is a cold start
	mov	bx,biosdseg
	mov	ds,bx
	cmp	ah,05h
	je	.eoi_jump
	cmp	ah,09h
	je	block_move_done
	cmp	ah,0Ah
	je	.jump
	cmp	ah,0Bh
	je	.iret
	cmp	ah,0Ch
	je	.retf
	cmp	ah,move_faulted
	je	block_move_faulted
	jmp	cold_start_post

.power_on:
	mov	al,cmos_shutdown | 80h
	out	rtc_addr_reg,al
	jmp	$+2
	xor	al,al
	out	rtc_data_reg,al
	jmp	cold_start_post

.eoi_jump:				; 05h - end the interrupt, then jump
	mov	al,20h
	out	pic2_reg0,al
	out	pic1_reg0,al
.jump:					; 0Ah - jump to 40:67
	jmp	far [reset_vector]

.iret:					; 0Bh - IRET with SS:SP from 40:67
	mov	ss,word [reset_vector+2]
	mov	sp,word [reset_vector]
	iret

.retf:					; 0Ch - RETF with SS:SP from 40:67
	mov	ss,word [reset_vector+2]
	mov	sp,word [reset_vector]
	retf

;=========================================================================
; at_dma2_init - set up the second DMA controller: channel 4 carries the
;	first controller (cascade), 5 - 7 are left masked
;-------------------------------------------------------------------------
at_dma2_init:
	out	dmac2_clear,al		; master clear: all channels masked
	mov	al,0C0h			; cascade mode, channel 4
	out	dmac2_mode,al
	mov	al,41h			; single mode, verify, channel 5
	out	dmac2_mode,al
	mov	al,42h			; single mode, verify, channel 6
	out	dmac2_mode,al
	mov	al,43h			; single mode, verify, channel 7
	out	dmac2_mode,al
	xor	al,al
	out	dmac2_command,al	; controller enable
	out	dmac2_mask,al		; unmask channel 4
	out	87h,al			; DMA Page, channel 0
	out	89h,al			; DMA Page, channel 6
	out	8Ah,al			; DMA Page, channel 7
	out	8Bh,al			; DMA Page, channel 5
	ret

;=========================================================================
; at_post_extra - print extended memory, turn A20 off, unmask IRQ13
;-------------------------------------------------------------------------
at_post_extra:
	push	ax
	push	si
	mov	si,msg_ram_ext
	call	print
	call	at_ext_size
	call	print_dec
	mov	si,msg_kib
	call	print
	mov	ah,a20_off
	call	at_a20
	in	al,pic2_reg1
	and	al,~20h			; IRQ13 - 80287 errors
	out	pic2_reg1,al
	pop	si
	pop	ax
	ret

;=========================================================================
; at_ext_size - extended memory size, as the setup holds it
; Output:
;	AX = KiB above 1 MiB
;-------------------------------------------------------------------------
at_ext_size:
	mov	al,cmos_ext_hi
	call	rtc_read
	mov	ah,al
	mov	al,cmos_ext_lo
	call	rtc_read
	ret

;=========================================================================
; at_a20 - set the keyboard controller's output port
; Input:
;	AH = a20_on or a20_off
;-------------------------------------------------------------------------
at_a20:
	push	ax
	mov	al,0D1h			; write output port
	call	kbc_send_cmd
	call	kbc_wait_write		; the controller has taken the byte
	pop	ax
	ret

;=========================================================================
; int_15_at286 - INT 15h functions of an AT
;	AH = 86h - wait CX:DX microseconds
;	AH = 87h - move CX words of memory, ES:SI = GDT (see int_15_fn87)
;	AH = 88h - extended memory size: AX = KiB above 1 MiB
;	the rest - as an 8088 board
;-------------------------------------------------------------------------
int_15_at286:
	cmp	ah,88h
	je	.fn88
	cmp	ah,87h
	je	int_15_fn87
	cmp	ah,86h
	je	.fn86
	jmp	int_15_8088

.fn88:
	call	at_ext_size
	jmp	int_15_ok

.fn86:
	push	ax
	push	bx
	push	cx
	push	dx
	push	si
	mov	bx,15			; delay_15us counts 15 us
	mov	si,dx
	mov	ax,cx
	xor	dx,dx
	div	bx			; AX = high word of the count
	mov	cx,ax
	mov	ax,si
	div	bx			; AX = low word of the count
	jcxz	.last
.whole:					; 65536 units at a time
	push	cx
	mov	cx,0FFFFh
	call	delay_15us
	mov	cx,1
	call	delay_15us
	pop	cx
	loop	.whole
.last:
	mov	cx,ax
	jcxz	.waited
	call	delay_15us
.waited:
	pop	si
	pop	dx
	pop	cx
	pop	bx
	pop	ax
	mov	ah,00h
	jmp	int_15_ok

;=========================================================================
; int_15_fn87 - move a block of memory anywhere in the 16 MiB
; Input:
;	CX = words to move
;	ES:SI = global descriptor table, 48 bytes:
;		00h - zero
;		08h - (BIOS) the table itself
;		10h - source: limit, 24-bit base, access 93h
;		18h - destination: limit, 24-bit base, access 93h
;		20h - (BIOS) this code
;		28h - (BIOS) the stack
; Output:
;	AH = 00h, CF = 0 - moved
;	AH = 02h, CF = 1 - a fault in protected mode (a limit too small)
;	A20 as the caller had it
; Note: a 286 cannot go back to real mode: once moved, the processor is
;	reset through the keyboard controller with shutdown code 09h,
;	which comes back to block_move_done. A fault before that resets it
;	too (there is no IDT), with move_faulted still in the shutdown byte.
;-------------------------------------------------------------------------
	cpu	286
int_15_fn87:
	cli
	pusha
	push	ds
	push	es
	call	at_a20_state
	push	ax			; AH: A20 to put back
	mov	ax,biosdseg
	mov	ds,ax
	mov	word [reset_vector],sp	; where block_move_done goes on
	mov	word [reset_vector+2],ss
	mov	al,cmos_shutdown | 80h	; NMI off
	out	rtc_addr_reg,al
	jmp	$+2
	mov	al,move_faulted
	out	rtc_data_reg,al		; until the move is done
	mov	ah,a20_on
	call	at_a20

	mov	ax,es			; the table itself, at ES:SI
	mov	dx,ax
	shl	ax,4
	shr	dx,12
	add	ax,si
	adc	dl,0
	mov	word [es:si+08h],002Fh
	mov	word [es:si+0Ah],ax
	mov	byte [es:si+0Ch],dl
	mov	byte [es:si+0Dh],93h
	mov	word [es:si+0Eh],0
	mov	word [es:si+20h],0FFFFh	; this code, at F0000h
	mov	word [es:si+22h],0000h
	mov	byte [es:si+24h],0Fh
	mov	byte [es:si+25h],9Bh
	mov	word [es:si+26h],0
	mov	ax,ss			; the stack
	mov	dx,ax
	shl	ax,4
	shr	dx,12
	mov	word [es:si+28h],0FFFFh
	mov	word [es:si+2Ah],ax
	mov	byte [es:si+2Ch],dl
	mov	byte [es:si+2Dh],93h
	mov	word [es:si+2Eh],0

	lgdt	[es:si+08h]
	lidt	[cs:no_idt]		; any interrupt now resets the processor
	mov	ax,1
	lmsw	ax			; protected mode
	jmp	20h:.protected
.protected:
	mov	ax,28h
	mov	ss,ax
	mov	ax,10h
	mov	ds,ax
	mov	ax,18h
	mov	es,ax
	mov	bx,sp
	mov	cx,word [ss:bx+18]	; CX as pushed by PUSHA
	xor	si,si
	xor	di,di
	cld
	rep	movsw

	mov	al,cmos_shutdown | 80h	; moved: shutdown code 09h
	out	rtc_addr_reg,al
	jmp	$+2
	mov	al,09h
	out	rtc_data_reg,al

.wait:					; reset the processor
	in	al,kbc_status_reg
	test	al,kbc_stat_ibf
	jnz	.wait
	mov	al,0FEh			; pulse the reset line
	out	kbc_command_reg,al
.halt:
	hlt
	jmp	.halt

no_idt	dw	0, 0, 0

;=========================================================================
; at_a20_state - is A20 on? (0:0 and FFFF:10 the same word means off)
; Output:
;	AH = a20_on or a20_off
; Note: interrupts disabled (it changes the word at 0:0 for a moment)
;-------------------------------------------------------------------------
at_a20_state:
	push	ds
	push	es
	push	bx
	push	cx
	xor	bx,bx
	mov	ds,bx
	dec	bx
	mov	es,bx			; FFFF:10 = 100000h, or 0:0 with A20 off
	mov	bx,word [0]
	mov	cx,bx
	not	cx
	mov	word [0],cx
	cmp	cx,word [es:10h]
	mov	word [0],bx		; back as it was (flags unchanged)
	mov	ah,a20_off
	je	.exit
	mov	ah,a20_on
.exit:
	pop	cx
	pop	bx
	pop	es
	pop	ds
	ret

;=========================================================================
; block_move_done - back from int_15_fn87 after the reset
; Input:
;	DS = BIOS data area, interrupts disabled
;-------------------------------------------------------------------------
%macro	block_move_back 0	; no stack until the caller's is back
	mov	ss,word [reset_vector+2]
	mov	sp,word [reset_vector]
	pop	ax			; A20 as the caller had it
	call	at_a20
	mov	al,0Dh			; NMI on again
	out	rtc_addr_reg,al
	pop	es
	pop	ds
	popa
%endmacro

block_move_done:
	block_move_back
	mov	ah,00h
	jmp	int_15_ok

block_move_faulted:
	block_move_back
	mov	ah,02h			; exception interrupt error
	jmp	int_15_err
	cpu	8086
