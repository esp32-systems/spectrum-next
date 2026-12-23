; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      zexshim.asm
;       Purpose :   Runs a CP/M program (ZEXDOC, ZEXALL) with nothing but its printing.
;       Date :      23rd December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       The program follows this. It is moved to $0100, with RAM there. BDOS functions 2 (print E)
;       and 9 (print the text at DE, ended by $) are all it has. Going back to 0 ends it.
;
            org $8000
            di
            db $ED,$91,$07,3                ; nextreg $07,3 : 28MHz
            db $ED,$91,$50,32               ; nextreg $50,32 : RAM at 0
            db $ED,$91,$51,33               ; nextreg $51,33
            db $ED,$91,$22,4                ; nextreg $22,4 : no interrupts (ZEX turns them on)
            ld hl,program
            ld de,$0100
            ld bc,$3000
            ldir
            ld hl,low
            ld de,0
            ld bc,lowEnd - low
            ldir
            ld hl,bdos
            ld de,$F000
            ld bc,bdosEnd - bdos
            ldir
            ld sp,$F000
            jp $0100

low:        xor a                           ; (This goes to 0)
            out ($D7),a                     ; Finished
stop:       jr stop
            db 0
            jp $F000                        ; BDOS, high up, as the program puts its stack below it.
lowEnd:

bdos:       ld a,c                          ; (This is moved, so it only has relative jumps.)
            cp 2
            jr nz,text
            ld a,e
            out ($D3),a
            ret
text:       ld a,(de)
            cp '$'
            ret z
            out ($D3),a
            inc de
            jr text
bdosEnd:
program:
