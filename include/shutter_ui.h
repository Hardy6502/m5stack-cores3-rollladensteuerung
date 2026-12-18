#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <M5Unified.h>
#include <lvgl.h>
#include "2-relay.h"
#include "shutter_scheduler.h"

// =========================================================================
// LVGL-BENUTZEROBERFLÄCHE & BILDSCHIRMSCHONER-VERWALTUNG
// =========================================================================
class ShutterUI
{
public:
    ShutterUI(TwoRelayController &relayCtrl, ShutterScheduler &scheduler)
        : _relay(relayCtrl), _sched(scheduler)
    {
        _instance = this;
    }

    // Initialisiert LVGL, Display-/Touch-Treiber und erstellt alle 4 Screens
    void begin()
    {
        lv_init();
        lv_disp_draw_buf_init(&_drawBuf, _buf1, nullptr, 320 * 40);

        // Display-Treiber für 320x240 Pixel (M5Stack CoreS3-SE Querformat)
        static lv_disp_drv_t dispDrv;
        lv_disp_drv_init(&dispDrv);
        dispDrv.hor_res = 320;
        dispDrv.ver_res = 240;
        dispDrv.flush_cb = dispFlushCb;
        dispDrv.draw_buf = &_drawBuf;
        lv_disp_drv_register(&dispDrv);

        // Kapazitiver Touchscreen-Treiber mit integriertem Bildschirmschoner-Schutz
        static lv_indev_drv_t indevDrv;
        lv_indev_drv_init(&indevDrv);
        indevDrv.type = LV_INDEV_TYPE_POINTER;
        indevDrv.read_cb = touchpadReadCb;
        lv_indev_drv_register(&indevDrv);

        // Alle Bildschirme vorab im Speicher aufbauen
        buildMainScreen();
        updateClockDisplay(); // Uhrzeit, Datum & Schaltzeiten sofort beim Start anzeigen
        buildSetupScreen();
        buildWifiScreen();
        buildGpsScreen();

        lv_scr_load(_scrMain);
        _lastActivityMs = millis();
    }

    // Zyklisches UI-Update (LVGL-Timer, Bildschirmschoner, asynchroner Scan & Sekundentakt)
    void update()
    {
        lv_timer_handler();
        updateScreensaver();

        if (_wifiScanning)
        {
            pollWifiScan();
        }

        uint32_t now = millis();
        if (now - _lastUiUpdateMs >= 1000)
        {
            _lastUiUpdateMs = now;
            updateWifiIcon();
            updateClockDisplay();
        }
    }

    // Aktualisiert die zentrale Statuszeile (z. B. "BEREIT", "FAEHRT AUF", "I2C STOERUNG!")
    void setStatus(const char *text, uint32_t hexColor)
    {
        if (_lblStatus != nullptr)
        {
            lv_label_set_text(_lblStatus, text);
            lv_obj_set_style_text_color(_lblStatus, lv_color_hex(hexColor), 0);
        }
    }

private:
    static ShutterUI *_instance;

    TwoRelayController &_relay;
    ShutterScheduler &_sched;

    // LVGL-Zeichenpuffer (40 Zeilen à 320 Pixel)
    lv_disp_draw_buf_t _drawBuf;
    lv_color_t _buf1[320 * 40];

    // Die 4 Hauptansichten der Anwendung
    lv_obj_t *_scrMain = nullptr;  // Hauptsteuerung (AUF / STOPP / AB / AUTO)
    lv_obj_t *_scrSetup = nullptr; // 4-Tab-Einstellungsmenü
    lv_obj_t *_scrWifi = nullptr;  // WLAN-Scanner & Zugangsdaten
    lv_obj_t *_scrGps = nullptr;   // GPS-Koordinaten-Eingabe

    // Elemente auf dem Hauptbildschirm
    lv_obj_t *_lblTime = nullptr;
    lv_obj_t *_lblDate = nullptr;
    lv_obj_t *_lblWifi = nullptr;
    lv_obj_t *_lblStatus = nullptr;
    lv_obj_t *_lblSchedule = nullptr;
    lv_obj_t *_btnAuto = nullptr;
    lv_obj_t *_lblAuto = nullptr;

    // Reiter-Buttons und Container im Setup-Menü
    lv_obj_t *_btnTabWd = nullptr;
    lv_obj_t *_btnTabWe = nullptr;
    lv_obj_t *_btnTabTime = nullptr;
    lv_obj_t *_btnTabSys = nullptr;

    lv_obj_t *_contTabWd = nullptr;
    lv_obj_t *_contTabWe = nullptr;
    lv_obj_t *_contTabTime = nullptr;
    lv_obj_t *_contTabSys = nullptr;

    // Temporäre Arbeitskopie der Konfiguration während der Bearbeitung im Setup
    SchedulerConfig _tempCfg;
    lv_obj_t *_lblWdUpMin = nullptr;
    lv_obj_t *_lblWdUpMax = nullptr;
    lv_obj_t *_lblWdDnMin = nullptr;
    lv_obj_t *_lblWdDnMax = nullptr;

    lv_obj_t *_lblWeUpMin = nullptr;
    lv_obj_t *_lblWeUpMax = nullptr;
    lv_obj_t *_lblWeDnMin = nullptr;
    lv_obj_t *_lblWeDnMax = nullptr;

    // Zwischenspeicher für den manuellen Zeit-/Datums-Editor (Reiter ZEIT)
    int _editYear = 2026;
    int _editMonth = 12;
    int _editDay = 18;
    int _editHour = 12;
    int _editMinute = 0;

    lv_obj_t *_lblTDay = nullptr;
    lv_obj_t *_lblTMonth = nullptr;
    lv_obj_t *_lblTYear = nullptr;
    lv_obj_t *_lblTHour = nullptr;
    lv_obj_t *_lblTMin = nullptr;

    // Elemente im Reiter WLAN/SYS
    lv_obj_t *_lblSysSs = nullptr;
    lv_obj_t *_btnWifiToggle = nullptr;
    lv_obj_t *_lblWifiToggle = nullptr;

    // Elemente im WLAN-Menü
    lv_obj_t *_taSsid = nullptr;
    lv_obj_t *_taPass = nullptr;
    lv_obj_t *_listWifiScan = nullptr;
    lv_obj_t *_lblWifiInfo = nullptr;
    lv_obj_t *_kbWifi = nullptr;

    // Elemente im GPS-Menü
    lv_obj_t *_taLat = nullptr;
    lv_obj_t *_taLon = nullptr;
    lv_obj_t *_lblGpsMsg = nullptr;
    lv_obj_t *_kbGps = nullptr;

    // Zeitstempel & Status-Flags für Bildschirmschoner und Hintergrund-Scan
    uint32_t _lastActivityMs = 0;
    uint32_t _lastUiUpdateMs = 0;
    bool _isDimmed = false;
    bool _wifiScanning = false;

    // Setzt die Display-Helligkeit wieder auf den normalen Arbeitswert
    void wakeDisplay()
    {
        _lastActivityMs = millis();
        if (_isDimmed)
        {
            _isDimmed = false;
            M5.Display.setBrightness(_sched.config().activeBrightness);
        }
    }

    // Dimmt das Display nach Ablauf der eingestellten Inaktivitätszeit ab
    void updateScreensaver()
    {
        uint16_t timeoutSec = _sched.config().screensaverSec;
        if (timeoutSec == 0)
        {
            if (_isDimmed)
                wakeDisplay();
            return;
        }
        if (!_isDimmed && (millis() - _lastActivityMs >= static_cast<uint32_t>(timeoutSec) * 1000UL))
        {
            _isDimmed = true;
            M5.Display.setBrightness(_sched.config().dimBrightness);
        }
    }

    // Färbt das WLAN-Symbol je nach Status (Grün = verbunden, Orange = sucht, Grau = aus)
    void updateWifiIcon()
    {
        if (_lblWifi == nullptr)
            return;
        uint32_t col = 0x444444;
        if (_sched.isWifiConnected())
            col = 0x00FF88;
        else if (_sched.isWifiEnabled())
            col = 0xFFAA00;
        lv_obj_set_style_text_color(_lblWifi, lv_color_hex(col), 0);
    }

