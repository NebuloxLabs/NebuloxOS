"""Check the UTF-8 UI source tree for the Windows-1252 round-trip regression."""
import re
import sys
from pathlib import Path


def windows_character(byte):
    try:
        return bytes([byte]).decode("cp1252")
    except UnicodeDecodeError:
        return chr(byte)


def character_range(first, last):
    return "[" + re.escape("".join(windows_character(byte) for byte in range(first, last + 1))) + "]"


continuation = character_range(0x80, 0xBF)
mojibake = re.compile(
    character_range(0xC2, 0xDF) + continuation + "|"
    + character_range(0xE0, 0xEF) + continuation + "{2}|"
    + character_range(0xF0, 0xF4) + continuation + "{3}"
)
windows_bytes = {windows_character(byte): byte for byte in range(256)}


def transcode(match):
    try:
        return bytes(windows_bytes[character] for character in match.group()).decode("utf-8")
    except UnicodeDecodeError:
        return match.group()


def errors(text):
    for match in mojibake.finditer(text):
        # The Spanish character repertoire contains this intentional adjacent pair.
        if match.group() == "\u00d1\u00bf" and text[match.start() - 2:match.end() + 1] == "\u00da\u00dc\u00d1\u00bf\u00a1":
            continue
        if transcode(match) != match.group():
            yield match


def source_files(root):
    for directory in ("Gepatchter-Quellbaum/source", "Build-Eingaben/NEBULOX/native",
                      "Build-Eingaben/NEBULOX/localization"):
        yield from sorted(path for path in (root / directory).rglob("*")
                          if path.suffix in {".cpp", ".hpp", ".inc", ".c", ".h"})


def main():
    root = Path(__file__).resolve().parents[1] / "src/h/RC4"
    assert not list(errors("NEBUL\u00d8X: \u00c4\u00d6\u00dc\u00e4\u00f6\u00fc\u00df \u2212 \u00b7"))
    assert list(errors("Ausw\u00c3\u00a4hlen / \u00e2\u02c6\u2019"))
    failures = 0
    files = list(source_files(root))
    for path in files:
        try:
            text = path.read_bytes().decode("utf-8-sig")
        except UnicodeDecodeError as error:
            print(f"{path}: invalid UTF-8 at byte {error.start}")
            failures += 1
            continue
        for match in errors(text):
            line = text.count("\n", 0, match.start()) + 1
            print(f"{path}:{line}: Windows-1252 mojibake {ascii(match.group())}")
            failures += 1
    print(f"UI encoding: {len(files)} source files, {failures} failures")
    return int(not files or failures != 0)


if __name__ == "__main__":
    sys.exit(main())
