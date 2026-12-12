"""Produce the in-game 16:9 art and the small lazy-loaded character atlas."""
from argparse import ArgumentParser
from hashlib import file_digest
from pathlib import Path
from zlib import crc32

from PIL import Image, ImageOps

SOURCES = {
    "noxi_pixel": "noxi_pixel.png",
    "noxi_3d": "noxi_3d.png",
    "vyra_magic": "vyra_magic.png",
    "kobalt_cyber": "kobalt_cyber.png",
    "lumi_fantasy": "lumi_fantas.png",
}
ROOT = Path(__file__).resolve().parent
BACKGROUND = (1280, 720)
THUMB = (256, 144)
LIMIT = 384 * 1024


def digest(path):
    with path.open("rb") as stream:
        return file_digest(stream, "sha256").hexdigest()


def encode(image, path):
    image.save(path, format="JPEG", quality=89, subsampling=0, optimize=True)
    if path.stat().st_size > LIMIT:
        image.save(path, format="JPEG", quality=87, subsampling=2, optimize=True)
    if path.stat().st_size > LIMIT:
        raise ValueError(f"{path.name} exceeds the runtime limit")
    return f"0x{crc32(path.read_bytes()):08X}u"


def prepare(sources, output):
    output.mkdir(parents=True, exist_ok=True)
    atlas = Image.new("RGB", (THUMB[0] * 3, THUMB[1] * 2), (8, 24, 47))
    checks = {}
    manifest = ["# Character Edition · Ressourcenmanifest", "",
        "Charakter-PNGs von NebuloxLabs zur Integration in den lokalen Entwicklungsstand bereitgestellt.",
        "Die Weitergabe außerhalb des Entwicklungsstands bedarf der Freigabe durch den Rechteinhaber.",
        "Die Konzeptübersicht wird ausschließlich als Designreferenz verwendet.", "",
        "| Original | SHA-256 Original | Ressource | SHA-256 Ressource | Byte |", "| --- | --- | --- | --- | --- |"]
    for i, (slug, filename) in enumerate(SOURCES.items()):
        source = sources / filename
        path = output / f"{slug}.jpg"
        with Image.open(source) as image:
            if image.format != "PNG":
                raise ValueError(f"{source.name} is not a PNG")
            art = ImageOps.fit(image.convert("RGB"), BACKGROUND, Image.Resampling.LANCZOS)
        checks[slug] = encode(art, path)
        atlas.paste(art.resize(THUMB, Image.Resampling.LANCZOS),
                    ((i % 3) * THUMB[0], (i // 3) * THUMB[1]))
        manifest.append(f"| {filename} | {digest(source)} | {path.name} | {digest(path)} | {path.stat().st_size} |")
    path = output / "character_previews.jpg"
    checks["character_previews"] = encode(atlas, path)
    manifest.append(f"| 5 optimierte Hintergründe | — | {path.name} | {digest(path)} | {path.stat().st_size} |")
    manifest.extend(["", f"Konzeptübersicht (nur Referenz): `{digest(sources / 'character_design_reference.png')}`.",
        "Hintergründe 1280 × 720, Atlas 768 × 288. Expliziter 16:9-Zuschnitt ohne Streckung.", ""])
    return checks, "\n".join(manifest)


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("sources", type=Path)
    parser.add_argument("--assets", type=Path, default=ROOT / "assets")
    parser.add_argument("--checksums", type=Path, default=ROOT / "character_asset_checks.hpp")
    parser.add_argument("--manifest", type=Path, required=True)
    options = parser.parse_args()
    checks, manifest = prepare(options.sources, options.assets)
    lines = ["#pragma once", "#include <cstdint>", "", "namespace themes::art {"]
    lines += [f"inline constexpr std::uint32_t {slug} = {value};" for slug, value in checks.items()]
    lines += ["} // namespace themes::art", ""]
    options.checksums.write_text("\n".join(lines), encoding="utf-8", newline="\n")
    options.manifest.write_text(manifest, encoding="utf-8", newline="\n")
