#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <M5Unified.h>
#include <lvgl.h>
#include "2-relay.h"
#include "shutter_scheduler.h"

// =========================================================================
// LVGL-BENUTZEROBERFLÄCHE & BILDSCHIRMSCHONER-VERWALTUNG (0/90/180/270°)
// =========================================================================
class ShutterUI {
public:
    ShutterUI(TwoRelayController& relayCtrl, ShutterScheduler& scheduler)
        : _relay(relayCtrl), _sched(scheduler) {
        _instance = this;
    }

    // Initialisiert LVGL, Display-/Touch-Treiber und erstellt alle 4 Screens
    void begin() {
        lv_init();
        lv_disp_draw_buf_init(&_drawBuf, _buf1, nullptr, 320 * 40);

        uint8_t rot = _sched.getScreenRotation();
        if (M5.Display.getRotation() != rot) {
            M5.Display.setRotation(rot);
        }

        // Display-Treiber mit echten Hardware-Abmessungen initialisieren
        lv_disp_drv_init(&_dispDrv);
        _dispDrv.hor_res  = M5.Display.width();
        _dispDrv.ver_res  = M5.Display.height();
        _dispDrv.flush_cb = dispFlushCb;
        _dispDrv.draw_buf = &_drawBuf;
        _disp = lv_disp_drv_register(&_dispDrv);

        // Kapazitiver Touchscreen-Treiber mit integriertem Bildschirmschoner-Schutz
        static lv_indev_drv_t indevDrv;
        lv_indev_drv_init(&indevDrv);
        indevDrv.type    = LV_INDEV_TYPE_POINTER;
        indevDrv.read_cb = touchpadReadCb;
        lv_indev_drv_register(&indevDrv);

        // Alle Bildschirme vorab im Speicher aufbauen
        buildMainScreen();
        updateClockDisplay();
        buildSetupScreen();
        buildWifiScreen();
        buildGpsScreen();

        // Gespeicherte Ausrichtung auf alle Screens anwenden
        applyLayoutForRotation(rot);

        lv_scr_load(_scrMain);
        _lastActivityMs = millis();
    }

    // Zyklisches UI-Update (LVGL-Timer, Bildschirmschoner, asynchroner Scan & Sekundentakt)
    void update() {
        lv_timer_handler();
        updateScreensaver();

        if (_wifiScanning) {
            pollWifiScan();
        }

        uint32_t now = millis();
        if (now - _lastUiUpdateMs >= 1000) {
            _lastUiUpdateMs = now;
            updateWifiIcon();
            updateClockDisplay();
        }
    }

    // Aktualisiert die zentrale Statuszeile (z. B. "BEREIT", "FAEHRT AUF", "I2C STOERUNG!")
    void setStatus(const char* text, uint32_t hexColor) {
        if (_lblStatus != nullptr) {
            lv_label_set_text(_lblStatus, text);
            lv_obj_set_style_text_color(_lblStatus, lv_color_hex(hexColor), 0);
        }
    }

private:
    static ShutterUI* _instance;

    TwoRelayController& _relay;
    ShutterScheduler& _sched;

    // LVGL-Zeichenpuffer & Display-Treiber
    lv_disp_draw_buf_t _drawBuf;
    lv_color_t _buf1[320 * 40];
    lv_disp_drv_t _dispDrv;
    lv_disp_t* _disp = nullptr;

    // Die 4 Hauptansichten der Anwendung
    lv_obj_t* _scrMain  = nullptr;
    lv_obj_t* _scrSetup = nullptr;
    lv_obj_t* _scrWifi  = nullptr;
    lv_obj_t* _scrGps   = nullptr;

    // Elemente auf dem Hauptbildschirm
    lv_obj_t* _lblTime     = nullptr;
    lv_obj_t* _lblDate     = nullptr;
    lv_obj_t* _lblWifi     = nullptr;
    lv_obj_t* _btnSetup    = nullptr;
    lv_obj_t* _lblStatus   = nullptr;
    lv_obj_t* _lblSchedule = nullptr;
    lv_obj_t* _btnAuto     = nullptr;
    lv_obj_t* _lblAuto     = nullptr;
    lv_obj_t* _btnUp       = nullptr;
    lv_obj_t* _btnStop     = nullptr;
    lv_obj_t* _btnDown     = nullptr;

    // Reiter-Buttons und Container im Setup-Menü
    lv_obj_t* _btnTabWd   = nullptr;
    lv_obj_t* _btnTabWe   = nullptr;
    lv_obj_t* _btnTabTime = nullptr;
    lv_obj_t* _btnTabSys  = nullptr;

    lv_obj_t* _contTabWd   = nullptr;
    lv_obj_t* _contTabWe   = nullptr;
    lv_obj_t* _contTabTime = nullptr;
    lv_obj_t* _contTabSys  = nullptr;

    lv_obj_t* _btnCancel = nullptr;
    lv_obj_t* _btnSave   = nullptr;

    // Zeilen-Elemente für dynamisches Quer-/Hochformat-Resizing
    struct SetupRowWidgets {
        lv_obj_t* title = nullptr;
        lv_obj_t* minus = nullptr;
        lv_obj_t* val   = nullptr;
        lv_obj_t* plus  = nullptr;
    };

    SchedulerConfig _tempCfg;
    SetupRowWidgets _rowWdUpMin, _rowWdUpMax, _rowWdDnMin, _rowWdDnMax;
    SetupRowWidgets _rowWeUpMin, _rowWeUpMax, _rowWeDnMin, _rowWeDnMax;
    SetupRowWidgets _rowSysSs;

    // Zeit-Editor-Elemente (Reiter ZEIT)
    int _editYear   = 2026;
    int _editMonth  = 12;
    int _editDay    = 18;
    int _editHour   = 12;
    int _editMinute = 0;

    lv_obj_t* _lblDHdr = nullptr;
    lv_obj_t* _lblTHdr = nullptr;
    lv_obj_t* _lblTDay = nullptr, *_btnDayP = nullptr, *_btnDayM = nullptr;
    lv_obj_t* _lblTMonth = nullptr, *_btnMonP = nullptr, *_btnMonM = nullptr;
    lv_obj_t* _lblTYear = nullptr, *_btnYrP = nullptr, *_btnYrM = nullptr;
    lv_obj_t* _dot1 = nullptr, *_dot2 = nullptr, *_colon = nullptr;
    lv_obj_t* _lblTHour = nullptr, *_btnHrP = nullptr, *_btnHrM = nullptr;
    lv_obj_t* _lblTMin = nullptr, *_btnMinP = nullptr, *_btnMinM = nullptr;
    lv_obj_t* _btnSetTime = nullptr;
    // Elemente im Reiter WLAN/SYS
    lv_obj_t* _btnWifiToggle = nullptr;
    lv_obj_t* _lblWifiToggle = nullptr;
    lv_obj_t* _btnOpenWifi   = nullptr;
    lv_obj_t* _btnOpenGps    = nullptr;
    lv_obj_t* _btnRotate     = nullptr;
    lv_obj_t* _lblRotate     = nullptr;

    // Elemente im WLAN-Menü
    lv_obj_t* _taSsid        = nullptr;
    lv_obj_t* _taPass        = nullptr;
    lv_obj_t* _listWifiScan  = nullptr;
    lv_obj_t* _lblWifiInfo   = nullptr;
    lv_obj_t* _kbWifi        = nullptr;
    lv_obj_t* _btnWifiBack   = nullptr;
    lv_obj_t* _btnWifiConn   = nullptr;

    // Elemente im GPS-Menü
    lv_obj_t* _taLat      = nullptr;
    lv_obj_t* _taLon      = nullptr;
    lv_obj_t* _lblGpsMsg  = nullptr;
    lv_obj_t* _kbGps      = nullptr;
    lv_obj_t* _btnGpsBack = nullptr;
    lv_obj_t* _btnGpsSave = nullptr;

    // Zeitstempel & Status-Flags für Bildschirmschoner und Hintergrund-Scan
    uint32_t _lastActivityMs = 0;
    uint32_t _lastUiUpdateMs = 0;
    bool _isDimmed           = false;
    bool _wifiScanning       = false;

    // Setzt die Display-Helligkeit wieder auf den normalen Arbeitswert
    void wakeDisplay() {
        _lastActivityMs = millis();
        if (_isDimmed) {
            _isDimmed = false;
            M5.Display.setBrightness(_sched.config().activeBrightness);
        }
    }

    // Dimmt das Display nach Ablauf der eingestellten Inaktivitätszeit ab
    void updateScreensaver() {
        uint16_t timeoutSec = _sched.config().screensaverSec;
        if (timeoutSec == 0) {
            if (_isDimmed) wakeDisplay();
            return;
        }
        if (!_isDimmed && (millis() - _lastActivityMs >= static_cast<uint32_t>(timeoutSec) * 1000UL)) {
            _isDimmed = true;
            M5.Display.setBrightness(_sched.config().dimBrightness);
        }
    }

