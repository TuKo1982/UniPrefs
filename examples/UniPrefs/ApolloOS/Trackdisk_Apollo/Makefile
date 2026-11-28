# Trackdisk_Apollo.module alone: make here, or make -C modules/ApolloOS/Trackdisk_Apollo from UniPrefs' top
UNIPREFS_SDK ?= ../../../..
PREFIX ?= $(HOME)/ApolloCrossDev/Compilers/GCC-6.50-Dev
AP_CC ?= $(firstword $(wildcard $(PREFIX)/bin/m68k-amigaos-gcc) m68k-amigaos-gcc)
MODULES = Trackdisk_Apollo
# apollo_b.h (pure parts) and apollo_prefswin.h (Test/Revert), shared by the ApolloOS modules
AP_INCS = ../../common
include $(UNIPREFS_SDK)/module.mk
