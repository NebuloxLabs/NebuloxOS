"""Audit NEBULØX localization catalogs and flag C++ UI text for review."""
import argparse
import json
import re
from collections import defaultdict
from pathlib import Path

LANGUAGES = ("en", "es", "pl", "ru")
LITERAL = r'"(?:\\.|[^"\\])*"'
ROW = re.compile(r"\{\s*(" + LITERAL + r"),\s*\{(.*)\}\},")
FORMAT_MARKER = re.compile(r"\{([0-3])\}")
PRINTF = re.compile(r"%(?:0?\d+)?(?:ll|l|z)?[disuxX]")
TOKENS = re.compile(r"//[^\n]*|/\*.*?\*/|R\"(?P<delimiter>[^\s()\\]{0,16})\(.*?\)(?P=delimiter)\"|(?P<literal>" + LITERAL + r")", re.S)
GERMAN = re.compile(
    r"[äöüÄÖÜß]|\b(?:und|oder|bitte|keine[rmns]?|nicht|wurde[n]?|konnte[n]?|"
    r"prüfen|erforderlich|auswählen|aktiviert|deaktiviert|fehlgeschlagen|wiederherstellen|"
    r"löschen|gespeichert|verbunden|gefunden|zurück|warten|schutz|dauerhaft|einrichtung)\b",
    re.I,
)
DIRECT_UI = re.compile(r"\b(?:label|wrappedLabel|notice|refButton|infoLine|localized|puts)\s*\(")


def load_catalog(path, patterned, errors):
    table = {}
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        row = ROW.fullmatch(line.strip())
        if not row:
            errors.append(f"{path.name}:{number}: invalid row")
            continue
        key = json.loads(row[1])
        values = [json.loads(value) for value in re.findall(LITERAL, row[2])]
        if key in table or len(values) != len(LANGUAGES):
            errors.append(f"{path.name}:{number}: duplicate key or invalid number of columns")
            continue
        markers = set(FORMAT_MARKER.findall(key))
        if patterned and (not markers or any(
            value and set(FORMAT_MARKER.findall(value)) != markers for value in values
        )):
            errors.append(f"{path.name}:{number}: inconsistent placeholders")
        table[key] = values
    if not patterned and list(table) != sorted(table, key=str.encode):
        errors.append(f"{path.name}: ordering required by the runtime lookup")
    return table


def source_inventory(source_root, catalogs):
    sightings = defaultdict(list)
    candidates = defaultdict(list)
    direct = defaultdict(list)
    verbatim = []
    for folder in ("Gepatchter-Quellbaum/source", "Build-Eingaben/NEBULOX/native"):
        for path in sorted((source_root / folder).rglob("*")):
            if path.suffix not in {".cpp", ".hpp", ".inc", ".c", ".h"}:
                continue
            text = path.read_text(encoding="utf-8-sig")
            relative = path.relative_to(source_root).as_posix()
            for match in TOKENS.finditer(text):
                if not match["literal"]:
                    continue
                try:
                    value = json.loads(match["literal"])
                except json.JSONDecodeError:
                    continue
                if not value:
                    continue
                line = text.count("\n", 0, match.start()) + 1
                position = f"{relative}:{line}"
                index = iter(range(4))
                try:
                    key = PRINTF.sub(lambda _: "{" + str(next(index)) + "}", value)
                except StopIteration:
                    key = value
                if key in catalogs or "{0}" + key in catalogs:
                    key = key if key in catalogs else "{0}" + key
                    sightings[key].append(position)
                elif GERMAN.search(value):
                    candidates[value].append(position)
                if key not in catalogs and DIRECT_UI.search(text[max(0, match.start() - 115):match.start()]):
                    direct[value].append(position)
            verbatim.extend(f"{relative}:{n}" for n, line in enumerate(text.splitlines(), 1)
                            if "Content::Verbatim" in line)
    return sightings, candidates, direct, verbatim


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--json", type=Path)
    parser.add_argument("--check", action="store_true", help="fail if translations are still missing")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1] / "src/h/RC4"
    directory = root / "Build-Eingaben/NEBULOX/localization"
    errors = []
    catalog = load_catalog(directory / "catalog.inc", False, errors)
    patterns = load_catalog(directory / "patterns.inc", True, errors)
    if catalog.keys() & patterns.keys():
        errors.append("Duplicate keys across exact and pattern catalogs")
    combined = catalog | patterns
    used, candidates, direct, verbatim = source_inventory(root, combined)
    missing = {lang: [key for key, row in combined.items() if not row[i].strip()]
               for i, lang in enumerate(LANGUAGES)}
    suspect = {lang: [key for key, row in combined.items() if row[i] == key and GERMAN.search(key)]
               for i, lang in enumerate(LANGUAGES)}
    report = {
        "exact_keys": len(catalog), "pattern_keys": len(patterns), "structure_errors": errors,
        "empty_translations": missing, "same_as_german_review": suspect,
        "possible_unregistered_german": candidates, "unregistered_near_ui_call_review": direct,
        "verbatim_rendering_review": verbatim, "no_literal_reference_review": sorted(combined.keys() - used.keys()),
    }
    if args.json:
        args.json.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"{len(catalog)} exact keys, {len(patterns)} patterns, {len(errors)} structural errors")
    for language in LANGUAGES:
        print(f"{language}: {len(missing[language])} missing, {len(suspect[language])} unchanged German candidates")
    print(f"{len(candidates)} unregistered German candidates, {len(direct)} UI-adjacent literal candidates, "
          f"{len(verbatim)} verbatim call sites")
    for error in errors:
        print(error)
    return int(bool(errors or (args.check and (any(missing.values()) or candidates))))


if __name__ == "__main__":
    raise SystemExit(main())
