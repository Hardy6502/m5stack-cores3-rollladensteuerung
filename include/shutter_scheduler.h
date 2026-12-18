#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <Preferences.h>
#include <M5Unified.h>
#include <sys/time.h>
#include <esp_sntp.h>
#include <time.h>
#include <math.h>
#include "2-relay.h"

// =========================================================================
// KONFIGURATIONSSTRUKTUR FÜR ZEITFENSTER, STANDORT & BILDSCHIRMSCHONER
// =========================================================================
struct SchedulerConfig {
    // Geografische Koordinaten in Dezimalgrad (Standard: Usingen / Hessen)
    double latitude  = 50.21;
    double longitude = 8.40;

    // Zeitliche Verschiebung gegenüber dem astronomischen Sonnenereignis (in Minuten)
    int sunriseOffsetMin       = 0;
    int sunsetOffsetMin        = 15;

    // Zeitfenster Werktag (Mo–Fr) in Minuten ab 00:00 Uhr
    int earliestUpWeekdayMin   = 7 * 60;       // 07:00 Uhr
    int latestUpWeekdayMin     = 9 * 60 + 30;  // 09:30 Uhr
    int earliestDownWeekdayMin = 16 * 60 + 30; // 16:30 Uhr
    int latestDownWeekdayMin   = 22 * 60;      // 22:00 Uhr

    // Zeitfenster Wochenende & Feiertage (Sa–So / Feiertag) in Minuten ab 00:00 Uhr
    int earliestUpWeekendMin   = 8 * 60 + 30;  // 08:30 Uhr
    int latestUpWeekendMin     = 10 * 60 + 30; // 10:30 Uhr
    int earliestDownWeekendMin = 16 * 60 + 30; // 16:30 Uhr
    int latestDownWeekendMin   = 22 * 60 + 30; // 22:30 Uhr

    // Bildschirmschoner-Einstellungen
    uint16_t screensaverSec    = 60;           // Timeout in Sekunden (0 = deaktiviert)
    uint8_t activeBrightness   = 128;          // Helligkeit bei Bedienung (0..255)
    uint8_t dimBrightness      = 5;            // Helligkeit im gedimmten Zustand (0..255)
};

// =========================================================================
// ZEIT-, ASTRONOMIE-, FEIERTAGS- & PERSISTENZ-MANAGER
// =========================================================================
class ShutterScheduler {
public:
    // POSIX-Zeitzonenregel für Mitteleuropa (automatische Umstellung CET <-> CEST)
    static constexpr const char* kTimezoneRule = "CET-1CEST,M3.5.0,M10.5.0/3";

    ShutterScheduler(TwoRelayController& relayCtrl, const SchedulerConfig& defaultCfg = SchedulerConfig())
        : _relay(relayCtrl), _cfg(defaultCfg) {}

    // Initialisiert Flash-Werte, Zeitzone, Hardware-RTC und (falls aktiviert) das WLAN
    void begin(const char* defaultSsid, const char* defaultPass,
               const char* ntp1 = "pool.ntp.org", const char* ntp2 = "fritz.box") {
        _ssid = defaultSsid;
        _pass = defaultPass;
        _ntp1 = ntp1;
        _ntp2 = ntp2;

        // Gespeicherte Einstellungen laden und Zeitzone aktivieren
        loadFromFlash();
        applyTimezone();

        // Sofort beim Start Uhrzeit aus der batteriegepufferten Hardware-RTC laden
        syncSystemFromRtc();

        if (_wifiEnabled) {
            connectWifi(_ssid.c_str(), _pass.c_str());
            configTzTime(kTimezoneRule, _ntp1.c_str(), _ntp2.c_str());
        } else {
            WiFi.mode(WIFI_OFF);
            applyTimezone();
            Serial.println("[WiFi] Offline-Modus aktiv (TZ gesetzt).");
        }
    }

