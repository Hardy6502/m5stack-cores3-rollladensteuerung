# M5Stack CoreS3-SE – Astronomische Rollladensteuerung

Autarke Rollladensteuerung für den **M5Stack CoreS3-SE** 

<p align="left">
  <img src="screenshots/CoreS3SE.jpg" alt="M5Stack CORES3/SE" width="150">
</p>

mit **Module13.2 2Relay** (I2C) 

<p align="left">
  <img src="screenshots/2-relay.jpg" alt="M5Stack 2-Relay Modul" width="150">
</p>

oder **Grove 2-Channel Relay Unit**. Berechnet täglich Sonnenauf- und -untergang anhand der lokalen GPS-Koordinaten und steuert den Rollladen innerhalb konfigurierbarer Zeitfenster – online per NTP oder komplett offline per Hardware-RTC.

## Features
* **Astronomische Steuerung:** Automatische Berechnung von Sonnenauf- und -untergang (NOAA-Algorithmus) mit einstellbaren GPS-Koordinaten (`-65°..+65° N`).
* **Werktags-, Wochenend- & Feiertagslogik:** Einstellbare Mindest- und Höchstzeiten (`frühestens` / `spätestens`) getrennt für **Mo–Fr** und **Sa–So**. Gesetzliche Feiertage (Hessen / DE, inkl. Ostern, Himmelfahrt, Pfingsten & Fronleichnam) werden automatisch wie ein Wochenende behandelt (`FEIERTAG`).
* **Offline- & DST-fähig:** Eingebaute Echtzeituhr (`BM8563` RTC) mit automatischer Sommer-/Winterzeitumstellung (`CET/CEST`) und täglichem NTP-Abgleich bei aktivem WLAN.
* **24/7-Betriebssicherheit:** Integrierter ESP32-Hardware-Watchdog (10 s), gegenseitige Relais-Verriegelung, 500 ms Richtungswechsel-Totzeit sowie zyklischer I2C-Healthcheck mit automatischer Bus-Wiederherstellung.
* **Touch-Oberfläche (LVGL 8):** Manuelle Steuerung (`AUF`, `STOPP`, `AB`), großer `AUTO EIN/AUS`-Schalter, schaltbares WLAN (`WLAN EIN/AUS`), WLAN-Scanner, manuelle Uhrzeiteinstellung und Bildschirmschoner.

## Hardware & Einrichtung
1. **Hardware:** M5Stack CoreS3-SE + M5Stack Module13.2 2Relay (`0x25`) oder 2-Channel SPST Relay Unit.
2. **Konfiguration:** Datei `include/secrets.h` anlegen:
   ```cpp
   #pragma once
   #define WIFI_SSID "DEIN_WLAN"
   #define WIFI_PASS "DEIN_PASSWORT"
   #define LATITUDE  XX.XXXX
   #define LONGITUDE XX.XXXX
   ```
3. **Build & Flash:** Projekt in VS Code mit **PlatformIO** öffnen, kompilieren und auf den CoreS3-SE übertragen.

## Bedienung (Kurzübersicht)
* **Hauptbildschirm:** Zeigt Uhrzeit, Datum, WLAN-Status, nächste Schaltzeiten (`(LIM)` = durch Zeitfenster begrenzt), den **`AUTO EIN/AUS`**-Schalter sowie **`AUF` / `STOPP` / `AB`**.
* **Setup-Menü (Zahnrad):**
  * **`MO-FR` / `SA-SO`:** Früheste und späteste Schaltzeiten anpassen und mit `SPEICHERN` sichern.
  * **`ZEIT`:** Datum und Uhrzeit manuell stellen.
  * **`WLAN/SYS`:** Bildschirmschoner-Timeout, `WLAN EIN/AUS`, WLAN-Scan/Passwort und GPS-Koordinaten konfigurieren.

<p align="center">
  <img src="screenshots/Main-Screen.png" alt="Beschreibung des Bildes" width="400">
</p>

<p align="center">
  <img src="screenshots/Schedules.png" alt="Beschreibung des Bildes" width="400">
</p>

<p align="center">
  <img src="screenshots/Time-settings.png" alt="Beschreibung des Bildes" width="400">
</p>

<p align="center">
  <img src="screenshots/WLAN-GPS-Settings.png" alt="Beschreibung des Bildes" width="400">
</p>

> **Sicherheitshinweis:** Arbeiten an 230-V-Netzspannung dürfen nur von qualifizierten Elektrofachkräften im spannungsfreien Zustand durchgeführt werden.

## Lizenz
Dieses Projekt steht unter der **MIT-Lizenz**.
