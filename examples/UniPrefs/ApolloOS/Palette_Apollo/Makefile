# Palette_Apollo.module alone: make here, or make -C modules/ApolloOS/Palette_Apollo from UniPrefs' top
UNIPREFS_SDK ?= ../../../..
PREFIX ?= $(HOME)/ApolloCrossDev/Compilers/GCC-6.50-Dev
AP_CC ?= $(firstword $(wildcard $(PREFIX)/bin/m68k-amigaos-gcc) m68k-amigaos-gcc)
MODULES = Palette_Apollo
# apollo_spw.h: the Test and Revert buttons of the ApolloOS (Zune) preferences window
AP_INCS = ../../common
include $(UNIPREFS_SDK)/module.mk
