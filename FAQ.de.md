# FAQ und Fehlerbehebung

- **Wie aktualisiere ich auf 1.0.8?** Die microSD sichern, das Release-ZIP per SHA-256 prüfen und das manuelle Overlay nach der [Installationsanleitung](docs/INSTALLATION.de.md) anwenden. Eine vorhandene funktionierende emuMMC und persönliche Einstellungen beibehalten.
- **Warum meldet Hekate/Nyx eine package3-Abweichung?** Die laufende Atmosphère-Version und die auf der SD liegenden Startdateien werden getrennt geprüft. Bei Abweichung die vorhandene Bootkonfiguration und den vollständigen Upstream-Komponentenstand prüfen. Die Integritätsprüfung bleibt aktiv.
- **Die Netzprüfung besteht, der Download scheitert.** Uhrzeit und Zeitzone in den Systemeinstellungen sowie die Uhr in Hekate prüfen. DNS-Ergebnisse gelten für die getesteten Abfragen. TLS prüft die Zeit unabhängig davon.
- **Warum steht bei c-ares „Nicht unterstützt“?** Den Firmwarestand prüfen. Die asynchrone DNS-Prüfung benötigt 23.0.0 oder neuer. Legacy-DNS ist getrennt verfügbar.
- **Kann ich NEBULØX direkt online installieren?** Die öffentliche NEBULØX-Online-Installation bleibt gesperrt. Das System Update Center zeigt Versionsinformationen und getrennte, qualifizierte Pfade für unterstützte Upstream-Komponenten.

[Kompatibilität und historische Befunde](COMPATIBILITY.de.md) · [English](FAQ.md)
