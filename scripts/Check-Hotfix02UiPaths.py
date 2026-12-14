"""Trace Hotfix 02 screen paths and generate host checks from production UI sources."""
import argparse
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "src/h/RC4"
CPP = SOURCE / "Gepatchter-Quellbaum/source"
NATIVE = SOURCE / "Build-Eingaben/NEBULOX/native"
STRING = r'"(?:\\.|[^"\\])*"'

PANE_TEXTS = {
    "Datum & Uhrzeit": ("Date & time", "Fecha y hora", "Data i godzina", "Дата и время"),
    "Datenverwaltung": ("Data management", "Gestión de datos", "Zarządzanie danymi", "Управление данными"),
}
TRANSFER_TEXTS = (
    ("Send", "Select", "Speicherdaten senden", "Send save data", "Enviar datos de guardado",
     "Wyślij dane zapisu", "Отправить сохранения"),
    ("Receive", "Receive", "Speicherdaten empfangen", "Receive save data", "Recibir datos de guardado",
     "Odbierz dane zapisu", "Получить сохранения"),
    ("History", "History", "Transferverlauf", "Transfer history", "Historial de transferencias",
     "Historia transferów", "История передач"),
)


def read(path):
    return path.read_text(encoding="utf-8-sig")


def match(text, pattern):
    result = re.search(pattern, text)
    if not result:
        raise ValueError(f"Production render path unavailable: {pattern}")
    return result


