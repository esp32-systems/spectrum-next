; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      machine.asm
;       Purpose :   Test the Next's registers, paging, interrupts and NMI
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
            nextreg $03,$B3                     ; A +3, and out of configuration mode
            nextreg $07,3
            nextreg $82,$FF
            nextreg $83,$FE                     ; No divMMC
            nextreg $84,$FF
            nextreg $85,$FF
            nextreg $08,$80                     ; Not locked
            nextreg $22,4                       ; No interrupts
            nextreg $0A,0
            ld bc,$1FFD
            xor a
            out (c),a
            ld b,$DF
            out (c),a
            ld b,$7F
            out (c),a
            nextreg $50,$FF
            nextreg $51,$FF
            nextreg $52,10
            nextreg $53,11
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
;
;       The Z80N's instructions that need the machine
;
            nextreg $7F,$12
            ld a,$7F
            call readreg
            keep                                ;= NEXTREG r,n : 12
            ld a,$34
            nextreg $7F,a
            ld a,$7F
            call readreg
            keep                                ;= NEXTREG r,A : 34
            ld hl,somebyte                      ; OUTINB : $7F is still selected
            ld bc,$253B
            db $ED,$90
            in a,(c)
            keep                                ;= OUTINB : 56
            ld a,l
            sub somebyte & 255
            keep                                ;= OUTINB, HL : 01
            ld a,b
            keep                                ;= OUTINB, B : 25
            nextreg $7F,(target/64)&$FF         ; JP (C) : bits 6 up of where to go, in this 16K
            ld bc,$253B
            db $ED,$98
notjumped:  ld a,0
            jr jumped
            ds (0-$)&63
target:     ld a,1
jumped:     keep                                ;= JP (C) : 01
;
;       What is kept of the registers : each is written with $55 and $AA, then put back.
;
            ld hl,registers
regloop:    ld a,(hl)
            or a
            jr z,regdone
            ld bc,$243B
            out (c),a
            inc b
            in e,(c)
            ld a,$55
            out (c),a
            in a,(c)
            keep
            ld a,$AA
            out (c),a
            in a,(c)
            keep
            out (c),e
            inc hl
            jr regloop
regdone:
;
;       Clip windows, and their indexes
;
            nextreg $1C,15
            nextreg $18,1
            nextreg $18,2
            nextreg $1A,3
            ld a,$1C
            call readreg
            keep                                ;= Clip indexes : 12
            nextreg $18,3
            nextreg $18,4
            ld a,$18
            call readreg
            keep                                ;= Clip, around again : 01
            nextreg $1C,15
            nextreg $18,0
            nextreg $18,255
            nextreg $18,0
            nextreg $18,191
;
;       Palettes
;
            nextreg $43,$10
            nextreg $40,5
            nextreg $41,$E1                     ; Writing moves on
            nextreg $41,$E4
            ld a,$40
            call readreg
            keep                                ;= Palette index : 07
            nextreg $40,5
            ld a,$41
            call readreg
            keep                                ;= Colour, 8 bits : E1
            ld a,$44
            call readreg
            keep                                ;= Colour's 9th bit : 01
            nextreg $40,6
            ld a,$44
            call readreg
            keep                                ;= No blue, no 9th bit : 00
            nextreg $44,$92                     ; 9 bits, with priority
            nextreg $44,$81
            nextreg $40,6
            ld a,$41
            call readreg
            keep                                ;= 9 bits : 92
            ld a,$44
            call readreg
            keep                                ;= 9th bit and priority : 81
            nextreg $43,$90                     ; Not moving on
            nextreg $40,9
            nextreg $41,1
            ld a,$40
            call readreg
            keep                                ;= Index left alone : 09
            nextreg $43,0
;
;       Paging : each page is marked, by slot 7
;
            ld b,64
mark:       ld a,b
            dec a
            cp 4                                ; (This program is in 4 and 5.)
            jr z,marked
            cp 5
            jr z,marked
            nextreg $57,a
            ld ($E000),a
