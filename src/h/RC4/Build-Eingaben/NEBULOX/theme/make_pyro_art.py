"""Convert NebuloxLabs' supplied PYRØ PNG into the two fixed SD resources."""
from argparse import ArgumentParser
from pathlib import Path
from PIL import Image, ImageOps

from make_character_art import BACKGROUND, THUMB, digest, encode

p = ArgumentParser(description=__doc__)
p.add_argument("source", type=Path)
p.add_argument("--out", type=Path, default=Path(__file__).parent / "pyro-assets")
p.add_argument("--header", type=Path, default=Path(__file__).parent / "pyro_asset_checks.hpp")
args = p.parse_args()
args.out.mkdir(parents=True, exist_ok=True)
original = digest(args.source)
with Image.open(args.source) as image:
    if image.format != "PNG":
        p.error("Expected the supplied PYRØ PNG")
    art = ImageOps.fit(image.convert("RGB"), BACKGROUND, Image.Resampling.LANCZOS)
checks = {}
for name, image in (("wallpaper", art), ("preview", art.resize(THUMB, Image.Resampling.LANCZOS))):
    target = args.out / (name + ".jpg")
    checks[name] = encode(image, target)
    print(f"{target.name} {digest(target)} {target.stat().st_size} bytes")
assert digest(args.source) == original
print("Original SHA-256", original)
args.header.write_text(
    "#pragma once\n#include <cstdint>\n\nnamespace pyro_assets {\n" +
    "".join(f"inline constexpr std::uint32_t {name}Crc = {crc};\n" for name, crc in checks.items()) +
    "} // namespace pyro_assets\n", encoding="ascii", newline="\n")
