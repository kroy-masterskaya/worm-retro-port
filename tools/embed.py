"""Embed the executable module so the browser build opens from file://."""
# Кодирование байтов в текст для встраивания в HTML.
import base64
# File Path используется для чтения шаблона, модуля и записи результата.
import pathlib
# Аргументы командной строки передаются в sys.argv.
import sys

# Преобразуем три аргумента сборки в пути к файлам.
template, module, output = map(pathlib.Path, sys.argv[1:])
# Читаем HTML-шаблон вместе с русским текстом.
page = template.read_text(encoding="utf-8")
# Проверяем, что в шаблоне ровно одно место для вставки модуля.
assert page.count("__WORM_WASM__") == 1
# Кодируем WASM в Base64, заменяем метку и записываем автономную страницу.
output.write_text(page.replace("__WORM_WASM__", base64.b64encode(module.read_bytes()).decode("ascii")), encoding="utf-8")