marked:     djnz mark
            nextreg $56,40
            nextreg $57,41
            ld a,($C000)
            keep                                ;= Page 40 in slot 6 : 28
            ld a,($E000)
            keep                                ;= Page 41 in slot 7 : 29
            nextreg $52,33
            ld a,($4000)
            keep                                ;= Page 33 in slot 2 : 21
            nextreg $52,10
            nextreg $50,20
            nextreg $51,21
            ld a,($0000)
            keep                                ;= Page 20 in slot 0 : 14
            ld a,$99
            ld ($2000),a
            ld a,($2000)
            keep                                ;= Slot 1 can be written : 99
            ld a,21
            ld ($2000),a
            nextreg $50,$FF
            nextreg $51,$FF
            ld a,$FF
            nextreg $57,$FF
            ld a,$57
            call readreg
            keep                                ;= No page, in slot 7's register : FF
            ld bc,$7FFD
            ld a,$13
            out (c),a
            ld a,($C000)
            keep                                ;= $7FFD, bank 3 : 06
            ld a,($E000)
            keep                                ;= and the other half : 07
            ld a,$56
            call readreg
            keep                                ;= NextREG $56 has it : 06
            ld a,$8E
            call readreg
            keep                                ;= NextREG $8E : 39
            ld bc,$DFFD
            ld a,1
            out (c),a
            ld a,($C000)
            keep                                ;= $DFFD, bank 11 : 16
            ld bc,$1FFD
            ld a,1                              ; All RAM : 0,1,2,3
            out (c),a
            ld a,($0000)
            keep                                ;= All RAM 0 : 00
            ld a,($4000)
            keep                                ;= All RAM 0, slot 2 : 02
            ld a,($C000)
            keep                                ;= All RAM 0, slot 6 : 06
            nextreg $54,4                       ; (All RAM leaves this where it is)
            ld a,0
            out (c),a
            ld a,$52
            call readreg
            keep                                ;= All RAM off, slot 2 : 0A
            ld bc,$DFFD
            xor a
            out (c),a
            ld bc,$7FFD
            ld a,$20                            ; Locked
            out (c),a
            ld a,$01
            out (c),a
            ld a,($C000)
            keep                                ;= Locked : 00
            ld a,$08
            call readreg
            and $80
            keep                                ;= NextREG $08 says so : 00
            nextreg $08,$80
            ld a,$01
            ld bc,$7FFD
            out (c),a
            ld a,($C000)
            keep                                ;= Unlocked : 02
            nextreg $8E,$48                     ; Bank 4 by NextREG $8E
            ld a,($C000)
            keep                                ;= NextREG $8E, bank 4 : 08
            nextreg $8E,$08
;
;       Layer 2 at $0000
;
            nextreg $12,10                      ; Pages 20 up
            nextreg $13,12
            ld bc,$123B
            ld a,4
            out (c),a
            ld a,($0000)
            keep                                ;= Layer 2 read, first third : 14
            ld a,$44
            out (c),a
            ld a,($2000)
            keep                                ;= second third : 17
            nextreg $56,24                      ; (That covers this program too, so it has to be there.)
            nextreg $57,25
            ld hl,$8000
            ld de,$C000
            ld bc,$4000
            ldir
            ld bc,$123B
            ld a,$C4
            out (c),a
            ld a,($4000)
            keep                                ;= All 48K, slot 2 : 16
            ld a,4
            out (c),a
            ld a,$14                            ; Another 4 banks on
            out (c),a
            ld a,($0000)
            keep                                ;= With an offset : 1C
            ld a,$10
            out (c),a
            in a,(c)
            keep                                ;= $123B reads : 04
            ld a,$09                            ; Write only, to the shadow
            out (c),a
            ld a,$77
            ld ($0001),a
            xor a
            out (c),a
            nextreg $50,24
            ld a,($0001)
            keep                                ;= Shadow written : 77
            nextreg $50,$FF
;
;       Interrupts, the usual way, by IM 2 : the bus has $FF
;
            ld hl,$9E00                         ; A table, all to $9D9D, which jumps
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
            xor a
            ld (count),a
            nextreg $22,0
            ei
            halt
            halt
            di
            ld a,(count)
            keep                                ;= ULA interrupts : 02
            nextreg $C8,$FF
            nextreg $22,6                       ; The line one, only
            nextreg $23,100
            ei
            halt
            di
            ld a,$1F
            call readreg
            sub 99                              ; (It is at the end of the line before)
            cp 2
            sbc a,a
            keep                                ;= Line interrupt, where it should be : FF
            ld a,(count)
            keep                                ;= and once : 03
            ld a,$C8
            call readreg
            and 2
            keep                                ;= its status : 02
            nextreg $C8,2
            ld a,$C8
            call readreg
            and 2
            keep                                ;= and cleared : 00
            nextreg $22,4
            xor a
            ld (count),a
            ei
            nextreg $20,$40                     ; One that is turned off, asked for
            nop
            nop
            di
            ld a,(count)
            keep                                ;= Unqualified : 01
;
;       Hardware IM 2
;
            ld hl,isrula
            ld ($9E00+$A0+22),hl
            ld hl,isrline
            ld ($9E00+$A0+0),hl
            nextreg $C0,$A1
            ld a,$C0
            call readreg
            keep                                ;= NextREG $C0, in IM 2 : A5
            xor a
            ld (count),a
            ld (order),a
            ld (order+1),a
            nextreg $20,$C0                     ; Both, while off : the line first
            ei
            nop
            nop
            nop
            di
            ld a,(count)
            keep                                ;= Both were taken : 02
            ld a,(order)
            keep                                ;= The line first : 01
            ld a,(order+1)
            keep                                ;= then the ULA : 02
            nextreg $C0,0
;
;       NMIs, with the Multiface not there
;
            nextreg $83,$FC
            nextreg $06,$A8
            nextreg $50,20
            ld hl,nmicode
            ld de,$0066
            ld bc,nmiend-nmicode
            ldir
            xor a
            ld ($0000),a
            ld hl,0
            nextreg $02,8
            nop
            nop
            ld a,l
            keep                                ;= NMI happened : 01
            ld a,$02
            call readreg
            and 12
            keep                                ;= NextREG $02 says so : 08
            nextreg $02,0
            ld a,$02
            call readreg
            and 12
            keep                                ;= and cleared : 00
            nextreg $C0,8                       ; Stackless
            ld ($8FE0),sp
            ld hl,$1234
            push hl
            pop hl                              ; (Below SP is $1234)
            ld hl,0
            nextreg $02,8
            nop
            nop
            ld a,l
            keep                                ;= Stackless NMI happened : 01
            dec sp
            dec sp
            pop hl
            ld a,l
            keep                                ;= The stack wasn't written : 34
            nextreg $C0,0
            nextreg $50,$FF
;
;       Time : how many times around a loop there are in a frame, at 3.5MHz, and where the lines end
;
            nextreg $07,0
            ld hl,counter
            ld ($9D9E),hl
            nextreg $22,0
            ei
            halt
            ld de,0
            xor a
            ld (count),a
wait:       inc de                              ; 6
            ld a,(count)                        ; 13
            or a                                ; 4
            jp z,wait                           ; 10
            di
            ld a,e
            keep
            ld a,d
            keep                                ;= Loops in a frame, high byte (70908/33 = $864) : 08
            nextreg $07,3
            nextreg $22,4
            ld a,$07
            call readreg
            keep                                ;= NextREG $07 : 33
waitline:   ld a,$1E                            ; The last value before 0, in the second 256
            call readreg
            or a
            jr z,waitline
waitlast:   ld a,$1F
            call readreg
            ld e,a
            ld a,$1E
            call readreg
            or a
            ld a,e
            jr z,waitend
            ld d,a
            jr waitlast
waitend:    ld a,d
            keep                                ;= The last line, low byte (310) : 36
;
;       Port $FE, $FF, and those that aren't there
;
            nextreg $08,$84
            ld a,$3E
            out ($FF),a
            in a,($FF)
            keep                                ;= Timex port : 3E
            nextreg $08,$80
            in a,($FF)
            keep                                ;= not there, on a +3 : FF
            nextreg $69,0
            nextreg $82,$BF                     ; (Without joystick 1's)
            in a,($1F)
            keep                                ;= No joystick : FF

            ld hl,$9000
            nextreg $56,0
            nextreg $57,1
            ld de,$C000
            ld bc,$400
            ldir
stop:       jr stop

readreg:    push bc
            ld bc,$243B
            out (c),a
            inc b
            in a,(c)
            pop bc
            ret

counter:    push hl
            ld hl,count
            inc (hl)
            pop hl
            ei
            ret

isrula:     push af
            ld a,2
            jr isrboth
isrline:    push af
            ld a,1
isrboth:    push hl
            ld hl,count
            inc (hl)
            dec (hl)
            jr z,isrfirst
            ld (order+1),a
            jr isrend
isrfirst:   ld (order),a
isrend:     inc (hl)
            pop hl
            pop af
            ei
            reti

nmicode:    ld l,1
            retn
nmiend:

somebyte:   db $56
count:      db 0
order:      db 0,0
;
;       Those that can be written with anything, and nothing much happens
;
registers:  db $0B,$12,$13,$14,$15,$16,$17,$23,$26,$27,$2F,$30,$31,$32,$33,$42,$43,$4A,$4B,$4C
            db $64,$68,$6A,$6B,$6C,$6E,$6F,$70,$71,$7F,$81,$86,$87,$88,$89,$8A,$8F
            db $90,$91,$92,$93,$98,$99,$9A,$9B,$A0,$A2,$A8,$B8,$B9,$BA,$BB,$C6,$CC,$CD,$CE,0
