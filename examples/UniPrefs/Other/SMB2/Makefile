# SMB2.module alone: make here, or make -C modules/Other/SMB2 from UniPrefs' top
UNIPREFS_SDK ?= ../../../..
PREFIX ?= $(HOME)/ApolloCrossDev/Compilers/GCC-6.50-Dev
AP_CC ?= $(firstword $(wildcard $(PREFIX)/bin/m68k-amigaos-gcc) m68k-amigaos-gcc)
MODULES = SMB2
include $(UNIPREFS_SDK)/module.mk
