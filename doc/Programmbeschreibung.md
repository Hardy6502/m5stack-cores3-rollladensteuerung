# Programmbeschreibung – Astronomische Rollladensteuerung (M5Stack CoreS3-SE)

## 1. Projektziel & Systemüberblick
Dieses Projekt realisiert eine eigenständige, für den 24/7-Dauerbetrieb ausgelegte Rollladensteuerung für den **M5Stack CoreS3-SE** (ESP32-S3) in Verbindung mit einem 2-Kanal-Relaismodul (**M5Stack Module13.2 2Relay** über I2C oder **Grove 2-Channel SPST Relay Unit**). 

Die Steuerung berechnet täglich vollautomatisch die lokalen Sonnenauf- und Sonnenuntergangszeiten anhand frei konfigurierbarer GPS-Koordinaten und kombiniert diese mit individuellen Zeitfenstern (getrennt nach Werktagen sowie Wochenenden/Feiertagen). Dank der im CoreS3-SE integrierten Echtzeituhr (`BM8563` RTC) inklusive automatischer Sommer-/Winterzeitumstellung arbeitet das System sowohl mit WLAN-Anbindung (NTP-Zeitabgleich) als auch im reinen Offline-Betrieb zuverlässig.

---

## 2. Software-Architektur (3-Schichten-Modell)
Der Quellcode ist in **C++ (Arduino-Framework unter PlatformIO / ESP-IDF 5.x)** umgesetzt und trennt Hardware-Ansteuerung, Astronomie-/Zeitlogik und Benutzeroberfläche sauber voneinander:

```text
+-------------------------------------------------------------------+

|                     src/main.cpp (Einstieg)                       |
|  Initialisierung, Hardware-Watchdog (10s) & zyklische Hauptschleife|
+---------------------------------+---------------------------------+
                                  |
          +-----------------------+-----------------------+
          v                                               v
+-----------------------------------+   +---------------------------+

|     include/shutter_ui.h          |   | include/shutter_scheduler.h|
|  - LVGL 8 Display & Touch-Treiber |   | - NOAA Sonnenstand        |
|  - Hauptbildschirm & Setup-Tabs   |   | - Feiertage (Hessen / DE) |
|  - WLAN-Scanner & GPS-Eingabe     |   | - RTC / NTP / DST-Logik   |
|  - Bildschirmschoner & Wake-Guard |   | - NVS Flash-Speicher      |
+-----------------------------------+   +-------------+-------------+
                                                      |
                                                      v
                                        +---------------------------+

                                        |     include/2-relay.h     |
                                        | - I2C / Grove Relais-Logik|
                                        | - Gegenseitige Verriegelung|
                                        | - I2C-Healthcheck & Reset |
                                        +---------------------------+
```

---

## 3. Beschreibung der Programmmodule

### 3.1 `include/2-relay.h` – Hardware-, Sicherheits- & Selbstheilungsschicht (`TwoRelayController`)
Dieses Modul kapselt die physische Ansteuerung der beiden Motor-Relais (`AUF` und `AB`) und schützt sowohl Motor als auch Bus-Kommunikation im Dauerbetrieb:

* **Dual-Interface-Unterstützung:** Unterstützt das gestapelte **Module13.2 2Relay** über den internen I2C-Bus (Adresse `0x25`) oder eine externe **2-Channel SPST Relay Unit** über digitale GPIO-Pins.
* **Gegenseitige Verriegelung (Interlock):** Verhindert softwareseitig, dass jemals beide Relais gleichzeitig angezogen sein können.
* **Richtungswechsel-Totzeit (500 ms):** Erzwingt bei direktem Richtungswechsel eine Pause mit abgeschalteten Relais, bevor das Gegenrelais aktiviert wird.
* **Tastimpuls-Steuerung (1200 ms):** Sendet einen definierten Steuerimpuls und kehrt danach automatisch in den Ruhezustand (`BEREIT`) zurück.
* **I2C-Healthcheck & Bus-Recovery:** Prüft im Ruhezustand alle 5 Sekunden die Erreichbarkeit des Relais-Moduls. Schlägt ein Schaltbefehl durch EMV-Störungen beim Motoreinschalten fehl, setzt die Routine den I2C-Bus automatisch zurück (`M5.In_I2C.release()` / `begin()`) und wiederholt den Befehl bis zu dreimal, bevor eine Störung gemeldet wird.

