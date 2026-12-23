# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   Test the machine, on the PC (needs z80asm, and MAME : see scripts/mamecompare.py)
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************

test:
	python3 machine.py $(wildcard *.asm)
	python3 load.py

emulator compile:

clean:
	rm -rf build

.PHONY: test emulator compile clean
