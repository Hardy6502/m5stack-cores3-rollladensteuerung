# Bedienungsanleitung – Rollladensteuerung (M5Stack CoreS3-SE)

## 1. Übersicht & Hauptbildschirm
Nach dem Einschalten startet die Steuerung sofort mit der aktuellen Uhrzeit (aus der eingebauten Echtzeituhr oder per WLAN/NTP) und zeigt den Hauptbildschirm an:

* **Oben links (Uhrzeit & Datum):** Zeigt die aktuelle lokale Uhrzeit (`HH:MM:SS`) inklusive automatischer Sommer-/Winterzeit sowie das Datum (`TT.MM.JJJJ`).
* **WLAN-Symbol (neben der Uhrzeit):**
  * **Grün:** Mit dem WLAN verbunden (Uhrzeit wird täglich automatisch abgeglichen).
  * **Orange:** WLAN ist eingeschaltet, Verbindung wird gesucht.
  * **Dunkelgrau:** WLAN ist im Setup-Menü ausgeschaltet (reiner Offline-Betrieb).
* **Zahnrad-Taste (oben Mitte):** Öffnet das Setup-Menü für Zeitfenster, Uhrzeit, WLAN und Standort.
* **Taste `AUTO EIN` / `AUTO AUS` (oben rechts):**
  * **`AUTO EIN` (grün):** Die automatische Steuerung nach Sonnenstand und Zeitfenster ist aktiv.
  * **`AUTO AUS` (grau):** Die Automatik ist pausiert (z. B. im Urlaub oder bei Wartung). Manuelle Fahrten über die großen Tasten bleiben jederzeit möglich.
* **Statuszeile (Mitte):** Zeigt den aktuellen Betriebszustand (`BEREIT`, `FAEHRT AUF`, `FAEHRT AB`, `STOPP`). Erscheint hier `RELAIS-MODUL FEHLT!`, wurde das Relais-Modul nicht erkannt.
* **Schaltzeiten-Zeile (darunter):**
  * Zeigt den aktiven Tagesmodus (`MO-FR` für Werktag oder `WE` für Wochenende) und die berechneten Schaltzeiten für `AUF` und `AB`.
  * Steht hinter einer Uhrzeit **`(LIM)`**, greift deine eingestellte Begrenzung (frühestens/spätestens) statt des reinen Sonnenstands.
  * Bei `AUTO AUS` wird `AUF: --:--  AB: --:--` angezeigt.
* **Große Fahr-Tasten (unten):**
  * **`AUF`:** Fährt den Rollladen hoch.
  * **`STOPP`:** Hält die laufende Fahrt sofort an.
  * **`AB`:** Fährt den Rollladen herunter.

  <p align="center">
  <img src="screenshots/Main-screen.png" alt="Hauptbildschirm" width="400">
</p>

> **Hinweis zum Bildschirmschoner:** Nach Ablauf der eingestellten Zeit dunkelt sich das Display automatisch ab. Der **erste Tipp** auf das abgedunkelte Display weckt den Bildschirm nur auf, ohne versehentlich eine Taste auszulösen.

---

## 2. Das Setup-Menü
Tippe auf dem Hauptbildschirm oben auf das **Zahnrad-Symbol**. Oben im Setup-Menü stehen vier Reiter zur Auswahl:

### Reiter 1: `MO-FR` (Werktags-Zeitfenster)
Hier legst du fest, in welchem Zeitraum der Rollladen von **Montag bis Freitag** automatisch fahren darf (Einstellung über `-` und `+` in 15-Minuten-Schritten):

* **`AUF fruehestens`:** Früheste Uhrzeit am Morgen (verhindert im Sommer zu frühes Hochfahren bei Sonnenaufgang um 05:30 Uhr).
* **`AUF spaetestens`:** Späteste Uhrzeit am Morgen (sorgt im Winter dafür, dass der Rollladen spätestens zu dieser Uhrzeit hochfährt, auch wenn die Sonne erst später aufgeht).
* **`AB fruehestens`:** Früheste Uhrzeit am Abend.
* **`AB spaetestens`:** Späteste Uhrzeit am Abend (sorgt im Sommer dafür, dass der Rollladen abends rechtzeitig schließt).

