# The modules, one drawer each with its own Makefile, in one drawer per OS (user 29.11.2026).
# make, make check, make clean here do it in every drawer; one module alone:
# make -C <group>/<Name> (or make inside it).
DIRS = $(patsubst %/Makefile,%,$(wildcard */*/Makefile))

all check clean:
	@for d in $(DIRS); do $(MAKE) --no-print-directory -C $$d $(filter-out all,$@) || exit 1; done

.PHONY: all check clean
