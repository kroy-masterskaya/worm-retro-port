"""Convert the shared Wasm binary into a C initializer for offline executables."""
from pathlib import Path
import sys

module, output = map(Path, sys.argv[1:])
data = module.read_bytes()
lines = [", ".join(f"0x{byte:02x}" for byte in data[i:i+12])
         for i in range(0, len(data), 12)]
output.write_text("static const unsigned char worm_module[] = {\n    "
                  + ",\n    ".join(lines) + "\n};\n", encoding="ascii")