    // Schaltet das WLAN-Funkmodul dauerhaft ein oder aus und speichert den Zustand
    void setWifiEnabled(bool enabled) {
        _wifiEnabled = enabled;
        Preferences prefs;
        if (prefs.begin("shutter", false)) {
            prefs.putBool("wifiEn", _wifiEnabled);
            prefs.end();
        }

        if (_wifiEnabled) {
            _lastRtcSyncDay = -1;
            _ntpResyncRequested = false;
            connectWifi(_ssid.c_str(), _pass.c_str());
            configTzTime(kTimezoneRule, _ntp1.c_str(), _ntp2.c_str());
        } else {
            WiFi.disconnect(true);
            WiFi.mode(WIFI_OFF);
            _lastWifiConnected = false;
            applyTimezone();
            Serial.println("[WiFi] Funkmodul deaktiviert.");
        }
    }

    bool isWifiEnabled() const { return _wifiEnabled; }

    // Speichert neue GPS-Koordinaten (begrenzt auf gültige Breiten-/Längengrade)
    void saveGpsCoordinates(double lat, double lon) {
        // Begrenzung auf -65..+65 Grad Breite verhindert Polarnacht-Singularitäten (NaN)
        _cfg.latitude  = constrain(lat, -65.0, 65.0);
        _cfg.longitude = constrain(lon, -180.0, 180.0);

        Preferences prefs;
        if (prefs.begin("shutter", false)) {
            prefs.putDouble("lat", _cfg.latitude);
            prefs.putDouble("lon", _cfg.longitude);
            prefs.end();
        }
        forceRecalculate();
    }

    // Setzt Datum & Uhrzeit manuell in Systemuhr (Lokalzeit) und Hardware-RTC (UTC)
    void setManualDateTime(int year, int month, int day, int hour, int minute, int second = 0) {
        applyTimezone();

        struct tm t = {};
        t.tm_year  = constrain(year, 2024, 2099) - 1900;
        t.tm_mon   = constrain(month, 1, 12) - 1;
        t.tm_mday  = constrain(day, 1, 31);
        t.tm_hour  = constrain(hour, 0, 23);
        t.tm_min   = constrain(minute, 0, 59);
        t.tm_sec   = constrain(second, 0, 59);
        t.tm_isdst = -1; // Sommer-/Winterzeit automatisch aus Datum bestimmen

        time_t epoch = mktime(&t);
        if (epoch > 0) {
            struct timeval tv = { .tv_sec = epoch, .tv_usec = 0 };
            settimeofday(&tv, nullptr);

            // Hardware-RTC läuft immer in neutraler UTC-Zeit
            writeEpochToRtc(epoch);
            _timeValid = true;

            struct tm localTm;
            localtime_r(&epoch, &localTm);
            recalculateDailyTargets(localTm);
            _calculatedDay = localTm.tm_yday;
        }
    }

    // Liest beim Start die UTC-Zeit aus der Hardware-RTC (BM8563) in die Systemuhr
    void syncSystemFromRtc() {
        auto dt = M5.Rtc.getDateTime();
        if (dt.date.year >= 2024 && dt.date.year <= 2099) {
            struct tm utcTm = dt.get_tm();
            setenv("TZ", "UTC0", 1);
            tzset();
            time_t epoch = mktime(&utcTm);
            applyTimezone();

            // Prüfen, ob Zeitstempel plausibel ist (> 01.01.2024)
            if (epoch > 1704067200) {
                struct timeval tv = { .tv_sec = epoch, .tv_usec = 0 };
                settimeofday(&tv, nullptr);
                _timeValid = true;

                struct tm localTm;
                localtime_r(&epoch, &localTm);
                recalculateDailyTargets(localTm);
                _calculatedDay = localTm.tm_yday;
                return;
            }
        }
        // Fallback, falls RTC noch ungesetzt ist: Kompilierzeitpunkt nutzen
        setBuildTimeFallback();
    }

