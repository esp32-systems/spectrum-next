; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      contention.asm
;       Purpose :   Test contention, by how many NOPs a frame has time for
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
            ld hl,first
            ld ($9D9E),hl
            ld a,$9E
            ld i,a
            im 2
;
;       NOPs from $C000 up, until the interrupt : in a bank that is shared, and one that isn't. What is
;       kept is how far they got, in 64s. Shared, a NOP takes 8 T-states while the ULA draws, so there
;       are 192 x 16 fewer (a +3 is the same). 16 or so are lost by the interrupts.
;
            nextreg $03,$93
            nextreg $08,$80
            nextreg $56,10
            nextreg $57,11
            call nops
            keep                                ;= 48K, bank 5 : shared : 38
            nextreg $03,$93
            nextreg $08,$80
            nextreg $56,2
            nextreg $57,3
            call nops
            keep                                ;= 48K, bank 1 : not : 44
            nextreg $03,$A3
            nextreg $08,$80
            nextreg $56,2
            nextreg $57,3
            call nops
            keep                                ;= 128K, bank 1 : shared : 39
            nextreg $03,$A3
            nextreg $08,$80
            nextreg $56,8
            nextreg $57,9
            call nops
            keep                                ;= 128K, bank 4 : not : 45
            nextreg $03,$B3
            nextreg $08,$80
            nextreg $56,8
            nextreg $57,9
            call nops
            keep                                ;= +3, bank 4 : shared : 39
            nextreg $03,$B3
            nextreg $08,$80
            nextreg $56,2
            nextreg $57,3
            call nops
            keep                                ;= +3, bank 1 : not : 45
            nextreg $03,$C3
            nextreg $08,$80
            nextreg $56,10
            nextreg $57,11
            call nops
            keep                                ;= Pentagon, bank 5 : not : 45
            nextreg $03,$93
            nextreg $08,$C0
            nextreg $56,10
            nextreg $57,11
            call nops
            keep                                ;= 48K, turned off by NextREG $08 : 44

            ld hl,$9000
            nextreg $07,3
            nextreg $56,0
            nextreg $57,1
            ld de,$C000
            ld bc,$400
            ldir
stop:       jr stop

nops:       nextreg $07,3                       ; 16K of NOPs, then a jump back to count them again
            ld hl,$C000
            ld de,$C001
            ld bc,$3FFF
            ld (hl),0
            ldir
            ld a,$C3
            ld ($FF00),a
            ld hl,again
            ld ($FF01),hl
            ld hl,first
            ld ($9D9E),hl
            xor a
            ld (rounds),a
            nextreg $07,0
            nextreg $22,0
            ei
            halt
            halt
            halt                                ; (Not reached : second goes on)
first:      ld hl,start2
            ld ($9D9E),hl
            pop hl
            ei
            halt
start2:     ld hl,finished
            ld ($9D9E),hl
            pop hl
            ei
            jp $C000
again:      ld a,$3F                            ; $C000-$FEFF were done
            ld (rounds),a
            jp $C000
finished:   pop hl                              ; Where it had got to
            nextreg $22,4
            nextreg $07,3
            ld a,h
            sub $C0
            ld hl,rounds
            add a,(hl)
            ret
rounds:     db 0
