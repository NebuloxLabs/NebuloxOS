"""Measure selected UI strings with NEBULØX's embedded fallback font."""
import json
from pathlib import Path
import re
from struct import unpack_from
import sys

root = Path(__file__).resolve().parents[1]
folder = root / "src/h/RC4/Build-Eingaben/NEBULOX/localization"
font = bytes(int(value, 16) for value in re.findall(r"0x([0-9a-f]{2})", (folder / "fallback_font.inc").read_text()))
tables = {}
for offset in range(12, 12 + 16 * unpack_from(">H", font, 4)[0], 16):
    name, _, table, length = unpack_from(">4sIII", font, offset)
    tables[name] = font[table:table + length]
cmap = tables[b"cmap"]
formats = [unpack_from(">HHI", cmap, offset)[2]
           for offset in range(4, 4 + 8 * unpack_from(">H", cmap, 2)[0], 8)]
u16 = lambda data, offset: unpack_from(">H", data, offset)[0]
format4 = next(offset for offset in formats if u16(cmap, offset) == 4)
segment_count = u16(cmap, format4 + 6) // 2
ends = format4 + 14
starts = ends + 2 * segment_count + 2
deltas = starts + 2 * segment_count
ranges = deltas + 2 * segment_count
metrics = u16(tables[b"hhea"], 34)
units = u16(tables[b"head"], 18)


def glyph(character):
    code = ord(character)
    for i in range(segment_count):
        if code > u16(cmap, ends + 2 * i):
            continue
        start = u16(cmap, starts + 2 * i)
        if code < start:
            return 0
        delta = u16(cmap, deltas + 2 * i)
        address = ranges + 2 * i
        distance = u16(cmap, address)
        if not distance:
            return (code + delta) & 0xFFFF
        value = u16(cmap, address + distance + 2 * (code - start))
        return (value + delta) & 0xFFFF if value else 0
    return 0


samples = {
    "Datum & Uhrzeit": (18, 221),
    "Datenverwaltung": (18, 221),
    "Update installieren": (22, 370),
    "Hintergrundbild": (18, 243),
    "Spieleansicht": (18, 243),
    "Speicherdaten senden": (22, 373),
    "Speicherdaten empfangen": (22, 375),
    "Transferverlauf": (22, 782),
    "Alle": (22, 129),
    "Steuerkreuz / Stick  Navigieren     A  Auswählen     B  Zurück": (18, 745),
    "+  Schnellmenü": (18, 231),
    "HOME-Start bestätigen": (24, 361),
    "Neuere öffentliche Version": (18, 290),
    "Datum & Uhrzeit einstellen": (24, 336),
    "Datum und Uhrzeit automatisch einstellen · Ein": (24, 684),
    "Datum und Uhrzeit automatisch einstellen · Aus": (24, 684),
    "Zeitzonen suchen": (24, 228),
    "Neue Zeitzone: ": (22, 790),
    "A  Auswählen     B  Zurück": (18, 600),
}
catalog = {}
for line in (folder / "catalog.inc").read_text(encoding="utf-8").splitlines():
    key, *translations = (json.loads(value) for value in re.findall(r'"(?:\\.|[^"\\])*"', line))
    catalog[key] = [key, *translations]
languages = ("de", "en", "es", "pl", "ru")
failed = 0
for key, (size, width) in samples.items():
    measurements = []
    for language, value in zip(languages, catalog[key]):
        glyphs = [glyph(character) for character in value]
        missing = {character for character, glyph_id in zip(value, glyphs) if not glyph_id}
        advance = sum(u16(tables[b"hmtx"], min(index, metrics - 1) * 4) for index in glyphs)
        pixels = round(advance * size / units, 1)
        if missing or pixels > width:
            failed += 1
        measurements.append(f"{language}={pixels}/{width}" + (f" missing={ascii(sorted(missing))}" if missing else ""))
    print(f"{key}: {', '.join(measurements)}")
print(f"{len(samples) * len(languages)} sample measurements, {failed} findings. Switch rendering remains untested.")
sys.exit(bool(failed))
