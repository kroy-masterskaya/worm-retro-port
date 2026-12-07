# Компилятор нативной Linux-сборки. Его можно переопределить при вызове make.
CC ?= cc
# Zig используется как C-компилятор для Windows и WebAssembly.
ZIG ?= zig
# Python запускает скрипты встраивания байткода.
PYTHON ?= python3
# Node.js запускает тесты JavaScript и WebAssembly.
NODE ?= node

# Полный исходник правил после применения патча к коду NetBSD.
RULES = build/gen/worm.c
# Общий байткод правил для всех трёх платформ.
WASM = build/gen/worm.wasm
# Папка исходников стороннего интерпретатора.
VENDOR = vendor/wasm3/source
# Набор частей wasm3, которые нужны нативной оболочке.
VM_NAMES = bind code compile core deterministic env exec function info module parse snapshot validate xxh64
# Из коротких имён получаем пути к исходным файлам wasm3.
VM = $(foreach name,$(VM_NAMES),$(VENDOR)/m3_$(name).c)
# Изменение любого из этих заголовков запускает пересборку нативной версии.
HEADERS = src/interface.h src/engine.h $(wildcard $(VENDOR)/*.h)
# Нативный мост к модулю и консольный интерфейс.
HOST = src/engine.c src/terminal.c
# Выбираем стандарт C, оптимизацию и каталоги поиска заголовков.
HOST_FLAGS = -std=gnu11 -O2 -Isrc -Ibuild/gen -I$(VENDOR)

# Эти цели обозначают действия, а не файлы с такими именами.
.PHONY: all linux windows web test clean
# Общая цель запускает сборку трёх вариантов.
all: linux windows web
# Цель linux собирает нативный исполняемый файл.
linux: build/linux/worm
# Цель windows собирает консольное приложение Windows x86.
windows: build/windows/Worm.exe
# Цель web собирает один автономный HTML-файл.
web: build/web/Worm.html

# Повторно применяем патч, если меняется исходный файл или список изменений.
$(RULES): upstream/worm.c patches/worm.patch
	@mkdir -p $(@D)
	patch --batch -o $@ $< patches/worm.patch

# Компилируем адаптированные правила на C в один модуль WebAssembly.
$(WASM): $(RULES) src/interface.h
	$(ZIG) cc -target wasm32-freestanding -std=c11 -Oz -Wall -Wextra -Werror -nostdlib -Isrc \
	  -Wl,--no-entry -Wl,--export=worm_init -Wl,--export=worm_step \
	  -Wl,--export=worm_turn -Wl,--export=worm_read -Wl,--export=worm_board $< -o $@

# Создаём заголовок C, чтобы Linux и Windows запускались с одним исполняемым файлом.
build/gen/module.h: $(WASM) tools/embed_c.py
	$(PYTHON) tools/embed_c.py $< $@

# Компилируем терминальную оболочку и интерпретатор для Linux.
build/linux/worm: $(HOST) $(VM) $(HEADERS) build/gen/module.h
	@mkdir -p $(@D)
	$(CC) $(HOST_FLAGS) $(HOST) $(VM) -lm -o $@

# Кросс-компилируем тот же терминальный код для Windows x86.
build/windows/Worm.exe: $(HOST) $(VM) $(HEADERS) build/gen/module.h
	@mkdir -p $(@D)
	$(ZIG) cc -target x86-windows-gnu $(HOST_FLAGS) $(HOST) $(VM) -lm -o $@

# Вставляем общий модуль в шаблон страницы.
build/web/Worm.html: $(WASM) web/index.html tools/embed.py
	@mkdir -p $(@D)
	$(PYTHON) tools/embed.py web/index.html $< $@

# Перед проверками подготавливаем нативный Linux-файл и автономный HTML.
test: linux web
	$(NODE) tests/spec.mjs $(WASM) build/linux/worm build/web/Worm.html

# Удаляем только каталог, в котором находятся результаты сборки.
clean:
	rm -rf build
