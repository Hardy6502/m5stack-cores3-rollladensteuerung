#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <M5Unified.h>

// =========================================================================
// RELAIS-CONTROLLER MIT MOTOR-VERRIEGELUNG & I2C-SELBSTHEILUNG
// =========================================================================
class TwoRelayController {
public:
    // Betriebszustände der Zustandsmaschine
    enum State {
        STATE_IDLE,         // Ruhestellung: Beide Relais sind sicher ausgeschaltet
        STATE_DEADTIME,     // Umschaltpause: Beide Relais AUS vor Richtungswechsel
        STATE_MOVING_UP,    // Fahrbefehl AUF aktiv (Relais 1 EIN, Relais 2 AUS)
        STATE_MOVING_DOWN   // Fahrbefehl AB aktiv  (Relais 1 AUS, Relais 2 EIN)
    };

    // Funktionszeiger-Typ für Status-Rückmeldungen an die Benutzeroberfläche
    typedef void (*StatusCallback)(const char* text, uint32_t hexColor);

    TwoRelayController(
        bool useI2C = true,
        uint8_t i2cAddr = 0x25,
        uint8_t regStart = 0x00,
        int pinUp = 1,
        int pinDown = 2,
        uint32_t pulseMs = 1200,
        uint32_t deadtimeMs = 500
    ) : _useI2C(useI2C),
        _i2cAddr(i2cAddr),
        _regStart(regStart),
        _pinUp(pinUp),
        _pinDown(pinDown),
        _pulseMs(pulseMs),
        _deadtimeMs(deadtimeMs) {}

    // Registriert den Callback, der bei jeder Statusänderung aufgerufen wird
    void setStatusCallback(StatusCallback cb) { _statusCb = cb; }

    // Initialisiert die Schnittstelle (I2C oder GPIO) und schaltet beide Relais aus
    bool begin() {
        if (_useI2C) {
            M5.In_I2C.begin();
            _ready = checkI2CDevice();
            if (_ready) {
                _ready = writeRelays(false, false);
            }
        } else {
            pinMode(_pinUp, OUTPUT);
            pinMode(_pinDown, OUTPUT);
            writeRelays(false, false);
            _ready = true;
        }
        return _ready;
    }

    // Gibt true zurück, wenn das Relais-Modul erreichbar ist
    bool isReady() const { return _ready; }

    // Nimmt einen neuen Steuerbefehl entgegen (AUF, AB oder STOPP/IDLE)
    void command(State targetDir) {
        // Sofortiger Stopp: Alle Relais abschalten und geplante Richtungswechsel löschen
        if (targetDir == STATE_IDLE) {
            writeRelays(false, false);
            _state = STATE_IDLE;
            _pendingState = STATE_IDLE;
            notifyStatus(_ready ? "STOPP" : "I2C STOERUNG!", _ready ? 0xFFAA00 : 0xFF4444);
            return;
        }

        // Schutz bei direktem Richtungswechsel (z. B. von AUF direkt auf AB):
        // Erst beide Relais abschalten und Totzeit abwarten, um den Rohrmotor zu schützen
        if (_state == STATE_MOVING_UP || _state == STATE_MOVING_DOWN) {
            if (_state != targetDir) {
                writeRelays(false, false);
                _pendingState = targetDir;
                _state = STATE_DEADTIME;
                _stateStartMs = millis();
                notifyStatus("UMSCHALTEN...", 0xFFAA00);
                return;
            }
        }

        // Gewünschte Fahrtrichtung aktivieren
        activateDirection(targetDir);
    }