<p align="center">
  <img src="screenshots/Schedules.png" alt="AUF/AB Zeiten einstellen" width="400">
</p>

### Reiter 2: `SA-SO` (Wochenend-Zeitfenster)
Hier stellst du dieselben vier Grenzwerte unabhängig für **Samstag und Sonntag** ein (z. B. späteres Hochfahren am Wochenende).

### Reiter 3: `ZEIT` (Uhrzeit & Datum manuell stellen)
Falls kein WLAN genutzt wird oder die Uhrzeit nach einem langen Stromausfall gestellt werden muss:

1. Stelle oben über `+` und `-` **Tag, Monat, Jahr** sowie **Stunde und Minute** ein.
2. Tippe auf **`UHRZEIT & DATUM UEBERNEHMEN`**.
3. Die neue Zeit wird sofort in die Systemuhr und in die batteriegepufferte Echtzeituhr (`RTC`) des Geräts gespeichert.

<p align="center">
  <img src="screenshots/Time-settings.png" alt="Uhrzeit Einstllung manuell" width="400">
</p>

### Reiter 4: `WLAN/SYS` (System, WLAN & GPS-Standort)
* **`Bildschirmschoner`:** Stellt ein, nach wie vielen Sekunden ohne Berührung das Display abgedunkelt wird (`AUS` = Display bleibt dauerhaft hell).
* **`WLAN EIN` / `WLAN AUS`:** Schaltet das WLAN-Funkmodul komplett ein oder aus. Im Modus `WLAN AUS` arbeitet das Gerät völlig autark ohne Funkverbindung.
* **`WLAN SCAN / SSID`:** Öffnet das WLAN-Konfigurationsmenü:
  1. Das Gerät sucht automatisch nach verfügbaren WLAN-Netzen (erneut suchen über **`SCAN`**).
  2. Tippe dein WLAN in der Liste an (oder tippe in das Feld `SSID` / `Pass`, um die Bildschirmtastatur zu öffnen).
  3. Bestätige die Tastatur mit dem Häkchen und tippe unten rechts auf **`VERBINDEN & SAVE`**.
* **`GPS KOORDINATEN EINGEBEN`:** Öffnet das Standort-Menü zur Berechnung des lokalen Sonnenstands:
  1. Tippe in das Feld **`Breite (N)`** (z. B. `50.2100`) und **`Laenge (E)`** (z. B. `8.4000`) und gib die Werte über das Ziffernfeld ein.
  2. Tippe auf **`SPEICHERN`**. Die neuen Schaltzeiten werden sofort berechnet und dauerhaft gespeichert.

  <p align="center">
  <img src="screenshots/WLAN-GPS-Settings.png" alt="WLAN und GPS Einstellungen" width="400">
</p>

### Änderungen speichern oder verwerfen
* **`SPEICHERN` (unten rechts):** Speichert alle Änderungen aus den Reitern `MO-FR`, `SA-SO` und `Bildschirmschoner` dauerhaft im Flash-Speicher und kehrt zum Hauptbildschirm zurück.
* **`ZURUECK` (unten links):** Verwirft ungespeicherte Änderungen und kehrt zum Hauptbildschirm zurück.

---

## 3. Verhalten nach einem Stromausfall
* Alle eingestellten Zeitfenster, GPS-Koordinaten, WLAN-Daten sowie der Zustand von `AUTO EIN/AUS` bleiben dauerhaft gespeichert.
* Die aktuelle Uhrzeit läuft über die eingebaute Echtzeituhr (`RTC`) weiter und wird bei aktivem WLAN automatisch wieder mit dem Zeitserver abgeglichen.
* Aus Sicherheitsgründen bleiben nach einem Neustart beide Motor-Relais zunächst ausgeschaltet (`BEREIT`).
