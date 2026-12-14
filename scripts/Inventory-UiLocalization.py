"""Inventory string literals reaching known NEBULØX UI calls, independent of language clues."""
import argparse
import importlib.util
import json
from pathlib import Path
import re

script = Path(__file__).with_name("Check-Localization.py")
spec = importlib.util.spec_from_file_location("catalog_audit", script)
audit = importlib.util.module_from_spec(spec)
spec.loader.exec_module(audit)

SOURCE = script.parents[1] / "src/h/RC4"
NATIVE = SOURCE / "Build-Eingaben/NEBULOX/native"
CPP = SOURCE / "Gepatchter-Quellbaum/source"
# Argument indices for product-owned text. The generic "row" and "command"
# wrappers intentionally yield some review candidates from unrelated overloads.
CALLS = {
    "label": (0,), "centered": (0,), "wrappedLabel": (0,), "viewTitle": (0,),
    "wrappedTitle": (0,), "localized": (0,), "notice": (0,), "infoLine": (0, 1),
    "refButton": (1,), "transferButton": (1,), "row": (0, 1, 2), "command": (1,),
}
CALL = re.compile(r"\b(" + "|".join(CALLS) + r")\s*\(")
# These local variables and arrays feed the same UI helpers indirectly.
ASSIGNMENT = re.compile(r"\b(label|heading|title|connection|panes|tools)\s*(?:\[\s*\]\s*\{([^}]+)\}|=([^;]*);)")
MARKER = re.compile(r"\{[0-3]\}")


def spans(text, start):
    """Split a call's arguments using a mask with comments and strings removed."""
    pairs = {"(": ")", "[": "]", "{": "}"}
    result = []
    stack = [")"]
    for end in range(start, len(text)):
        char = text[end]
        if char in pairs:
            stack.append(pairs[char])
        elif char in pairs.values():
            if stack[-1] != char:
                return []
            stack.pop()
            if not stack:
                return result + [(start, end)]
        elif char == "," and len(stack) == 1:
            result.append((start, end))
            start = end + 1
    return []


def missing_ui_strings():
    errors = []
    directories = NATIVE.parent / "localization"
    catalog = audit.load_catalog(directories / "catalog.inc", False, errors)
    patterns = audit.load_catalog(directories / "patterns.inc", True, errors)
    if errors:
        raise ValueError(errors)
    known = catalog.keys() | patterns.keys()
    pattern_segments = {part for key in patterns for part in MARKER.split(key)}
    found = {}
    for folder in (CPP, NATIVE):
        for path in sorted(folder.rglob("*")):
            if path.suffix not in {".cpp", ".hpp", ".inc", ".c", ".h"}:
                continue
            text = path.read_text(encoding="utf-8-sig")
            mask = audit.TOKENS.sub(lambda match: re.sub(r"[^\n]", " ", match[0]), text)
            def record(start, end, source):
                for literal in audit.TOKENS.finditer(text, start, end):
                    if not literal["literal"]:
                        continue
                    try:
                        value = json.loads(literal["literal"])
                    except json.JSONDecodeError:
                        continue
                    if not any(char.isalpha() for char in value) or value in pattern_segments:
                        continue
                    tail = text[literal.end():end].lstrip()
                    needs_pattern = tail.startswith("+") and value.endswith((" ", "·", ":"))
                    if value in known and not needs_pattern:
                        continue
                    location = f"{path.relative_to(SOURCE).as_posix()}:{text.count(chr(10), 0, literal.start()) + 1}"
                    found.setdefault(value, []).append((source, location))

            for match in CALL.finditer(mask):
                arguments = spans(mask, match.end())
                if not arguments:
                    continue
                call = match[1]
                plain_data = any(re.search(r"Content::(?:Verbatim|LanguageName)", text[a:b])
                                 for a, b in arguments)
                if plain_data:
                    continue
                for index in CALLS[call]:
                    if index < len(arguments):
                        record(*arguments[index], call)
            for match in ASSIGNMENT.finditer(mask):
                record(*match.span(2 if match[2] is not None else 3), match[1])
    return found


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--json", type=Path, required=True)
    args = parser.parse_args()
    candidates = missing_ui_strings()
    args.json.write_text(json.dumps(candidates, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"{len(candidates)} uncatalogued UI-call candidates, including proper names and technical data")
