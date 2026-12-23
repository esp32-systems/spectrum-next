; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      devices.asm
;       Purpose :   Test the Copper, DMA, CTC, and the Next's IM 2
;       Date :      23rd December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       Each "keep" stores A as a result. What it should be, from the FPGA source, is after ";=" on
;       the same line, where machine.py finds it : they run in the order they are written.
;
            org $8000
            di
            ld sp,$8FF0
            nextreg $03,$B3
            nextreg $82,$FF
            nextreg $83,$FE
            nextreg $85,$FF
            nextreg $08,$C0
            nextreg $05,$41
            nextreg $07,0
            nextreg $22,4                       ; No ULA interrupt
            nextreg $C5,0
            nextreg $C6,0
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
;
;       The Copper. $7F is written at line 100, and again at 150.
;
            nextreg $62,0
            nextreg $61,0
            nextreg $7F,0
            nextreg $60,$80                     ; Wait for line 100
            nextreg $60,100
            nextreg $60,$7F
            nextreg $60,$55
            nextreg $63,$80                     ; and 150
            nextreg $63,150
            nextreg $63,$7F
            nextreg $63,$AA
            nextreg $63,$FF
            nextreg $63,$FF
            ld a,$61
            call read
            keep                                ;= Its address after 5 instructions : 0A
            call line0
            nextreg $62,$40
            ld a,$7F
            call read
            keep                                ;= Not yet : 00
            ld d,$55
            call until
            keep                                ;= Written at line 100 (seen up to one later) : 64
            ld d,$AA
            call until
            keep                                ;= and 150 : 96
            nextreg $7F,0
            call line0
            ld d,120
            call toline
            ld a,$7F
            call read
            keep                                ;= Mode 1 is once only : 00
            nextreg $62,$C0
            call line0
            ld d,120
            call toline
            ld a,$7F
            call read
            keep                                ;= Mode 3 is each frame : 55
            call line0
            ld d,160
            call toline
            ld a,$7F
            call read
            keep                                ;= both of them : AA
            nextreg $62,0
            nextreg $7F,1
            call line0
            ld d,160
            call toline
            ld a,$7F
            call read
            keep                                ;= Off : 01
            ld a,$62
            call read
            keep                                ;= and it says so : 00
;
;       The DMA : 5 bytes up, then down, then from one place
;
            ld hl,up
            call dma
            ld a,($A004)
            keep                                ;= The last of 5 : 15
            ld a,($A005)
            keep                                ;= and no more : 00
            ld bc,$6B
            ld a,$A7
            out (c),a
            in a,(c)
            keep                                ;= Status, done : 1A
            in a,(c)
            keep                                ;= Counter, low : 05
            in a,(c)
            keep                                ;= and high : 00
            in a,(c)
            keep
            in a,(c)
            keep
            in a,(c)
            keep                                ;= Port B, low : 05
            in a,(c)
            keep                                ;= and high : A0
            in a,(c)
            keep                                ;= The status again : 1A
            ld hl,down
            call dma
            ld a,($A010)
            keep                                ;= Down, from the top : 11
            ld a,($A00E)
            keep                                ;= the third : 13
            ld hl,fixed
            call dma
            ld a,($A022)
            keep                                ;= Always the same byte : 11
            ld hl,zilog
            ld c,$0B
            call dma2
            ld a,($A035)
            keep                                ;= A Z80 DMA moves one more : 16
            ld a,($A036)
            keep                                ;= but only one : 00
            ld a,$7F
            call read
            ld hl,ports
            call dma
            ld a,$7F
            call read
            keep                                ;= The last of 5 to a port : 15
;
;       How long it takes : in lines, for 7000 bytes at 3 + 3 T-states, of 228 a line
;
            call line0
            ld hl,long
            call dma
            ld a,$1F
            call read
            keep                                ;= 184.2 lines, and 2 or 3 to start it : BB
;
;       A prescaler of 55 is 220 T-states, and 3 more to go on : 100 bytes is 97.8 lines, and 2 or 3
;       to start it. In burst mode the Z80 runs.
;
            call line0
            ld hl,paced
            call dma
            ld a,$1F
            call read
            keep                                ;= The Z80 was stopped for it all : 64
            call line0
            ld hl,burst
            call dma
            ld a,$1F
            call read
            cp 6
            sbc a,a
            keep                                ;= It wasn't : FF
            ld a,($A063)
            keep                                ;= so the last isn't there yet : 00
            ld d,110
            call toline
            ld a,($A063)
            keep                                ;= Now it is : 11
;
;       The CTC : 0 is a timer of 256 x 200, 1 counts those
;
            nextreg $C9,$FF
            ld bc,$183B
            ld a,$27
            out (c),a
            ld a,200
            out (c),a
            ld b,$19
            ld a,$47
            out (c),a
            ld a,3
            out (c),a
            in a,(c)
            keep                                ;= None yet : 03
            ld a,$C9
            call read
            keep                                ;= so nothing in the status : 00
            call line0
            call line0
            ld bc,$193B
            in a,(c)
            keep
            ld a,$C9
            call read
            keep                                ;= Both have been zero : 03
            nextreg $C9,1
            ld a,$C9
            call read
            keep                                ;= Clear one : 02
            ld b,$1A                            ; Channel 2 isn't started, and 4 isn't there.
            in a,(c)
            keep
            ld b,$1C
            in a,(c)
            keep                                ;= There is no 4 : 00
;
;       The Next's IM 2 : a vector for each. Each handler counts its own.
;
            ld a,$91
            ld i,a
            im 2
            ld hl,$9100
            ld b,16
vectors:    ld (hl),low other
            inc hl
            ld (hl),high other
            inc hl
            djnz vectors
            ld hl,ctc0
            ld ($9106),hl
            ld hl,ctc1
            ld ($9108),hl
            ld hl,ula
            ld ($9116),hl
            nextreg $C0,1
            ld bc,$183B                         ; 0 : 256 x 256, so 8.5 in a frame of 559104
            ld a,$A7
            out (c),a
            xor a
            out (c),a
            ld b,$19                            ; 1 : every 4 of those
            ld a,$C7
            out (c),a
            ld a,4
            out (c),a
            call line0
            ld hl,0
            ld (count0),hl
            ld (countU),hl
            nextreg $22,0
            ei
            ld b,4                              ; Four frames : 34.1, and one was waiting
frames:     push bc
            call line0
            pop bc
            djnz frames
            di
            ld a,(count0)
            keep                                ;= Channel 0's (35 or 36) : 24
            ld a,(count1)
            and $FE
            keep                                ;= Channel 1's (8 or 9) : 08
            ld a,(countU)
            keep                                ;= The ULA's : 04
            ld a,(countO)
            keep                                ;= No others : 00
            ld a,$C5
            call read
            keep                                ;= Which are on : 03
            nextreg $C5,0
            nextreg $22,4
            ld bc,$183B
            ld a,3
            out (c),a
            ld b,$19
            out (c),a
;
;       Interrupts during DMA : the ULA's, in a block that takes 2.2 frames
;
            ld hl,0
            ld (countU),hl
            nextreg $CC,1
            call line0
            nextreg $22,0
            ei
            ld hl,slow
            call dma
            di
            ld a,(countU)
            keep                                ;= It was let in : 02
            ld hl,0
            ld (countU),hl
            nextreg $CC,0
            nextreg $22,4
            call line0
            nextreg $22,0
            ei
            ld hl,slow
            call dma
            nop
            di
            ld a,(countU)
            keep                                ;= It had to wait until the end : 01
            nextreg $22,4
            nextreg $C0,0

            ld hl,$9000                         ; Finished
            ld de,$C000
            ld bc,256
            ldir
            ld a,(ix+0)
            ld bc,$D7
            xor a
            out (c),a
stop:       jr stop

;
;       Interrupts
;
ctc0:       push hl
            ld hl,count0
            jr counted
ctc1:       push hl
            ld hl,count1
            jr counted
ula:        push hl
            ld hl,countU
            jr counted
other:      push hl
            ld hl,countO
counted:    inc (hl)
            pop hl
            ei
            reti
count0:     db 0
count1:     db 0
countU:     db 0
countO:     db 0
;
;       Read a NextREG
;
read:       push bc
            ld bc,$243B
            out (c),a
            inc b
            in a,(c)
            pop bc
            ret
;
;       Wait for the start of the next line 0
;
line0:      push de
            ld d,200
            call toline
            ld d,0
            call toline
            pop de
            ret
toline:     ld a,$1F                            ; and for line D
            call read
            cp d
            jr nz,toline
            ld a,$1E
            call read
            and 1
            jr nz,toline
            ret
;
;       Which line is it when $7F becomes D ?
;
until:      ld a,$7F
            call read
            cp d
            jr nz,until
            ld a,$1F
            jp read
;
;       Send a list to the DMA : its length, then the list
;
dma:        ld c,$6B
dma2:       ld b,(hl)
            inc hl
            otir
            ret
up:         db 17,$C3,$7D
            dw bytes,5
            db $14,$10,$AD
            dw $A000
            db $82,$BB,$7F,$CF,$87,$00,$00
down:       db 14,$C3,$7D
            dw bytes,5
            db $14,$00,$AD
            dw $A010
            db $82,$CF,$87,$00
fixed:      db 14,$C3,$7D
            dw bytes,5
            db $24,$10,$AD
            dw $A020
            db $82,$CF,$87,$00
zilog:      db 14,$C3,$7D
            dw bytes,5
            db $14,$10,$AD
            dw $A030
            db $82,$CF,$87,$00
ports:      db 14,$C3,$7D
            dw bytes,5
            db $14,$28,$AD
            dw $253B
            db $82,$CF,$87,$00
long:       db 14,$C3,$7D
            dw $0000,7000
            db $14,$20,$AD
            dw $A040
            db $82,$CF,$87,$00
paced:      db 16,$C3,$7D
            dw twos,100
            db $24,$50,$22,55,$AD
            dw $A000
            db $82,$CF,$87
burst:      db 16,$C3,$7D
            dw bytes,100
            db $24,$50,$22,55,$CD
            dw $A000
            db $82,$CF,$87
slow:       db 14,$C3,$7D
            dw $0000,26000
            db $14,$20,$AD
            dw $A040
            db $82,$CF,$87,$00
bytes:      db $11,$12,$13,$14,$15,$16,$17
twos:       db $00
