; sramtest.gb - battery-backed SRAM and input test for Raspberry Pi Game Card Builder
;
; Screen layout (dark block = 1, light block = 0):
;   row 4:  16-bit counter stored in cartridge SRAM, MSB first.
;           +1 on every boot and every time A is pressed.
;   row 8:  live buttons: Down Up Left Right Start Select B A
;
; Cartridge: MBC1+RAM+BATTERY, 8 KiB SRAM, DMG (header flag 0x00), so it
; also exercises CGB compatibility mode when built with MODEL=cgb.

DEF rP1          EQU $FF00
DEF rLCDC        EQU $FF40
DEF rLY          EQU $FF44
DEF rBGP         EQU $FF47

DEF SRAM_ENABLE  EQU $0000
DEF SRAM_MAGIC   EQU $A000       ; "SB"
DEF SRAM_COUNT   EQU $A002       ; little-endian u16

DEF hPrevPad     EQU $FF80

DEF BG_MAP       EQU $9800
DEF COUNTER_POS  EQU BG_MAP + 4 * 32 + 2
DEF BUTTONS_POS  EQU BG_MAP + 8 * 32 + 6

DEF TILE_ON      EQU 1
DEF TILE_OFF     EQU 2


SECTION "Header", ROM0[$100]
    nop
    jp Start
    ds $150 - @, 0              ; filled in by rgbfix


SECTION "Main", ROM0[$150]
Start:
    di
    ld sp, $FFFE

.waitVBlank
    ldh a, [rLY]
    cp 144
    jr c, .waitVBlank
    xor a
    ldh [rLCDC], a              ; LCD off: VRAM is freely accessible

    ; tiles -> $8000
    ld hl, $8000
    ld de, Tiles
    ld bc, TilesEnd - Tiles
.copyTiles
    ld a, [de]
    inc de
    ld [hli], a
    dec bc
    ld a, b
    or c
    jr nz, .copyTiles

    ; clear BG map
    ld hl, BG_MAP
    ld bc, 32 * 32
.clearMap
    xor a
    ld [hli], a
    dec bc
    ld a, b
    or c
    jr nz, .clearMap

    ; SRAM: initialise on first boot, then count this boot
    ld a, $0A
    ld [SRAM_ENABLE], a
    ld a, [SRAM_MAGIC]
    cp $53                      ; 'S'
    jr nz, .fresh
    ld a, [SRAM_MAGIC + 1]
    cp $42                      ; 'B'
    jr z, .valid
.fresh
    ld a, $53
    ld [SRAM_MAGIC], a
    ld a, $42
    ld [SRAM_MAGIC + 1], a
    xor a
    ld [SRAM_COUNT], a
    ld [SRAM_COUNT + 1], a
.valid
    call IncrementCounter
    call DrawCounter

    xor a
    ldh [hPrevPad], a
    ld hl, BUTTONS_POS          ; draw an initial "no buttons" row
    call DrawByte

    ld a, %11100100
    ldh [rBGP], a
    ld a, %10010001             ; LCD on, BG tiles at $8000, BG on
    ldh [rLCDC], a

MainLoop:
    call WaitVBlank
    call ReadJoypad             ; b = Down Up Left Right Start Select B A
    ldh a, [hPrevPad]
    cpl
    and b
    ld c, a                     ; c = newly pressed
    ld a, b
    ldh [hPrevPad], a

    ld hl, BUTTONS_POS
    ld a, b
    call DrawByte

    bit 0, c                    ; A pressed this frame?
    jr z, MainLoop
    call IncrementCounter
    call DrawCounter
    jr MainLoop


; Waits for the start of the next VBlank period.
WaitVBlank:
.leave
    ldh a, [rLY]
    cp 144
    jr nc, .leave
.enter
    ldh a, [rLY]
    cp 144
    jr c, .enter
    ret


; Returns the pressed buttons in b (1 = pressed).
ReadJoypad:
    ld a, $20                   ; select d-pad
    ldh [rP1], a
    ldh a, [rP1]
    ldh a, [rP1]
    cpl
    and $0F
    swap a
    ld b, a
    ld a, $10                   ; select buttons
    ldh [rP1], a
    ldh a, [rP1]
    ldh a, [rP1]
    ldh a, [rP1]
    ldh a, [rP1]
    cpl
    and $0F
    or b
    ld b, a
    ld a, $30
    ldh [rP1], a
    ret


; Increments the SRAM counter. SRAM is enabled and disabled around the write,
; like a real game would do.
IncrementCounter:
    ld a, $0A
    ld [SRAM_ENABLE], a
    ld hl, SRAM_COUNT
    inc [hl]
    jr nz, .done
    inc hl
    inc [hl]
.done
    xor a
    ld [SRAM_ENABLE], a
    ret


; Draws the SRAM counter (16 bits, MSB first).
DrawCounter:
    ld a, $0A
    ld [SRAM_ENABLE], a
    ld hl, COUNTER_POS
    ld a, [SRAM_COUNT + 1]
    call DrawByte
    ld a, [SRAM_COUNT]
    call DrawByte
    xor a
    ld [SRAM_ENABLE], a
    ret


; Draws a as 8 tiles at hl (MSB first), advancing hl.
DrawByte:
    ld d, a
    ld e, 8
.loop
    sla d
    ld a, TILE_OFF
    jr nc, .write
    ld a, TILE_ON
.write
    ld [hli], a
    dec e
    jr nz, .loop
    ret


Tiles:
    ds 16, $00                  ; 0: blank (colour 0)
    ds 16, $FF                  ; 1: solid colour 3
    REPT 8                      ; 2: solid colour 1
        db $FF, $00
    ENDR
TilesEnd:
