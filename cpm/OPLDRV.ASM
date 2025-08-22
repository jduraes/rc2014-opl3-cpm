; OPLDRV.ASM - Z80 OPL3 I/O routines for RC2014 (CP/M)
; Ports: 0x60=index A, 0x61=data A, 0x62=index B, 0x63=data B
; CPU: Z80 at 7.3728 MHz
; Toolchain: z88dk (z80asm), sccz80/sdcc calling convention
;
; Exposed C symbols (leading underscore):
;   void opl_init(void);
;   void opl_silence(void);
;   void opl_write_a(unsigned char reg, unsigned char val);
;   void opl_write_b(unsigned char reg, unsigned char val);
;   void tick_delay_20ms(void);  ; ~50 Hz busy-wait
;
; Timing (conservative):
; - After address write: >= 3.3us -> short delay
; - After data write:    >= 23us  -> long delay
; These routines add extra slack to ensure reliability.

SECTION code_user

PUBLIC _opl_init
PUBLIC _opl_silence
PUBLIC _opl_write_a
PUBLIC _opl_write_b
PUBLIC _tick_delay_20ms

; -----------------------------------------------------------------------------
; Constants
; -----------------------------------------------------------------------------
PORT_IDX_A  EQU 060h
PORT_DATA_A EQU 061h
PORT_IDX_B  EQU 062h
PORT_DATA_B EQU 063h

; -----------------------------------------------------------------------------
; Small delay ~4-6us @7.3728MHz (NOPs only)
; -----------------------------------------------------------------------------
DELAY_SHORT:
    ; 8x NOP -> ~32T ~= 4.3us
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    ret

; -----------------------------------------------------------------------------
; Long delay ~24us @7.3728MHz
; -----------------------------------------------------------------------------
DELAY_LONG:
    ; Inner: 255 * djnz (~13T each) ~= 3315T
    ; Outer repeats A times. With A=5 => ~16575T ~= 2.25ms (too long)
    ; We'll do a tuned loop for ~24us ~= 177T. Use B-loop with fewer iters.
    ; 12 * djnz ~= 156T + call/ret overhead -> ~> 24us
    ld b,12
._dl_loop:
    djnz ._dl_loop
    ret

; -----------------------------------------------------------------------------
; Write to bank A: index then data with required delays
; C prototype: void opl_write_a(unsigned char reg, unsigned char val);
; Stack layout (cdecl): retL, retH, reg, val
; -----------------------------------------------------------------------------
_opl_write_a:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)        ; reg
    out (PORT_IDX_A),a
    call DELAY_SHORT
    ld a,(ix+5)        ; val
    out (PORT_DATA_A),a
    call DELAY_LONG
    pop ix
    ret

; -----------------------------------------------------------------------------
; Write to bank B: index then data with required delays
; C prototype: void opl_write_b(unsigned char reg, unsigned char val);
; Stack layout (cdecl): retL, retH, reg, val
; -----------------------------------------------------------------------------
_opl_write_b:
    push ix
    ld ix,0
    add ix,sp
    ld a,(ix+4)        ; reg
    out (PORT_IDX_B),a
    call DELAY_SHORT
    ld a,(ix+5)        ; val
    out (PORT_DATA_B),a
    call DELAY_LONG
    pop ix
    ret

; -----------------------------------------------------------------------------
; OPL init: clear key-on on all 18 channels (both banks), basic defaults
; -----------------------------------------------------------------------------
_opl_init:
    ; Disable rhythm, clear key-on for channels 0-8 on both banks
    ; Bank A: 0xBD rhythm off
    ld a,0BDh
    out (PORT_IDX_A),a
    call DELAY_SHORT
    xor a
    out (PORT_DATA_A),a
    call DELAY_LONG

    ; Clear B0 key-on bits on A bank (channels 0..8)
    ld c,9
    ld b,0
._clka:
    ld a,0B0h
    add a,b
    out (PORT_IDX_A),a
    call DELAY_SHORT
    xor a
    out (PORT_DATA_A),a
    call DELAY_LONG
    inc b
    dec c
    jr nz,._clka

    ; Bank B: 0xBD rhythm off
    ld a,0BDh
    out (PORT_IDX_B),a
    call DELAY_SHORT
    xor a
    out (PORT_DATA_B),a
    call DELAY_LONG

    ; Clear B0 key-on bits on B bank (channels 0..8)
    ld c,9
    ld b,0
._clkb:
    ld a,0B0h
    add a,b
    out (PORT_IDX_B),a
    call DELAY_SHORT
    xor a
    out (PORT_DATA_B),a
    call DELAY_LONG
    inc b
    dec c
    jr nz,._clkb

    ret

; -----------------------------------------------------------------------------
; OPL silence: set TL high on all carriers in both banks (simple blanket mute)
; For a precise mute we'd iterate proper op mapping; here we coarse-mute TL regs.
; -----------------------------------------------------------------------------
_opl_silence:
    ; Iterate operator slots 0..17 in each bank, set TL=0x3F (max attenuation)
    ; TL base = 0x40
    ld d,0              ; bank selector: 0 for A, 1 for B
._bank_loop:
    ld e,0              ; operator index 0..17
._op_loop:
    ld a,040h           ; TL base
    add a,e
    push de
    push af
    ; write index
    pop af
    bit 0,d
    jr z,._wA_idx1
    out (PORT_IDX_B),a
    jr ._wA_idx1_done
._wA_idx1:
    out (PORT_IDX_A),a
._wA_idx1_done:
    call DELAY_SHORT
    ; write data = 0x3F
    ld a,03Fh
    bit 0,d
    jr z,._wA_dat1
    out (PORT_DATA_B),a
    jr ._wA_dat1_done
._wA_dat1:
    out (PORT_DATA_A),a
._wA_dat1_done:
    call DELAY_LONG
    pop de
    inc e
    ld a,e
    cp 18
    jr nz,._op_loop

    inc d
    ld a,d
    cp 2
    jr nz,._bank_loop
    ret

; -----------------------------------------------------------------------------
; Busy-wait ~20ms at 7.3728 MHz (50 Hz tick). Tuned nested loop.
; Outer: A=45; Inner: B=255 djnz loop (~3315T) => ~149kT + overhead ~20.2ms
; -----------------------------------------------------------------------------
_tick_delay_20ms:
    ld a,45
._t_outer:
    ld b,255
._t_inner:
    djnz ._t_inner
    dec a
    jr nz,._t_outer
    ret