    // Färbt das WLAN-Symbol je nach Status (Grün = verbunden, Orange = sucht, Grau = aus)
    void updateWifiIcon() {
        if (_lblWifi == nullptr) return;
        uint32_t col = 0x444444;
        if (_sched.isWifiConnected())     col = 0x00FF88;
        else if (_sched.isWifiEnabled())  col = 0xFFAA00;
        lv_obj_set_style_text_color(_lblWifi, lv_color_hex(col), 0);
    }

    // Aktualisiert Farbe und Beschriftung des großen AUTO-Buttons oben rechts
    void updateAutoButtonVisual() {
        if (_btnAuto == nullptr || _lblAuto == nullptr) return;
        bool en = _sched.isEnabled();
        lv_obj_set_style_bg_color(_btnAuto, lv_color_hex(en ? 0x1E6B52 : 0x444A52), 0);
        lv_label_set_text(_lblAuto, en ? "AUTO EIN" : "AUTO AUS");
    }

    // Aktualisiert Farbe und Beschriftung des WLAN-Schalters im Setup-Menü
    void updateWifiToggleVisual() {
        if (_btnWifiToggle == nullptr || _lblWifiToggle == nullptr) return;
        bool en = _sched.isWifiEnabled();
        lv_obj_set_style_bg_color(_btnWifiToggle, lv_color_hex(en ? 0x1E6B52 : 0x6B2626), 0);
        lv_label_set_text(_lblWifiToggle, en ? "WLAN EIN" : "WLAN AUS");
    }

    // Aktualisiert die Anzeige der nächsten berechneten Schaltzeiten (responsiv für Quer- & Hochformat)
    void updateScheduleDisplay() {
        if (_lblSchedule == nullptr) return;
        bool portrait = (M5.Display.height() > M5.Display.width());

        if (!_sched.isEnabled()) {
            lv_label_set_text(_lblSchedule, portrait ? "AUTO AUS | --:-- / --:--" : "AUTO AUS | AUF: --:--  AB: --:--");
        } else if (_sched.isTimeValid()) {
            char upStr[8], downStr[8], schedBuf[64];
            ShutterScheduler::formatMinutes(_sched.getTargetUpMinutes(), upStr, sizeof(upStr));
            ShutterScheduler::formatMinutes(_sched.getTargetDownMinutes(), downStr, sizeof(downStr));
            const char* dayMode = _sched.isHolidayToday() ? "FEIERTAG" : (_sched.isWeekendToday() ? "WE" : "MO-FR");

            if (portrait) {
                snprintf(schedBuf, sizeof(schedBuf), "%s | %s%s - %s%s",
                         dayMode,
                         upStr, _sched.isUpCapped() ? "*" : "",
                         downStr, _sched.isDownCapped() ? "*" : "");
            } else {
                snprintf(schedBuf, sizeof(schedBuf), "%s | AUF: %s%s  AB: %s%s",
                         dayMode,
                         upStr, _sched.isUpCapped() ? " (LIM)" : "",
                         downStr, _sched.isDownCapped() ? " (LIM)" : "");
            }
            lv_label_set_text(_lblSchedule, schedBuf);
        } else {
            lv_label_set_text(_lblSchedule, portrait ? "AUTO: --:-- / --:--" : "AUTO AUF: --:--  |  AB: --:--");
        }
    }

    // Aktualisiert Uhrzeit, Datum und Schaltzeiten auf dem Hauptbildschirm
    void updateClockDisplay() {
        struct tm timeinfo;
        if (getLocalTime(&timeinfo, 5) && timeinfo.tm_year >= 124) {
            char timeStr[16], dateStr[16];
            strftime(timeStr, sizeof(timeStr), "%H:%M:%S", &timeinfo);
            strftime(dateStr, sizeof(dateStr), "%d.%m.%Y", &timeinfo);
            if (_lblTime) lv_label_set_text(_lblTime, timeStr);
            if (_lblDate) lv_label_set_text(_lblDate, dateStr);
        }
        updateScheduleDisplay();
    }