    // Baut eine WLAN-Verbindung im Station-Modus auf
    void connectWifi(const char* ssid, const char* pass) {
        _ssid = ssid;
        _pass = pass;
        if (!_wifiEnabled) return;

        WiFi.disconnect(true);
        delay(50);
        WiFi.mode(WIFI_STA);
        WiFi.begin(_ssid.c_str(), _pass.c_str());
        _lastWifiConnected = false;
    }

    // Speichert neue WLAN-Zugangsdaten im Flash und verbindet neu
    void saveWifiCredentials(const String& ssid, const String& pass) {
        _ssid = ssid;
        _pass = pass;
        Preferences prefs;
        if (prefs.begin("shutter", false)) {
            prefs.putString("wifiSsid", _ssid);
            prefs.putString("wifiPass", _pass);
            prefs.end();
        }
        if (_wifiEnabled) {
            _lastRtcSyncDay = -1;
            _ntpResyncRequested = false;
            connectWifi(_ssid.c_str(), _pass.c_str());
        }
    }

    String getWifiSsid() const       { return _ssid; }
    String getWifiPass() const       { return _pass; }
    SchedulerConfig& config()        { return _cfg; }
    const SchedulerConfig& config() const { return _cfg; }
    // Speichert alle Zeitfenster-, Bildschirmschoner- und Automatik-Werte im Flash
    void saveToFlash() {
        Preferences prefs;
        if (prefs.begin("shutter", false)) {
            prefs.putInt("upWdE", _cfg.earliestUpWeekdayMin);
            prefs.putInt("upWdL", _cfg.latestUpWeekdayMin);
            prefs.putInt("dnWdE", _cfg.earliestDownWeekdayMin);
            prefs.putInt("dnWdL", _cfg.latestDownWeekdayMin);

            prefs.putInt("upWeE", _cfg.earliestUpWeekendMin);
            prefs.putInt("upWeL", _cfg.latestUpWeekendMin);
            prefs.putInt("dnWeE", _cfg.earliestDownWeekendMin);
            prefs.putInt("dnWeL", _cfg.latestDownWeekendMin);

            prefs.putUShort("ssSec", _cfg.screensaverSec);
            prefs.putBool("autoEn", _enabled);
            prefs.end();
        }
        forceRecalculate();
    }

    // Lädt gespeicherte Einstellungen aus dem Flash (nutzt Standardwerte, falls leer)
    void loadFromFlash() {
        Preferences prefs;
        if (prefs.begin("shutter", true)) {
            _cfg.latitude               = constrain(prefs.getDouble("lat", _cfg.latitude), -65.0, 65.0);
            _cfg.longitude              = constrain(prefs.getDouble("lon", _cfg.longitude), -180.0, 180.0);

            _cfg.earliestUpWeekdayMin   = prefs.getInt("upWdE", _cfg.earliestUpWeekdayMin);
            _cfg.latestUpWeekdayMin     = prefs.getInt("upWdL", _cfg.latestUpWeekdayMin);
            _cfg.earliestDownWeekdayMin = prefs.getInt("dnWdE", _cfg.earliestDownWeekdayMin);
            _cfg.latestDownWeekdayMin   = prefs.getInt("dnWdL", _cfg.latestDownWeekdayMin);

            _cfg.earliestUpWeekendMin   = prefs.getInt("upWeE", _cfg.earliestUpWeekendMin);
            _cfg.latestUpWeekendMin     = prefs.getInt("upWeL", _cfg.latestUpWeekendMin);
            _cfg.earliestDownWeekendMin = prefs.getInt("dnWeE", _cfg.earliestDownWeekendMin);
            _cfg.latestDownWeekendMin   = prefs.getInt("dnWeL", _cfg.latestDownWeekendMin);

            _cfg.screensaverSec         = prefs.getUShort("ssSec", _cfg.screensaverSec);
            _enabled                    = prefs.getBool("autoEn", true);
            _wifiEnabled                = prefs.getBool("wifiEn", true);

            String savedSsid = prefs.getString("wifiSsid", "");
            if (savedSsid.length() > 0) {
                _ssid = savedSsid;
                _pass = prefs.getString("wifiPass", "");
            }
            prefs.end();
        }
    }

