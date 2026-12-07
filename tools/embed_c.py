"""Convert the shared Wasm binary into a C initializer for offline executables."""
# Операции с путями и бинарными файлами.
from pathlib import Path
# Источник аргументов командной строки.
import sys

# Первый аргумент — WASM-файл, второй — выходной заголовок C.
module, output = map(Path, sys.argv[1:])
# Читаем байткод без перекодирования.
data = module.read_bytes()
# На каждой строке будущего массива записываем до двенадцати шестнадцатеричных байтов.
lines = [", ".join(f"0x{byte:02x}" for byte in data[i:i+12])
         # Переходим к следующей группе по двенадцать байтов.
         for i in range(0, len(data), 12)]
# Строим объявление константного массива C, в который войдут байты WASM.
output.write_text("static const unsigned char worm_module[] = {\n    "
                  # Соединяем группы запятыми, закрываем массив и сохраняем заголовок.
                  + ",\n    ".join(lines) + "\n};\n", encoding="ascii")
