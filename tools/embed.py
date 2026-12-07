"""Embed the executable module so the browser build opens from file://."""
import base64
import pathlib
import sys

template, module, output = map(pathlib.Path, sys.argv[1:])
page = template.read_text(encoding="utf-8")
assert page.count("__WORM_WASM__") == 1
output.write_text(page.replace("__WORM_WASM__", base64.b64encode(module.read_bytes()).decode("ascii")), encoding="utf-8")
