# M5Stack CoreS3-SE – 24/7 Rollladensteuerung (Astro- & Zeitautomatik)

Eine ausfallsichere, netzunabhängige Rollladensteuerung für den **M5Stack CoreS3-SE** in Kombination mit dem **M5Stack 2-Relay Modul (SKU: U097)** über I²C.

## Hauptmerkmale
* **Astronomische Steuerung (NOAA-Algorithmus):** Berechnet täglich Sonnenauf- und Sonnenuntergang anhand konfigurierbarer GPS-Koordinaten (Standard: Usingen / Hessen).
* **Intelligente Zeitfenster & Feiertage:** Getrennte Mindest- und Höchstfahrzeiten für Werktage (`MO–FR`) und Wochenenden (`SA–SO`). Gesetzliche Feiertage in Hessen/Deutschland werden automatisch wie ein Wochenende behandelt.
* **24/7-Hardware-Sicherheit & Motor-Schutz:**
  * Verriegelung der Relais (kein gleichzeitiges AUF/AB möglich).
  * 500 ms Umschalt-Totzeit bei Richtungswechsel zum Schutz des Rohrmotors.
  * Automatische Sicherheits-Endabschaltung nach 60 Sekunden Fahrzeit.
  * Hardware-Watchdog (10 s) & nicht-blockierende I²C-Fehlerüberwachung mit automatischer Wiederherstellung.
* **Echtzeituhr & Offline-Betrieb:** Nutzt die interne `BM8563`-RTC inklusive automatischer Sommer-/Winterzeitumstellung (`CET/CEST`). Optionaler täglicher NTP-Abgleich per WLAN; das WLAN-Modul kann vollständig deaktiviert werden.
* **Responsives 4-Wege-Display (`0° / 90° / 180° / 270°`):** Umschaltung in 90°-Schritten zwischen Querformat (`320 × 240 px`) und Hochformat (`240 × 320 px`) inklusive automatischer Layout-Anpassung und Flash-Speicherung.
* **Bildschirmschoner mit Touch-Schutz:** Dimmt das Display nach einstellbarer Inaktivität ab; der erste Tipp weckt nur das Display auf, ohne versehentlich einen Fahrbefehl auszulösen.

## Hardware & Verdrahtung
* **Controller:** M5Stack CoreS3-SE (ESP32-S3)
* **Aktor:** M5Stack 2-Relay Unit (`0x26`) am internen I²C-Port (`SDA = GPIO 2`, `SCL = GPIO 1`)
  * **Relais 1:** Rollladen AUF
  * **Relais 2:** Rollladen AB

## Projektstruktur
* `src/main.cpp` – Hauptprogramm, Hardware-Watchdog und Initialisierung
* `include/2-relay.h` – I²C-Relaistreiber mit Motor-Totzeit, 60-s-Timeout und Bus-Recovery
* `include/shutter_scheduler.h` – Astro-Berechnung, Feiertagskalender, RTC/NTP und NVS-Flash-Speicher
* `include/shutter_ui.h` – LVGL-Touch-Oberfläche, 4-Wege-Layout-Manager und Bildschirmschoner