    // Erzwingt eine sofortige Neuberechnung der Tages-Schaltzeiten
    void forceRecalculate() {
        _calculatedDay = -1;
        struct tm timeinfo;
        if (getLocalTime(&timeinfo, 5) && timeinfo.tm_year >= 124) {
            recalculateDailyTargets(timeinfo);
            _calculatedDay = timeinfo.tm_yday;
        }
    }

    // Aktiviert oder deaktiviert die Zeitautomatik dauerhaft
    void setEnabled(bool enabled) {
        _enabled = enabled;
        Preferences prefs;
        if (prefs.begin("shutter", false)) {
            prefs.putBool("autoEn", _enabled);
            prefs.end();
        }
    }

    bool isEnabled() const           { return _enabled; }
    bool isWifiConnected() const     { return _wifiEnabled && (WiFi.status() == WL_CONNECTED); }
    bool isTimeValid() const         { return _timeValid; }
    bool isWeekendToday() const      { return _isWeekend; }
    bool isHolidayToday() const      { return _isHoliday; }
    int getTargetUpMinutes() const   { return _targetUpMin; }
    int getTargetDownMinutes() const { return _targetDownMin; }
    bool isUpCapped() const          { return _upCapped; }
    bool isDownCapped() const        { return _downCapped; }

    // Zyklische Hauptprüfung (läuft im Sekundentakt)
    void update() {
        uint32_t nowMs = millis();
        if (nowMs - _lastCheckMs < 1000) return;
        _lastCheckMs = nowMs;

        // WLAN-Verbindung überwachen und bei Abbruch alle 30s neu verbinden
        handleWifiReconnect(nowMs);

        // Aktuelle lokale Uhrzeit abfragen
        struct tm timeinfo;
        if (!getLocalTime(&timeinfo, 5) || timeinfo.tm_year < 124) return;
        _timeValid = true;

        // Hardware-RTC 1x täglich per NTP nachsynchronisieren (gleicht Quarz-Drift aus)
        handleDailyRtcSync(timeinfo);

        // Bei Tageswechsel (Mitternacht) neue Sonnenzeiten & Feiertag berechnen
        if (_calculatedDay != timeinfo.tm_yday) {
            recalculateDailyTargets(timeinfo);
            _calculatedDay = timeinfo.tm_yday;
        }

        if (!_enabled) return;

        // Schaltpunkte prüfen (pro Tag jeweils nur einmal auslösen)
        int currentMin = timeinfo.tm_hour * 60 + timeinfo.tm_min;
        if (currentMin == _targetUpMin && _lastTriggeredUpDay != timeinfo.tm_yday) {
            _lastTriggeredUpDay = timeinfo.tm_yday;
            _relay.command(TwoRelayController::STATE_MOVING_UP);
        }
        if (currentMin == _targetDownMin && _lastTriggeredDownDay != timeinfo.tm_yday) {
            _lastTriggeredDownDay = timeinfo.tm_yday;
            _relay.command(TwoRelayController::STATE_MOVING_DOWN);
        }
    }

    // Formatiert Minuten ab Mitternacht sicher als "HH:MM"
    static void formatMinutes(int totalMin, char* buf, size_t len) {
        if (buf == nullptr || len == 0) return;
        if (totalMin < 0) {
            snprintf(buf, len, "--:--");
            return;
        }
        snprintf(buf, len, "%02d:%02d", (totalMin / 60) % 24, totalMin % 60);
    }

private:
    TwoRelayController& _relay;
    SchedulerConfig _cfg;

    String _ssid;
    String _pass;
    String _ntp1;
    String _ntp2;

    bool _enabled            = true;
    bool _wifiEnabled        = true;
    bool _timeValid          = false;
    bool _isWeekend          = false;
    bool _isHoliday          = false;
    bool _lastWifiConnected  = false;
    bool _ntpResyncRequested = false;

