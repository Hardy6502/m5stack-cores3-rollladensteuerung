#include <Arduino.h>
#include <M5Unified.h>
#include <esp_task_wdt.h>
#include <esp_system.h>
#include "secrets.h"
#include "2-relay.h"
#include "shutter_scheduler.h"
#include "shutter_ui.h"

// =========================================================================
// SYSTEMKONFIGURATION & HARDWARE-INSTANZEN
// =========================================================================

// Timeout für den ESP32-Hardware-Watchdog in Sekunden.
// Hängt der Startvorgang oder die Hauptschleife länger als 10s, startet der Controller neu.
constexpr uint32_t kWatchdogTimeoutSec = 10;

// Relais-Controller für M5Stack Module13.2 2Relay (I2C-Adresse 0x25)
TwoRelayController relayCtrl(
    true,   // true = I2C Module13.2 2Relay, false = Grove Unit (Port A)
    0x25,   // Standard-I2C-Adresse des 2Relay-Moduls
    0x00,   // Register 0x00 = Relais 1 (AUF), Register 0x01 = Relais 2 (AB)
    1,      // Fallback GPIO-Pin für AUF (nur bei useI2C = false)
    2,      // Fallback GPIO-Pin für AB  (nur bei useI2C = false)
    1200,   // Dauer des Steuerimpulses in Millisekunden
    500     // Sicherheits-Totzeit bei direktem Richtungswechsel in Millisekunden
);

// Standard-Konfiguration für den ersten Start (wird danach aus dem NVS-Flash geladen)
SchedulerConfig defaultSchedCfg = {
    .latitude               = LATITUDE,
    .longitude              = LONGITUDE,
    .sunriseOffsetMin       = 0,
    .sunsetOffsetMin        = 15,
    .earliestUpWeekdayMin   = 7 * 60,
    .latestUpWeekdayMin     = 9 * 60 + 30,
    .earliestDownWeekdayMin = 16 * 60 + 30,
    .latestDownWeekdayMin   = 22 * 60,
    .earliestUpWeekendMin   = 8 * 60 + 30,
    .latestUpWeekendMin     = 10 * 60 + 30,
    .earliestDownWeekendMin = 16 * 60 + 30,
    .latestDownWeekendMin   = 22 * 60 + 30,
    .screensaverSec         = 60,
    .activeBrightness       = 128,
    .dimBrightness          = 5
};

// Zentrale Logik- und UI-Instanzen
ShutterScheduler scheduler(relayCtrl, defaultSchedCfg);
ShutterUI ui(relayCtrl, scheduler);

// Callback-Brücke: Leitet Statusmeldungen des Relais-Controllers an das Display weiter
void onRelayStatusChanged(const char* text, uint32_t hexColor) {
    ui.setStatus(text, hexColor);
}

// =========================================================================
// RESET-GRUND-DIAGNOSE (ERKENNT BROWNOUT, WATCHDOG & STROMAUSFALL)
// =========================================================================
const char* getResetReasonText(esp_reset_reason_t reason) {
    switch (reason) {
        case ESP_RST_POWERON:   return "Power-On / Kaltstart";
        case ESP_RST_SW:        return "Software-Neustart";
        case ESP_RST_PANIC:     return "System-Panic / Exception";
        case ESP_RST_INT_WDT:   return "Interrupt-Watchdog";
        case ESP_RST_TASK_WDT:  return "Task-Watchdog (Haenger)";
        case ESP_RST_WDT:       return "Sonstiger Watchdog";
        case ESP_RST_BROWNOUT:  return "Brownout (Spannungseinbruch!)";
        case ESP_RST_DEEPSLEEP: return "Deep-Sleep Wakeup";
        default:                return "Unbekannter Reset-Grund";
    }
}

void reportResetReason() {
    esp_reset_reason_t reason = esp_reset_reason();
    Serial.printf("[System] Neustart-Ursache: %s (%d)\n", getResetReasonText(reason), static_cast<int>(reason));

    // Bei kritischen Hardware-Resets (Spannungseinbruch oder Watchdog) Warnhinweis einblenden
    if (relayCtrl.isReady()) {
        if (reason == ESP_RST_BROWNOUT) {
            ui.setStatus("RESET: SPANNUNG!", 0xFFAA00);
        } else if (reason == ESP_RST_TASK_WDT || reason == ESP_RST_INT_WDT || reason == ESP_RST_WDT) {
            ui.setStatus("RESET: WATCHDOG!", 0xFFAA00);
        }
    }
}

// =========================================================================
// INITIALISIERUNG (SETUP)
// =========================================================================
void setup() {
    Serial.begin(115200);
    delay(1000);

    // M5Stack CoreS3-SE Hardware initialisieren
    auto cfg = M5.config();
    M5.begin(cfg);
    M5.Display.setBrightness(defaultSchedCfg.activeBrightness);

    // ESP32-Hardware-Watchdog (ESP-IDF 5.x API) frühzeitig aktivieren,
    // damit auch der Startvorgang abgesichert ist
    esp_task_wdt_config_t wdtConfig = {
        .timeout_ms     = kWatchdogTimeoutSec * 1000,
        .idle_core_mask = 0,
        .trigger_panic  = true
    };
    if (esp_task_wdt_init(&wdtConfig) == ESP_ERR_INVALID_STATE) {
        esp_task_wdt_reconfigure(&wdtConfig);
    }
    esp_task_wdt_add(nullptr);
    esp_task_wdt_reset();

    // Relais-Hardware prüfen und sofort in sicheren Ausgangszustand (beide AUS) versetzen
    relayCtrl.setStatusCallback(onRelayStatusChanged);
    relayCtrl.begin();
    esp_task_wdt_reset();

    // Zeitdienst (RTC + NTP), Flash-Einstellungen und WLAN starten
    scheduler.begin(WIFI_SSID, WIFI_PASS);
    esp_task_wdt_reset();

    // LVGL-Touchscreen-Oberfläche aufbauen und starten
    ui.begin();
    esp_task_wdt_reset();

    // Reset-Grund auswerten und protokollieren
    reportResetReason();
    Serial.println("[System] Hardware-Watchdog aktiv (10s).");
}

// =========================================================================
// HAUPTSCHLEIFE (LOOP)
// =========================================================================
void loop() {
    // Watchdog zurücksetzen, solange das System normal läuft
    esp_task_wdt_reset();

    M5.update();        // Tasten- und Touch-Hardware abfragen
    relayCtrl.update(); // Relais-Timer, Totzeiten und I2C-Healthcheck ausführen
    scheduler.update(); // Uhrzeit, täglichen NTP-Sync und Automatik-Schaltpunkte prüfen
    ui.update();        // LVGL-GUI neu zeichnen, WLAN-Scan abfragen und Bildschirmschoner steuern

    delay(5);           // Kurze Pause zur Entlastung der CPU
}
