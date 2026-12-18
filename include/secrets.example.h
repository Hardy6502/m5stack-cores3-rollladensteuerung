#pragma once

// Vorlage für Ihre lokalen Zugangsdaten und Standort-Koordinaten:
// 1. Kopieren Sie diese Datei im Ordner 'include/' zu 'secrets.h'
// 2. Tragen Sie in 'secrets.h' Ihre echten Daten ein
// ('include/secrets.h' wird durch .gitignore automatisch nicht auf GitHub hochgeladen)

constexpr char WIFI_SSID[] = "DEIN_WLAN_NAME";
constexpr char WIFI_PASS[] = "DEIN_WLAN_PASSWORT";

// Geografische Koordinaten für die astronomische Sonnenstandsberechnung
constexpr double LATITUDE  = 50.21; // Breitengrad
constexpr double LONGITUDE = 8.40;  // Längengrad