    uint32_t _lastCheckMs     = 0;
    uint32_t _lastWifiRetryMs = 0;

    int _lastRtcSyncDay       = -1;
    int _calculatedDay        = -1;
    int _lastTriggeredUpDay   = -1;
    int _lastTriggeredDownDay = -1;

    int _targetUpMin   = -1;
    int _targetDownMin = -1;
    bool _upCapped     = false;
    bool _downCapped   = false;

    // Aktiviert die mitteleuropäische Zeitzone inklusive Sommer-/Winterzeitregel
    void applyTimezone() {
        setenv("TZ", kTimezoneRule, 1);
        tzset();
    }

    // Schreibt einen Unix-Zeitstempel als UTC in die Hardware-RTC
    void writeEpochToRtc(time_t epoch) {
        struct tm utcTm;
        gmtime_r(&epoch, &utcTm);
        M5.Rtc.setDateTime(&utcTm);
    }

    // Übernimmt bei ungesetzter RTC den Kompilierzeitpunkt der Firmware als Startwert
    void setBuildTimeFallback() {
        char monthStr[5] = {0};
        int day = 1, year = 2026, hour = 12, minute = 0, second = 0;
        if (sscanf(__DATE__, "%3s %d %d", monthStr, &day, &year) != 3) {
            day = 1; year = 2026;
        }
        if (sscanf(__TIME__, "%d:%d:%d", &hour, &minute, &second) != 3) {
            hour = 12; minute = 0; second = 0;
        }

        const char* months = "JanFebMarAprMayJunJulAugSepOctNovDec";
        const char* found  = strstr(months, monthStr);
        int month = found ? static_cast<int>((found - months) / 3 + 1) : 1;

        setManualDateTime(year, month, day, hour, minute, second);
    }
    // Überwacht die WLAN-Verbindung und stößt bei Abbruch einen Reconnect an
    void handleWifiReconnect(uint32_t nowMs) {
        if (!_wifiEnabled) return;
        bool connected = (WiFi.status() == WL_CONNECTED);
        if (connected != _lastWifiConnected) {
            _lastWifiConnected = connected;
        }
        if (!connected && (nowMs - _lastWifiRetryMs >= 30000)) {
            _lastWifiRetryMs = nowMs;
            WiFi.reconnect();
        }
    }

    // Gleicht die Hardware-RTC beim Start und danach 1x täglich per NTP ab
    void handleDailyRtcSync(const struct tm& timeinfo) {
        if (!_wifiEnabled || WiFi.status() != WL_CONNECTED) return;

        if (_lastRtcSyncDay != timeinfo.tm_yday) {
            // Nur synchronisieren, wenn ein echtes NTP-Zeitpaket angekommen ist
            if (sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED) {
                _lastRtcSyncDay = timeinfo.tm_yday;
                _ntpResyncRequested = false;
                time_t nowEpoch;
                time(&nowEpoch);
                writeEpochToRtc(nowEpoch);
                _calculatedDay = -1; // Tagesziele mit exakter NTP-Zeit neu berechnen
                Serial.printf("[Zeit] Hardware-RTC taeglich per NTP synchronisiert (%02d.%02d.%04d %02d:%02d).\n",
                              timeinfo.tm_mday, timeinfo.tm_mon + 1, timeinfo.tm_year + 1900,
                              timeinfo.tm_hour, timeinfo.tm_min);
            } else if (!_ntpResyncRequested) {
                _ntpResyncRequested = true;
                configTzTime(kTimezoneRule, _ntp1.c_str(), _ntp2.c_str());
            }
        }
    }

