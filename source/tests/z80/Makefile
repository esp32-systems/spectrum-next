# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   Test the Z80N, on the PC (needs z80asm)
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       make            the Z80N's own instructions, here and in MAME (see scripts/mamecompare.py)
#       make zex        ZEXDOC and ZEXALL, at once (ZEX is the directory with zexdoc.com and
#                       zexall.com, which aren't kept here)
#
include ../../environment/system.make

EMULATOR = $(ROOTDIR)../build/next
ZEX = $(CURDIR)/build

test:
	python3 z80n.py

build/zexshim.bin: zexshim.asm
	mkdir -p build
	z80asm -o $@ $<

build/%.test: build/zexshim.bin $(ZEX)/%.com
	cat $^ >$@

zex: build/zexdoc.test build/zexall.test
	timeout 200 $(EMULATOR) -headless -speed 0 -test build/zexdoc.test | head -c 20000 >build/zexdoc.log & \
	timeout 200 $(EMULATOR) -headless -speed 0 -test build/zexall.test | head -c 20000 >build/zexall.log ; wait
	grep -c OK build/zexdoc.log build/zexall.log
	! grep -i error build/zexdoc.log build/zexall.log

emulator compile:

clean:
	rm -rf build

.PHONY: test zex emulator compile clean
.PRECIOUS: build/%.bin build/%.test
