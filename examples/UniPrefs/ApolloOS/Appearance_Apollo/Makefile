# Appearance_Apollo.module alone: make here, or make -C modules/ApolloOS/Appearance_Apollo from UniPrefs' top
UNIPREFS_SDK ?= ../../../..
PREFIX ?= $(HOME)/ApolloCrossDev/Compilers/GCC-6.50-Dev
AP_CC ?= $(firstword $(wildcard $(PREFIX)/bin/m68k-amigaos-gcc) m68k-amigaos-gcc)
MODULES = Appearance_Apollo
include $(UNIPREFS_SDK)/module.mk
