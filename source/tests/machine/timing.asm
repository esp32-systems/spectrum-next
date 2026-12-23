; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      timing.asm
;       Purpose :   Test each timing and speed, the ROMs, and the Pentagon's paging
;       Date :      23rd December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       Each "keep" stores A as a result. What it should be, from the FPGA source, is after ";=" on
;       the same line, where machine.py finds it : they run in the order they are written.
;
;       Results are kept from $9000, and copied to $C000 at the end.
;
;       machine.py turns "nextreg n,n", "nextreg n,a" and "keep" into what z80asm knows.
;
            org $8000
            di
            ld sp,$8FF0
            nextreg $03,$B3
            nextreg $83,$FE
            nextreg $85,$FF
            nextreg $08,$C0                     ; Not locked, no contention
            nextreg $0A,0
            nextreg $8C,0
            nextreg $8F,0
            nextreg $22,4
            nextreg $50,$FF
            nextreg $51,$FF
            nextreg $54,4
            nextreg $55,5
            nextreg $56,0
            nextreg $57,1
            ld hl,$9000
            ld de,$9001
            ld bc,$3FF
            ld (hl),0
            ldir
            ld ix,$9000
            ld hl,$9E00                         ; IM 2, all to counter
            ld de,$9E01
            ld bc,$100
            ld (hl),$9D
            ldir
            ld a,$C3
            ld ($9D9D),a
            ld hl,counter
            ld ($9D9E),hl
            ld a,$9E
            ld i,a
            im 2
;
;       Times around a loop of 33 T-states in a frame, at 3.5MHz
;
            nextreg $03,$93
            nextreg $05,$41
            nextreg $07,0
            call frame
            keep
            ld a,d
            keep                                ;= 48K 50Hz (69888/33 = $845) : 08
            nextreg $03,$A3
            nextreg $05,$41
            nextreg $07,0
            call frame
            keep
            ld a,d
            keep                                ;= 128K 50Hz (70908/33 = $864) : 08
            nextreg $03,$C3
            nextreg $05,$41
            nextreg $07,0
            call frame
            keep
            ld a,d
            keep                                ;= Pentagon (71680/33 = $87C) : 08
            nextreg $03,$93
            nextreg $05,$45
            nextreg $07,0
            call frame
            keep
            ld a,d
            keep                                ;= 48K 60Hz (59136/33 = $700, less the interrupt) : 06
            nextreg $03,$A3
            nextreg $05,$45
            nextreg $07,0
            call frame
            keep
            ld a,d
            keep                                ;= 128K 60Hz (60192/33 = $720) : 07
            nextreg $03,$B3
            nextreg $05,$45
            nextreg $07,0
            call frame
            keep
            ld a,d
            keep                                ;= +3 60Hz (60192/33 = $720) : 07
            nextreg $03,$B3
            nextreg $05,$41
            nextreg $07,1
            call frame
            keep
            ld a,d
            keep                                ;= +3 at 7MHz (141816/33 = $10C9) : 10
            nextreg $03,$B3
            nextreg $05,$41
            nextreg $07,2
            call frame
            keep
            ld a,d
            keep                                ;= at 14MHz (283632/33 = $2192) : 21
            nextreg $03,$B3
            nextreg $05,$41
            nextreg $07,3
            call frame
            keep
            ld a,d
            keep                                ;= at 28MHz, with waits (567264/42 = $34C2) : 34
;
;       The ROMs, written in configuration mode : each has its number, and the alternates $A0 and $A1
;
            nextreg $03,7
            ld e,0
roms:       ld a,e
            nextreg $04,a
            ld ($0000),a
            ld ($2000),a
            inc e
            ld a,e
            cp 4
            jr nz,roms
            nextreg $04,6
            ld a,$A0
            ld ($0000),a
            nextreg $04,7
            ld a,$A1
            ld ($0000),a
            nextreg $04,2
            ld a,($0000)
            keep                                ;= Configuration mode reads : 02
            nextreg $04,0
            nextreg $03,$B3
            ld a,$FF
            ld ($0000),a
            ld a,($0000)
            keep                                ;= ROM 0, not written : 00
            ld bc,$7FFD
            ld a,$10
            out (c),a
            ld a,($0000)
            keep                                ;= ROM 1 : 01
            ld bc,$1FFD
            ld a,4
            out (c),a
            ld a,($0000)
            keep                                ;= ROM 3 : 03
            ld a,($2000)
            keep                                ;= its other half : 03
            nextreg $8C,$80
            ld a,($0000)
            keep                                ;= Alternate, for ROM 3 : A1
            nextreg $8C,$90
            ld a,($0000)
            keep                                ;= Alternate, locked to the 128K one : A0
            nextreg $8C,$C0                     ; Written, ROM read
            ld a,$B1
            ld ($0000),a
            ld a,($0000)
            keep                                ;= Alternate written, ROM read : 03
            nextreg $8C,$80
            ld a,($0000)
            keep                                ;= and it was : B1
            nextreg $8C,$20
            ld a,($0000)
            keep                                ;= ROM locked to 2 : 02
            nextreg $8C,0
            ld bc,$1FFD
            xor a
            out (c),a
;
;       The Pentagon's paging : 512K by $7FFD's top bits, 1024K by bit 5 as well
;
            nextreg $8F,2
            ld bc,$7FFD
            ld a,$C1
            out (c),a
            ld a,$56
            call readreg
            keep                                ;= 512K, bank 25 : 32
            nextreg $8F,3
            ld a,$E1
            out (c),a
            ld a,$56
            call readreg
            keep                                ;= 1024K, bank 57 : 72
            ld a,$02
            out (c),a
            ld a,$56
            call readreg
            keep                                ;= and it isn't locked : 04
            ld bc,$EFF7
            ld a,8
            out (c),a
            ld a,$50
            call readreg
            keep                                ;= RAM at 0, by $EFF7 : 00
            xor a
            out (c),a
            ld a,$50
            call readreg
            keep                                ;= and the ROM again : FF
            nextreg $8F,0

            ld hl,$9000
            nextreg $56,0
            nextreg $57,1
            ld de,$C000
            ld bc,$400
            ldir
stop:       jr stop

frame:      nextreg $22,0                       ; The loops in a frame, in DE and A
            ei
            halt                                ; (The timing changes at the end of a frame)
            halt
            ld de,0
            xor a
            ld (count),a
wait:       inc de                              ; 6
            ld a,(count)                        ; 13
            or a                                ; 4
            jp z,wait                           ; 10
            di
            nextreg $22,4
            nextreg $07,3
            ld a,e
            ret

counter:    push hl
            ld hl,count
            inc (hl)
            pop hl
            ei
            ret

readreg:    push bc
            ld bc,$243B
            out (c),a
            inc b
            in a,(c)
            pop bc
            ret

count:      db 0