    // Berechnet Sonnenauf-/-untergang, wendet Feiertags-/Wochenend-Limits an
    void recalculateDailyTargets(const struct tm& t) {
        int year  = t.tm_year + 1900;
        int month = t.tm_mon + 1;
        int day   = t.tm_mday;

        // Gesetzliche Feiertage (Hessen / DE) werden wie Wochenende behandelt
        _isHoliday = isPublicHolidayHessen(year, month, day);
        _isWeekend = (t.tm_wday == 0 || t.tm_wday == 6) || _isHoliday;

        int sunriseUtcMin = 0;
        int sunsetUtcMin  = 0;
        calcSunEventsUTC(year, month, day, _cfg.latitude, _cfg.longitude, sunriseUtcMin, sunsetUtcMin);

        // Aktuellen UTC-Offset (inkl. Sommerzeit +60/+120 Min) addieren
        int tzOffsetMin = getLocalUtcOffsetMinutes(t);
        int rawUpMin    = sunriseUtcMin + tzOffsetMin + _cfg.sunriseOffsetMin;
        int rawDownMin  = sunsetUtcMin  + tzOffsetMin + _cfg.sunsetOffsetMin;

        // Passende Zeitfenster-Grenzen für Werktag oder Wochenende/Feiertag wählen
        int minUp   = _isWeekend ? _cfg.earliestUpWeekendMin   : _cfg.earliestUpWeekdayMin;
        int maxUp   = _isWeekend ? _cfg.latestUpWeekendMin     : _cfg.latestUpWeekdayMin;
        int minDown = _isWeekend ? _cfg.earliestDownWeekendMin : _cfg.earliestDownWeekdayMin;
        int maxDown = _isWeekend ? _cfg.latestDownWeekendMin   : _cfg.latestDownWeekdayMin;

        _targetUpMin   = constrain(rawUpMin,   minUp,   maxUp);
        _targetDownMin = constrain(rawDownMin, minDown, maxDown);

        // Merken, ob eine Grenze gegriffen hat (für "(LIM)"-Anzeige im Display)
        _upCapped   = (_targetUpMin != rawUpMin);
        _downCapped = (_targetDownMin != rawDownMin);
    }