### 3.2 `include/shutter_scheduler.h` – Astronomie, Feiertage, Zeit & Persistenz (`ShutterScheduler`)
Dieses Modul bildet das logische Herzstück der Automatik:

* **Astronomische Sonnenstandsberechnung (NOAA-Algorithmus):** Berechnet anhand des Kalendertags und der hinterlegten GPS-Koordinaten (`-65.0°..+65.0°` Breite, `-180.0°..+180.0°` Länge) Sonnenauf- und -untergang in UTC. Numerische Bereichsprüfungen verhindern Grenzwertfehler bei trigonometrischen Funktionen.
* **Automatische Feiertagserkennung (Hessen / Deutschland):** Berechnet über die Gaußsche Osterformel alle beweglichen Feiertage (Karfreitag, Ostersonntag/-montag, Christi Himmelfahrt, Pfingstsonntag/-montag, Fronleichnam) sowie feste Feiertage (Neujahr, 1. Mai, 3. Oktober, 25./26. Dezember) und wendet an diesen Tagen automatisch die Wochenend-Zeitfenster an.
* **Zeitfenster-Begrenzung (Clamping):** Verschiebt die Sonnenzeiten um konfigurierbare Offsets und begrenzt sie auf die eingestellten Mindest- und Höchstzeiten (gekennzeichnet durch `(LIM)`).
* **Zeitzonen- & Sommerzeitverwaltung (DST):** Setzt die POSIX-Zeitzonenregel `CET-1CEST,M3.5.0,M10.5.0/3` für die automatische Umstellung zwischen Winterzeit (CET) und Sommerzeit (CEST) ohne Internetzugang.
* **Zweistufige Uhren-Synchronisation (RTC + täglicher NTP-Sync):** Lädt beim Start sofort die UTC-Zeit aus der Hardware-RTC (`BM8563`). Bei aktivem WLAN wird die RTC zusätzlich einmal täglich per NTP (`sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED`) nachsynchronisiert, um langfristige Quarz-Drift auszugleichen.
* **Persistente Datenspeicherung (NVS / Flash):** Speichert alle 8 Zeitfenster-Grenzen, GPS-Koordinaten, WLAN-Zugangsdaten, WLAN-Schaltzustand, Automatik-Status und Bildschirmschoner-Timeout dauerhaft im Flash.

### 3.3 `include/shutter_ui.h` – Grafische Benutzeroberfläche (`ShutterUI`)
Die Oberfläche basiert auf **LVGL 8** (`320 × 240 Pixel`):

* **Hauptbildschirm:** Zeigt Uhrzeit, Datum, farbcodiertes WLAN-Symbol, Relais-Status, Tagesmodus (`MO-FR`, `WE`, `FEIERTAG`) samt berechneten Schaltzeiten, den großen `AUTO EIN/AUS`-Schalter sowie drei großflächige Tasten für `AUF`, `STOPP` und `AB`.
* **4-Tab-Setup-Menü:**
  * **`MO-FR` & `SA-SO`:** Anpassung der vier Zeitgrenzen in 15-Minuten-Schritten mit gegenseitiger Plausibilitätsprüfung.
  * **`ZEIT`:** Manuelles Stellen von Datum und Uhrzeit inklusive Schaltjahresprüfung und Zurückschreiben in die Hardware-RTC.
  * **`WLAN/SYS`:** Einstellung des Bildschirmschoner-Timeouts, Hardware-Umschalter zum Deaktivieren des WLAN-Moduls (`WiFi.mode(WIFI_OFF)`), Zugang zum WLAN-Scanner (mit Watchdog-Reset während des Scans) sowie Zugang zum GPS-Menü.
* **Bildschirmschoner mit Touch-Schutz:** Dimmt das Display nach Inaktivität ab und schluckt die erste Berührung beim Aufwecken (`swallowUntilRelease`), um Fehlbedienungen auszuschließen.

### 3.4 `src/main.cpp` – Hauptprogramm & Hardware-Watchdog
Initialisiert Hardware, Scheduler und UI und überwacht die Hauptschleife über den **ESP32-Task-Watchdog (`esp_task_wdt`, 10 Sekunden Timeout)**, sodass sich das System bei einem unerwarteten Software- oder Bus-Hänger selbstständig neu startet.