    // Berechnet die maximale Anzahl der Tage eines Monats (inkl. Schaltjahresregel)
    static int getDaysInMonth(int year, int month) {
        constexpr int kDays[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
        if (month < 1 || month > 12) return 31;
        if (month == 2 && ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0))) return 29;
        return kDays[month - 1];
    }

    // Übernimmt die aktuelle Systemzeit als Startwert in den manuellen Zeit-Editor
    void loadCurrentTimeIntoEditor() {
        struct tm timeinfo;
        if (getLocalTime(&timeinfo, 5) && timeinfo.tm_year >= 124) {
            _editYear   = timeinfo.tm_year + 1900;
            _editMonth  = timeinfo.tm_mon + 1;
            _editDay    = timeinfo.tm_mday;
            _editHour   = timeinfo.tm_hour;
            _editMinute = timeinfo.tm_min;
        }
    }

    // Aktualisiert alle Wert-Anzeigen innerhalb der 4 Setup-Tabs
    void refreshSetupLabels() {
        char buf[24];

        // Tab 1: Werktag (MO-FR)
        ShutterScheduler::formatMinutes(_tempCfg.earliestUpWeekdayMin, buf, sizeof(buf));
        lv_label_set_text(_rowWdUpMin.val, buf);
        ShutterScheduler::formatMinutes(_tempCfg.latestUpWeekdayMin, buf, sizeof(buf));
        lv_label_set_text(_rowWdUpMax.val, buf);
        ShutterScheduler::formatMinutes(_tempCfg.earliestDownWeekdayMin, buf, sizeof(buf));
        lv_label_set_text(_rowWdDnMin.val, buf);
        ShutterScheduler::formatMinutes(_tempCfg.latestDownWeekdayMin, buf, sizeof(buf));
        lv_label_set_text(_rowWdDnMax.val, buf);

        // Tab 2: Wochenende & Feiertage (SA-SO)
        ShutterScheduler::formatMinutes(_tempCfg.earliestUpWeekendMin, buf, sizeof(buf));
        lv_label_set_text(_rowWeUpMin.val, buf);
        ShutterScheduler::formatMinutes(_tempCfg.latestUpWeekendMin, buf, sizeof(buf));
        lv_label_set_text(_rowWeUpMax.val, buf);
        ShutterScheduler::formatMinutes(_tempCfg.earliestDownWeekendMin, buf, sizeof(buf));
        lv_label_set_text(_rowWeDnMin.val, buf);
        ShutterScheduler::formatMinutes(_tempCfg.latestDownWeekendMin, buf, sizeof(buf));
        lv_label_set_text(_rowWeDnMax.val, buf);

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
        if (_tempCfg.screensaverSec == 0) {
            lv_label_set_text(_rowSysSs.val, "AUS");
        } else {
            snprintf(buf, sizeof(buf), "%u s", _tempCfg.screensaverSec);
            lv_label_set_text(_rowSysSs.val, buf);
        }
        updateWifiToggleVisual();
    }

    // Blendet den gewählten Setup-Tab ein und hebt den zugehörigen Reiter farblich hervor
    void selectSetupTab(int idx) {
        if (idx == 0) lv_obj_clear_flag(_contTabWd, LV_OBJ_FLAG_HIDDEN);
        else          lv_obj_add_flag(_contTabWd, LV_OBJ_FLAG_HIDDEN);

        if (idx == 1) lv_obj_clear_flag(_contTabWe, LV_OBJ_FLAG_HIDDEN);
        else          lv_obj_add_flag(_contTabWe, LV_OBJ_FLAG_HIDDEN);

        if (idx == 2) {
            loadCurrentTimeIntoEditor();
            refreshSetupLabels();
            lv_obj_clear_flag(_contTabTime, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(_contTabTime, LV_OBJ_FLAG_HIDDEN);
        }

        if (idx == 3) {
            updateWifiToggleVisual();
            lv_obj_clear_flag(_contTabSys, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(_contTabSys, LV_OBJ_FLAG_HIDDEN);
        }

        lv_obj_set_style_bg_color(_btnTabWd,   lv_color_hex(idx == 0 ? 0x1F5673 : 0x2A3038), 0);
        lv_obj_set_style_bg_color(_btnTabWe,   lv_color_hex(idx == 1 ? 0x1F5673 : 0x2A3038), 0);
        lv_obj_set_style_bg_color(_btnTabTime, lv_color_hex(idx == 2 ? 0x1F5673 : 0x2A3038), 0);
        lv_obj_set_style_bg_color(_btnTabSys,  lv_color_hex(idx == 3 ? 0x1F5673 : 0x2A3038), 0);
    }

    // Startet einen asynchronen, nicht-blockierenden WLAN-Scan im Hintergrund
    void runWifiScan() {
        lv_obj_clean(_listWifiScan);
        if (!_sched.isWifiEnabled()) {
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
    void pollWifiScan() {
        int n = WiFi.scanComplete();
        if (n == WIFI_SCAN_RUNNING) {
            return;
        }

        _wifiScanning = false;
        if (n <= 0) {
            lv_label_set_text(_lblWifiInfo, "Keine WLAN-Netze gefunden.");
            WiFi.scanDelete();
            return;
        }

        lv_label_set_text_fmt(_lblWifiInfo, "%d Netze gefunden (antippen):", n);
        for (int i = 0; i < n && i < 10; i++) {
            String ssid = WiFi.SSID(i);
            if (ssid.length() == 0) continue;
            lv_obj_t* btn = lv_list_add_btn(_listWifiScan, LV_SYMBOL_WIFI, ssid.c_str());
            lv_obj_set_style_text_font(btn, &lv_font_montserrat_14, 0);
            lv_obj_add_event_cb(btn, wifiScanItemCb, LV_EVENT_CLICKED, nullptr);
        }
        WiFi.scanDelete();
    }

    // Hilfsfunktion zur responsiven Positionierung einer Einstellzeile (Quer- & Hochformat)
    void layoutSetupRow(SetupRowWidgets& r, int y, bool portrait) {
        if (portrait) {
            lv_obj_set_width(r.title, 108);
            lv_obj_set_pos(r.title, 4, y + 6);
            lv_obj_set_size(r.minus, 30, 28);
            lv_obj_set_pos(r.minus, 114, y);
            lv_obj_set_width(r.val, 50);
            lv_obj_set_pos(r.val, 146, y + 6);
            lv_obj_set_size(r.plus, 30, 28);
            lv_obj_set_pos(r.plus, 198, y);
        } else {
            lv_obj_set_width(r.title, 168);
            lv_obj_set_pos(r.title, 4, y + 6);
            lv_obj_set_size(r.minus, 36, 28);
            lv_obj_set_pos(r.minus, 176, y);
            lv_obj_set_width(r.val, 58);
            lv_obj_set_pos(r.val, 214, y + 6);
            lv_obj_set_size(r.plus, 36, 28);
            lv_obj_set_pos(r.plus, 274, y);
        }
    }

    // Hilfsfunktion zur Positionierung eines vertikalen Zeit-/Datumsfelds
    void layoutCompactTimeField(lv_obj_t* btnP, lv_obj_t* lbl, lv_obj_t* btnM, int x, int y, int w) {
        lv_obj_set_size(btnP, w, 24);
        lv_obj_set_pos(btnP, x, y);
        lv_obj_set_width(lbl, w);
        lv_obj_set_pos(lbl, x, y + 28);
        lv_obj_set_size(btnM, w, 24);
        lv_obj_set_pos(btnM, x, y + 50);
    }

    // Passt LVGL-Auflösung und alle 4 Bildschirme an 0°, 90°, 180° oder 270° an
    void applyLayoutForRotation(uint8_t rot) {
        if (M5.Display.getRotation() != rot) {
            M5.Display.setRotation(rot);
        }

        // Echte Hardware-Abmessungen direkt vom Display-Treiber abfragen
        int W = M5.Display.width();
        int H = M5.Display.height();
        bool portrait = (H > W);

        _dispDrv.hor_res = W;
        _dispDrv.ver_res = H;
        if (_disp != nullptr) {
            lv_disp_drv_update(_disp, &_dispDrv);
        }

        // 1. Hauptbildschirm anpassen
        if (portrait) {
            lv_obj_set_size(_btnSetup, 46, 34);
            lv_obj_set_pos(_btnSetup, 114, 5);
            lv_obj_set_size(_btnAuto, 68, 34);
            lv_obj_align(_btnAuto, LV_ALIGN_TOP_RIGHT, -6, 5);

            lv_obj_set_size(_btnUp, 216, 62);
            lv_obj_align(_btnUp, LV_ALIGN_TOP_MID, 0, 106);
            lv_obj_set_size(_btnStop, 216, 62);
            lv_obj_align(_btnStop, LV_ALIGN_TOP_MID, 0, 176);
            lv_obj_set_size(_btnDown, 216, 62);
            lv_obj_align(_btnDown, LV_ALIGN_TOP_MID, 0, 246);
        } else {
            lv_obj_set_size(_btnSetup, 92, 34);
            lv_obj_set_pos(_btnSetup, 122, 5);
            lv_obj_set_size(_btnAuto, 86, 34);
            lv_obj_align(_btnAuto, LV_ALIGN_TOP_RIGHT, -6, 5);

            lv_obj_set_size(_btnUp, 92, 120);
            lv_obj_align(_btnUp, LV_ALIGN_BOTTOM_LEFT, 12, -12);
            lv_obj_set_size(_btnStop, 92, 120);
            lv_obj_align(_btnStop, LV_ALIGN_BOTTOM_MID, 0, -12);
            lv_obj_set_size(_btnDown, 92, 120);
            lv_obj_align(_btnDown, LV_ALIGN_BOTTOM_RIGHT, -12, -12);
        }

        // 2. Setup-Menü: Reiterleiste, Container & untere Buttons anpassen
        int tabW = portrait ? 54 : 73;
        int gap  = portrait ? 4 : 5;
        lv_obj_set_size(_btnTabWd,   tabW, 30); lv_obj_set_pos(_btnTabWd,   6, 6);
        lv_obj_set_size(_btnTabWe,   tabW, 30); lv_obj_set_pos(_btnTabWe,   6 + (tabW + gap), 6);
        lv_obj_set_size(_btnTabTime, tabW, 30); lv_obj_set_pos(_btnTabTime, 6 + 2 * (tabW + gap), 6);
        lv_obj_set_size(_btnTabSys,  tabW, 30); lv_obj_set_pos(_btnTabSys,  6 + 3 * (tabW + gap), 6);

        int contW = W - 6;
        int contH = H - 90;
        lv_obj_set_size(_contTabWd,   contW, contH);
        lv_obj_set_size(_contTabWe,   contW, contH);
        lv_obj_set_size(_contTabTime, contW, contH);
        lv_obj_set_size(_contTabSys,  contW, contH);

        int btmW = (W - 24) / 2;
        int btmY = H - 42;
        lv_obj_set_size(_btnCancel, btmW, 36);
        lv_obj_set_pos(_btnCancel, 8, btmY);
        lv_obj_set_size(_btnSave, btmW, 36);
        lv_obj_set_pos(_btnSave, 16 + btmW, btmY);

        // Zeilen in MO-FR, SA-SO und WLAN/SYS anpassen
        layoutSetupRow(_rowWdUpMin, 4,   portrait);
        layoutSetupRow(_rowWdUpMax, 40,  portrait);
        layoutSetupRow(_rowWdDnMin, 76,  portrait);
        layoutSetupRow(_rowWdDnMax, 112, portrait);

        layoutSetupRow(_rowWeUpMin, 4,   portrait);
        layoutSetupRow(_rowWeUpMax, 40,  portrait);
        layoutSetupRow(_rowWeDnMin, 76,  portrait);
        layoutSetupRow(_rowWeDnMax, 112, portrait);

        layoutSetupRow(_rowSysSs, 6, portrait);

        // Zeit-Editor (Reiter ZEIT) anpassen
        if (portrait) {
            lv_obj_set_pos(_lblDHdr, 12, 4);
            layoutCompactTimeField(_btnDayP, _lblTDay,   _btnDayM, 12,  22, 46);
            lv_obj_set_pos(_dot1, 61, 52);
            layoutCompactTimeField(_btnMonP, _lblTMonth, _btnMonM, 68,  22, 46);
            lv_obj_set_pos(_dot2, 117, 52);
            layoutCompactTimeField(_btnYrP,  _lblTYear,  _btnYrM,  124, 22, 68);

            lv_obj_set_pos(_lblTHdr, 12, 102);
            layoutCompactTimeField(_btnHrP,  _lblTHour,  _btnHrM,  12,  120, 52);
            lv_obj_set_pos(_colon, 68, 148);
            layoutCompactTimeField(_btnMinP, _lblTMin,   _btnMinM, 76,  120, 52);

            lv_obj_set_size(_btnSetTime, 214, 34);
            lv_obj_set_pos(_btnSetTime, 10, 196);
        } else {
            lv_obj_set_pos(_lblDHdr, 12, 4);
            layoutCompactTimeField(_btnDayP, _lblTDay,   _btnDayM, 10,  22, 42);
            lv_obj_set_pos(_dot1, 54, 52);
            layoutCompactTimeField(_btnMonP, _lblTMonth, _btnMonM, 60,  22, 42);
            lv_obj_set_pos(_dot2, 104, 52);
            layoutCompactTimeField(_btnYrP,  _lblTYear,  _btnYrM,  110, 22, 58);

            lv_obj_set_pos(_lblTHdr, 198, 4);
            layoutCompactTimeField(_btnHrP,  _lblTHour,  _btnHrM,  196, 22, 46);
            lv_obj_set_pos(_colon, 246, 50);
            layoutCompactTimeField(_btnMinP, _lblTMin,   _btnMinM, 254, 22, 46);

            lv_obj_set_size(_btnSetTime, 294, 34);
            lv_obj_set_pos(_btnSetTime, 10, 108);
        }

        // Buttons im Reiter WLAN/SYS anpassen
        if (portrait) {
            lv_obj_set_size(_btnWifiToggle, 222, 38); lv_obj_set_pos(_btnWifiToggle, 6, 46);
            lv_obj_set_size(_btnOpenWifi,   222, 38); lv_obj_set_pos(_btnOpenWifi,   6, 90);
            lv_obj_set_size(_btnOpenGps,    108, 38); lv_obj_set_pos(_btnOpenGps,    6, 134);
            lv_obj_set_size(_btnRotate,     108, 38); lv_obj_set_pos(_btnRotate,     120, 134);
        } else {
            lv_obj_set_size(_btnWifiToggle, 110, 38); lv_obj_set_pos(_btnWifiToggle, 6, 46);
            lv_obj_set_size(_btnOpenWifi,   184, 38); lv_obj_set_pos(_btnOpenWifi,   124, 46);
            lv_obj_set_size(_btnOpenGps,    148, 38); lv_obj_set_pos(_btnOpenGps,    6, 94);
            lv_obj_set_size(_btnRotate,     148, 38); lv_obj_set_pos(_btnRotate,     160, 94);
        }

        // 3. WLAN- & GPS-Screens an Breite/Höhe anpassen
        lv_obj_set_size(_listWifiScan, W - 20, portrait ? 130 : 76);
        lv_obj_set_size(_taSsid, W - 80, 32);
        lv_obj_set_pos(_taSsid, 70, portrait ? 172 : 115);
        lv_obj_set_size(_taPass, W - 80, 32);
        lv_obj_set_pos(_taPass, 70, portrait ? 210 : 153);
        lv_obj_set_size(_kbWifi, W, 125);

        lv_obj_set_size(_taLat, W - 125, 34);
        lv_obj_set_size(_taLon, W - 125, 34);
        lv_obj_set_size(_kbGps, W, 105);

        if (_lblRotate != nullptr) {
            int deg = (rot == 1) ? 0 : (rot == 2 ? 90 : (rot == 3 ? 180 : 270));
            lv_label_set_text_fmt(_lblRotate, LV_SYMBOL_REFRESH " %d GRAD", deg);
        }

        updateScheduleDisplay();
        lv_obj_update_layout(_scrMain);
        lv_obj_update_layout(_scrSetup);
        lv_obj_update_layout(_scrWifi);
        lv_obj_update_layout(_scrGps);
        lv_obj_invalidate(lv_scr_act());
    }
    // Baut den Hauptbildschirm mit Uhrzeit, Status, Schaltzeiten und Fahr-Buttons auf
    void buildMainScreen() {
        _scrMain = lv_obj_create(nullptr);
        lv_obj_set_style_bg_color(_scrMain, lv_color_hex(0x121417), 0);

        _lblTime = lv_label_create(_scrMain);
        lv_label_set_text(_lblTime, "--:--:--");
        lv_obj_set_style_text_font(_lblTime, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(_lblTime, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_pos(_lblTime, 8, 5);

        _lblDate = lv_label_create(_scrMain);
        lv_label_set_text(_lblDate, "--.--.----");
        lv_obj_set_style_text_font(_lblDate, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(_lblDate, lv_color_hex(0x88A0B8), 0);
        lv_obj_set_pos(_lblDate, 8, 24);

        _lblWifi = lv_label_create(_scrMain);
        lv_label_set_text(_lblWifi, LV_SYMBOL_WIFI);
        lv_obj_set_style_text_font(_lblWifi, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(_lblWifi, lv_color_hex(0x555555), 0);
        lv_obj_set_pos(_lblWifi, 92, 13);

        _btnSetup = lv_btn_create(_scrMain);
        lv_obj_set_size(_btnSetup, 92, 34);
        lv_obj_set_pos(_btnSetup, 122, 5);
        lv_obj_set_style_bg_color(_btnSetup, lv_color_hex(0x2A3038), 0);
        lv_obj_add_event_cb(_btnSetup, openSetupCb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t* lblGear = lv_label_create(_btnSetup);
        lv_label_set_text(lblGear, LV_SYMBOL_SETTINGS);
        lv_obj_set_style_text_font(lblGear, &lv_font_montserrat_20, 0);
        lv_obj_center(lblGear);

        _btnAuto = lv_btn_create(_scrMain);
        lv_obj_set_size(_btnAuto, 86, 34);
        lv_obj_align(_btnAuto, LV_ALIGN_TOP_RIGHT, -6, 5);
        lv_obj_add_event_cb(_btnAuto, toggleAutoCb, LV_EVENT_CLICKED, nullptr);
        _lblAuto = lv_label_create(_btnAuto);
        lv_obj_set_style_text_font(_lblAuto, &lv_font_montserrat_12, 0);
        lv_obj_center(_lblAuto);
        updateAutoButtonVisual();

        _lblStatus = lv_label_create(_scrMain);
        bool ready = _relay.isReady();
        lv_label_set_text(_lblStatus, ready ? "BEREIT" : "RELAIS-MODUL FEHLT!");
        lv_obj_set_style_text_font(_lblStatus, &lv_font_montserrat_20, 0);
        lv_obj_set_style_text_color(_lblStatus, lv_color_hex(ready ? 0xCCCCCC : 0xFF4444), 0);
        lv_obj_align(_lblStatus, LV_ALIGN_TOP_MID, 0, 48);

        _lblSchedule = lv_label_create(_scrMain);
        lv_obj_set_style_text_font(_lblSchedule, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(_lblSchedule, lv_color_hex(0x88A0B8), 0);
        lv_obj_align(_lblSchedule, LV_ALIGN_TOP_MID, 0, 76);

        _btnUp   = createActionBtn(_scrMain, LV_ALIGN_BOTTOM_LEFT,  12,  0x1E6B52, LV_SYMBOL_UP "\nAUF",     btnUpCb);
        _btnStop = createActionBtn(_scrMain, LV_ALIGN_BOTTOM_MID,   0,   0x8B2635, LV_SYMBOL_STOP "\nSTOPP", btnStopCb);
        _btnDown = createActionBtn(_scrMain, LV_ALIGN_BOTTOM_RIGHT, -12, 0x1F5673, LV_SYMBOL_DOWN "\nAB",    btnDownCb);
    }

    lv_obj_t* createActionBtn(lv_obj_t* parent, lv_align_t align, int xOfs, uint32_t bgHex,
                              const char* txt, lv_event_cb_t cb) {
        lv_obj_t* btn = lv_btn_create(parent);
        lv_obj_set_size(btn, 92, 120);
        lv_obj_align(btn, align, xOfs, -12);
        lv_obj_set_style_bg_color(btn, lv_color_hex(bgHex), 0);
        lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t* lbl = lv_label_create(btn);
        lv_label_set_text(lbl, txt);
        lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(lbl);
        return btn;
    }

    SetupRowWidgets createSetupRow(lv_obj_t* parent, int y, const char* title, lv_event_cb_t cb, int step) {
        SetupRowWidgets r;
        r.title = lv_label_create(parent);
        lv_label_set_text(r.title, title);
        lv_obj_set_width(r.title, 168);
        lv_obj_set_style_text_font(r.title, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(r.title, lv_color_hex(0xDDDDDD), 0);
        lv_obj_set_pos(r.title, 4, y + 6);

        r.minus = lv_btn_create(parent);
        lv_obj_set_size(r.minus, 36, 28);
        lv_obj_set_pos(r.minus, 176, y);
        lv_obj_set_style_bg_color(r.minus, lv_color_hex(0x333B45), 0);
        lv_obj_add_event_cb(r.minus, cb, LV_EVENT_CLICKED, reinterpret_cast<void*>(static_cast<intptr_t>(-step)));
        lv_obj_t* lm = lv_label_create(r.minus);
        lv_label_set_text(lm, "-");
        lv_obj_center(lm);

        r.val = lv_label_create(parent);
        lv_label_set_text(r.val, "--:--");
        lv_obj_set_style_text_font(r.val, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(r.val, lv_color_hex(0x00FF88), 0);
        lv_obj_set_width(r.val, 58);
        lv_obj_set_style_text_align(r.val, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(r.val, 214, y + 6);

        r.plus = lv_btn_create(parent);
        lv_obj_set_size(r.plus, 36, 28);
        lv_obj_set_pos(r.plus, 274, y);
        lv_obj_set_style_bg_color(r.plus, lv_color_hex(0x333B45), 0);
        lv_obj_add_event_cb(r.plus, cb, LV_EVENT_CLICKED, reinterpret_cast<void*>(static_cast<intptr_t>(step)));
        lv_obj_t* lp = lv_label_create(r.plus);
        lv_label_set_text(lp, "+");
        lv_obj_center(lp);

        return r;
    }

    void createCompactTimeField(lv_obj_t* parent, int x, int y, int valW, lv_event_cb_t cb,
                                lv_obj_t*& btnP, lv_obj_t*& lbl, lv_obj_t*& btnM) {
        btnP = lv_btn_create(parent);
        lv_obj_set_size(btnP, valW, 24);
        lv_obj_set_pos(btnP, x, y);
        lv_obj_set_style_bg_color(btnP, lv_color_hex(0x333B45), 0);
        lv_obj_add_event_cb(btnP, cb, LV_EVENT_CLICKED, reinterpret_cast<void*>(static_cast<intptr_t>(1)));
        lv_obj_t* lp = lv_label_create(btnP);
        lv_label_set_text(lp, "+");
        lv_obj_center(lp);

        lbl = lv_label_create(parent);
        lv_label_set_text(lbl, "--");
        lv_obj_set_width(lbl, valW);
        lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(lbl, lv_color_hex(0x00FF88), 0);
        lv_obj_set_pos(lbl, x, y + 28);

        btnM = lv_btn_create(parent);
        lv_obj_set_size(btnM, valW, 24);
        lv_obj_set_pos(btnM, x, y + 50);
        lv_obj_set_style_bg_color(btnM, lv_color_hex(0x333B45), 0);
        lv_obj_add_event_cb(btnM, cb, LV_EVENT_CLICKED, reinterpret_cast<void*>(static_cast<intptr_t>(-1)));
        lv_obj_t* lm = lv_label_create(btnM);
        lv_label_set_text(lm, "-");
        lv_obj_center(lm);
    }

    lv_obj_t* createTabContainer(lv_obj_t* parent) {
        lv_obj_t* cont = lv_obj_create(parent);
        lv_obj_set_size(cont, 314, 150);
        lv_obj_set_pos(cont, 3, 42);
        lv_obj_set_style_bg_color(cont, lv_color_hex(0x121417), 0);
        lv_obj_set_style_border_width(cont, 0, 0);
        lv_obj_set_style_pad_all(cont, 0, 0);
        lv_obj_clear_flag(cont, LV_OBJ_FLAG_SCROLLABLE);
        return cont;
    }

    lv_obj_t* createTabBtn(lv_obj_t* parent, int x, int w, const char* txt, int idx) {
        lv_obj_t* btn = lv_btn_create(parent);
        lv_obj_set_size(btn, w, 30);
        lv_obj_set_pos(btn, x, 6);
        lv_obj_add_event_cb(btn, tabSelectCb, LV_EVENT_CLICKED, reinterpret_cast<void*>(static_cast<intptr_t>(idx)));
        lv_obj_t* lbl = lv_label_create(btn);
        lv_label_set_text(lbl, txt);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_12, 0);
        lv_obj_center(lbl);
        return btn;
    }

    // Baut das Setup-Menü mit seinen 4 Reitern (MO-FR, SA-SO, ZEIT, WLAN/SYS) auf
    void buildSetupScreen() {
        _scrSetup = lv_obj_create(nullptr);
        lv_obj_set_style_bg_color(_scrSetup, lv_color_hex(0x121417), 0);

        // Obere Reiter-Leiste
        _btnTabWd   = createTabBtn(_scrSetup, 6,   73, "MO-FR",    0);
        _btnTabWe   = createTabBtn(_scrSetup, 84,  73, "SA-SO",    1);
        _btnTabTime = createTabBtn(_scrSetup, 162, 73, "ZEIT",     2);
        _btnTabSys  = createTabBtn(_scrSetup, 240, 74, "WLAN/SYS", 3);

        // Reiter 1: Werktags-Zeitfenster (MO-FR)
        _contTabWd   = createTabContainer(_scrSetup);
        _rowWdUpMin  = createSetupRow(_contTabWd, 4,   "AUF fruehestens", adjWdUpMinCb, 15);
        _rowWdUpMax  = createSetupRow(_contTabWd, 40,  "AUF spaetestens", adjWdUpMaxCb, 15);
        _rowWdDnMin  = createSetupRow(_contTabWd, 76,  "AB fruehestens",  adjWdDnMinCb, 15);
        _rowWdDnMax  = createSetupRow(_contTabWd, 112, "AB spaetestens",  adjWdDnMaxCb, 15);

        // Reiter 2: Wochenend- & Feiertags-Zeitfenster (SA-SO)
        _contTabWe   = createTabContainer(_scrSetup);
        _rowWeUpMin  = createSetupRow(_contTabWe, 4,   "AUF fruehestens", adjWeUpMinCb, 15);
        _rowWeUpMax  = createSetupRow(_contTabWe, 40,  "AUF spaetestens", adjWeUpMaxCb, 15);
        _rowWeDnMin  = createSetupRow(_contTabWe, 76,  "AB fruehestens",  adjWeDnMinCb, 15);
        _rowWeDnMax  = createSetupRow(_contTabWe, 112, "AB spaetestens",  adjWeDnMaxCb, 15);

        // Reiter 3: Manuelle Uhrzeit- & Datumseinstellung (ZEIT)
        _contTabTime = createTabContainer(_scrSetup);
        _lblDHdr = lv_label_create(_contTabTime);
        lv_label_set_text(_lblDHdr, "DATUM (TT.MM.JJJJ)");
        lv_obj_set_style_text_font(_lblDHdr, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(_lblDHdr, lv_color_hex(0x88A0B8), 0);
        lv_obj_set_pos(_lblDHdr, 12, 4);

        _lblTHdr = lv_label_create(_contTabTime);
        lv_label_set_text(_lblTHdr, "ZEIT (HH:MM)");
        lv_obj_set_style_text_font(_lblTHdr, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(_lblTHdr, lv_color_hex(0x88A0B8), 0);
        lv_obj_set_pos(_lblTHdr, 198, 4);

        createCompactTimeField(_contTabTime, 10,  22, 42, adjDayCb,   _btnDayP, _lblTDay,   _btnDayM);
        createCompactTimeField(_contTabTime, 60,  22, 42, adjMonthCb, _btnMonP, _lblTMonth, _btnMonM);
        createCompactTimeField(_contTabTime, 110, 22, 58, adjYearCb,  _btnYrP,  _lblTYear,  _btnYrM);

        _dot1 = lv_label_create(_contTabTime);
        lv_label_set_text(_dot1, ".");
        lv_obj_set_pos(_dot1, 54, 52);

        _dot2 = lv_label_create(_contTabTime);
        lv_label_set_text(_dot2, ".");
        lv_obj_set_pos(_dot2, 104, 52);

        createCompactTimeField(_contTabTime, 196, 22, 46, adjHourCb,   _btnHrP,  _lblTHour, _btnHrM);
        createCompactTimeField(_contTabTime, 254, 22, 46, adjMinuteCb, _btnMinP, _lblTMin,  _btnMinM);

        _colon = lv_label_create(_contTabTime);
        lv_label_set_text(_colon, ":");
        lv_obj_set_pos(_colon, 246, 50);

        _btnSetTime = lv_btn_create(_contTabTime);
        lv_obj_set_size(_btnSetTime, 294, 34);
        lv_obj_set_pos(_btnSetTime, 10, 108);
        lv_obj_set_style_bg_color(_btnSetTime, lv_color_hex(0x1F5673), 0);
        lv_obj_add_event_cb(_btnSetTime, applyTimeCb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t* lst = lv_label_create(_btnSetTime);
        lv_label_set_text(lst, LV_SYMBOL_OK "  ZEIT UEBERNEHMEN");
        lv_obj_set_style_text_font(lst, &lv_font_montserrat_12, 0);
        lv_obj_center(lst);

        // Reiter 4: System, WLAN-Schalter, GPS-Standort & 90°-Drehung (WLAN/SYS)
        _contTabSys = createTabContainer(_scrSetup);
        _rowSysSs   = createSetupRow(_contTabSys, 6, "Bildschirmschoner", adjSsSecCb, 15);

        _btnWifiToggle = lv_btn_create(_contTabSys);
        lv_obj_set_size(_btnWifiToggle, 110, 38);
        lv_obj_set_pos(_btnWifiToggle, 6, 46);
        lv_obj_add_event_cb(_btnWifiToggle, toggleWifiCb, LV_EVENT_CLICKED, nullptr);
        _lblWifiToggle = lv_label_create(_btnWifiToggle);
        lv_obj_set_style_text_font(_lblWifiToggle, &lv_font_montserrat_12, 0);
        lv_obj_center(_lblWifiToggle);
        updateWifiToggleVisual();

        _btnOpenWifi = lv_btn_create(_contTabSys);
        lv_obj_set_size(_btnOpenWifi, 184, 38);
        lv_obj_set_pos(_btnOpenWifi, 124, 46);
        lv_obj_set_style_bg_color(_btnOpenWifi, lv_color_hex(0x1F5673), 0);
        lv_obj_add_event_cb(_btnOpenWifi, openWifiCb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t* lwf = lv_label_create(_btnOpenWifi);
        lv_label_set_text(lwf, LV_SYMBOL_WIFI "  WLAN SCAN / SSID");
        lv_obj_set_style_text_font(lwf, &lv_font_montserrat_12, 0);
        lv_obj_center(lwf);

        _btnOpenGps = lv_btn_create(_contTabSys);
        lv_obj_set_size(_btnOpenGps, 148, 38);
        lv_obj_set_pos(_btnOpenGps, 6, 94);
        lv_obj_set_style_bg_color(_btnOpenGps, lv_color_hex(0x2A3038), 0);
        lv_obj_add_event_cb(_btnOpenGps, openGpsCb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t* lgps = lv_label_create(_btnOpenGps);
        lv_label_set_text(lgps, LV_SYMBOL_GPS " GPS");
        lv_obj_set_style_text_font(lgps, &lv_font_montserrat_12, 0);
        lv_obj_center(lgps);

        _btnRotate = lv_btn_create(_contTabSys);
        lv_obj_set_size(_btnRotate, 148, 38);
        lv_obj_set_pos(_btnRotate, 160, 94);
        lv_obj_set_style_bg_color(_btnRotate, lv_color_hex(0x2A3038), 0);
        lv_obj_add_event_cb(_btnRotate, rotateScreenCb, LV_EVENT_CLICKED, nullptr);
        _lblRotate = lv_label_create(_btnRotate);
        lv_label_set_text(_lblRotate, LV_SYMBOL_REFRESH " 0 GRAD");
        lv_obj_set_style_text_font(_lblRotate, &lv_font_montserrat_12, 0);
        lv_obj_center(_lblRotate);

        // Untere Aktionsleiste: ZURUECK & SPEICHERN
        _btnCancel = lv_btn_create(_scrSetup);
        lv_obj_set_size(_btnCancel, 146, 36);
        lv_obj_set_pos(_btnCancel, 8, 198);
        lv_obj_set_style_bg_color(_btnCancel, lv_color_hex(0x555555), 0);
        lv_obj_add_event_cb(_btnCancel, setupCancelCb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t* lc = lv_label_create(_btnCancel);
        lv_label_set_text(lc, "ZURUECK");
        lv_obj_set_style_text_font(lc, &lv_font_montserrat_12, 0);
        lv_obj_center(lc);

        _btnSave = lv_btn_create(_scrSetup);
        lv_obj_set_size(_btnSave, 146, 36);
        lv_obj_set_pos(_btnSave, 166, 198);
        lv_obj_set_style_bg_color(_btnSave, lv_color_hex(0x1E6B52), 0);
        lv_obj_add_event_cb(_btnSave, setupSaveCb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t* ls = lv_label_create(_btnSave);
        lv_label_set_text(ls, "SPEICHERN");
        lv_obj_set_style_text_font(ls, &lv_font_montserrat_12, 0);
        lv_obj_center(ls);
    }
    // Baut das WLAN-Konfigurationsmenü auf
    void buildWifiScreen() {
        _scrWifi = lv_obj_create(nullptr);
        lv_obj_set_style_bg_color(_scrWifi, lv_color_hex(0x121417), 0);

        _lblWifiInfo = lv_label_create(_scrWifi);
        lv_label_set_text(_lblWifiInfo, "WLAN Konfiguration");
        lv_obj_set_style_text_font(_lblWifiInfo, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(_lblWifiInfo, lv_color_hex(0x88A0B8), 0);
        lv_obj_set_pos(_lblWifiInfo, 10, 10);

        lv_obj_t* btnScan = lv_btn_create(_scrWifi);
        lv_obj_set_size(btnScan, 74, 26);
        lv_obj_align(btnScan, LV_ALIGN_TOP_RIGHT, -10, 5);
        lv_obj_set_style_bg_color(btnScan, lv_color_hex(0x2A3038), 0);
        lv_obj_add_event_cb(btnScan, wifiRescanCb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t* lsc = lv_label_create(btnScan);
        lv_label_set_text(lsc, LV_SYMBOL_REFRESH " SCAN");
        lv_obj_set_style_text_font(lsc, &lv_font_montserrat_12, 0);
        lv_obj_center(lsc);

        _listWifiScan = lv_list_create(_scrWifi);
        lv_obj_set_size(_listWifiScan, 300, 76);
        lv_obj_set_pos(_listWifiScan, 10, 34);
        lv_obj_set_style_bg_color(_listWifiScan, lv_color_hex(0x1C2026), 0);

        lv_obj_t* lblS = lv_label_create(_scrWifi);
        lv_label_set_text(lblS, "SSID:");
        lv_obj_set_style_text_font(lblS, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(lblS, lv_color_hex(0xDDDDDD), 0);
        lv_obj_align(lblS, LV_ALIGN_BOTTOM_LEFT, 10, -96);

        _taSsid = lv_textarea_create(_scrWifi);
        lv_textarea_set_one_line(_taSsid, true);
        lv_textarea_set_max_length(_taSsid, 32);
        lv_obj_set_size(_taSsid, 240, 32);
        lv_obj_align(_taSsid, LV_ALIGN_BOTTOM_RIGHT, -10, -88);
        lv_obj_add_event_cb(_taSsid, wifiFocusCb, LV_EVENT_CLICKED, nullptr);

        lv_obj_t* lblP = lv_label_create(_scrWifi);
        lv_label_set_text(lblP, "Pass:");
        lv_obj_set_style_text_font(lblP, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(lblP, lv_color_hex(0xDDDDDD), 0);
        lv_obj_align(lblP, LV_ALIGN_BOTTOM_LEFT, 10, -58);

        _taPass = lv_textarea_create(_scrWifi);
        lv_textarea_set_one_line(_taPass, true);
        lv_textarea_set_max_length(_taPass, 63);
        lv_textarea_set_password_mode(_taPass, true);
        lv_obj_set_size(_taPass, 240, 32);
        lv_obj_align(_taPass, LV_ALIGN_BOTTOM_RIGHT, -10, -50);
        lv_obj_add_event_cb(_taPass, wifiFocusCb, LV_EVENT_CLICKED, nullptr);

        _btnWifiBack = lv_btn_create(_scrWifi);
        lv_obj_set_size(_btnWifiBack, 105, 34);
        lv_obj_align(_btnWifiBack, LV_ALIGN_BOTTOM_LEFT, 10, -8);
        lv_obj_set_style_bg_color(_btnWifiBack, lv_color_hex(0x555555), 0);
        lv_obj_add_event_cb(_btnWifiBack, wifiBackCb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t* lb = lv_label_create(_btnWifiBack);
        lv_label_set_text(lb, "ZURUECK");
        lv_obj_set_style_text_font(lb, &lv_font_montserrat_12, 0);
        lv_obj_center(lb);

        _btnWifiConn = lv_btn_create(_scrWifi);
        lv_obj_set_size(_btnWifiConn, 110, 34);
        lv_obj_align(_btnWifiConn, LV_ALIGN_BOTTOM_RIGHT, -10, -8);
        lv_obj_set_style_bg_color(_btnWifiConn, lv_color_hex(0x1E6B52), 0);
        lv_obj_add_event_cb(_btnWifiConn, wifiSaveCb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t* lc = lv_label_create(_btnWifiConn);
        lv_label_set_text(lc, "SPEICHERN");
        lv_obj_set_style_text_font(lc, &lv_font_montserrat_12, 0);
        lv_obj_center(lc);

        _kbWifi = lv_keyboard_create(_scrWifi);
        lv_obj_set_size(_kbWifi, 320, 125);
        lv_obj_align(_kbWifi, LV_ALIGN_BOTTOM_MID, 0, 0);
        lv_obj_add_flag(_kbWifi, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_event_cb(_kbWifi, kbWifiEventCb, LV_EVENT_ALL, nullptr);
    }

    // Baut das Menü zur Eingabe der geografischen GPS-Koordinaten auf
    void buildGpsScreen() {
        _scrGps = lv_obj_create(nullptr);
        lv_obj_set_style_bg_color(_scrGps, lv_color_hex(0x121417), 0);

        lv_obj_t* title = lv_label_create(_scrGps);
        lv_label_set_text(title, "STANDORT (GPS)");
        lv_obj_set_style_text_font(title, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(title, lv_color_hex(0x88A0B8), 0);
        lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 8);

        _lblGpsMsg = lv_label_create(_scrGps);
        lv_label_set_text(_lblGpsMsg, "Dezimalgrad (z.B. 50.21 / 8.40)");
        lv_obj_set_style_text_font(_lblGpsMsg, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(_lblGpsMsg, lv_color_hex(0xAAAAAA), 0);
        lv_obj_align(_lblGpsMsg, LV_ALIGN_TOP_MID, 0, 28);

        lv_obj_t* lblLat = lv_label_create(_scrGps);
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

        lv_obj_t* lblLon = lv_label_create(_scrGps);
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

        _btnGpsBack = lv_btn_create(_scrGps);
        lv_obj_set_size(_btnGpsBack, 105, 36);
        lv_obj_align(_btnGpsBack, LV_ALIGN_BOTTOM_LEFT, 10, -8);
        lv_obj_set_style_bg_color(_btnGpsBack, lv_color_hex(0x555555), 0);
        lv_obj_add_event_cb(_btnGpsBack, gpsBackCb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t* lb = lv_label_create(_btnGpsBack);
        lv_label_set_text(lb, "ZURUECK");
        lv_obj_set_style_text_font(lb, &lv_font_montserrat_12, 0);
        lv_obj_center(lb);

        _btnGpsSave = lv_btn_create(_scrGps);
        lv_obj_set_size(_btnGpsSave, 105, 36);
        lv_obj_align(_btnGpsSave, LV_ALIGN_BOTTOM_RIGHT, -10, -8);
        lv_obj_set_style_bg_color(_btnGpsSave, lv_color_hex(0x1E6B52), 0);
        lv_obj_add_event_cb(_btnGpsSave, gpsSaveCb, LV_EVENT_CLICKED, nullptr);
        lv_obj_t* ls = lv_label_create(_btnGpsSave);
        lv_label_set_text(ls, "SPEICHERN");
        lv_obj_set_style_text_font(ls, &lv_font_montserrat_12, 0);
        lv_obj_center(ls);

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

    static void dispFlushCb(lv_disp_drv_t* d, const lv_area_t* a, lv_color_t* c) {
        uint32_t w = (a->x2 - a->x1 + 1), h = (a->y2 - a->y1 + 1);
        M5.Display.startWrite();
        M5.Display.setAddrWindow(a->x1, a->y1, w, h);
        M5.Display.pushPixels(reinterpret_cast<uint16_t*>(&c->full), w * h, true);
        M5.Display.endWrite();
        lv_disp_flush_ready(d);
    }

    static void touchpadReadCb(lv_indev_drv_t* drv, lv_indev_data_t* data) {
        static bool swallow = false;
        auto t = M5.Touch.getDetail();
        if (t.isPressed()) {
            if (_instance && _instance->_isDimmed) {
                _instance->wakeDisplay();
                swallow = true;
                data->state = LV_INDEV_STATE_REL;
                return;
            }
            if (swallow) {
                data->state = LV_INDEV_STATE_REL;
                return;
            }
            if (_instance) _instance->_lastActivityMs = millis();
            data->state = LV_INDEV_STATE_PR;
            data->point.x = t.x;
            data->point.y = t.y;
        } else {
            swallow = false;
            data->state = LV_INDEV_STATE_REL;
        }
    }

    static void btnUpCb(lv_event_t*)   { if (_instance) _instance->_relay.command(TwoRelayController::STATE_MOVING_UP); }
    static void btnStopCb(lv_event_t*) { if (_instance) _instance->_relay.command(TwoRelayController::STATE_IDLE); }
    static void btnDownCb(lv_event_t*) { if (_instance) _instance->_relay.command(TwoRelayController::STATE_MOVING_DOWN); }

    static void toggleAutoCb(lv_event_t*) {
        if (!_instance) return;
        _instance->_sched.setEnabled(!_instance->_sched.isEnabled());
        _instance->updateAutoButtonVisual();
        _instance->updateScheduleDisplay();
    }

    static void openSetupCb(lv_event_t*) {
        if (!_instance) return;
        _instance->_tempCfg = _instance->_sched.config();
        _instance->loadCurrentTimeIntoEditor();
        _instance->refreshSetupLabels();
        _instance->selectSetupTab(0);
        lv_scr_load(_instance->_scrSetup);
    }

    static void tabSelectCb(lv_event_t* e) {
        if (_instance) {
            int idx = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
            _instance->selectSetupTab(idx);
        }
    }

    static void setupCancelCb(lv_event_t*) {
        if (_instance) lv_scr_load(_instance->_scrMain);
    }

    static void setupSaveCb(lv_event_t*) {
        if (!_instance) return;
        double lat = _instance->_sched.config().latitude;
        double lon = _instance->_sched.config().longitude;
        _instance->_sched.config() = _instance->_tempCfg;
        _instance->_sched.config().latitude  = lat;
        _instance->_sched.config().longitude = lon;
        _instance->_sched.saveToFlash();
        _instance->updateScheduleDisplay();
        lv_scr_load(_instance->_scrMain);
    }

    static void adjWdUpMinCb(lv_event_t* e) {
        if (!_instance) return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        auto& c = _instance->_tempCfg;
        c.earliestUpWeekdayMin = constrain(c.earliestUpWeekdayMin + d, 5 * 60, 11 * 60);
        if (c.earliestUpWeekdayMin > c.latestUpWeekdayMin) c.latestUpWeekdayMin = c.earliestUpWeekdayMin;
        _instance->refreshSetupLabels();
    }

    static void adjWdUpMaxCb(lv_event_t* e) {
        if (!_instance) return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        auto& c = _instance->_tempCfg;
        c.latestUpWeekdayMin = constrain(c.latestUpWeekdayMin + d, 5 * 60, 11 * 60 + 30);
        if (c.latestUpWeekdayMin < c.earliestUpWeekdayMin) c.earliestUpWeekdayMin = c.latestUpWeekdayMin;
        _instance->refreshSetupLabels();
    }

    static void adjWdDnMinCb(lv_event_t* e) {
        if (!_instance) return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        auto& c = _instance->_tempCfg;
        c.earliestDownWeekdayMin = constrain(c.earliestDownWeekdayMin + d, 15 * 60, 23 * 60);
        if (c.earliestDownWeekdayMin > c.latestDownWeekdayMin) c.latestDownWeekdayMin = c.earliestDownWeekdayMin;
        _instance->refreshSetupLabels();
    }

    static void adjWdDnMaxCb(lv_event_t* e) {
        if (!_instance) return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        auto& c = _instance->_tempCfg;
        c.latestDownWeekdayMin = constrain(c.latestDownWeekdayMin + d, 15 * 60 + 30, 23 * 60 + 45);
        if (c.latestDownWeekdayMin < c.earliestDownWeekdayMin) c.earliestDownWeekdayMin = c.latestDownWeekdayMin;
        _instance->refreshSetupLabels();
    }

    static void adjWeUpMinCb(lv_event_t* e) {
        if (!_instance) return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        auto& c = _instance->_tempCfg;
        c.earliestUpWeekendMin = constrain(c.earliestUpWeekendMin + d, 5 * 60, 12 * 60);
        if (c.earliestUpWeekendMin > c.latestUpWeekendMin) c.latestUpWeekendMin = c.earliestUpWeekendMin;
        _instance->refreshSetupLabels();
    }

    static void adjWeUpMaxCb(lv_event_t* e) {
        if (!_instance) return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        auto& c = _instance->_tempCfg;
        c.latestUpWeekendMin = constrain(c.latestUpWeekendMin + d, 5 * 60, 12 * 60 + 30);
        if (c.latestUpWeekendMin < c.earliestUpWeekendMin) c.earliestUpWeekendMin = c.latestUpWeekendMin;
        _instance->refreshSetupLabels();
    }

    static void adjWeDnMinCb(lv_event_t* e) {
        if (!_instance) return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        auto& c = _instance->_tempCfg;
        c.earliestDownWeekendMin = constrain(c.earliestDownWeekendMin + d, 15 * 60, 23 * 60);
        if (c.earliestDownWeekendMin > c.latestDownWeekendMin) c.latestDownWeekendMin = c.earliestDownWeekendMin;
        _instance->refreshSetupLabels();
    }

    static void adjWeDnMaxCb(lv_event_t* e) {
        if (!_instance) return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        auto& c = _instance->_tempCfg;
        c.latestDownWeekendMin = constrain(c.latestDownWeekendMin + d, 15 * 60 + 30, 23 * 60 + 45);
        if (c.latestDownWeekendMin < c.earliestDownWeekendMin) c.earliestDownWeekendMin = c.latestDownWeekendMin;
        _instance->refreshSetupLabels();
    }

    static void adjDayCb(lv_event_t* e) {
        if (!_instance) return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        int maxD = getDaysInMonth(_instance->_editYear, _instance->_editMonth);
        _instance->_editDay += d;
        if (_instance->_editDay > maxD) _instance->_editDay = 1;
        if (_instance->_editDay < 1)    _instance->_editDay = maxD;
        _instance->refreshSetupLabels();
    }

    static void adjMonthCb(lv_event_t* e) {
        if (!_instance) return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        _instance->_editMonth += d;
        if (_instance->_editMonth > 12) _instance->_editMonth = 1;
        if (_instance->_editMonth < 1)  _instance->_editMonth = 12;
        int maxD = getDaysInMonth(_instance->_editYear, _instance->_editMonth);
        if (_instance->_editDay > maxD) _instance->_editDay = maxD;
        _instance->refreshSetupLabels();
    }

    static void adjYearCb(lv_event_t* e) {
        if (!_instance) return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        _instance->_editYear = constrain(_instance->_editYear + d, 2024, 2099);
        int maxD = getDaysInMonth(_instance->_editYear, _instance->_editMonth);
        if (_instance->_editDay > maxD) _instance->_editDay = maxD;
        _instance->refreshSetupLabels();
    }

    static void adjHourCb(lv_event_t* e) {
        if (!_instance) return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        _instance->_editHour = (_instance->_editHour + d + 24) % 24;
        _instance->refreshSetupLabels();
    }

    static void adjMinuteCb(lv_event_t* e) {
        if (!_instance) return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        _instance->_editMinute = (_instance->_editMinute + d + 60) % 60;
        _instance->refreshSetupLabels();
    }

    static void applyTimeCb(lv_event_t*) {
        if (!_instance) return;
        _instance->_sched.setManualDateTime(_instance->_editYear, _instance->_editMonth,
                                            _instance->_editDay, _instance->_editHour,
                                            _instance->_editMinute, 0);
        _instance->updateClockDisplay();
        lv_scr_load(_instance->_scrMain);
    }

    static void adjSsSecCb(lv_event_t* e) {
        if (!_instance) return;
        int d = static_cast<int>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
        int next = static_cast<int>(_instance->_tempCfg.screensaverSec) + d;
        _instance->_tempCfg.screensaverSec = static_cast<uint16_t>(constrain(next, 0, 600));
        _instance->refreshSetupLabels();
    }

    static void toggleWifiCb(lv_event_t*) {
        if (!_instance) return;
        _instance->_sched.setWifiEnabled(!_instance->_sched.isWifiEnabled());
        _instance->updateWifiToggleVisual();
    }

    // Schaltet die Bildschirmausrichtung um 90° weiter (0° -> 90° -> 180° -> 270°)
    static void rotateScreenCb(lv_event_t*) {
        if (!_instance) return;
        _instance->_sched.cycleScreenRotation();
        _instance->applyLayoutForRotation(_instance->_sched.getScreenRotation());
    }

    static void wifiScanItemCb(lv_event_t* e) {
        if (!_instance) return;
        lv_obj_t* btn = lv_event_get_target(e);
        const char* ssid = lv_list_get_btn_text(_instance->_listWifiScan, btn);
        if (ssid) {
            lv_textarea_set_text(_instance->_taSsid, ssid);
            lv_label_set_text_fmt(_instance->_lblWifiInfo, "Uebernommen: %s", ssid);
        }
    }

    static void openWifiCb(lv_event_t*) {
        if (!_instance) return;
        lv_textarea_set_text(_instance->_taSsid, _instance->_sched.getWifiSsid().c_str());
        lv_textarea_set_text(_instance->_taPass, _instance->_sched.getWifiPass().c_str());
        lv_obj_add_flag(_instance->_kbWifi, LV_OBJ_FLAG_HIDDEN);
        lv_scr_load(_instance->_scrWifi);
        _instance->runWifiScan();
    }

    static void wifiRescanCb(lv_event_t*) {
        if (!_instance) return;
        lv_obj_add_flag(_instance->_kbWifi, LV_OBJ_FLAG_HIDDEN);
        _instance->runWifiScan();
    }

    static void wifiFocusCb(lv_event_t* e) {
        if (!_instance) return;
        lv_keyboard_set_textarea(_instance->_kbWifi, lv_event_get_target(e));
        lv_obj_clear_flag(_instance->_kbWifi, LV_OBJ_FLAG_HIDDEN);
    }

    static void kbWifiEventCb(lv_event_t* e) {
        if (!_instance) return;
        lv_event_code_t code = lv_event_get_code(e);
        if (code == LV_EVENT_READY || code == LV_EVENT_CANCEL) {
            lv_obj_add_flag(_instance->_kbWifi, LV_OBJ_FLAG_HIDDEN);
        }
    }

    static void wifiBackCb(lv_event_t*) {
        if (!_instance) return;
        _instance->_wifiScanning = false;
        WiFi.scanDelete();
        lv_obj_add_flag(_instance->_kbWifi, LV_OBJ_FLAG_HIDDEN);
        lv_scr_load(_instance->_scrSetup);
    }

    static void wifiSaveCb(lv_event_t*) {
        if (!_instance) return;
        _instance->_wifiScanning = false;
        WiFi.scanDelete();
        lv_obj_add_flag(_instance->_kbWifi, LV_OBJ_FLAG_HIDDEN);
        String newSsid = lv_textarea_get_text(_instance->_taSsid);
        String newPass = lv_textarea_get_text(_instance->_taPass);
        newSsid.trim();
        if (newSsid.length() > 0) {
            _instance->_sched.saveWifiCredentials(newSsid, newPass);
        }
        lv_scr_load(_instance->_scrMain);
    }

    static void openGpsCb(lv_event_t*) {
        if (!_instance) return;
        char latBuf[20], lonBuf[20];
        snprintf(latBuf, sizeof(latBuf), "%.4f", _instance->_sched.config().latitude);
        snprintf(lonBuf, sizeof(lonBuf), "%.4f", _instance->_sched.config().longitude);
        lv_textarea_set_text(_instance->_taLat, latBuf);
        lv_textarea_set_text(_instance->_taLon, lonBuf);
        lv_label_set_text(_instance->_lblGpsMsg, "Dezimalgrad (z.B. 50.21 / 8.40)");
        lv_obj_add_flag(_instance->_kbGps, LV_OBJ_FLAG_HIDDEN);
        lv_scr_load(_instance->_scrGps);
    }

    static void gpsFocusCb(lv_event_t* e) {
        if (!_instance) return;
        lv_keyboard_set_textarea(_instance->_kbGps, lv_event_get_target(e));
        lv_obj_clear_flag(_instance->_kbGps, LV_OBJ_FLAG_HIDDEN);
    }

    static void kbGpsEventCb(lv_event_t* e) {
        if (!_instance) return;
        lv_event_code_t code = lv_event_get_code(e);
        if (code == LV_EVENT_READY || code == LV_EVENT_CANCEL) {
            lv_obj_add_flag(_instance->_kbGps, LV_OBJ_FLAG_HIDDEN);
        }
    }

    static void gpsBackCb(lv_event_t*) {
        if (!_instance) return;
        lv_obj_add_flag(_instance->_kbGps, LV_OBJ_FLAG_HIDDEN);
        lv_scr_load(_instance->_scrSetup);
    }

    static void gpsSaveCb(lv_event_t*) {
        if (!_instance) return;
        lv_obj_add_flag(_instance->_kbGps, LV_OBJ_FLAG_HIDDEN);
        String latStr = lv_textarea_get_text(_instance->_taLat);
        String lonStr = lv_textarea_get_text(_instance->_taLon);
        latStr.replace(',', '.');
        lonStr.replace(',', '.');
        latStr.trim();
        lonStr.trim();

        char* endLat = nullptr;
        char* endLon = nullptr;
        double newLat = strtod(latStr.c_str(), &endLat);
        double newLon = strtod(lonStr.c_str(), &endLon);

        if (latStr.length() == 0 || lonStr.length() == 0 ||
            *endLat != '\0' || *endLon != '\0' ||
            newLat < -65.0 || newLat > 65.0 || newLon < -180.0 || newLon > 180.0) {
            lv_label_set_text(_instance->_lblGpsMsg, "Ungueltige Koordinaten (-65..65)!");
            return;
        }

        _instance->_sched.saveGpsCoordinates(newLat, newLon);
        _instance->updateScheduleDisplay();
        lv_scr_load(_instance->_scrMain);
    }
};

ShutterUI* ShutterUI::_instance = nullptr;
