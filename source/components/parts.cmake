# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      parts.cmake
#       Purpose :   What the library is made of, on the board and on the PC.
#       Date :      11th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       Each part is a directory here, or in source/shared : systems or parts. They are in the order that their
#       include files are looked for. source/shared/environment/parts.cmake uses this.
#
set(LIBRARY_PARTS common display usb keyboard hid sound storage roms z80 network next control)
set(LIBRARY_DEBUGGER z80/debugger-z80n)
list(APPEND LIBRARY_DEFINITIONS Z80N)
