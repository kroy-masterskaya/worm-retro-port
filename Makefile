CC ?= cc
ZIG ?= zig
PYTHON ?= python3
NODE ?= node

RULES = build/gen/worm.c
WASM = build/gen/worm.wasm
VENDOR = vendor/wasm3/source
VM_NAMES = bind code compile core deterministic env exec function info module parse snapshot validate xxh64
VM = $(foreach name,$(VM_NAMES),$(VENDOR)/m3_$(name).c)
HEADERS = src/interface.h src/engine.h $(wildcard $(VENDOR)/*.h)
HOST = src/engine.c src/terminal.c
HOST_FLAGS = -std=gnu11 -O2 -Isrc -Ibuild/gen -I$(VENDOR)

.PHONY: all linux windows web test clean
all: linux windows web
linux: build/linux/worm
windows: build/windows/Worm.exe
web: build/web/Worm.html

$(RULES): upstream/worm.c patches/worm.patch
	@mkdir -p $(@D)
	patch --batch -o $@ $< patches/worm.patch

$(WASM): $(RULES) src/interface.h
	$(ZIG) cc -target wasm32-freestanding -std=c11 -Oz -Wall -Wextra -Werror -nostdlib -Isrc \
	  -Wl,--no-entry -Wl,--export=worm_init -Wl,--export=worm_step \
	  -Wl,--export=worm_turn -Wl,--export=worm_read -Wl,--export=worm_board $< -o $@

build/gen/module.h: $(WASM) tools/embed_c.py
	$(PYTHON) tools/embed_c.py $< $@

build/linux/worm: $(HOST) $(VM) $(HEADERS) build/gen/module.h
	@mkdir -p $(@D)
	$(CC) $(HOST_FLAGS) $(HOST) $(VM) -lm -o $@

build/windows/Worm.exe: $(HOST) $(VM) $(HEADERS) build/gen/module.h
	@mkdir -p $(@D)
	$(ZIG) cc -target x86-windows-gnu $(HOST_FLAGS) $(HOST) $(VM) -lm -o $@

build/web/Worm.html: $(WASM) web/index.html tools/embed.py
	@mkdir -p $(@D)
	$(PYTHON) tools/embed.py web/index.html $< $@

test: linux web
	$(NODE) tests/spec.mjs $(WASM) build/linux/worm build/web/Worm.html

clean:
	rm -rf build