    // Aktualisiert Farbe und Beschriftung des großen AUTO-Buttons oben rechts
    void updateAutoButtonVisual()
    {
        if (_btnAuto == nullptr || _lblAuto == nullptr)
            return;
        bool en = _sched.isEnabled();
        lv_obj_set_style_bg_color(_btnAuto, lv_color_hex(en ? 0x1E6B52 : 0x444A52), 0);
        lv_label_set_text(_lblAuto, en ? "AUTO EIN" : "AUTO AUS");
    }

    // Aktualisiert Farbe und Beschriftung des WLAN-Schalters im Setup-Menü
    void updateWifiToggleVisual()
    {
        if (_btnWifiToggle == nullptr || _lblWifiToggle == nullptr)
            return;
        bool en = _sched.isWifiEnabled();
        lv_obj_set_style_bg_color(_btnWifiToggle, lv_color_hex(en ? 0x1E6B52 : 0x6B2626), 0);
        lv_label_set_text(_lblWifiToggle, en ? "WLAN EIN" : "WLAN AUS");
    }
    // Aktualisiert die Anzeige der nächsten berechneten Schaltzeiten (inkl. Feiertags- & Limit-Info)
    void updateScheduleDisplay()
    {
        if (_lblSchedule == nullptr)
            return;

        if (!_sched.isEnabled())
        {
            lv_label_set_text(_lblSchedule, "AUTO AUS | AUF: --:--  AB: --:--");
        }
        else if (_sched.isTimeValid())
        {
            char upStr[8], downStr[8], schedBuf[64];
            ShutterScheduler::formatMinutes(_sched.getTargetUpMinutes(), upStr, sizeof(upStr));
            ShutterScheduler::formatMinutes(_sched.getTargetDownMinutes(), downStr, sizeof(downStr));
            const char *dayMode = _sched.isHolidayToday() ? "FEIERTAG" : (_sched.isWeekendToday() ? "WE" : "MO-FR");
            snprintf(schedBuf, sizeof(schedBuf), "%s | AUF: %s%s  AB: %s%s",
                     dayMode,
                     upStr, _sched.isUpCapped() ? " (LIM)" : "",
                     downStr, _sched.isDownCapped() ? " (LIM)" : "");
            lv_label_set_text(_lblSchedule, schedBuf);
        }
        else
        {
            lv_label_set_text(_lblSchedule, "AUTO AUF: --:--  |  AB: --:--");
        }
    }

    // Aktualisiert Uhrzeit, Datum und Schaltzeiten auf dem Hauptbildschirm
    void updateClockDisplay()
    {
        struct tm timeinfo;
        if (getLocalTime(&timeinfo, 5) && timeinfo.tm_year >= 124)
        {
            char timeStr[16], dateStr[16];
            strftime(timeStr, sizeof(timeStr), "%H:%M:%S", &timeinfo);
            strftime(dateStr, sizeof(dateStr), "%d.%m.%Y", &timeinfo);
            if (_lblTime)
                lv_label_set_text(_lblTime, timeStr);
            if (_lblDate)
                lv_label_set_text(_lblDate, dateStr);
        }
        updateScheduleDisplay();
    }