    // Zyklische Aktualisierung (muss regelmäßig in loop() aufgerufen werden)
    void update() {
        uint32_t now = millis();

        // Alle 5 Sekunden im Ruhezustand prüfen, ob das I2C-Relaismodul noch antwortet
        if (_useI2C && _state == STATE_IDLE && (now - _lastHealthCheckMs >= 5000)) {
            _lastHealthCheckMs = now;
            bool alive = checkI2CDevice();
            if (!alive) {
                // Bei fehlender Antwort versuchen, den I2C-Bus neu zu initialisieren
                recoverI2CBus();
                alive = checkI2CDevice();
            }

            // Wenn das Modul nach einer Unterbrechung wieder antwortet:
            // Explizites Relais-Reset senden und Rückgabewert prüfen
            if (alive && !_ready) {
                alive = writeRelays(false, false);
            }

            if (alive != _ready) {
                _ready = alive;
                notifyStatus(_ready ? "BEREIT" : "RELAIS-MODUL FEHLT!", _ready ? 0xCCCCCC : 0xFF4444);
            }
        }

        // Ablauf der Richtungswechsel-Totzeit überwachen
        if (_state == STATE_DEADTIME) {
            if (now - _stateStartMs >= _deadtimeMs) {
                activateDirection(_pendingState);
                _pendingState = STATE_IDLE;
            }
        }
        // Ablauf der Tastimpuls-Dauer überwachen und Relais wieder freigeben
        else if (_state == STATE_MOVING_UP || _state == STATE_MOVING_DOWN) {
            if (now - _stateStartMs >= _pulseMs) {
                writeRelays(false, false);
                _state = STATE_IDLE;
                notifyStatus(_ready ? "BEREIT" : "I2C STOERUNG!", _ready ? 0xCCCCCC : 0xFF4444);
            }
        }
    }

private:
    bool _useI2C;
    uint8_t _i2cAddr;
    uint8_t _regStart;
    int _pinUp;
    int _pinDown;
    uint32_t _pulseMs;
    uint32_t _deadtimeMs;

    bool _ready                 = false;
    State _state                = STATE_IDLE;
    State _pendingState         = STATE_IDLE;
    uint32_t _stateStartMs      = 0;
    uint32_t _lastHealthCheckMs = 0;
    StatusCallback _statusCb    = nullptr;

    // Sendet Text und Farbe an das UI-Statuslabel, falls ein Callback gesetzt ist
    void notifyStatus(const char* text, uint32_t hexColor) {
        if (_statusCb != nullptr) {
            _statusCb(text, hexColor);
        }
    }

    // Prüft per I2C-Scan, ob das Relais-Modul unter seiner Adresse antwortet
    bool checkI2CDevice() {
        return M5.In_I2C.scanID(_i2cAddr);
    }

    // Setzt den internen I2C-Bus des CoreS3-SE zurück (Hilfe bei EMV-Störungen)
    void recoverI2CBus() {
        M5.In_I2C.release();
        delay(20);
        M5.In_I2C.begin();
        delay(20);
    }

    // Schaltet die gewünschte Fahrtrichtung ein und aktualisiert den Zustand
    void activateDirection(State dir) {
        bool ok = false;
        if (dir == STATE_MOVING_UP) {
            ok = writeRelays(true, false);
            if (ok) {
                _state = STATE_MOVING_UP;
                _stateStartMs = millis();
                notifyStatus("FAEHRT AUF", 0x00FF88);
            }
        } else if (dir == STATE_MOVING_DOWN) {
            ok = writeRelays(false, true);
            if (ok) {
                _state = STATE_MOVING_DOWN;
                _stateStartMs = millis();
                notifyStatus("FAEHRT AB", 0x33B5E5);
            }
        }

        // Falls der Schreibvorgang auch nach Wiederholungsversuchen fehlschlägt: Störung melden
        if (!ok) {
            _ready = false;
            _state = STATE_IDLE;
            notifyStatus("I2C STOERUNG!", 0xFF4444);
        }
    }

    // Schreibt die Schaltzustände auf die Hardware (inkl. Software-Interlock und 3x I2C-Retry)
    bool writeRelays(bool upOn, bool downOn) {
        // Sicherheits-Interlock: Niemals beide Relais gleichzeitig einschalten
        if (upOn && downOn) {
            upOn = false;
            downOn = false;
        }

        if (!_useI2C) {
            digitalWrite(_pinUp, upOn ? HIGH : LOW);
            digitalWrite(_pinDown, downOn ? HIGH : LOW);
            return true;
        }

        // Bis zu 3 Schreibversuche mit automatischem Bus-Reset bei Übertragungsfehlern
        for (int attempt = 0; attempt < 3; ++attempt) {
            uint8_t buf[2] = {
                static_cast<uint8_t>(upOn ? 1 : 0),
                static_cast<uint8_t>(downOn ? 1 : 0)
            };
            if (M5.In_I2C.writeRegister(_i2cAddr, _regStart, buf, 2, 100000)) {
                _ready = true;
                return true;
            }
            recoverI2CBus();
        }
        return false;
    }
};