def decode(token):
    return json.loads(token)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=ROOT / "tests/Hotfix02Generated.inc")
    args = parser.parse_args()
    dashboard = read(CPP / "main.cpp")
    graphics = read(CPP / "graphics.cpp")
    graphics_header = read(CPP / "graphics.hpp")
    updates = read(NATIVE / "home_update_panel.inc")
    transfer = read(NATIVE / "save_transfer_panel.inc")
    backup = read(NATIVE / "expansion_panel.inc")

    # The fixture compiles the very expression used before the render cache and
    # confirms that the call sites still reach it as Interface text.
    for sink in ("label", "centered"):
        match(graphics_header, rf"void {sink}\([^;]+Content content = Content::Interface\);")
        match(graphics, rf"void Graphics::{sink}\([^{{]+\{{\s*const Text\* item = renderText\(value,")
    match(dashboard, r"if \(icon < 0\) ui_\.centered\(label, [^\n]+ 22, color\);")
    match(dashboard, r"ui_\.label\(label, box\.x \+ 49,[^\n]+ box\.w - 60\);")
    renderer = match(graphics, r"Graphics::renderText\([^}]+?\bconst auto value = ([^;]+);")[1]
    fixtures = []

    def fixture(path, actual, source_language, translations):
        if actual != source_language:
            raise ValueError(f"{path}: expected source {source_language!r}, found {actual!r}")
        fixtures.append((path, actual, (source_language, *translations)))

    panes = match(dashboard, r"void settingsView\(\) \{\s*constexpr const char\* panes\[\]\{([^}]+)\};")[1]
    pane_keys = {decode(token) for token in re.findall(STRING, panes)}
    match(dashboard, r"sidebar\(panes, settingsPane_, \{39, 84, 307, 566\}, icons\);")
    match(dashboard, r"refButton\(item, names\[i\], action,")
    match(dashboard, r"ui_\.label\(panes\[settingsPane_\], x, 104, 26, White, 791\);")
    for key, translations in PANE_TEXTS.items():
        if key not in pane_keys:
            raise ValueError(f"Settings sidebar is missing {key}")
        for path in ("Settings sidebar", "Settings heading"):
            fixture(path, key, key, translations)

    install = decode(match(updates, rf"case InstallOnline: label = ({STRING}); break;")[1])
    match(updates, r"if \(control\.enabled\) refButton\(box, label, Action::ReleaseCheck,")
    match(updates, r"else \{\s*ui_\.panel\(box\);\s*ui_\.centered\(label, \{box\.x \+ 8, box\.y, box\.w - 16, box\.h\}, 18, Muted\);")
    for path in ("Enabled install action", "Disabled install action"):
        fixture(path, install, "Update installieren",
                ("Install update", "Instalar actualización", "Zainstaluj aktualizację", "Установить обновление"))

    match(dashboard, r"ui_\.label\(text, area\.x \+ 9, area\.y \+ 5, 18, active \? Cyan : White, labelWidth\);")
    for index, key, translations in (
        (2, "Spieleansicht", ("Game view", "Vista de juegos", "Widok gier", "Вид списка игр")),
        (5, "Hintergrundbild", ("Wallpaper", "Fondo de pantalla", "Tapeta", "Обои")),
    ):
        fixture("Display preference label", decode(match(dashboard, rf"\brow\({index}, ({STRING}),")[1]), key, translations)

    match(transfer, r"refButton\(box, title, Action::SaveTransfer, row, column, -1, transferParameter")
    match(transfer, r"ui_\.label\(heading, 120, 85, 34, White, 873\);")
    for action, view, key, *translations in TRANSFER_TEXTS:
        buttons = re.findall(rf"transferButton\(\{{[^}}]+\}}, ({STRING}), TransferButton::{action},", transfer)
        if len(buttons) != 2:
            raise ValueError(f"Missing settings or dialog button for {action}")
        for path, token in zip(("Data settings action", "Transfer dialog action"), buttons):
            fixture(path, decode(token), key, translations)
        heading = match(transfer, rf"case TransferView::{view}: heading = (?:transferBackup_ \? {STRING} : )?({STRING});")[1]
        fixture("Transfer heading", decode(heading), key, translations)

    match(backup, r"refButton\(box, label, Action::ExpansionBackupCommand,")
    all_actions = re.findall(rf"\bcommand\(\{{[^}}]+\}}, ({STRING}), \d+, \d+, BackupAction::All\);", backup)
    if len(all_actions) != 2:
        raise ValueError("Both Backup Center layouts must use the localized All action")
    for token in all_actions:
        fixture("Backup Center selection", decode(token), "Alle", ("All", "Todo", "Wszystko", "Все"))

    pid = decode(match(dashboard, rf"std::string process = missionStatus_\.pid \? ({STRING}) \+ std::to_string\(missionStatus_\.pid\)")[1])
    match(dashboard, r'std::snprintf\(code, sizeof\(code\), " \(0x%08X\)", missionStatus_\.processResult\);\s*process \+= code;')
    match(dashboard, r'infoLine\("Systemprozess", process, x, 295, 747\);')
    match(dashboard, r"ui_\.label\(value, x \+ 287, y, 22, White, width - 287\);")
    for suffix in ("130", "130 (0x0000002A)"):
        fixture("Controller Center PID", pid + suffix, "Erkannt · PID " + suffix,
                tuple(prefix + suffix for prefix in ("Detected · PID ", "Detectado · PID ",
                                                    "Wykryto · PID ", "Обнаружен · PID ")))
    fixture("Controller Center result", "Nicht bestätigt (0x0000002A)", "Nicht bestätigt (0x0000002A)",
            ("Unconfirmed (0x0000002A)", "Sin confirmar (0x0000002A)",
             "Niepotwierdzone (0x0000002A)", "Не подтверждено (0x0000002A)"))
    match(dashboard, r'infoLine\("Verbindung",')
    fixture("Network connection", decode(match(dashboard, rf"case Connection::Wifi: connection = ({STRING});")[1]), "WLAN verbunden",
            ("Wi-Fi connected", "Wi-Fi conectado", "Połączono z Wi-Fi", "Wi-Fi подключён"))

    quote = lambda value: json.dumps(value, ensure_ascii=False)
    lines = [
        "// Generated from production screen inputs by Check-Hotfix02UiPaths.py.",
        "std::string_view renderInterfaceText(std::string_view original, localization::Language language_,",
        "                                     localization::Content content, std::string& scratch) {",
        "    using Content = localization::Content;",
        f"    return {renderer};",
        "}",
        "constexpr Hotfix02Case hotfix02Cases[]{",
    ]
    for path, observed, expected in fixtures:
        row = ", ".join(quote(value) for value in expected)
        lines.append(f"    {{{quote(path)}, {quote(observed)}, {{{row}}}}},")
    lines.append("};")
    args.output.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"{len(fixtures)} actual UI paths captured, including the runtime render expression.")


if __name__ == "__main__":
    main()