    // Berechnet die maximale Anzahl der Tage eines Monats (inkl. Schaltjahresregel)
    static int getDaysInMonth(int year, int month)
    {
        constexpr int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        if (month < 1 || month > 12)
            return 31;
        if (month == 2 && ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0)))
            return 29;
        return kDays[month - 1];
    }

    // Übernimmt die aktuelle Systemzeit als Startwert in den manuellen Zeit-Editor
    void loadCurrentTimeIntoEditor()
    {
        struct tm timeinfo;
        if (getLocalTime(&timeinfo, 5) && timeinfo.tm_year >= 124)
        {
            _editYear = timeinfo.tm_year + 1900;
            _editMonth = timeinfo.tm_mon + 1;
            _editDay = timeinfo.tm_mday;
            _editHour = timeinfo.tm_hour;
            _editMinute = timeinfo.tm_min;
        }
    }

    // Aktualisiert alle Wert-Anzeigen innerhalb der 4 Setup-Tabs
    void refreshSetupLabels()
    {
        char buf[24];

        // Tab 1: Werktag (MO-FR)
        ShutterScheduler::formatMinutes(_tempCfg.earliestUpWeekdayMin, buf, sizeof(buf));
        lv_label_set_text(_lblWdUpMin, buf);
        ShutterScheduler::formatMinutes(_tempCfg.latestUpWeekdayMin, buf, sizeof(buf));
        lv_label_set_text(_lblWdUpMax, buf);
        ShutterScheduler::formatMinutes(_tempCfg.earliestDownWeekdayMin, buf, sizeof(buf));
        lv_label_set_text(_lblWdDnMin, buf);
        ShutterScheduler::formatMinutes(_tempCfg.latestDownWeekdayMin, buf, sizeof(buf));
        lv_label_set_text(_lblWdDnMax, buf);

        // Tab 2: Wochenende & Feiertage (SA-SO)
        ShutterScheduler::formatMinutes(_tempCfg.earliestUpWeekendMin, buf, sizeof(buf));
        lv_label_set_text(_lblWeUpMin, buf);
        ShutterScheduler::formatMinutes(_tempCfg.latestUpWeekendMin, buf, sizeof(buf));
        lv_label_set_text(_lblWeUpMax, buf);
        ShutterScheduler::formatMinutes(_tempCfg.earliestDownWeekendMin, buf, sizeof(buf));
        lv_label_set_text(_lblWeDnMin, buf);
        ShutterScheduler::formatMinutes(_tempCfg.latestDownWeekendMin, buf, sizeof(buf));
        lv_label_set_text(_lblWeDnMax, buf);

        // Tab 3: Manuelle Uhrzeit & Datum
        snprintf(buf, sizeof(buf), "%02d", _editDay);
        lv_label_set_text(_lblTDay, buf);
        snprintf(buf, sizeof(buf), "%02d", _editMonth);
        lv_label_set_text(_lblTMonth, buf);
        snprintf(buf, sizeof(buf), "%04d", _editYear);
        lv_label_set_text(_lblTYear, buf);
        snprintf(buf, sizeof(buf), "%02d", _editHour);
        lv_label_set_text(_lblTHour, buf);
        snprintf(buf, sizeof(buf), "%02d", _editMinute);
        lv_label_set_text(_lblTMin, buf);

        // Tab 4: System & WLAN
        if (_tempCfg.screensaverSec == 0)
        {
            lv_label_set_text(_lblSysSs, "AUS");
        }
        else
        {
            snprintf(buf, sizeof(buf), "%u s", _tempCfg.screensaverSec);
            lv_label_set_text(_lblSysSs, buf);
        }
        updateWifiToggleVisual();
    }

    // Blendet den gewählten Setup-Tab ein und hebt den zugehörigen Reiter farblich hervor
    void selectSetupTab(int idx)
    {
        if (idx == 0)
            lv_obj_clear_flag(_contTabWd, LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_add_flag(_contTabWd, LV_OBJ_FLAG_HIDDEN);

        if (idx == 1)
            lv_obj_clear_flag(_contTabWe, LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_add_flag(_contTabWe, LV_OBJ_FLAG_HIDDEN);

        if (idx == 2)
        {
            loadCurrentTimeIntoEditor();
            refreshSetupLabels();
            lv_obj_clear_flag(_contTabTime, LV_OBJ_FLAG_HIDDEN);
        }
        else
        {
            lv_obj_add_flag(_contTabTime, LV_OBJ_FLAG_HIDDEN);
        }

        if (idx == 3)
        {
            updateWifiToggleVisual();
            lv_obj_clear_flag(_contTabSys, LV_OBJ_FLAG_HIDDEN);
        }
        else
        {
            lv_obj_add_flag(_contTabSys, LV_OBJ_FLAG_HIDDEN);
        }

        lv_obj_set_style_bg_color(_btnTabWd, lv_color_hex(idx == 0 ? 0x1F5673 : 0x2A3038), 0);
        lv_obj_set_style_bg_color(_btnTabWe, lv_color_hex(idx == 1 ? 0x1F5673 : 0x2A3038), 0);
        lv_obj_set_style_bg_color(_btnTabTime, lv_color_hex(idx == 2 ? 0x1F5673 : 0x2A3038), 0);
        lv_obj_set_style_bg_color(_btnTabSys, lv_color_hex(idx == 3 ? 0x1F5673 : 0x2A3038), 0);
    }

    // Startet einen asynchronen, nicht-blockierenden WLAN-Scan im Hintergrund
    void runWifiScan()
    {
        lv_obj_clean(_listWifiScan);
        if (!_sched.isWifiEnabled())
        {
            _wifiScanning = false;
            lv_label_set_text(_lblWifiInfo, "WLAN ist ausgeschaltet!");
            return;
        }
        WiFi.scanDelete();
        WiFi.scanNetworks(true); // true = asynchron (Touchscreen & Watchdog bleiben frei)
        _wifiScanning = true;
        lv_label_set_text(_lblWifiInfo, "Suche WLAN-Netze...");
    }

    // Prüft zyklisch, ob der Hintergrund-Scan abgeschlossen ist, und füllt die Liste
    void pollWifiScan()
    {
        int n = WiFi.scanComplete();
        if (n == WIFI_SCAN_RUNNING)
        {
            return; // Scan läuft noch im Hintergrund -> UI bleibt flüssig
        }

        _wifiScanning = false;
        if (n <= 0)
        {
            lv_label_set_text(_lblWifiInfo, "Keine WLAN-Netze gefunden.");
            WiFi.scanDelete();
            return;
        }

        lv_label_set_text_fmt(_lblWifiInfo, "%d Netze gefunden (antippen):", n);
        for (int i = 0; i < n && i < 10; i++)
        {
            String ssid = WiFi.SSID(i);
            if (ssid.length() == 0)
                continue;
            lv_obj_t *btn = lv_list_add_btn(_listWifiScan, LV_SYMBOL_WIFI, ssid.c_str());
            lv_obj_set_style_text_font(btn, &lv_font_montserrat_14, 0);
            lv_obj_add_event_cb(btn, wifiScanItemCb, LV_EVENT_CLICKED, nullptr);
        }
        WiFi.scanDelete();
    }
    // Baut den Hauptbildschirm mit Uhrzeit, Status, Schaltzeiten und Fahr-Buttons auf
    void buildMainScreen()
    {
        _scrMain = lv_obj_create(nullptr);
        lv_obj_set_style_bg_color(_scrMain, lv_color_hex(0x121417), 0);

        // Uhrzeit (HH:MM:SS) oben links
        _lblTime = lv_label_create(_scrMain);
        lv_label_set_text(_lblTime, "--:--:--");
        lv_obj_set_style_text_font(_lblTime, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(_lblTime, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_pos(_lblTime, 8, 5);

        // Datum (TT.MM.JJJJ) darunter
        _lblDate = lv_label_create(_scrMain);
        lv_label_set_text(_lblDate, "--.--.----");
        lv_obj_set_style_text_font(_lblDate, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(_lblDate, lv_color_hex(0x88A0B8), 0);
        lv_obj_set_pos(_lblDate, 8, 24);

        // WLAN-Status-Icon
        _lblWifi = lv_label_create(_scrMain);
        lv_label_set_text(_lblWifi, LV_SYMBOL_WIFI);
        lv_obj_set_style_text_font(_lblWifi, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(_lblWifi, lv_color_hex(0x555555), 0);
        lv_obj_set_pos(_lblWifi, 92, 13);

        // Breiter Setup-Button (92x34 px) mit zentriertem Zahnrad
        lv_obj_t *btnSetup = lv_btn_create(_scrMain);
        lv_obj_set_size(btnSetup, 92, 34);
        lv_obj_set_pos(btnSetup, 122, 5);
        lv_obj_set_style_bg_color(btnSetup, lv_color_hex(0x2A3038), 0);
        lv_obj_add_event_cb(btnSetup, openSetupCb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t *lblGear = lv_label_create(btnSetup);
        lv_label_set_text(lblGear, LV_SYMBOL_SETTINGS);
        lv_obj_set_style_text_font(lblGear, &lv_font_montserrat_20, 0);
        lv_obj_center(lblGear);

        // Großer, leicht treffbarer AUTO-Umschalter oben rechts (86x34 px)
        _btnAuto = lv_btn_create(_scrMain);
        lv_obj_set_size(_btnAuto, 86, 34);
        lv_obj_align(_btnAuto, LV_ALIGN_TOP_RIGHT, -6, 5);
        lv_obj_add_event_cb(_btnAuto, toggleAutoCb, LV_EVENT_CLICKED, nullptr);
        _lblAuto = lv_label_create(_btnAuto);
        lv_obj_set_style_text_font(_lblAuto, &lv_font_montserrat_12, 0);
        lv_obj_center(_lblAuto);
        updateAutoButtonVisual();

        // Zentrale Statusanzeige (Relais-Zustand)
        _lblStatus = lv_label_create(_scrMain);
        bool ready = _relay.isReady();
        lv_label_set_text(_lblStatus, ready ? "BEREIT" : "RELAIS-MODUL FEHLT!");
        lv_obj_set_style_text_font(_lblStatus, &lv_font_montserrat_20, 0);
        lv_obj_set_style_text_color(_lblStatus, lv_color_hex(ready ? 0xCCCCCC : 0xFF4444), 0);
        lv_obj_align(_lblStatus, LV_ALIGN_TOP_MID, 0, 48);

        // Berechnete Automatik-Schaltzeiten für den aktuellen Tag
        _lblSchedule = lv_label_create(_scrMain);
        lv_obj_set_style_text_font(_lblSchedule, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(_lblSchedule, lv_color_hex(0x88A0B8), 0);
        lv_obj_align(_lblSchedule, LV_ALIGN_TOP_MID, 0, 76);

        // Drei große Touch-Tasten für die manuelle Steuerung (AUF / STOPP / AB)
        createActionBtn(_scrMain, LV_ALIGN_BOTTOM_LEFT, 12, 0x1E6B52, LV_SYMBOL_UP "\nAUF", btnUpCb);
        createActionBtn(_scrMain, LV_ALIGN_BOTTOM_MID, 0, 0x8B2635, LV_SYMBOL_STOP "\nSTOPP", btnStopCb);
        createActionBtn(_scrMain, LV_ALIGN_BOTTOM_RIGHT, -12, 0x1F5673, LV_SYMBOL_DOWN "\nAB", btnDownCb);
    }

    // Hilfsfunktion zum Erstellen eines großen Fahr-Buttons auf dem Hauptbildschirm
    void createActionBtn(lv_obj_t *parent, lv_align_t align, int xOfs, uint32_t bgHex,
                         const char *txt, lv_event_cb_t cb)
    {
        lv_obj_t *btn = lv_btn_create(parent);
        lv_obj_set_size(btn, 92, 120);
        lv_obj_align(btn, align, xOfs, -12);
        lv_obj_set_style_bg_color(btn, lv_color_hex(bgHex), 0);
        lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t *lbl = lv_label_create(btn);
        lv_label_set_text(lbl, txt);
        lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(lbl);
    }

    // Erzeugt eine Einstellzeile mit Beschriftung, Minus-Button, Wertanzeige und Plus-Button
    lv_obj_t *createSetupRow(lv_obj_t *parent, int y, const char *title, lv_event_cb_t cb, int step)
    {
        lv_obj_t *lblTitle = lv_label_create(parent);
        lv_label_set_text(lblTitle, title);
        lv_obj_set_width(lblTitle, 168);
        lv_obj_set_style_text_font(lblTitle, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(lblTitle, lv_color_hex(0xDDDDDD), 0);
        lv_obj_set_pos(lblTitle, 4, y + 6);

        lv_obj_t *btnMinus = lv_btn_create(parent);
        lv_obj_set_size(btnMinus, 36, 28);
        lv_obj_set_pos(btnMinus, 176, y);
        lv_obj_set_style_bg_color(btnMinus, lv_color_hex(0x333B45), 0);
        lv_obj_add_event_cb(btnMinus, cb, LV_EVENT_CLICKED, reinterpret_cast<void *>(static_cast<intptr_t>(-step)));
        lv_obj_t *lm = lv_label_create(btnMinus);
        lv_label_set_text(lm, "-");
        lv_obj_center(lm);

        lv_obj_t *lblVal = lv_label_create(parent);
        lv_label_set_text(lblVal, "--:--");
        lv_obj_set_style_text_font(lblVal, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(lblVal, lv_color_hex(0x00FF88), 0);
        lv_obj_set_width(lblVal, 58);
        lv_obj_set_style_text_align(lblVal, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(lblVal, 214, y + 6);

        lv_obj_t *btnPlus = lv_btn_create(parent);
        lv_obj_set_size(btnPlus, 36, 28);
        lv_obj_set_pos(btnPlus, 274, y);
        lv_obj_set_style_bg_color(btnPlus, lv_color_hex(0x333B45), 0);
        lv_obj_add_event_cb(btnPlus, cb, LV_EVENT_CLICKED, reinterpret_cast<void *>(static_cast<intptr_t>(step)));
        lv_obj_t *lp = lv_label_create(btnPlus);
        lv_label_set_text(lp, "+");
        lv_obj_center(lp);

        return lblVal;
    }

    // Erzeugt ein vertikales Ziffernfeld (+ oben, Zahl mittig, - unten) für den Zeit-Editor
    lv_obj_t *createCompactTimeField(lv_obj_t *parent, int x, int y, int valW, lv_event_cb_t cb)
    {
        lv_obj_t *btnP = lv_btn_create(parent);
        lv_obj_set_size(btnP, valW, 24);
        lv_obj_set_pos(btnP, x, y);
        lv_obj_set_style_bg_color(btnP, lv_color_hex(0x333B45), 0);
        lv_obj_add_event_cb(btnP, cb, LV_EVENT_CLICKED, reinterpret_cast<void *>(static_cast<intptr_t>(1)));
        lv_obj_t *lp = lv_label_create(btnP);
        lv_label_set_text(lp, "+");
        lv_obj_center(lp);

        lv_obj_t *lbl = lv_label_create(parent);
        lv_label_set_text(lbl, "--");
        lv_obj_set_width(lbl, valW);
        lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(lbl, lv_color_hex(0x00FF88), 0);
        lv_obj_set_pos(lbl, x, y + 28);

        lv_obj_t *btnM = lv_btn_create(parent);
        lv_obj_set_size(btnM, valW, 24);
        lv_obj_set_pos(btnM, x, y + 50);
        lv_obj_set_style_bg_color(btnM, lv_color_hex(0x333B45), 0);
        lv_obj_add_event_cb(btnM, cb, LV_EVENT_CLICKED, reinterpret_cast<void *>(static_cast<intptr_t>(-1)));
        lv_obj_t *lm = lv_label_create(btnM);
        lv_label_set_text(lm, "-");
        lv_obj_center(lm);

        return lbl;
    }

    // Erzeugt einen nicht-scrollbaren Container für den Inhalt eines Setup-Reiters
    lv_obj_t *createTabContainer(lv_obj_t *parent)
    {
        lv_obj_t *cont = lv_obj_create(parent);
        lv_obj_set_size(cont, 314, 150);
        lv_obj_set_pos(cont, 3, 42);
        lv_obj_set_style_bg_color(cont, lv_color_hex(0x121417), 0);
        lv_obj_set_style_border_width(cont, 0, 0);
        lv_obj_set_style_pad_all(cont, 0, 0);
        lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
        return cont;
    }

    // Erzeugt einen Reiter-Button in der oberen Tab-Leiste des Setup-Menüs
    lv_obj_t *createTabBtn(lv_obj_t *parent, int x, int w, const char *txt, int idx)
    {
        lv_obj_t *btn = lv_btn_create(parent);
        lv_obj_set_size(btn, w, 30);
        lv_obj_set_pos(btn, x, 6);
        lv_obj_add_event_cb(btn, tabSelectCb, LV_EVENT_CLICKED, reinterpret_cast<void *>(static_cast<intptr_t>(idx)));
        lv_obj_t *lbl = lv_label_create(btn);
        lv_label_set_text(lbl, txt);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_12, 0);
        lv_obj_center(lbl);
        return btn;
    }
    // Baut das Setup-Menü mit seinen 4 Reitern (MO-FR, SA-SO, ZEIT, WLAN/SYS) auf
    void buildSetupScreen()
    {
        _scrSetup = lv_obj_create(nullptr);
        lv_obj_set_style_bg_color(_scrSetup, lv_color_hex(0x121417), 0);

        // Obere Reiter-Leiste
        _btnTabWd = createTabBtn(_scrSetup, 6, 73, "MO-FR", 0);
        _btnTabWe = createTabBtn(_scrSetup, 84, 73, "SA-SO", 1);
        _btnTabTime = createTabBtn(_scrSetup, 162, 73, "ZEIT", 2);
        _btnTabSys = createTabBtn(_scrSetup, 240, 74, "WLAN/SYS", 3);

        // Reiter 1: Werktags-Zeitfenster (MO-FR)
        _contTabWd = createTabContainer(_scrSetup);
        _lblWdUpMin = createSetupRow(_contTabWd, 4, "AUF fruehestens", adjWdUpMinCb, 15);
        _lblWdUpMax = createSetupRow(_contTabWd, 40, "AUF spaetestens", adjWdUpMaxCb, 15);
        _lblWdDnMin = createSetupRow(_contTabWd, 76, "AB fruehestens", adjWdDnMinCb, 15);
        _lblWdDnMax = createSetupRow(_contTabWd, 112, "AB spaetestens", adjWdDnMaxCb, 15);

        // Reiter 2: Wochenend- & Feiertags-Zeitfenster (SA-SO)
        _contTabWe = createTabContainer(_scrSetup);
        _lblWeUpMin = createSetupRow(_contTabWe, 4, "AUF fruehestens", adjWeUpMinCb, 15);
        _lblWeUpMax = createSetupRow(_contTabWe, 40, "AUF spaetestens", adjWeUpMaxCb, 15);
        _lblWeDnMin = createSetupRow(_contTabWe, 76, "AB fruehestens", adjWeDnMinCb, 15);
        _lblWeDnMax = createSetupRow(_contTabWe, 112, "AB spaetestens", adjWeDnMaxCb, 15);

        // Reiter 3: Manuelle Uhrzeit- & Datumseinstellung (ZEIT)
        _contTabTime = createTabContainer(_scrSetup);
        lv_obj_t *lblDHdr = lv_label_create(_contTabTime);
        lv_label_set_text(lblDHdr, "DATUM (TT.MM.JJJJ)");
        lv_obj_set_style_text_font(lblDHdr, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(lblDHdr, lv_color_hex(0x88A0B8), 0);
        lv_obj_set_pos(lblDHdr, 12, 4);

        lv_obj_t *lblTHdr = lv_label_create(_contTabTime);
        lv_label_set_text(lblTHdr, "ZEIT (HH:MM)");
        lv_obj_set_style_text_font(lblTHdr, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(lblTHdr, lv_color_hex(0x88A0B8), 0);
        lv_obj_set_pos(lblTHdr, 198, 4);

        _lblTDay = createCompactTimeField(_contTabTime, 10, 22, 42, adjDayCb);
        _lblTMonth = createCompactTimeField(_contTabTime, 60, 22, 42, adjMonthCb);
        _lblTYear = createCompactTimeField(_contTabTime, 110, 22, 58, adjYearCb);

        lv_obj_t *dot1 = lv_label_create(_contTabTime);
        lv_label_set_text(dot1, ".");
        lv_obj_set_pos(dot1, 54, 52);

        lv_obj_t *dot2 = lv_label_create(_contTabTime);
        lv_label_set_text(dot2, ".");
        lv_obj_set_pos(dot2, 104, 52);

        _lblTHour = createCompactTimeField(_contTabTime, 196, 22, 46, adjHourCb);
        _lblTMin = createCompactTimeField(_contTabTime, 254, 22, 46, adjMinuteCb);

        lv_obj_t *colon = lv_label_create(_contTabTime);
        lv_label_set_text(colon, ":");
        lv_obj_set_pos(colon, 246, 50);

        lv_obj_t *btnSetTime = lv_btn_create(_contTabTime);
        lv_obj_set_size(btnSetTime, 294, 34);
        lv_obj_set_pos(btnSetTime, 10, 108);
        lv_obj_set_style_bg_color(btnSetTime, lv_color_hex(0x1F5673), 0);
        lv_obj_add_event_cb(btnSetTime, applyTimeCb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t *lst = lv_label_create(btnSetTime);
        lv_label_set_text(lst, LV_SYMBOL_OK "  UHRZEIT & DATUM UEBERNEHMEN");
        lv_obj_set_style_text_font(lst, &lv_font_montserrat_12, 0);
        lv_obj_center(lst);

        // Reiter 4: System, WLAN-Schalter & GPS-Standort (WLAN/SYS)
        _contTabSys = createTabContainer(_scrSetup);
        _lblSysSs = createSetupRow(_contTabSys, 6, "Bildschirmschoner", adjSsSecCb, 15);

        // WLAN EIN / AUS Umschalter
        _btnWifiToggle = lv_btn_create(_contTabSys);
        lv_obj_set_size(_btnWifiToggle, 110, 38);
        lv_obj_set_pos(_btnWifiToggle, 6, 46);
        lv_obj_add_event_cb(_btnWifiToggle, toggleWifiCb, LV_EVENT_CLICKED, nullptr);
        _lblWifiToggle = lv_label_create(_btnWifiToggle);
        lv_obj_set_style_text_font(_lblWifiToggle, &lv_font_montserrat_12, 0);
        lv_obj_center(_lblWifiToggle);
        updateWifiToggleVisual();

        // WLAN-Scanner / Zugangsdaten-Menü öffnen
        lv_obj_t *btnOpenWifi = lv_btn_create(_contTabSys);
        lv_obj_set_size(btnOpenWifi, 184, 38);
        lv_obj_set_pos(btnOpenWifi, 124, 46);
        lv_obj_set_style_bg_color(btnOpenWifi, lv_color_hex(0x1F5673), 0);
        lv_obj_add_event_cb(btnOpenWifi, openWifiCb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t *lwf = lv_label_create(btnOpenWifi);
        lv_label_set_text(lwf, LV_SYMBOL_WIFI "  WLAN SCAN / SSID");
        lv_obj_set_style_text_font(lwf, &lv_font_montserrat_12, 0);
        lv_obj_center(lwf);

        // GPS-Koordinaten-Menü öffnen
        lv_obj_t *btnOpenGps = lv_btn_create(_contTabSys);
        lv_obj_set_size(btnOpenGps, 302, 38);
        lv_obj_set_pos(btnOpenGps, 6, 94);
        lv_obj_set_style_bg_color(btnOpenGps, lv_color_hex(0x2A3038), 0);
        lv_obj_add_event_cb(btnOpenGps, openGpsCb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t *lgps = lv_label_create(btnOpenGps);
        lv_label_set_text(lgps, LV_SYMBOL_GPS "  GPS KOORDINATEN EINGEBEN");
        lv_obj_set_style_text_font(lgps, &lv_font_montserrat_12, 0);
        lv_obj_center(lgps);

        // Untere Aktionsleiste: ZURUECK (verwerfen) & SPEICHERN (in Flash sichern)
        lv_obj_t *btnCancel = lv_btn_create(_scrSetup);
        lv_obj_set_size(btnCancel, 146, 36);
        lv_obj_set_pos(btnCancel, 8, 198);
        lv_obj_set_style_bg_color(btnCancel, lv_color_hex(0x555555), 0);
        lv_obj_add_event_cb(btnCancel, setupCancelCb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t *lc = lv_label_create(btnCancel);
        lv_label_set_text(lc, "ZURUECK");
        lv_obj_set_style_text_font(lc, &lv_font_montserrat_12, 0);
        lv_obj_center(lc);

        lv_obj_t *btnSave = lv_btn_create(_scrSetup);
        lv_obj_set_size(btnSave, 146, 36);
        lv_obj_set_pos(btnSave, 166, 198);
        lv_obj_set_style_bg_color(btnSave, lv_color_hex(0x1E6B52), 0);
        lv_obj_add_event_cb(btnSave, setupSaveCb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t *ls = lv_label_create(btnSave);
        lv_label_set_text(ls, "SPEICHERN");
        lv_obj_set_style_text_font(ls, &lv_font_montserrat_12, 0);
        lv_obj_center(ls);
    }

    // Baut das WLAN-Konfigurationsmenü mit Netzwerk-Scanner und Bildschirmtastatur auf
    void buildWifiScreen()
    {
        _scrWifi = lv_obj_create(nullptr);
        lv_obj_set_style_bg_color(_scrWifi, lv_color_hex(0x121417), 0);

        _lblWifiInfo = lv_label_create(_scrWifi);
        lv_label_set_text(_lblWifiInfo, "WLAN Konfiguration");
        lv_obj_set_style_text_font(_lblWifiInfo, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(_lblWifiInfo, lv_color_hex(0x88A0B8), 0);
        lv_obj_set_pos(_lblWifiInfo, 10, 10);

        lv_obj_t *btnScan = lv_btn_create(_scrWifi);
        lv_obj_set_size(btnScan, 82, 26);
        lv_obj_align(btnScan, LV_ALIGN_TOP_RIGHT, -10, 5);
        lv_obj_set_style_bg_color(btnScan, lv_color_hex(0x2A3038), 0);
        lv_obj_add_event_cb(btnScan, wifiRescanCb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t *lsc = lv_label_create(btnScan);
        lv_label_set_text(lsc, LV_SYMBOL_REFRESH " SCAN");
        lv_obj_set_style_text_font(lsc, &lv_font_montserrat_12, 0);
        lv_obj_center(lsc);

        _listWifiScan = lv_list_create(_scrWifi);
        lv_obj_set_size(_listWifiScan, 300, 76);
        lv_obj_set_pos(_listWifiScan, 10, 34);
        lv_obj_set_style_bg_color(_listWifiScan, lv_color_hex(0x1C2026), 0);

        lv_obj_t *lblS = lv_label_create(_scrWifi);
        lv_label_set_text(lblS, "SSID:");
        lv_obj_set_style_text_font(lblS, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(lblS, lv_color_hex(0xDDDDDD), 0);
        lv_obj_set_pos(lblS, 10, 122);

        _taSsid = lv_textarea_create(_scrWifi);
        lv_textarea_set_one_line(_taSsid, true);
        lv_textarea_set_max_length(_taSsid, 32); // IEEE 802.11 max. SSID-Länge
        lv_obj_set_size(_taSsid, 240, 32);
        lv_obj_set_pos(_taSsid, 70, 115);
        lv_obj_add_event_cb(_taSsid, wifiFocusCb, LV_EVENT_CLICKED, nullptr);

        lv_obj_t *lblP = lv_label_create(_scrWifi);
        lv_label_set_text(lblP, "Pass:");
        lv_obj_set_style_text_font(lblP, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(lblP, lv_color_hex(0xDDDDDD), 0);
        lv_obj_set_pos(lblP, 10, 160);

        _taPass = lv_textarea_create(_scrWifi);
        lv_textarea_set_one_line(_taPass, true);
        lv_textarea_set_max_length(_taPass, 63); // WPA2 max. Passwortlänge
        lv_textarea_set_password_mode(_taPass, true);
        lv_obj_set_size(_taPass, 240, 32);
        lv_obj_set_pos(_taPass, 70, 153);
        lv_obj_add_event_cb(_taPass, wifiFocusCb, LV_EVENT_CLICKED, nullptr);

        lv_obj_t *btnBack = lv_btn_create(_scrWifi);
        lv_obj_set_size(btnBack, 115, 34);
        lv_obj_align(btnBack, LV_ALIGN_BOTTOM_LEFT, 10, -8);
        lv_obj_set_style_bg_color(btnBack, lv_color_hex(0x555555), 0);
        lv_obj_add_event_cb(btnBack, wifiBackCb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t *lb = lv_label_create(btnBack);
        lv_label_set_text(lb, "ZURUECK");
        lv_obj_set_style_text_font(lb, &lv_font_montserrat_12, 0);
        lv_obj_center(lb);

        lv_obj_t *btnConn = lv_btn_create(_scrWifi);
        lv_obj_set_size(btnConn, 175, 34);
        lv_obj_align(btnConn, LV_ALIGN_BOTTOM_RIGHT, -10, -8);
        lv_obj_set_style_bg_color(btnConn, lv_color_hex(0x1E6B52), 0);
        lv_obj_add_event_cb(btnConn, wifiSaveCb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t *lc = lv_label_create(btnConn);
        lv_label_set_text(lc, "VERBINDEN & SAVE");
        lv_obj_set_style_text_font(lc, &lv_font_montserrat_12, 0);
        lv_obj_center(lc);
        _kbWifi = lv_keyboard_create(_scrWifi);
        lv_obj_set_size(_kbWifi, 320, 125);
        lv_obj_align(_kbWifi, LV_ALIGN_BOTTOM_MID, 0, 0);
        lv_obj_add_flag(_kbWifi, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_event_cb(_kbWifi, kbWifiEventCb, LV_EVENT_ALL, nullptr);
    }
    // Baut das Menü zur Eingabe der geografischen GPS-Koordinaten auf
    void buildGpsScreen()
    {
        _scrGps = lv_obj_create(nullptr);
        lv_obj_set_style_bg_color(_scrGps, lv_color_hex(0x121417), 0);

        lv_obj_t *title = lv_label_create(_scrGps);
        lv_label_set_text(title, "STANDORT (GPS KOORDINATEN)");
        lv_obj_set_style_text_font(title, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(title, lv_color_hex(0x88A0B8), 0);
        lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 8);

        _lblGpsMsg = lv_label_create(_scrGps);
        lv_label_set_text(_lblGpsMsg, "Dezimalgrad (z.B. 50.2100 / 8.4000)");
        lv_obj_set_style_text_font(_lblGpsMsg, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(_lblGpsMsg, lv_color_hex(0xAAAAAA), 0);
        lv_obj_align(_lblGpsMsg, LV_ALIGN_TOP_MID, 0, 28);

        // Eingabefeld Breitengrad (Latitude)
        lv_obj_t *lblLat = lv_label_create(_scrGps);
        lv_label_set_text(lblLat, "Breite (N):");
        lv_obj_set_style_text_font(lblLat, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(lblLat, lv_color_hex(0xDDDDDD), 0);
        lv_obj_set_pos(lblLat, 12, 58);

        _taLat = lv_textarea_create(_scrGps);
        lv_textarea_set_one_line(_taLat, true);
        lv_textarea_set_max_length(_taLat, 12);
        lv_textarea_set_accepted_chars(_taLat, "0123456789.-,");
        lv_obj_set_size(_taLat, 195, 34);
        lv_obj_set_pos(_taLat, 110, 50);
        lv_obj_add_event_cb(_taLat, gpsFocusCb, LV_EVENT_CLICKED, nullptr);

        // Eingabefeld Längengrad (Longitude)
        lv_obj_t *lblLon = lv_label_create(_scrGps);
        lv_label_set_text(lblLon, "Laenge (E):");
        lv_obj_set_style_text_font(lblLon, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(lblLon, lv_color_hex(0xDDDDDD), 0);
        lv_obj_set_pos(lblLon, 12, 102);

        _taLon = lv_textarea_create(_scrGps);
        lv_textarea_set_one_line(_taLon, true);
        lv_textarea_set_max_length(_taLon, 12);
        lv_textarea_set_accepted_chars(_taLon, "0123456789.-,");
        lv_obj_set_size(_taLon, 195, 34);
        lv_obj_set_pos(_taLon, 110, 94);
        lv_obj_add_event_cb(_taLon, gpsFocusCb, LV_EVENT_CLICKED, nullptr);

        // Untere Buttons: ZURUECK & SPEICHERN
        lv_obj_t *btnBack = lv_btn_create(_scrGps);
        lv_obj_set_size(btnBack, 142, 36);
        lv_obj_align(btnBack, LV_ALIGN_BOTTOM_LEFT, 10, -8);
        lv_obj_set_style_bg_color(btnBack, lv_color_hex(0x555555), 0);
        lv_obj_add_event_cb(btnBack, gpsBackCb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t *lb = lv_label_create(btnBack);
        lv_label_set_text(lb, "ZURUECK");
        lv_obj_set_style_text_font(lb, &lv_font_montserrat_12, 0);
        lv_obj_center(lb);

        lv_obj_t *btnSave = lv_btn_create(_scrGps);
        lv_obj_set_size(btnSave, 142, 36);
        lv_obj_align(btnSave, LV_ALIGN_BOTTOM_RIGHT, -10, -8);
        lv_obj_set_style_bg_color(btnSave, lv_color_hex(0x1E6B52), 0);
        lv_obj_add_event_cb(btnSave, gpsSaveCb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t *ls = lv_label_create(btnSave);
        lv_label_set_text(ls, "SPEICHERN");
        lv_obj_set_style_text_font(ls, &lv_font_montserrat_12, 0);
        lv_obj_center(ls);

        // Zifferntastatur für GPS-Eingabe (initial ausgeblendet)
        _kbGps = lv_keyboard_create(_scrGps);
        lv_keyboard_set_mode(_kbGps, LV_KEYBOARD_MODE_NUMBER);
        lv_obj_set_size(_kbGps, 320, 105);
        lv_obj_align(_kbGps, LV_ALIGN_BOTTOM_MID, 0, 0);
        lv_obj_add_flag(_kbGps, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_event_cb(_kbGps, kbGpsEventCb, LV_EVENT_ALL, nullptr);
    }

    // =====================================================================
    // STATISCHE C-CALLBACKS FÜR LVGL-TREIBER & BENUTZERINTERAKTIONEN
    // =====================================================================

    // Überträgt den gerenderten Bildausschnitt per DMA/SPI an das CoreS3-Display
    static void dispFlushCb(lv_disp_drv_t *d, const lv_area_t *a, lv_color_t *c)
    {
        uint32_t w = (a->x2 - a->x1 + 1), h = (a->y2 - a->y1 + 1);
        M5.Display.startWrite();
        M5.Display.setAddrWindow(a->x1, a->y1, w, h);
        M5.Display.pushPixels(reinterpret_cast<uint16_t *>(&c->full), w * h, true);
        M5.Display.endWrite();
        lv_disp_flush_ready(d);
    }

    // Liest Touch-Koordinaten und fängt den ersten Tipp im Bildschirmschoner ab
    static void touchpadReadCb(lv_indev_drv_t *drv, lv_indev_data_t *data)
    {
        static bool swallow = false;
        auto t = M5.Touch.getDetail();
        if (t.isPressed())
        {
            // Wenn Display gedimmt ist: nur aufwecken und Klick bis zum Loslassen schlucken
            if (_instance && _instance->_isDimmed)
            {
                _instance->wakeDisplay();
                swallow = true;
                data->state = LV_INDEV_STATE_REL;
                return;
            }
            if (swallow)
            {
                data->state = LV_INDEV_STATE_REL;
                return;
            }
            if (_instance)
                _instance->_lastActivityMs = millis();
            data->state = LV_INDEV_STATE_PR;
            data->point.x = t.x;
            data->point.y = t.y;
        }
        else
        {
            swallow = false;
            data->state = LV_INDEV_STATE_REL;
        }
    }

    // Manuelle Fahrbefehle auf dem Hauptbildschirm
    static void btnUpCb(lv_event_t *)
    {
        if (_instance)
            _instance->_relay.command(TwoRelayController::STATE_MOVING_UP);
    }
    static void btnStopCb(lv_event_t *)
    {
        if (_instance)
            _instance->_relay.command(TwoRelayController::STATE_IDLE);
    }
    static void btnDownCb(lv_event_t *)
    {
        if (_instance)
            _instance->_relay.command(TwoRelayController::STATE_MOVING_DOWN);
    }

    // Schaltet die Zeitautomatik (AUTO EIN / AUTO AUS) um
    static void toggleAutoCb(lv_event_t *)
    {
        if (!_instance)
            return;
        _instance->_sched.setEnabled(!_instance->_sched.isEnabled());
        _instance->updateAutoButtonVisual();
        _instance->updateScheduleDisplay();
    }

    // Öffnet das Setup-Menü und lädt die aktuellen Werte in die Arbeitskopie
    static void openSetupCb(lv_event_t *)
    {
        if (!_instance)
            return;
        _instance->_tempCfg = _instance->_sched.config();
        _instance->loadCurrentTimeIntoEditor();
        _instance->refreshSetupLabels();
        _instance->selectSetupTab(0);
        lv_scr_load(_instance->_scrSetup);
    }

    // Wechselt zwischen den 4 Setup-Reitern
    static void tabSelectCb(lv_event_t *e)
    {
        if (_instance)
        {
            int idx = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
            _instance->selectSetupTab(idx);
        }
    }

    // Verwirft Änderungen im Setup-Menü und kehrt zum Hauptbildschirm zurück
    static void setupCancelCb(lv_event_t *)
    {
        if (_instance)
            lv_scr_load(_instance->_scrMain);
    }

    // Speichert Zeitfenster & Bildschirmschoner im Flash und kehrt zurück
    static void setupSaveCb(lv_event_t *)
    {
        if (!_instance)
            return;
        double lat = _instance->_sched.config().latitude;
        double lon = _instance->_sched.config().longitude;
        _instance->_sched.config() = _instance->_tempCfg;
        _instance->_sched.config().latitude = lat;
        _instance->_sched.config().longitude = lon;
        _instance->_sched.saveToFlash();
        _instance->updateScheduleDisplay();
        lv_scr_load(_instance->_scrMain);
    }

    // Anpassungs-Callbacks für Werktags-Zeitfenster (MO-FR)
    static void adjWdUpMinCb(lv_event_t *e)
    {
        if (!_instance)
            return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        auto &c = _instance->_tempCfg;
        c.earliestUpWeekdayMin = constrain(c.earliestUpWeekdayMin + d, 5 * 60, 11 * 60);
        if (c.earliestUpWeekdayMin > c.latestUpWeekdayMin)
            c.latestUpWeekdayMin = c.earliestUpWeekdayMin;
        _instance->refreshSetupLabels();
    }

    static void adjWdUpMaxCb(lv_event_t *e)
    {
        if (!_instance)
            return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        auto &c = _instance->_tempCfg;
        c.latestUpWeekdayMin = constrain(c.latestUpWeekdayMin + d, 5 * 60, 11 * 60 + 30);
        if (c.latestUpWeekdayMin < c.earliestUpWeekdayMin)
            c.earliestUpWeekdayMin = c.latestUpWeekdayMin;
        _instance->refreshSetupLabels();
    }

    static void adjWdDnMinCb(lv_event_t *e)
    {
        if (!_instance)
            return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        auto &c = _instance->_tempCfg;
        c.earliestDownWeekdayMin = constrain(c.earliestDownWeekdayMin + d, 15 * 60, 23 * 60);
        if (c.earliestDownWeekdayMin > c.latestDownWeekdayMin)
            c.latestDownWeekdayMin = c.earliestDownWeekdayMin;
        _instance->refreshSetupLabels();
    }

    static void adjWdDnMaxCb(lv_event_t *e)
    {
        if (!_instance)
            return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        auto &c = _instance->_tempCfg;
        c.latestDownWeekdayMin = constrain(c.latestDownWeekdayMin + d, 15 * 60 + 30, 23 * 60 + 45);
        if (c.latestDownWeekdayMin < c.earliestDownWeekdayMin)
            c.earliestDownWeekdayMin = c.latestDownWeekdayMin;
        _instance->refreshSetupLabels();
    }
    // Anpassungs-Callbacks für Wochenend- & Feiertags-Zeitfenster (SA-SO)
    static void adjWeUpMinCb(lv_event_t *e)
    {
        if (!_instance)
            return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        auto &c = _instance->_tempCfg;
        c.earliestUpWeekendMin = constrain(c.earliestUpWeekendMin + d, 5 * 60, 12 * 60);
        if (c.earliestUpWeekendMin > c.latestUpWeekendMin)
            c.latestUpWeekendMin = c.earliestUpWeekendMin;
        _instance->refreshSetupLabels();
    }

    static void adjWeUpMaxCb(lv_event_t *e)
    {
        if (!_instance)
            return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        auto &c = _instance->_tempCfg;
        c.latestUpWeekendMin = constrain(c.latestUpWeekendMin + d, 5 * 60, 12 * 60 + 30);
        if (c.latestUpWeekendMin < c.earliestUpWeekendMin)
            c.earliestUpWeekendMin = c.latestUpWeekendMin;
        _instance->refreshSetupLabels();
    }

    static void adjWeDnMinCb(lv_event_t *e)
    {
        if (!_instance)
            return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        auto &c = _instance->_tempCfg;
        c.earliestDownWeekendMin = constrain(c.earliestDownWeekendMin + d, 15 * 60, 23 * 60);
        if (c.earliestDownWeekendMin > c.latestDownWeekendMin)
            c.latestDownWeekendMin = c.earliestDownWeekendMin;
        _instance->refreshSetupLabels();
    }

    static void adjWeDnMaxCb(lv_event_t *e)
    {
        if (!_instance)
            return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        auto &c = _instance->_tempCfg;
        c.latestDownWeekendMin = constrain(c.latestDownWeekendMin + d, 15 * 60 + 30, 23 * 60 + 45);
        if (c.latestDownWeekendMin < c.earliestDownWeekendMin)
            c.earliestDownWeekendMin = c.latestDownWeekendMin;
        _instance->refreshSetupLabels();
    }

    // Anpassungs-Callbacks für manuellen Datums- & Uhrzeit-Editor (Reiter ZEIT)
    static void adjDayCb(lv_event_t *e)
    {
        if (!_instance)
            return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        int maxD = getDaysInMonth(_instance->_editYear, _instance->_editMonth);
        _instance->_editDay += d;
        if (_instance->_editDay > maxD)
            _instance->_editDay = 1;
        if (_instance->_editDay < 1)
            _instance->_editDay = maxD;
        _instance->refreshSetupLabels();
    }

    static void adjMonthCb(lv_event_t *e)
    {
        if (!_instance)
            return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        _instance->_editMonth += d;
        if (_instance->_editMonth > 12)
            _instance->_editMonth = 1;
        if (_instance->_editMonth < 1)
            _instance->_editMonth = 12;
        int maxD = getDaysInMonth(_instance->_editYear, _instance->_editMonth);
        if (_instance->_editDay > maxD)
            _instance->_editDay = maxD;
        _instance->refreshSetupLabels();
    }

    static void adjYearCb(lv_event_t *e)
    {
        if (!_instance)
            return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        _instance->_editYear = constrain(_instance->_editYear + d, 2024, 2099);
        int maxD = getDaysInMonth(_instance->_editYear, _instance->_editMonth);
        if (_instance->_editDay > maxD)
            _instance->_editDay = maxD;
        _instance->refreshSetupLabels();
    }

    static void adjHourCb(lv_event_t *e)
    {
        if (!_instance)
            return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        _instance->_editHour = (_instance->_editHour + d + 24) % 24;
        _instance->refreshSetupLabels();
    }

    static void adjMinuteCb(lv_event_t *e)
    {
        if (!_instance)
            return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        _instance->_editMinute = (_instance->_editMinute + d + 60) % 60;
        _instance->refreshSetupLabels();
    }

    // Übernimmt die eingestellte Zeit in Systemuhr + Hardware-RTC und kehrt zurück
    static void applyTimeCb(lv_event_t *)
    {
        if (!_instance)
            return;
        _instance->_sched.setManualDateTime(_instance->_editYear, _instance->_editMonth,
                                            _instance->_editDay, _instance->_editHour,
                                            _instance->_editMinute, 0);
        _instance->updateClockDisplay();
        lv_scr_load(_instance->_scrMain);
    }

    // Ändert den Bildschirmschoner-Timeout in 15-Sekunden-Schritten (0 = AUS, max. 600s)
    static void adjSsSecCb(lv_event_t *e)
    {
        if (!_instance)
            return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        int next = static_cast<int>(_instance->_tempCfg.screensaverSec) + d;
        _instance->_tempCfg.screensaverSec = static_cast<uint16_t>(constrain(next, 0, 600));
        _instance->refreshSetupLabels();
    }

    // Schaltet das WLAN-Funkmodul im Reiter WLAN/SYS ein oder aus
    static void toggleWifiCb(lv_event_t *)
    {
        if (!_instance)
            return;
        _instance->_sched.setWifiEnabled(!_instance->_sched.isWifiEnabled());
        _instance->updateWifiToggleVisual();
    }

    // Übernimmt eine aus der Scan-Liste angetippte SSID in das Textfeld
    static void wifiScanItemCb(lv_event_t *e)
    {
        if (!_instance)
            return;
        lv_obj_t *btn = lv_event_get_target(e);
        const char *ssid = lv_list_get_btn_text(_instance->_listWifiScan, btn);
        if (ssid)
        {
            lv_textarea_set_text(_instance->_taSsid, ssid);
            lv_label_set_text_fmt(_instance->_lblWifiInfo, "Uebernommen: %s", ssid);
        }
    }

    // Öffnet das WLAN-Menü und startet sofort einen asynchronen Netzwerk-Scan
    static void openWifiCb(lv_event_t *)
    {
        if (!_instance)
            return;
        lv_textarea_set_text(_instance->_taSsid, _instance->_sched.getWifiSsid().c_str());
        lv_textarea_set_text(_instance->_taPass, _instance->_sched.getWifiPass().c_str());
        lv_obj_add_flag(_instance->_kbWifi, LV_OBJ_FLAG_HIDDEN);
        lv_scr_load(_instance->_scrWifi);
        _instance->runWifiScan();
    }

    static void wifiRescanCb(lv_event_t *)
    {
        if (!_instance)
            return;
        lv_obj_add_flag(_instance->_kbWifi, LV_OBJ_FLAG_HIDDEN);
        _instance->runWifiScan();
    }

    static void wifiFocusCb(lv_event_t *e)
    {
        if (!_instance)
            return;
        lv_keyboard_set_textarea(_instance->_kbWifi, lv_event_get_target(e));
        lv_obj_clear_flag(_instance->_kbWifi, LV_OBJ_FLAG_HIDDEN);
    }

    static void kbWifiEventCb(lv_event_t *e)
    {
        if (!_instance)
            return;
        lv_event_code_t code = lv_event_get_code(e);
        if (code == LV_EVENT_READY || code == LV_EVENT_CANCEL)
        {
            lv_obj_add_flag(_instance->_kbWifi, LV_OBJ_FLAG_HIDDEN);
        }
    }

    static void wifiBackCb(lv_event_t *)
    {
        if (!_instance)
            return;
        _instance->_wifiScanning = false;
        WiFi.scanDelete();
        lv_obj_add_flag(_instance->_kbWifi, LV_OBJ_FLAG_HIDDEN);
        lv_scr_load(_instance->_scrSetup);
    }

    // Speichert WLAN-Zugangsdaten im NVS-Flash und verbindet sich neu
    static void wifiSaveCb(lv_event_t *)
    {
        if (!_instance)
            return;
        _instance->_wifiScanning = false;
        WiFi.scanDelete();
        lv_obj_add_flag(_instance->_kbWifi, LV_OBJ_FLAG_HIDDEN);
        String newSsid = lv_textarea_get_text(_instance->_taSsid);
        String newPass = lv_textarea_get_text(_instance->_taPass);
        newSsid.trim();
        if (newSsid.length() > 0)
        {
            _instance->_sched.saveWifiCredentials(newSsid, newPass);
        }
        lv_scr_load(_instance->_scrMain);
    }

    // Öffnet das GPS-Menü und lädt die aktuellen Dezimalgrad-Koordinaten
    static void openGpsCb(lv_event_t *)
    {
        if (!_instance)
            return;
        char latBuf[20], lonBuf[20];
        snprintf(latBuf, sizeof(latBuf), "%.4f", _instance->_sched.config().latitude);
        snprintf(lonBuf, sizeof(lonBuf), "%.4f", _instance->_sched.config().longitude);
        lv_textarea_set_text(_instance->_taLat, latBuf);
        lv_textarea_set_text(_instance->_taLon, lonBuf);
        lv_label_set_text(_instance->_lblGpsMsg, "Dezimalgrad (z.B. 50.2100 / 8.4000)");
        lv_obj_add_flag(_instance->_kbGps, LV_OBJ_FLAG_HIDDEN);
        lv_scr_load(_instance->_scrGps);
    }

    static void gpsFocusCb(lv_event_t *e)
    {
        if (!_instance)
            return;
        lv_keyboard_set_textarea(_instance->_kbGps, lv_event_get_target(e));
        lv_obj_clear_flag(_instance->_kbGps, LV_OBJ_FLAG_HIDDEN);
    }

    static void kbGpsEventCb(lv_event_t *e)
    {
        if (!_instance)
            return;
        lv_event_code_t code = lv_event_get_code(e);
        if (code == LV_EVENT_READY || code == LV_EVENT_CANCEL)
        {
            lv_obj_add_flag(_instance->_kbGps, LV_OBJ_FLAG_HIDDEN);
        }
    }

    static void gpsBackCb(lv_event_t *)
    {
        if (!_instance)
            return;
        lv_obj_add_flag(_instance->_kbGps, LV_OBJ_FLAG_HIDDEN);
        lv_scr_load(_instance->_scrSetup);
    }

    // Validiert und speichert die eingegebenen GPS-Koordinaten (-65..+65° N, -180..+180° E)
    static void gpsSaveCb(lv_event_t *)
    {
        if (!_instance)
            return;
        lv_obj_add_flag(_instance->_kbGps, LV_OBJ_FLAG_HIDDEN);
        String latStr = lv_textarea_get_text(_instance->_taLat);
        String lonStr = lv_textarea_get_text(_instance->_taLon);
        latStr.replace(',', '.');
        lonStr.replace(',', '.');
        latStr.trim();
        lonStr.trim();

        char *endLat = nullptr;
        char *endLon = nullptr;
        double newLat = strtod(latStr.c_str(), &endLat);
        double newLon = strtod(lonStr.c_str(), &endLon);

        if (latStr.length() == 0 || lonStr.length() == 0 ||
            *endLat != '\0' || *endLon != '\0' ||
            newLat < -65.0 || newLat > 65.0 || newLon < -180.0 || newLon > 180.0)
        {
            lv_label_set_text(_instance->_lblGpsMsg, "Ungueltige Koordinaten (-65..65)!");
            return;
        }
        _instance->_sched.saveGpsCoordinates(newLat, newLon);
        _instance->updateScheduleDisplay();
        lv_scr_load(_instance->_scrMain);
    }
};
ShutterUI *ShutterUI::_instance = nullptr;
