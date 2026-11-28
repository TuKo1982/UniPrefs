# DefBrowser.module alone: make here, or make -C modules/Other/DefBrowser from UniPrefs' top
UNIPREFS_SDK ?= ../../../..
PREFIX ?= $(HOME)/ApolloCrossDev/Compilers/GCC-6.50-Dev
AP_CC ?= $(firstword $(wildcard $(PREFIX)/bin/m68k-amigaos-gcc) m68k-amigaos-gcc)
MODULES = DefBrowser
# DefBrowser's own sources (its 1.4 release, commit 7d23e12), linked into the
# module as they are; its catalog header and built-in browser list generated
DB_SRC := model integrate textfix browserdb locale bases
DB_OBJS = $(addprefix $(AP_OBJ)/,$(addsuffix .o,$(DB_SRC)))
AP_EXTRA_DefBrowser = $(DB_OBJS) $(AP_OBJ)/db_builtin.o
include $(UNIPREFS_SDK)/module.mk

$(AP_OBJ)/locale_strings.h: DefBrowser.cd catgen.py | $(AP_OBJ)
	python3 catgen.py header $< $@
$(AP_OBJ)/db_builtin.c: browsers.db | $(AP_OBJ)
	{ echo '/* generated from browsers.db - do not edit */'; \
	  echo 'const char db_builtin[] = {'; xxd -i < $<; echo ', 0 };'; } > $@
$(DB_OBJS): $(AP_OBJ)/%.o: %.c $(wildcard *.h) $(AP_OBJ)/locale_strings.h
	$(AP_CC) -O2 $(AP_CPU) -noixemul -fno-common -Wall -Wno-pointer-sign -fomit-frame-pointer -I. -Iopenurl-sdk -I$(AP_OBJ) \
	    -I$(AP_INC) -c -o $@ $<
$(AP_OBJ)/db_builtin.o: $(AP_OBJ)/db_builtin.c
	$(AP_CC) -O2 $(AP_CPU) -noixemul -c -o $@ $<
$(AP_OBJ)/DefBrowser.o: $(AP_OBJ)/locale_strings.h
$(AP_OBJ)/DefBrowser.o: AP_MODCFLAGS += -I. -Iopenurl-sdk -I$(AP_OBJ)
