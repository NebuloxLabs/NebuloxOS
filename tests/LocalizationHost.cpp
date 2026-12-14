#include "localization.hpp"

#include <cstdlib>
#include <iostream>
#include <string_view>

using localization::Language;
using namespace std::literals;

int checks;
int failures;

void expect(std::string_view actual, std::string_view expected) {
    ++checks;
    if (actual == expected) return;
    ++failures;
    std::cerr << "Expected [" << expected << "], received [" << actual << "]\n";
}

struct Hotfix02Case {
    std::string_view path;
    std::string_view actual;
    std::string_view expected[5];
};

#include "Hotfix02Generated.inc"

int main() {
    const std::string_view names[]{"Deutsch", "English", "Español", "Polski", "Русский"};
    const std::string_view confirm[]{"HOME-Start bestätigt.", "HOME boot confirmed.",
        "Inicio de HOME confirmado.", "Potwierdzono uruchomienie HOME.", "Запуск HOME подтверждён."};
    const std::string_view scan[]{"2 sichtbare WLANs gefunden", "Wi-Fi networks found: 2",
        "Redes Wi-Fi visibles encontradas: 2", "Liczba znalezionych widocznych sieci Wi-Fi: 2",
        "Найдено видимых сетей Wi-Fi: 2"};
    const std::string_view error[]{"Horizon-Übernahme nicht bestätigt (Setzen 0x0007BC74, Lesen 0x00000000).",
        "Horizon change not verified (set 0x0007BC74, read 0x00000000).",
        "Cambio sin confirmar (ajuste 0x0007BC74, lectura 0x00000000).",
        "Nie potwierdzono zmiany (ustawienie 0x0007BC74, odczyt 0x00000000).",
        "Изменение не подтверждено (установка 0x0007BC74, чтение 0x00000000)."};
    for (int i = 0; i < 5; ++i) {
        const auto language = localization::fromPreference(i);
        expect(localization::name(language), names[i]);
        expect(localization::owned(confirm[0], language), confirm[i]);
        expect(localization::owned(scan[0], language), scan[i]);
        expect(localization::owned(error[0], language), error[i]);
        expect(localization::owned("Customer supplied name 123", language), "Customer supplied name 123");
    }
    expect(localization::owned("Release Notes", Language::German), "Versionshinweise");
    expect(localization::owned("Nintendo-Benutzerauswahl öffnen", Language::Spanish), "Abrir selector de usuario de Nintendo");
    expect(localization::owned("A  Auswählen     B  Zurück", Language::Russian), "A  Выбрать     B  Назад");
    expect(localization::owned("NEBULOX HOME 1.0.7.1: Initialisierung fehlgeschlagen.", Language::Spanish),
           "NEBULOX HOME 1.0.7.1: falló la inicialización.");
    expect(localization::owned("Result: 0x0007BC74  Modul: 116  Beschreibung: 990", Language::Polish),
           "Wynik: 0x0007BC74  Moduł: 116  Opis: 990");
    expect(localization::owned("12 Zeitzonen  ·  Seite 2", Language::Russian), "Часовые пояса: 12 · Страница 2");
    expect(localization::name(localization::fromPreference(-1)), "Deutsch");
    expect(localization::name(localization::fromPreference(5)), "Deutsch");
    for (const auto& fixture : hotfix02Cases) {
        for (int i = 0; i < 5; ++i) {
            const auto language = localization::fromPreference(i);
            std::string scratch;
            const auto value = renderInterfaceText(fixture.actual, language,
                                                   localization::Content::Interface, scratch);
            if (value != fixture.expected[i]) std::cerr << fixture.path << " (" << names[i] << ")\n";
            expect(value, fixture.expected[i]);
        }
    }
    std::string scratch;
    expect(renderInterfaceText("Alle", Language::English, localization::Content::Verbatim, scratch), "Alle");
    std::cout << checks - failures << '/' << checks << " host checks passed\n";
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
