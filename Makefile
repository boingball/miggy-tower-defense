CROSS_CC ?= m68k-amigaos-gcc
HOST_CC ?= cc
CFLAGS ?= -O2 -m68020-60 -Wall -Wextra -Wno-misleading-indentation
.PHONY: all adf test art
# The tower and enemy pixel art (src/art.h is generated and committed).
art:
	python3 tools/make_art.py
all: build/MiggyTD
adf: build/MiggyTD.adf
build/MiggyTD: src/native.c src/art.h src/defense.c src/defense.h src/board.S src/board.planar src/brand.h src/brand_data.c
	mkdir -p build
	$(CROSS_CC) $(CFLAGS) -noixemul -s -o $@ src/native.c src/defense.c src/brand_data.c src/board.S
build/MiggyTD.adf: build/MiggyTD tools/mkadf.py icons/MiggyTD.info
	python3 tools/mkadf.py $@ MiggyTD $< icons/MiggyTD.info
test: build/test_defense
	$<
build/test_defense: tests/test_defense.c src/defense.c src/defense.h
	mkdir -p build
	$(HOST_CC) -O2 -Wall -Wextra -Isrc -o $@ tests/test_defense.c src/defense.c
