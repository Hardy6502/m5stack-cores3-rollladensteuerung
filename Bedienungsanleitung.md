# Bedienungsanleitung – Rollladensteuerung (CoreS3-SE)

## 1. Hauptbildschirm
* **Oben links:** Aktuelle Uhrzeit und Datum. Das WLAN-Symbol zeigt den Verbindungsstatus (**Grün** = verbunden, **Orange** = sucht, **Grau** = ausgeschaltet).
* **Zahnrad-Taste (Setup):** Öffnet das Einstellungsmenü.
* **AUTO EIN / AUTO AUS:** Aktiviert oder deaktiviert die automatische Zeitsteuerung dauerhaft.
* **Statuszeile:** Zeigt den aktuellen Zustand (`BEREIT`, `FAEHRT AUF`, `FAEHRT AB` oder `I2C STOERUNG!`).
* **Schaltzeiten-Vorschau:** Zeigt den heutigen Modus (`MO-FR`, `WE` oder `FEIERTAG`) sowie die berechneten Zeiten für AUF und AB. Ein `(LIM)` bzw. `*` kennzeichnet, dass die Zeit durch dein eingestelltes Zeitfenster begrenzt wurde.
* **Fahr-Tasten (`AUF`, `STOPP`, `AB`):** Manuelle Steuerung. Nach 60 Sekunden schaltet der Motor automatisch ab. Im Hochformat (`90° / 270°`) werden die drei Tasten breit untereinander angeordnet.

## 2. Einstellungsmenü (Zahnrad-Symbol)
Das Menü ist in vier Reiter unterteilt:

### Reiter `MO-FR` (Werktage) & `SA-SO` (Wochenende / Feiertage)
* **AUF fruehestens / spaetestens:** Legt fest, wann der Rollladen morgens frühestens öffnen darf und wann er spätestens öffnet (auch wenn die Sonne noch nicht aufgegangen ist).
* **AB fruehestens / spaetestens:** Legt das Zeitfenster für das abendliche Schließen fest.
* Änderungen werden erst mit **SPEICHERN** dauerhaft übernommen.

### Reiter `ZEIT` (Datum & Uhrzeit manuell stellen)
* Über `+` und `-` lassen sich Tag, Monat, Jahr sowie Stunde und Minute direkt am Gerät einstellen (ideal für den reinen Offline-Betrieb ohne WLAN).
* Mit **ZEIT UEBERNEHMEN** wird die Uhrzeit sofort in die interne Echtzeituhr geschrieben.

### Reiter `WLAN/SYS` (System, WLAN, GPS & Display-Drehung)
* **Bildschirmschoner:** Legt die Zeit in Sekunden fest, bis das Display abgedimmt wird (`AUS` = dauerhaft hell). Tippt man auf das abgedimmte Display, wird es zunächst nur aufgeweckt, ohne eine Taste auszulösen.
* **WLAN EIN / WLAN AUS:** Schaltet das WLAN-Funkmodul komplett ein oder aus.
* **WLAN SCAN / SSID:** Sucht nach verfügbaren WLAN-Netzen in der Umgebung und erlaubt die Eingabe von Netzwerkname und Passwort.
* **GPS:** Ermöglicht die Eingabe der geografischen Koordinaten (Breiten- und Längengrad in Dezimalgrad) für die exakte Sonnenstandsberechnung.
* **Drehung (`0 GRAD` / `90 GRAD` / `180 GRAD` / `270 GRAD`):** Dreht die Bildschirmanzeige bei jedem Antippen um 90° im Uhrzeigersinn weiter und speichert die Ausrichtung dauerhaft.

## 3. Verhalten nach Stromausfall
Alle Einstellungen, Zeitfenster, GPS-Koordinaten, die Bildschirmausrichtung sowie Datum und Uhrzeit (über die interne Pufferbatterie der Echtzeituhr) bleiben nach einem Stromausfall vollständig erhalten.