    // Berechnet den Ostersonntag (Tag des Jahres, 1-basiert) nach Gauß/Meeus
    static int calcEasterDayOfYear(int year) {
        int a = year % 19;
        int b = year / 100;
        int c = year % 100;
        int d = b / 4;
        int e = b % 4;
        int f = (b + 8) / 25;
        int g = (b - f + 1) / 3;
        int h = (19 * a + b - d - g + 15) % 30;
        int i = c / 4;
        int k = c % 4;
        int l = (32 + 2 * e + 2 * i - h - k) % 7;
        int m = (a + 11 * h + 22 * l) / 451;
        int easterMonth = (h + l - 7 * m + 114) / 31;       // 3 = März, 4 = April
        int easterDay   = ((h + l - 7 * m + 114) % 31) + 1;

        bool leap = ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0));
        int janFebDays = 31 + (leap ? 29 : 28);
        return (easterMonth == 3) ? (janFebDays + easterDay) : (janFebDays + 31 + easterDay);
    }

    // Prüft auf gesetzliche Feiertage in Hessen / Deutschland (mit Bereichsschutz)
    static bool isPublicHolidayHessen(int year, int month, int day) {
        if (month < 1 || month > 12 || day < 1 || day > 31) return false;

        // Feste bundesweite Feiertage
        if (month == 1  && day == 1)  return true; // Neujahr
        if (month == 5  && day == 1)  return true; // Tag der Arbeit
        if (month == 10 && day == 3)  return true; // Tag der Deutschen Einheit
        if (month == 12 && day == 25) return true; // 1. Weihnachtsfeiertag
        if (month == 12 && day == 26) return true; // 2. Weihnachtsfeiertag

        // Bewegliche Feiertage relativ zum Ostersonntag berechnen
        bool leap = ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0));
        constexpr int kMonthOffsetNorm[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
        constexpr int kMonthOffsetLeap[12] = { 0, 31, 60, 91, 121, 152, 182, 213, 244, 274, 305, 335 };
        int doy = (leap ? kMonthOffsetLeap[month - 1] : kMonthOffsetNorm[month - 1]) + day;

        int easterDoy = calcEasterDayOfYear(year);
        int diff = doy - easterDoy;

        if (diff == -2) return true; // Karfreitag
        if (diff == 0)  return true; // Ostersonntag
        if (diff == 1)  return true; // Ostermontag
        if (diff == 39) return true; // Christi Himmelfahrt
        if (diff == 49) return true; // Pfingstsonntag
        if (diff == 50) return true; // Pfingstmontag
        if (diff == 60) return true; // Fronleichnam (Hessen)

        return false;
    }

    // Ermittelt den aktuellen lokalen Zeitversatz zu UTC in Minuten (+60 CET / +120 CEST)
    int getLocalUtcOffsetMinutes(const struct tm& localTm) {
        struct tm tmpTm = localTm;
        time_t localEpoch = mktime(&tmpTm);
        struct tm utcTm;
        gmtime_r(&localEpoch, &utcTm);
        utcTm.tm_isdst = 0;
        time_t utcEpoch = mktime(&utcTm);
        return static_cast<int>(difftime(localEpoch, utcEpoch)) / 60;
    }

    // Berechnet Sonnenaufgang und Sonnenuntergang in UTC-Minuten (NOAA-Algorithmus)
    void calcSunEventsUTC(int year, int month, int day, double lat, double lon,
                          int& sunriseMin, int& sunsetMin) {
        int n1 = floor(275.0 * month / 9.0);
        int n2 = floor((month + 9.0) / 12.0);
        int n3 = (1 + floor((year - 4.0 * floor(year / 4.0) + 2.0) / 3.0));
        int n  = n1 - (n2 * n3) + day - 30;

        double lngHour = lon / 15.0;
        sunriseMin = calcSingleEventUTC(n, lat, lngHour, true);
        sunsetMin  = calcSingleEventUTC(n, lat, lngHour, false);
    }

    // Einzelereignis-Berechnung (isSunrise = true für Aufgang, false für Untergang)
    int calcSingleEventUTC(int dayOfYear, double lat, double lngHour, bool isSunrise) {
        constexpr double deg2rad = M_PI / 180.0;
        constexpr double rad2deg = 180.0 / M_PI;
        constexpr double zenith  = 90.833; // Offizieller Sonnenzenit inkl. Refraktion

        double t = dayOfYear + ((isSunrise ? 6.0 : 18.0) - lngHour) / 24.0;
        double M = (0.9856 * t) - 3.289;

        double L = M + (1.916 * sin(M * deg2rad)) + (0.020 * sin(2.0 * M * deg2rad)) + 282.634;
        L = fmod(L, 360.0);
        if (L < 0) L += 360.0;

        double RA = rad2deg * atan(0.91764 * tan(L * deg2rad));
        RA = fmod(RA, 360.0);
        if (RA < 0) RA += 360.0;

        double Lquadrant  = floor(L / 90.0) * 90.0;
        double RAquadrant = floor(RA / 90.0) * 90.0;
        RA = (RA + (Lquadrant - RAquadrant)) / 15.0;

        // Numerische Absicherung der asin-Domäne [-1.0, 1.0]
        double sinDec = constrain(0.39782 * sin(L * deg2rad), -1.0, 1.0);
        double cosDec = cos(asin(sinDec));

        double cosH = (cos(zenith * deg2rad) - (sinDec * sin(lat * deg2rad))) / (cosDec * cos(lat * deg2rad));
        if (cosH > 1.0)  return 720; // Sonne geht nicht auf -> Fallback 12:00 UTC
        if (cosH < -1.0) return 0;   // Sonne geht nicht unter -> Fallback 00:00 UTC

        double H = isSunrise ? (360.0 - rad2deg * acos(cosH)) : (rad2deg * acos(cosH));
        H /= 15.0;

        double T  = H + RA - (0.06571 * t) - 6.622;
        double UT = fmod(T - lngHour, 24.0);
        if (UT < 0) UT += 24.0;

        return static_cast<int>(round(UT * 60.0));
    }
};
