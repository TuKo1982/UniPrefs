# ScreenBar.module alone: make here, or make -C modules/Other/ScreenBar from UniPrefs' top
# shared/ is ScreenBar's own shared/ and its screenbar.h: tools/sync_screenbar.py copies and compares them
UNIPREFS_SDK ?= ../../../..
PREFIX ?= $(HOME)/ApolloCrossDev/Compilers/GCC-6.50-Dev
AP_CC ?= $(firstword $(wildcard $(PREFIX)/bin/m68k-amigaos-gcc) m68k-amigaos-gcc)
MODULES = ScreenBar
include $(UNIPREFS_SDK)/module.mk

$(AP_OBJ)/ScreenBar.o: $(wildcard shared/*)
