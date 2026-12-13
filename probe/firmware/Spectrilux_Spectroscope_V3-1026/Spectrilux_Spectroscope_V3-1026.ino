/*
 * Bobsonic Photo-Lab Spectrilux Spectroscope V3-1026 — Probe Firmware
 * Copyright (C) 2026 Szymon Soboń — Bobsonic Lab / Bobsonic Photo-Lab
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Additional terms pursuant to GNU GPLv3 Section 7(b), 7(c), and 7(e):
 * - (7b) Preserve reasonable author attribution notices in source code and
 *        device identification/serial output (see probe/NOTICE).
 * - (7c) Clearly mark modified versions so they are not misrepresented as
 *        official Bobsonic Lab / Bobsonic Photo-Lab releases.
 * - (7e) No rights are granted to use the "Bobsonic Lab", "Bobsonic Photo-Lab",
 *        or "Bobsonic Photo-Lab Spectrilux Spectroscope V3-1026" trade names or
 *        copyrighted logos in commercially distributed forks (see BRAND_AND_COPYRIGHT.md).
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See ../../../LICENSE-GPLv3.txt for details.
 *
 * Build environment (Arduino IDE / PlatformIO):
 * - Target MCU: ESP32-S3-WROOM-1U-N16R2 ("ESP32S3 Dev Module")
 * - Core:       arduino-esp32 2.x or 3.x (LGPL-2.1) / ESP-IDF (Apache 2.0)
 * - Libraries:  Adafruit_NeoPixel (LGPL-3.0)
 * - Flash/RAM:  16MB Flash, 2MB QSPI PSRAM
 * - Repository: https://github.com/BOBSONIC-LAB/Spectrilux/tree/main/probe
 */

#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <Adafruit_NeoPixel.h>

// ============================================================================
// DEVICE IDENTIFICATION & COPYRIGHT NOTICE (GPLv3 SECTION 7b / 7e)
// ============================================================================
// 1 = Official release or personal DIY build
// 0 = Commercial fork (replaces official project name per BRAND_AND_COPYRIGHT.md,
//     keeping required GPLv3 Section 7b text attribution)
#define OFFICIAL_BOBSONIC_BUILD 1

#if OFFICIAL_BOBSONIC_BUILD
  #define DEVICE_NAME   "Bobsonic Photo-Lab Spectrilux Spectroscope V3-1026"
#else
  #define DEVICE_NAME   "Open Spectrometer Probe (based on Spectrilux V3-1026)"
#endif
#define FW_VERSION      "2.9-rc1"
#define REPO_URL        "https://github.com/BOBSONIC-LAB/Spectrilux/tree/main/probe"

// ============================================================================
// PROBE PINOUT (ESP32-S3-WROOM-1U-N16R2) — FIRMWARE v2.9
// ============================================================================
#define PIN_WS2812      6   // 12x GL2121RGB01H-T (WS2812-compatible, SMD 2020)
#define PIN_LDO_HOLD    7   // HIGH = latch main 3.3V LDO power supply
#define PIN_BTN_IN      8   // S8050-J3Y collector (pulls LOW when button pressed)
#define PIN_PCA_EN      9   // PCA9306DCUR I2C level shifter enable
#define PIN_HAP_EN      10  // DRV8601DRBR Pin 1 (EN, 100k R27 pulldown to GND)
#define PIN_HAP_IN1     12  // DRV8601DRBR Pin 4 (IN1 via 50k R20, RC filter R21 50k + C27 10nF)
#define PIN_LDO_1V8     15  // Enable 1.8V LDO (LP5912) for AS7343L optical sensor
#define PIN_BQ_GPOUT    16  // BQ27621YZFT-G1A fuel gauge GPOUT interrupt
#define PIN_I2C_SDA     17  // Shared I2C SDA (BQ27621 + AS7343L via PCA9306)
#define PIN_I2C_SCL     18  // Shared I2C SCL (BQ27621 + AS7343L via PCA9306)

#define NUM_LEDS        12
static const uint8_t I2C_ADDR_AS7343    = 0x39; // AS7343L Datasheet Fig. 15
static const uint8_t I2C_ADDR_BQ2762    = 0x55;
static const uint8_t AS7343_EXPECTED_ID = 0x81; // AS7343L Datasheet Fig. 34 (0b10000001)
#define ESPNOW_WIFI_CH  1
#define PROTO_MAGIC     0xAA                    // v2.9: rgbWhitePermille w skali 0..1000 (co 0.1%)

// ============================================================================
// KONFIGURACJA CZUJNIKA AS7343L — OPCJA B (KROK GŁOWICY 175 ms, 14 400 ZLICZEŃ)
// ============================================================================
// AGAIN w CFG1 (0xC6): 0=0.5x | 1=1x | 2=2x | 3=4x | 4=8x | 5=16x | 6=32x | 7=64x
#define AS7343_AGAIN_DEFAULT      4
#define AS7343_AGAIN_LIVE_MIN     0   // 0.5x (ochrona przed nasyceniem przy 100% 30W RGB)
#define AS7343_AGAIN_LIVE_MAX     7   // 64x  (wysoka czułość przy 10% przez maskę C-41)

// ATIME = 23, ASTEP = 599 -> tint = 40.032 ms / cykl SMUX (3 cykle = 120.096 ms)
// ADC_fullscale = 14 400 zliczeń; okno głowicy 175 ms = 25 ms soak + 120.1 ms ADC + ~3 ms I2C/radio
#define AS7343_ATIME_VAL          23
#define AS7343_ASTEP_VAL          599
#define AS7343_MAX_CNT            14400
#define AS7343_SAT_SAFE           13800
#define AS7343_SWEEP_GAIN_DROP    11500 // Proaktywne zejście AGAIN w skanie 4-kan (~80% skali)
#define AS7343_LOW_SIG_THRESH     900
#define AS7343_DARK_FLOOR_RAW     15  // Minimalny sygnał netto ponad tłem (ochrona przed kalibracją w ciemności)
#define PMEAS_SOAK_MS             25
#define PMEAS_ADC_POLL_START_MS   110 // Nie odpytuj I2C przed ~110 ms (integracja trwa 120.1 ms)
#define PMEAS_ADC_POLL_STEP_MS    2   // Ogranicz ruch I2C podczas czekania na AVALID
#define PMEAS_ADC_TIMEOUT_MS      145
#define SWEEP_ACTIVITY_TIMEOUT_MS 3000 // Szybki powrót do HELLO po przerwaniu/utracie pakietów
#define PROBE_HEARTBEAT_MS        1500
#define LIVE_CONV_STREAK_REQ      5

// Częstotliwość nośna PWM dla DRV8601 (20 kHz >> fc=318 Hz filtru R21*C27)
#define HAP_PWM_FREQ    20000
#define HAP_PWM_BITS    8

// Flagi jakości pomiaru (identyczne w głowicy i sondzie v2.9)
#define QF_SAT_RED       0x01
#define QF_SAT_GREEN     0x02
#define QF_SAT_BLUE      0x04
#define QF_SAT_WHITE     0x08
#define QF_SAT_ANY       0x0F
#define QF_SENSOR_FAULT  0x10
#define QF_SAT_RGB_WHITE 0x20

// Bity pola liveCalMode
#define LIVECAL_MODE_CIE_XY     0x00
#define LIVECAL_MODE_BAL_RGB    0x01
#define LIVECAL_FLAG_CONVERGED  0x80

// ============================================================================
// DEFINICJE TYPÓW (ENUM / STRUCT) — PROTOKÓŁ 0xAA (215 BAJTÓW)
// ============================================================================
enum EspNowMsgType : uint8_t {
  MSG_PROBE_HELLO     = 1,
  MSG_HEAD_SET_STEP   = 2, // Skan 4-kanałowy R, G, B, W (okno 3, co 0.25%)
  MSG_HEAD_STEP_ACK   = 3, // Odpowiedź kroku (zarówno dla okna 3, jak i okna 5)
  MSG_SPECTRAL_RESULT = 4, // Wynik końcowy skanu 4-kanałowego (okno 3)
  MSG_CMD_START_SWEEP = 5,
  MSG_CMD_ABORT_SWEEP = 6,
  MSG_HEAD_LIVE_CAL   = 7, // Kalibracja na żywo Bieli z RGB (okno 5, co 0.1% = 1..1000)
  MSG_LIVE_CAL_RESULT = 8  // Najlepszy wynik końcowy kalibracji Bieli z RGB (okno 5)
};

enum SweepChannelOrder : uint8_t {
  SWEEP_CH_RED       = 0,
  SWEEP_CH_GREEN     = 1,
  SWEEP_CH_BLUE      = 2,
  SWEEP_CH_WHITE     = 3,
  SWEEP_CH_RGB_WHITE = 4,
  SWEEP_CH_OFF       = 255
};

enum HapticPattern : uint8_t {
  HAP_NONE = 0,
  HAP_CLICK_OK,
  HAP_STARTUP,
  HAP_MEASURE_DONE,
  HAP_SHUTDOWN
};

enum LedAnimType : uint8_t {
  ANIM_OFF = 0,
  ANIM_STARTUP,
  ANIM_MEASURE_DONE,
  ANIM_SHUTDOWN
};

enum ProbeMeasState : uint8_t {
  PMEAS_IDLE = 0,
  PMEAS_THERMAL_SOAK,
  PMEAS_WAIT_ADC
};

enum BootStage : uint8_t {
  BOOT_STAGE_1V8 = 0,
  BOOT_STAGE_PCA,
  BOOT_STAGE_RUNNING
};

// Wspólny pakiet ESP-NOW v2.9: dokładnie 215 bajtów (<= 250 B limitu ESP-NOW)
struct __attribute__((packed)) SpectralPacket {
  uint8_t  magic;                // 0xAA (1B)
  uint8_t  msgType;              // EspNowMsgType (1B)
  uint8_t  battSocPct;           // 0..100% (1B)
  uint16_t battVoltageMv;        // mV (2B)
  uint8_t  sweepChannel;         // 0=R, 1=G, 2=B, 3=W, 4=RGB_WHITE, 255=OFF (1B)
  uint16_t sweepStep;            // 0..400 (skan 4-kan) lub 0..110 / 999 (kalibracja bieli) (2B)
  uint16_t calPermille[4];       // 0..400 (co 0.25%) dla [R, G, B, W] ze skanu 4-kan (8B)
  uint16_t rgbWhitePermille[3];  // 0..1000 (co 0.1%) dla [R, G, B] w kalibracji bieli (6B)
  uint16_t calcLuxX10;           // Natężenie kanału White (lx * 10) (2B)
  uint16_t calcCctKelvin;        // CCT kanału White (K) (2B)
  uint16_t rgbMixLuxX10;         // Zmierzone natężenie Bieli z RGB (lx * 10) (2B)
  uint16_t rgbMixCctKelvin;      // Zmierzone CCT Bieli z RGB (K) (2B)
  uint8_t  qualityFlags;         // QF_* (1B)
  uint8_t  liveCalMode;          // Bit 0: 0=CIE xy, 1=BALANS RGB; Bit 7 (0x80)=ustabilizowano (1B)
  uint8_t  liveTargetPct;        // Docelowa moc bieli 10..100% (1B)
  uint16_t targetX10000;         // Head->Probe: cel x*10000 | Probe->Head: pomiar x*10000 (2B)
  uint16_t targetY10000;         // Head->Probe: cel y*10000 | Probe->Head: pomiar y*10000 (2B)
  uint16_t liveErrX10000;        // Odchyłka dXY*10000 (lub błąd balansu*10000) (2B)
  uint16_t ledSpectrum[4][12];   // Widma 12 fal dla [0=R, 1=G, 2=B, 3=W] (96B)
  union {
    uint16_t stepSpectrum[12];   // Widmo kroku / wynikowe widmo Bieli z RGB (24B)
    uint8_t  powerCurve[4][20];  // 20-punktowa krzywa mocy dla R, G, B, W (80B)
  } payload;                     // (80B)
};
static_assert(sizeof(SpectralPacket) <= 250, "SpectralPacket przekracza limit 250 B ESP-NOW!");

// ============================================================================
// TABLICE KALIBRACYJNE (AS7343L DS001038 v2-00: Fig. 7, 8, 10, 11, 14)
// ============================================================================
static const float kAs7343SpdNorm[12] = {
  1.050f, // w=0: F1  (405nm)
  1.600f, // w=1: F2  (425nm)
  1.260f, // w=2: FZ  (450nm)
  1.320f, // w=3: F3  (475nm) - skorygowany względem Fig. 8/11 (LEDy testowe poza szczytem)
  1.000f, // w=4: F4  (515nm) - kanał odniesienia
  2.850f, // w=5: F5  (550nm) - mała fotodioda w Fig. 14
  0.830f, // w=6: FY  (555nm)
  0.800f, // w=7: FXL (600nm)
  0.810f, // w=8: F6  (640nm)
  0.580f, // w=9: F7  (690nm)
  1.050f, // w=10:F8  (745nm)
  0.420f  // w=11:NIR (855nm)
};

static const float kAs7343GainRatioRel64x[13] = {
  0.0079f, 0.0158f, 0.0316f, 0.0640f, 0.1240f, 0.2470f,
  0.5000f, 1.0000f, 2.0000f, 4.1000f, 8.6000f, 16.900f, 34.750f
};

// Całkowanie trapezowe CIE 1931 2-deg (uwzględnia odstępy dLambda, unormowane na Iluminant E = 0.3333/0.3333)
// Waga FY (w=6, 555nm, FWHM 100nm) = 0.0000f -> eliminuje przesłuch czerwieni do zieleni, pasmo pokrywa wąski F5 (550nm)
static const float kCieWhite_X[10] = {0.0187f, 0.1941f, 0.3375f, 0.1854f, 0.0439f, 0.7397f, 0.0000f, 1.9195f, 0.8093f, 0.0411f};
static const float kCieWhite_Y[10] = {0.0005f, 0.0066f, 0.0383f, 0.1474f, 0.9183f, 1.7027f, 0.0000f, 1.1433f, 0.3171f, 0.0149f};
static const float kCieWhite_Z[10] = {0.0873f, 0.9256f, 1.7538f, 1.3405f, 0.1659f, 0.0146f, 0.0000f, 0.0014f, 0.0000f, 0.0000f};

static const float kCieRgb_X[10]   = {0.0187f, 0.1941f, 0.3375f, 0.1854f, 0.0439f, 0.7397f, 0.0000f, 1.9195f, 0.8093f, 0.0411f};
static const float kCieRgb_Y[10]   = {0.0005f, 0.0066f, 0.0383f, 0.1474f, 0.9183f, 1.7027f, 0.0000f, 1.1433f, 0.3171f, 0.0149f};
static const float kCieRgb_Z[10]   = {0.0873f, 0.9256f, 1.7538f, 1.3405f, 0.1659f, 0.0146f, 0.0000f, 0.0014f, 0.0000f, 0.0000f};

// ============================================================================
// ZMIENNE GLOBALNE I SPINLOCK ESP-NOW (CORE 0 <-> CORE 1)
// ============================================================================
portMUX_TYPE espNowMux = portMUX_INITIALIZER_UNLOCKED;

Adafruit_NeoPixel strip(NUM_LEDS, PIN_WS2812, NEO_GRB + NEO_KHZ800);

SpectralPacket txPkt = {0};
uint8_t        broadcastMac[6]  = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
uint8_t        headPeerMac[6]   = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
uint8_t        activePeerMac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
volatile bool  peerMacDirty     = false;
bool           unicastPeerAdded = false;

volatile bool     rxStepReqFlag    = false;
volatile uint8_t  rxReqChannel     = SWEEP_CH_OFF;
volatile uint16_t rxReqStep        = 0;

volatile bool     rxLiveReqFlag    = false;
volatile uint16_t rxLiveStep       = 0;
volatile uint8_t  rxLiveMode       = LIVECAL_MODE_CIE_XY;
volatile uint8_t  rxLiveTargetPct  = 50;
volatile uint16_t rxLiveTargetX    = 3127;
volatile uint16_t rxLiveTargetY    = 3290;
uint16_t          rxLiveInitRgb[3] = {500, 500, 500}; // skala 1..1000 (0.1%)

volatile bool     rxStartSweepFlag = false;
volatile bool     rxAbortSweepFlag = false;

bool     sweepInProgressOnProbe = false;
bool     finalResultCached      = false;
uint32_t lastSweepActivityMs    = 0;

uint8_t  currentAgainCode         = AS7343_AGAIN_DEFAULT;
float    chTotalFlux[4][401];
uint16_t darkRawSpectrum[12]      = {0};
uint16_t lastUnsatSpectrum[4][12] = {{0}};
uint16_t lastUnsatStep[4]         = {0, 0, 0, 0};
uint8_t  chFinalGain[4]           = {AS7343_AGAIN_DEFAULT, AS7343_AGAIN_DEFAULT, AS7343_AGAIN_DEFAULT, AS7343_AGAIN_DEFAULT};
uint8_t  lastSweepCh              = SWEEP_CH_OFF;
bool     sensorOk                 = false;

// Stan kalibracji na żywo Bieli z RGB (okno 5 — skala 1..1000 co 0.1%)
bool     currMeasIsLive   = false;
uint8_t  liveCalModeCur   = LIVECAL_MODE_CIE_XY;
uint8_t  liveTargetPctCur = 50;
float    liveTargetXCur   = 0.3127f;
float    liveTargetYCur   = 0.3290f;
uint16_t liveRgbCur[3]    = {500, 500, 500};
uint8_t  liveConvStreak   = 0;
bool     liveResultSent   = false;

// Najlepsze zarejestrowane trafienie w trakcie kalibracji Bieli z RGB
bool     bestValid        = false;
bool     bestWasSat       = true;
float    bestErrMetric    = 999.0f;
uint16_t bestRgb[3]       = {500, 500, 500};
uint16_t bestSpec12[12]   = {0};
uint16_t bestMeasX10000   = 3127;
uint16_t bestMeasY10000   = 3290;
uint16_t bestLuxX10       = 0;
uint16_t bestCctKelvin    = 6500;
uint16_t bestErrX10000    = 9999;

HapticPattern hapPattern   = HAP_NONE;
uint8_t       hapStep      = 0;
uint32_t      hapStepTimer = 0;

LedAnimType   ledAnim      = ANIM_OFF;
uint8_t       ledAnimStep  = 0;
uint32_t      ledAnimTimer = 0;

ProbeMeasState pMeasState   = PMEAS_IDLE;
uint8_t        currMeasCh   = SWEEP_CH_OFF;
uint16_t       currMeasStep = 0;
uint32_t       pMeasTimer      = 0;
uint32_t       pMeasLastPollMs = 0;

BootStage bootStage     = BOOT_STAGE_1V8;
uint32_t  bootTimestamp = 0;
uint32_t  stageTimer    = 0;

bool      btnArmed      = false;
bool      lastBtnLow    = false;
uint32_t  btnPressStart = 0;
bool      shutdownTrig  = false;

// ============================================================================
// 1. GENERATOR EFEKTÓW HAPTYCZNYCH DRV8601DRBR
// ============================================================================
void setHapticPwmDuty(uint8_t duty) {
#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
  ledcWrite(PIN_HAP_IN1, duty);
#else
  ledcWrite(4, duty);
#endif
}

void initHapticDriver() {
  pinMode(PIN_HAP_EN, OUTPUT);
  digitalWrite(PIN_HAP_EN, LOW);
#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
  ledcAttach(PIN_HAP_IN1, HAP_PWM_FREQ, HAP_PWM_BITS);
  ledcWrite(PIN_HAP_IN1, 128);
#else
  ledcSetup(4, HAP_PWM_FREQ, HAP_PWM_BITS);
  ledcAttachPin(PIN_HAP_IN1, 4);
  ledcWrite(4, 128);
#endif
}

void hapShutdownBridge() {
  setHapticPwmDuty(128);
  digitalWrite(PIN_HAP_EN, LOW);
}

void startHaptic(HapticPattern pat) {
  hapPattern   = pat;
  hapStep      = 0;
  hapStepTimer = millis();

  digitalWrite(PIN_HAP_EN, HIGH);
  if (pat == HAP_STARTUP) setHapticPwmDuty(230);
  else                    setHapticPwmDuty(255);
}

void updateHapticTask(uint32_t now) {
  if (hapPattern == HAP_NONE) return;
  uint32_t el = now - hapStepTimer;

  switch (hapPattern) {
    case HAP_CLICK_OK:
      if (hapStep == 0 && el >= 75) {
        setHapticPwmDuty(0);
        hapStep = 1; hapStepTimer = now;
      } else if (hapStep == 1 && el >= 20) {
        hapShutdownBridge();
        hapPattern = HAP_NONE;
      }
      break;

    case HAP_STARTUP:
      if (hapStep == 0 && el >= 60) {
        setHapticPwmDuty(90);
        hapStep = 1; hapStepTimer = now;
      } else if (hapStep == 1 && el >= 50) {
        setHapticPwmDuty(190);
        hapStep = 2; hapStepTimer = now;
      } else if (hapStep == 2) {
        if (el < 175) {
          uint8_t ramp = 190 + (uint8_t)((el * 65) / 175);
          setHapticPwmDuty(ramp);
        } else {
          setHapticPwmDuty(0);
          hapStep = 3; hapStepTimer = now;
        }
      } else if (hapStep == 3 && el >= 25) {
        hapShutdownBridge();
        hapPattern = HAP_NONE;
      }
      break;

    case HAP_MEASURE_DONE:
      if (hapStep == 0 && el >= 60) {
        setHapticPwmDuty(100);
        hapStep = 1; hapStepTimer = now;
      } else if (hapStep == 1 && el >= 50) {
        setHapticPwmDuty(255);
        hapStep = 2; hapStepTimer = now;
      } else if (hapStep == 2 && el >= 60) {
        setHapticPwmDuty(100);
        hapStep = 3; hapStepTimer = now;
      } else if (hapStep == 3 && el >= 50) {
        setHapticPwmDuty(255);
        hapStep = 4; hapStepTimer = now;
      } else if (hapStep == 4 && el >= 160) {
        setHapticPwmDuty(0);
        hapStep = 5; hapStepTimer = now;
      } else if (hapStep == 5 && el >= 25) {
        hapShutdownBridge();
        hapPattern = HAP_NONE;
      }
      break;

    case HAP_SHUTDOWN:
      if (hapStep == 0 && el >= 110) {
        hapStep = 1; hapStepTimer = now;
      } else if (hapStep == 1) {
        if (el < 250) {
          uint8_t fade = 240 - (uint8_t)((el * 105) / 250);
          setHapticPwmDuty(fade);
        } else {
          setHapticPwmDuty(0);
          hapStep = 2; hapStepTimer = now;
        }
      } else if (hapStep == 2 && el >= 20) {
        hapShutdownBridge();
        hapPattern = HAP_NONE;
      }
      break;

    default:
      hapShutdownBridge();
      hapPattern = HAP_NONE;
      break;
  }
}

// ============================================================================
// 2. NIEBLOKUJĄCA MASZYNA STANÓW ANIMACJI 12 DIOD WS2812 MINI (IO6)
// ============================================================================
void forceLedsOffImmediate() {
  ledAnim = ANIM_OFF;
  strip.clear();
  strip.show();
}

void startLedAnim(LedAnimType a) {
  ledAnim      = a;
  ledAnimStep  = 0;
  ledAnimTimer = millis();
  strip.clear();
  strip.show();
}

void updateLedAnimTask(uint32_t now) {
  if (ledAnim == ANIM_OFF) return;
  uint32_t el = now - ledAnimTimer;

  if (ledAnim == ANIM_STARTUP) {
    if (ledAnimStep < NUM_LEDS && el >= 25) {
      strip.setPixelColor(ledAnimStep, strip.Color(0, 35, 45));
      strip.show();
      ledAnimStep++;
      ledAnimTimer = now;
    } else if (ledAnimStep == NUM_LEDS && el >= 150) {
      forceLedsOffImmediate();
    }
  } else if (ledAnim == ANIM_MEASURE_DONE) {
    if ((ledAnimStep == 0 || ledAnimStep == 2) && el >= 10) {
      for (int i = 0; i < NUM_LEDS; i++) strip.setPixelColor(i, strip.Color(0, 50, 0));
      strip.show();
      ledAnimStep++;
      ledAnimTimer = now;
    } else if ((ledAnimStep == 1 || ledAnimStep == 3) && el >= 90) {
      strip.clear();
      strip.show();
      ledAnimStep++;
      ledAnimTimer = now;
    } else if (ledAnimStep >= 4 && el >= 60) {
      forceLedsOffImmediate();
    }
  } else if (ledAnim == ANIM_SHUTDOWN) {
    if (ledAnimStep == 0) {
      for (int i = 0; i < NUM_LEDS; i++) strip.setPixelColor(i, strip.Color(50, 0, 0));
      strip.show();
      ledAnimStep = 1;
      ledAnimTimer = now;
    } else if (ledAnimStep <= NUM_LEDS && el >= 45) {
      strip.setPixelColor(NUM_LEDS - ledAnimStep, 0);
      strip.show();
      ledAnimStep++;
      ledAnimTimer = now;
    } else if (ledAnimStep > NUM_LEDS) {
      forceLedsOffImmediate();
      hapShutdownBridge();
      digitalWrite(PIN_PCA_EN,   LOW);
      digitalWrite(PIN_LDO_1V8,  LOW);
      digitalWrite(PIN_LDO_HOLD, LOW);
    }
  }
}

// ============================================================================
// 3. OBSŁUGA I2C: BQ27621 (0x55) ORAZ AS7343L (0x39) WG DATASHEETU DS001038
// ============================================================================
uint16_t bqReadWord(uint8_t reg) {
  Wire.beginTransmission(I2C_ADDR_BQ2762);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return 0;
  if (Wire.requestFrom(I2C_ADDR_BQ2762, (uint8_t)2) != 2) return 0;
  uint8_t lsb = Wire.read();
  uint8_t msb = Wire.read();
  return ((uint16_t)msb << 8) | lsb;
}

void readBatteryStatus(uint8_t* socPct, uint16_t* voltMv) {
  uint16_t v = bqReadWord(0x04);
  uint16_t s = bqReadWord(0x1C);
  if (v >= 2500 && v <= 4500) {
    *voltMv = v;
    *socPct = (uint8_t)constrain(s, 0, 100);
  } else {
    *voltMv = 3700;
    *socPct = 100;
  }
}

void updateTxBattery() {
  uint8_t  soc = 0;
  uint16_t mv  = 0;
  readBatteryStatus(&soc, &mv);
  txPkt.battSocPct    = soc;
  txPkt.battVoltageMv = mv;
}

bool asWriteReg(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(I2C_ADDR_AS7343);
  Wire.write(reg);
  Wire.write(val);
  return (Wire.endTransmission() == 0);
}

bool asWriteReg16(uint8_t regLsb, uint16_t val) {
  Wire.beginTransmission(I2C_ADDR_AS7343);
  Wire.write(regLsb);
  Wire.write((uint8_t)(val & 0xFF));
  Wire.write((uint8_t)((val >> 8) & 0xFF));
  return (Wire.endTransmission() == 0);
}

uint8_t asReadReg(uint8_t reg, bool* outOk = NULL) {
  Wire.beginTransmission(I2C_ADDR_AS7343);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) {
    if (outOk) *outOk = false;
    return 0;
  }
  if (Wire.requestFrom(I2C_ADDR_AS7343, (uint8_t)1) != 1) {
    if (outOk) *outOk = false;
    return 0;
  }
  if (outOk) *outOk = true;
  return Wire.read();
}

bool setAS7343Gain(uint8_t gainCode) {
  currentAgainCode = constrain(gainCode, (uint8_t)0, (uint8_t)12);
  bool ok = asWriteReg(0x80, 0x01); // SP_EN=0 przy zmianie CFG1 (0xC6)
  ok &= asWriteReg(0xC6, currentAgainCode & 0x1F);
  ok &= asWriteReg(0xFA, 0x04);     // SP_MAN_AZ (kończy się w ~15 ms w przerwie przed następnym pomiarem)
  return ok;
}

bool initAS7343L() {
  bool ok = true;

  ok &= asWriteReg(0x80, 0x01); // PON=1, SP_EN=0 (IDLE)
  delayMicroseconds(500);

  ok &= asWriteReg(0xBF, 0x00); // REG_BANK=0
  ok &= asWriteReg(0xFA, 0x03); // FIFO_CLR | CLEAR_SAI_ACT

  // Weryfikacja ID (0x5A = 0x81 w REG_BANK=1)
  ok &= asWriteReg(0xBF, 0x10);
  bool idOk = false;
  uint8_t partId = asReadReg(0x5A, &idOk);
  ok &= asWriteReg(0xBF, 0x00);
  if (!idOk || partId != AS7343_EXPECTED_ID) {
    return false;
  }

  // ATIME=23, ASTEP=599 (burst 16-bit) -> 40.032 ms / cykl SMUX
  ok &= asWriteReg(0x81, AS7343_ATIME_VAL);
  ok &= asWriteReg16(0xD4, AS7343_ASTEP_VAL);

  // AGAIN w CFG1 (0xC6), auto_smux = 3 (18 rejestrów / 3 cykle = 120.1 ms) w CFG20 (0xD6)
  currentAgainCode = AS7343_AGAIN_DEFAULT;
  ok &= asWriteReg(0xC6, currentAgainCode & 0x1F);
  ok &= asWriteReg(0xD6, 0x60);

  // Jednorazowe ręczne autozero (ok. 15 ms)
  ok &= asWriteReg(0xDE, 0x00);
  ok &= asWriteReg(0xFA, 0x04);
  delay(18);

  ok &= asWriteReg(0x93, 0xFF);

  bool rdOk = false;
  uint8_t atimeRead = asReadReg(0x81, &rdOk);
  ok &= (rdOk && atimeRead == AS7343_ATIME_VAL);
  return ok;
}

bool triggerAS7343Start() {
  forceLedsOffImmediate();
  asWriteReg(0x93, 0xFF);
  return asWriteReg(0x80, 0x03); // PON=1, SP_EN=1
}

bool isAS7343DataReady(uint8_t* outStatus2 = NULL) {
  bool ok = false;
  uint8_t st2 = asReadReg(0x90, &ok); // STATUS2: bit 6 = AVALID
  if (outStatus2) *outStatus2 = st2;
  return ok && ((st2 & 0x40) != 0);
}

bool fetchAS7343Spectrum12(uint16_t* outRaw12, uint16_t* outCal12, bool* outSaturated,
                           uint16_t* outMaxRaw = NULL, uint16_t* outMaxNetRaw = NULL) {
  uint8_t  status2 = 0;
  bool     valid   = isAS7343DataReady(&status2);
  uint16_t raw[18] = {0};
  uint8_t  astatus = 0;
  bool     readOk  = false;

  Wire.beginTransmission(I2C_ADDR_AS7343);
  Wire.write(0x94); // Burst 37 B od ASTATUS (0x94) -> spójny zatrzask DATA_0..DATA_17
  if (Wire.endTransmission(false) == 0) {
    if (Wire.requestFrom(I2C_ADDR_AS7343, (uint8_t)37) == 37) {
      astatus = Wire.read();
      for (int i = 0; i < 18; i++) {
        uint8_t l = Wire.read();
        uint8_t h = Wire.read();
        raw[i] = ((uint16_t)h << 8) | l;
      }
      readOk = true;
    }
  }
  if (!asWriteReg(0x80, 0x01)) {
    readOk = false;
  }

  if (!readOk || !valid) {
    *outSaturated = false;
    if (outMaxRaw)    *outMaxRaw    = 0;
    if (outMaxNetRaw) *outMaxNetRaw = 0;
    return false;
  }

  // Rzeczywisty układ rejestrów auto_smux=3 na krzemie AS7343L (Cykl 3: F1=12, F7=13, F8=14, F5=15)
  // Kolejność wyjściowa: {F1, F2, FZ, F3, F4, F5, FY, FXL, F6, F7, F8, NIR}
  const uint8_t usedIdx[12] = {12, 6, 0, 7, 8, 15, 1, 2, 9, 13, 14, 3};

  uint16_t maxRaw = 0;
  for (int w = 0; w < 12; w++) {
    uint16_t v = raw[usedIdx[w]];
    outRaw12[w] = v;
    if (v > maxRaw) maxRaw = v;
  }
  if (outMaxRaw) *outMaxRaw = maxRaw;

  bool analogSat  = (status2 & 0x08) != 0;
  bool digitalSat = (status2 & 0x10) != 0;
  bool latchSat   = (astatus & 0x80) != 0;
  bool threshSat  = (maxRaw >= AS7343_SAT_SAFE);
  *outSaturated   = (analogSat || digitalSat || latchSat || threshSat);

  // Przeskalowanie tła proporcjonalnie do aktywnego wzmocnienia AGAIN względem kroku 0
  float darkScale = kAs7343GainRatioRel64x[currentAgainCode] /
                    kAs7343GainRatioRel64x[AS7343_AGAIN_DEFAULT];

  uint16_t maxNetRaw = 0;
  for (int w = 0; w < 12; w++) {
    uint16_t darkAdj = (uint16_t)roundf((float)darkRawSpectrum[w] * darkScale);
    uint16_t netRaw  = (outRaw12[w] > darkAdj) ? (outRaw12[w] - darkAdj) : 0;
    if (netRaw > maxNetRaw) maxNetRaw = netRaw;
    float    calVal  = (float)netRaw * kAs7343SpdNorm[w];
    outCal12[w]      = (uint16_t)constrain((int)(calVal + 0.5f), 0, 65000);
  }
  if (outMaxNetRaw) *outMaxNetRaw = maxNetRaw;

  return true;
}

// ============================================================================
// 4. OBLICZENIA CIE 1931, SKAN 4-KANAŁOWY ORAZ KALIBRACJA BIELI Z RGB (0.1%)
// ============================================================================
const uint8_t* getTargetMac() {
  return unicastPeerAdded ? activePeerMac : broadcastMac;
}

void sendPacketToHead(const SpectralPacket& pkt) {
  const uint8_t* dst = getTargetMac();
  esp_err_t err = esp_now_send(dst, (const uint8_t*)&pkt, sizeof(pkt));
  if (err != ESP_OK && unicastPeerAdded) {
    // Awaryjny fallback na broadcast przy chwilowym błędzie kolejki/peera
    esp_now_send(broadcastMac, (const uint8_t*)&pkt, sizeof(pkt));
  }
}

void checkAndRegisterUnicastPeer() {
  static uint32_t lastRetryMs = 0;
  bool dirty = false;
  uint8_t newMac[6];

  portENTER_CRITICAL(&espNowMux);
  if (peerMacDirty) {
    memcpy(newMac, headPeerMac, 6);
    peerMacDirty = false;
    dirty = true;
  }
  portEXIT_CRITICAL(&espNowMux);

  if (!dirty) return;

  uint32_t now = millis();
  if (now - lastRetryMs < 200 && lastRetryMs != 0) {
    portENTER_CRITICAL(&espNowMux);
    peerMacDirty = true;
    portEXIT_CRITICAL(&espNowMux);
    return;
  }
  lastRetryMs = now;

  if (unicastPeerAdded && memcmp(newMac, activePeerMac, 6) != 0) {
    if (esp_now_is_peer_exist(activePeerMac)) {
      esp_now_del_peer(activePeerMac);
    }
    unicastPeerAdded = false;
  }

  if (!unicastPeerAdded) {
    if (!esp_now_is_peer_exist(newMac)) {
      esp_now_peer_info_t peerInfo = {};
      memcpy(peerInfo.peer_addr, newMac, 6);
      peerInfo.channel = ESPNOW_WIFI_CH;
      peerInfo.encrypt = false;
      if (esp_now_add_peer(&peerInfo) == ESP_OK) {
        memcpy(activePeerMac, newMac, 6);
        unicastPeerAdded = true;
      } else {
        // Ponów rejestrację przy kolejnej iteracji pętli
        portENTER_CRITICAL(&espNowMux);
        peerMacDirty = true;
        portEXIT_CRITICAL(&espNowMux);
      }
    } else {
      memcpy(activePeerMac, newMac, 6);
      unicastPeerAdded = true;
    }
  }
}

void computeCieFromSpectrum(const uint16_t* spec12, bool isContinuousWhite,
                            float* outX, float* outY, float* outCapY) {
  const float* tabX = isContinuousWhite ? kCieWhite_X : kCieRgb_X;
  const float* tabY = isContinuousWhite ? kCieWhite_Y : kCieRgb_Y;
  const float* tabZ = isContinuousWhite ? kCieWhite_Z : kCieRgb_Z;

  uint16_t peak = 0;
  for (int w = 0; w < 10; w++) {
    if (spec12[w] > peak) peak = spec12[w];
  }
  uint16_t floorVal = isContinuousWhite ? 0 : (peak / 50);

  float X = 0.0f, Y = 0.0f, Z = 0.0f;
  for (int w = 0; w < 10; w++) {
    float v = (spec12[w] > floorVal) ? (float)(spec12[w] - floorVal) : 0.0f;
    X += v * tabX[w];
    Y += v * tabY[w];
    Z += v * tabZ[w];
  }

  if (outCapY) *outCapY = max(1.0f, Y);
  float sum = X + Y + Z;
  if (sum > 0.01f) {
    *outX = X / sum;
    *outY = Y / sum;
  } else {
    *outX = 0.3127f;
    *outY = 0.3290f;
  }
}

uint16_t computeCctFromXY(float x, float y) {
  float denom = 0.1858f - y;
  if (fabsf(denom) < 1e-4f) denom = 1e-4f;
  float n   = (x - 0.3320f) / denom;
  float cct = 449.0f * n * n * n + 3525.0f * n * n + 6823.3f * n + 5520.33f;
  return (uint16_t)constrain((int)(cct + 0.5f), 1800, 15000);
}

uint16_t computeRealLuxX10(const uint16_t* spec12, bool isContinuousWhite, uint8_t gainCode) {
  float x, y, capY;
  computeCieFromSpectrum(spec12, isContinuousWhite, &x, &y, &capY);

  uint8_t gainIdx = constrain(gainCode, (uint8_t)0, (uint8_t)12);
  float gainRatio = kAs7343GainRatioRel64x[gainIdx];
  float tintMs    = (float)(AS7343_ATIME_VAL + 1) * (float)(AS7343_ASTEP_VAL + 1) * 0.00278f;

  float scaleVsFig8   = (16.9f / max(0.001f, gainRatio)) * (27.8f / max(0.5f, tintMs));
  float equivFyCounts = capY / 3.55f;
  float eeMwPerM2     = equivFyCounts * (155.0f / 3747.0f) * scaleVsFig8;
  float lux           = eeMwPerM2 * 0.52f;
  return (uint16_t)constrain((int)(lux * 10.0f + 0.5f), 1, 65000);
}

uint16_t findLinearizedSteps025(float* curve400, float targetFlux) {
  if (targetFlux <= 0.01f) return 1;
  if (targetFlux >= curve400[400]) return 400;

  for (int s = 1; s <= 400; s++) {
    if (curve400[s] >= targetFlux) {
      float prevFlux = (s == 1) ? 0.0f : curve400[s - 1];
      float span     = curve400[s] - prevFlux;
      float frac     = (span > 0.01f) ? constrain((targetFlux - prevFlux) / span, 0.0f, 1.0f) : 1.0f;
      float step025  = (float)(s - 1) + frac;
      return (uint16_t)constrain((int)(step025 + 0.5f), 1, 400);
    }
  }
  return 400;
}

void repairMissingSweepPoints() {
  for (int c = 0; c < 4; c++) {
    for (int s = 2; s <= 399; s++) {
      if (chTotalFlux[c][s] <= 0.01f && chTotalFlux[c][s - 1] > 0.01f) {
        int nextValid = s + 1;
        while (nextValid < 400 && chTotalFlux[c][nextValid] <= 0.01f) nextValid++;
        if (chTotalFlux[c][nextValid] > 0.01f) {
          float ratio = (float)(s - (s - 1)) / (float)(nextValid - (s - 1));
          chTotalFlux[c][s] = chTotalFlux[c][s - 1] +
                              ratio * (chTotalFlux[c][nextValid] - chTotalFlux[c][s - 1]);
        } else {
          chTotalFlux[c][s] = chTotalFlux[c][s - 1];
        }
      }
    }
    if (chTotalFlux[c][400] <= 0.01f) {
      chTotalFlux[c][400] = chTotalFlux[c][399];
    }

    if ((txPkt.qualityFlags & (1u << c)) && lastUnsatStep[c] >= 8) {
      uint16_t refStep = lastUnsatStep[c];
      float refFlux = chTotalFlux[c][refStep];
      if (refFlux > 0.01f) {
        for (int s = refStep + 1; s <= 400; s++) {
          chTotalFlux[c][s] = refFlux * ((float)s / (float)refStep);
        }
      }
      float scale = 400.0f / (float)refStep;
      for (int w = 0; w < 12; w++) {
        uint32_t est = (uint32_t)((float)lastUnsatSpectrum[c][w] * scale + 0.5f);
        txPkt.ledSpectrum[c][w] = (uint16_t)min((uint32_t)65000, est);
      }
    }
  }
}

void populatePayloadPowerCurves() {
  float maxArr[4] = {
    max(1.0f, chTotalFlux[0][400]),
    max(1.0f, chTotalFlux[1][400]),
    max(1.0f, chTotalFlux[2][400]),
    max(1.0f, chTotalFlux[3][400])
  };

  for (int c = 0; c < 4; c++) {
    for (int p = 0; p < 20; p++) {
      int stepEnd = (p + 1) * 20;
      float sumWindow = 0.0f;
      int   cntWindow = 0;
      for (int k = stepEnd - 4; k <= stepEnd; k++) {
        if (chTotalFlux[c][k] > 0.0f) {
          sumWindow += chTotalFlux[c][k];
          cntWindow++;
        }
      }
      float avgFlux = (cntWindow > 0) ? (sumWindow / (float)cntWindow) : chTotalFlux[c][stepEnd];
      float norm    = (avgFlux * 255.0f) / maxArr[c];
      txPkt.payload.powerCurve[c][p] = (uint8_t)constrain((int)(norm + 0.5f), 0, 255);
    }
  }
}

// Wynik końcowy skanu 4-kanałowego (R, G, B, W -> okno 3)
void computeAndSendSweepResult() {
  repairMissingSweepPoints();
  updateTxBattery();

  float maxR = max(1.0f, chTotalFlux[0][400]);
  float maxG = max(1.0f, chTotalFlux[1][400]);
  float maxB = max(1.0f, chTotalFlux[2][400]);
  float maxW = max(1.0f, chTotalFlux[3][400]);

  float commonTarget   = 0.85f * min(maxR, min(maxG, maxB));
  txPkt.calPermille[0] = findLinearizedSteps025(chTotalFlux[0], commonTarget);
  txPkt.calPermille[1] = findLinearizedSteps025(chTotalFlux[1], commonTarget);
  txPkt.calPermille[2] = findLinearizedSteps025(chTotalFlux[2], commonTarget);
  txPkt.calPermille[3] = findLinearizedSteps025(chTotalFlux[3], maxW * 0.85f);

  populatePayloadPowerCurves();

  // Ujednolicenie skali ledSpectrum[0..3] do najniższego użytego AGAIN,
  // aby wykres zbiorczy 4 LED, LumY% i Exposure mult w głowicy miały wspólną bazę
  uint8_t commonGain = chFinalGain[0];
  for (int c = 1; c < 4; c++) {
    if (chFinalGain[c] < commonGain) commonGain = chFinalGain[c];
  }
  float commonRatio = kAs7343GainRatioRel64x[commonGain];
  for (int c = 0; c < 4; c++) {
    if (chFinalGain[c] != commonGain) {
      float gScale = commonRatio / max(0.001f, kAs7343GainRatioRel64x[chFinalGain[c]]);
      for (int w = 0; w < 12; w++) {
        uint32_t scaled = (uint32_t)((float)txPkt.ledSpectrum[c][w] * gScale + 0.5f);
        txPkt.ledSpectrum[c][w] = (uint16_t)min((uint32_t)65000, scaled);
      }
    }
  }

  uint16_t whiteSpecAligned[12];
  memcpy(whiteSpecAligned, txPkt.ledSpectrum[3], sizeof(whiteSpecAligned));
  float xW, yW, capYW;
  computeCieFromSpectrum(whiteSpecAligned, true, &xW, &yW, &capYW);
  txPkt.calcCctKelvin = computeCctFromXY(xW, yW);
  txPkt.calcLuxX10    = computeRealLuxX10(whiteSpecAligned, true, commonGain);

  txPkt.magic        = PROTO_MAGIC;
  txPkt.msgType      = MSG_SPECTRAL_RESULT;
  txPkt.sweepChannel = SWEEP_CH_OFF;
  txPkt.sweepStep    = 400;
  sendPacketToHead(txPkt);
}

// Wysłanie najlepszego wyniku z kalibracji na żywo Bieli z RGB (okno 5, skala 1..1000 co 0.1%)
void sendLiveCalFinalResult() {
  updateTxBattery();
  txPkt.magic               = PROTO_MAGIC;
  txPkt.msgType             = MSG_LIVE_CAL_RESULT;
  txPkt.sweepChannel        = SWEEP_CH_RGB_WHITE;
  txPkt.sweepStep           = 999;
  txPkt.liveTargetPct       = liveTargetPctCur;
  txPkt.rgbWhitePermille[0] = bestRgb[0];
  txPkt.rgbWhitePermille[1] = bestRgb[1];
  txPkt.rgbWhitePermille[2] = bestRgb[2];

  if (!bestValid) {
    txPkt.liveCalMode     = liveCalModeCur;
    txPkt.rgbMixLuxX10    = 0;
    txPkt.rgbMixCctKelvin = 0;
    txPkt.targetX10000    = bestMeasX10000;
    txPkt.targetY10000    = bestMeasY10000;
    txPkt.liveErrX10000   = 9999;
    memset(txPkt.payload.stepSpectrum, 0, sizeof(txPkt.payload.stepSpectrum));
    txPkt.qualityFlags &= (uint8_t)~QF_SAT_RGB_WHITE;
  } else {
    txPkt.liveCalMode     = liveCalModeCur | ((liveConvStreak >= LIVE_CONV_STREAK_REQ) ? LIVECAL_FLAG_CONVERGED : 0);
    txPkt.rgbMixLuxX10    = bestLuxX10;
    txPkt.rgbMixCctKelvin = bestCctKelvin;
    txPkt.targetX10000    = bestMeasX10000;
    txPkt.targetY10000    = bestMeasY10000;
    txPkt.liveErrX10000   = bestErrX10000;
    memcpy(txPkt.payload.stepSpectrum, bestSpec12, sizeof(bestSpec12));
    if (bestWasSat) txPkt.qualityFlags |= QF_SAT_RGB_WHITE;
    else            txPkt.qualityFlags &= (uint8_t)~QF_SAT_RGB_WHITE;
  }

  sendPacketToHead(txPkt);
}

// Jeden krok pętli zamkniętej Bieli z RGB (v2.9: rozdzielczość 0.1% = 1..1000 + auto-gain AGAIN)
void processLiveWhiteCalStep(const uint16_t* cal12, bool isSat, uint16_t maxRaw, uint16_t maxNetRaw) {
  // 0. Brak światła ponad tłem (np. wyłączony zasilacz LED) -> blokada fałszywego D65
  if (!isSat && maxNetRaw < AS7343_DARK_FLOOR_RAW) {
    if (currentAgainCode < AS7343_AGAIN_LIVE_MAX && currMeasStep <= 16 && maxRaw < AS7343_LOW_SIG_THRESH) {
      setAS7343Gain(currentAgainCode + 1);
    }
    liveConvStreak = 0;
    txPkt.qualityFlags &= (uint8_t)~QF_SAT_RGB_WHITE;
    txPkt.rgbWhitePermille[0] = liveRgbCur[0];
    txPkt.rgbWhitePermille[1] = liveRgbCur[1];
    txPkt.rgbWhitePermille[2] = liveRgbCur[2];
    txPkt.rgbMixLuxX10        = 0;
    txPkt.rgbMixCctKelvin     = 0;
    txPkt.liveErrX10000       = 9999;
    txPkt.liveTargetPct       = liveTargetPctCur;
    txPkt.liveCalMode         = liveCalModeCur;
    memcpy(txPkt.payload.stepSpectrum, cal12, sizeof(txPkt.payload.stepSpectrum));
    return;
  }

  // 1. Auto-Gain AGAIN: zejdź w dół przy nasyceniu lub podbij przy słabym sygnale (np. C-41 @ 10%)
  if (isSat && currentAgainCode > AS7343_AGAIN_LIVE_MIN) {
    setAS7343Gain(currentAgainCode - 1);
    liveConvStreak = 0;
    txPkt.qualityFlags |= QF_SAT_RGB_WHITE;
    txPkt.rgbWhitePermille[0] = liveRgbCur[0];
    txPkt.rgbWhitePermille[1] = liveRgbCur[1];
    txPkt.rgbWhitePermille[2] = liveRgbCur[2];
    txPkt.liveTargetPct       = liveTargetPctCur;
    txPkt.liveCalMode         = liveCalModeCur;
    memcpy(txPkt.payload.stepSpectrum, cal12, sizeof(txPkt.payload.stepSpectrum));
    return;
  }

  if (!isSat && maxRaw < AS7343_LOW_SIG_THRESH &&
      currentAgainCode < AS7343_AGAIN_LIVE_MAX && currMeasStep <= 16) {
    setAS7343Gain(currentAgainCode + 1);
    liveConvStreak = 0;
    txPkt.qualityFlags &= (uint8_t)~QF_SAT_RGB_WHITE;
    txPkt.rgbWhitePermille[0] = liveRgbCur[0];
    txPkt.rgbWhitePermille[1] = liveRgbCur[1];
    txPkt.rgbWhitePermille[2] = liveRgbCur[2];
    txPkt.liveTargetPct       = liveTargetPctCur;
    txPkt.liveCalMode         = liveCalModeCur;
    memcpy(txPkt.payload.stepSpectrum, cal12, sizeof(txPkt.payload.stepSpectrum));
    return;
  }

  if (isSat) txPkt.qualityFlags |= QF_SAT_RGB_WHITE;
  else       txPkt.qualityFlags &= (uint8_t)~QF_SAT_RGB_WHITE;

  // 2. Wyznaczenie aktualnych parametrów optycznych
  float xMeas, yMeas, capY;
  computeCieFromSpectrum(cal12, false, &xMeas, &yMeas, &capY);
  uint16_t cctNow = computeCctFromXY(xMeas, yMeas);
  uint16_t luxNow = computeRealLuxX10(cal12, false, currentAgainCode);

  float targetAvgSteps = (float)liveTargetPctCur * 10.0f; // v2.9: 10..100% -> 100..1000 kroków co 0.1%
  bool  isFinePhase    = (currMeasStep > 16);
  bool  isBalMode      = ((liveCalModeCur & 0x01) == LIVECAL_MODE_BAL_RGB);

  float errMetric = 0.0f;
  float relR = 0.0f, relG = 0.0f, relB = 0.0f;
  float tolConv = 0.0018f;

  if (!isBalMode) {
    float errX = liveTargetXCur - xMeas;
    float errY = liveTargetYCur - yMeas;
    errMetric  = hypotf(errX, errY);
    // Przy kroku 0.1% możemy bezpiecznie zacieśnić próg zbieżności
    tolConv    = (liveTargetPctCur <= 20) ? 0.0025f : 0.0018f;

    float kMul = isFinePhase ? 0.55f : 1.00f;
    relR = (2.00f * errX - 0.50f * errY) * kMul;
    relG = (-0.35f * errX + 1.80f * errY) * kMul;
    relB = (-1.40f * errX - 2.00f * errY) * kMul;
  } else {
    // Całkowanie trapezowe pasm B (F1..F3), G (F4..F5, bez szerokiego FY), R (FXL..F7)
    // Wagi dLambda [nm] wyrównują odstępy filtrów AS7343L i eliminują przesłuch czerwieni przez FY
    float sumB = max(1.0f, 20.0f * (float)cal12[0] + 22.5f * (float)cal12[1] +
                           25.0f * (float)cal12[2] + 32.5f * (float)cal12[3]);
    float sumG = max(1.0f, 37.5f * (float)cal12[4] + 42.5f * (float)cal12[5]);
    float sumR = max(1.0f, 45.0f * (float)cal12[7] + 45.0f * (float)cal12[8] +
                           52.5f * (float)cal12[9]);
    float avgB = (sumR + sumG + sumB) / 3.0f;

    float eR = (avgB - sumR) / avgB;
    float eG = (avgB - sumG) / avgB;
    float eB = (avgB - sumB) / avgB;
    errMetric = max(fabsf(eR), max(fabsf(eG), fabsf(eB)));
    tolConv   = (liveTargetPctCur <= 20) ? 0.015f : 0.010f;

    float kMul = isFinePhase ? 0.45f : 0.75f;
    relR = eR * kMul;
    relG = eG * kMul;
    relB = eB * kMul;
  }

  uint16_t measX10k = (uint16_t)constrain((int)roundf(xMeas * 10000.0f), 0, 9999);
  uint16_t measY10k = (uint16_t)constrain((int)roundf(yMeas * 10000.0f), 0, 9999);
  uint16_t err10k   = (uint16_t)constrain((int)roundf(errMetric * 10000.0f), 0, 9999);

  // 3. Zapamiętywanie najlepszego trafienia (preferując pomiary bez nasycenia ADC)
  bool canReplaceBest = false;
  if (!bestValid) {
    canReplaceBest = true;
  } else if (bestWasSat && !isSat) {
    canReplaceBest = true;
  } else if (bestWasSat == isSat && errMetric < bestErrMetric) {
    canReplaceBest = true;
  }

  if (canReplaceBest) {
    bestValid      = true;
    bestWasSat     = isSat;
    bestErrMetric  = errMetric;
    bestRgb[0]     = liveRgbCur[0];
    bestRgb[1]     = liveRgbCur[1];
    bestRgb[2]     = liveRgbCur[2];
    bestMeasX10000 = measX10k;
    bestMeasY10000 = measY10k;
    bestLuxX10     = luxNow;
    bestCctKelvin  = cctNow;
    bestErrX10000  = err10k;
    memcpy(bestSpec12, cal12, sizeof(bestSpec12));
  }

  if (currMeasStep >= 22 && errMetric <= tolConv && !isSat) {
    if (liveConvStreak < 10) liveConvStreak++;
  } else {
    liveConvStreak = 0;
  }

  // 4. Wyznaczenie następnych nastaw (R, G, B) w krokach 0.1% (1..1000)
  int32_t rS = (int32_t)liveRgbCur[0];
  int32_t gS = (int32_t)liveRgbCur[1];
  int32_t bS = (int32_t)liveRgbCur[2];

  if (errMetric > (tolConv * 0.50f)) {
    int32_t maxDelta = isFinePhase ? max((int32_t)4,  (int32_t)(targetAvgSteps / 25.0f))
                                   : max((int32_t)15, (int32_t)(targetAvgSteps / 5.0f));

    int32_t dR = (int32_t)constrain((int)roundf((float)rS * relR), -maxDelta, maxDelta);
    int32_t dG = (int32_t)constrain((int)roundf((float)gS * relG), -maxDelta, maxDelta);
    int32_t dB = (int32_t)constrain((int)roundf((float)bS * relB), -maxDelta, maxDelta);

    if (dR == 0 && dG == 0 && dB == 0 && errMetric > tolConv) {
      bool canR = !((rS >= 1000 && relR > 0.0f) || (rS <= 1 && relR < 0.0f));
      bool canG = !((gS >= 1000 && relG > 0.0f) || (gS <= 1 && relG < 0.0f));
      bool canB = !((bS >= 1000 && relB > 0.0f) || (bS <= 1 && relB < 0.0f));
      float aR = canR ? fabsf(relR) : -1.0f;
      float aG = canG ? fabsf(relG) : -1.0f;
      float aB = canB ? fabsf(relB) : -1.0f;
      if (aR > 0.0f && aR >= aG && aR >= aB)      dR = (relR >= 0.0f) ? 1 : -1;
      else if (aG > 0.0f && aG >= aR && aG >= aB) dG = (relG >= 0.0f) ? 1 : -1;
      else if (aB > 0.0f)                         dB = (relB >= 0.0f) ? 1 : -1;
    }

    rS = constrain(rS + dR, (int32_t)1, (int32_t)1000);
    gS = constrain(gS + dG, (int32_t)1, (int32_t)1000);
    bS = constrain(bS + dB, (int32_t)1, (int32_t)1000);
  }

  // Kotwiczenie średniej (R+G+B)/3 do wybranej mocy docelowej (10%..100% -> 100..1000)
  float avgNow = (float)(rS + gS + bS) / 3.0f;
  float maxNow = (float)max(rS, max(gS, bS));
  bool  needAnchor = (!isFinePhase) || (fabsf(avgNow - targetAvgSteps) > max(10.0f, targetAvgSteps * 0.08f));

  if (needAnchor && avgNow > 1.0f) {
    float desiredRatio = targetAvgSteps / avgNow;
    if (desiredRatio > 1.0f && maxNow >= 995.0f) {
      desiredRatio = 1.0f;
    }
    if (fabsf(desiredRatio - 1.0f) > 0.03f) {
      float blend = isFinePhase ? 0.25f : 0.45f;
      float scale = 1.0f + blend * (desiredRatio - 1.0f);
      if (maxNow * scale > 1000.0f) scale = 1000.0f / maxNow;
      rS = constrain((int32_t)roundf((float)rS * scale), (int32_t)1, (int32_t)1000);
      gS = constrain((int32_t)roundf((float)gS * scale), (int32_t)1, (int32_t)1000);
      bS = constrain((int32_t)roundf((float)bS * scale), (int32_t)1, (int32_t)1000);
    }
  }

  liveRgbCur[0] = (uint16_t)rS;
  liveRgbCur[1] = (uint16_t)gS;
  liveRgbCur[2] = (uint16_t)bS;

  txPkt.rgbWhitePermille[0] = liveRgbCur[0];
  txPkt.rgbWhitePermille[1] = liveRgbCur[1];
  txPkt.rgbWhitePermille[2] = liveRgbCur[2];
  txPkt.rgbMixLuxX10        = luxNow;
  txPkt.rgbMixCctKelvin     = cctNow;
  txPkt.targetX10000        = measX10k;
  txPkt.targetY10000        = measY10k;
  txPkt.liveErrX10000       = err10k;
  txPkt.liveTargetPct       = liveTargetPctCur;
  txPkt.liveCalMode         = liveCalModeCur | ((liveConvStreak >= LIVE_CONV_STREAK_REQ) ? LIVECAL_FLAG_CONVERGED : 0);
  memcpy(txPkt.payload.stepSpectrum, cal12, sizeof(txPkt.payload.stepSpectrum));
}

void updateProbeMeasurementTask(uint32_t now) {
  bool     abortReq    = false;
  bool     stepReq     = false;
  bool     liveReq     = false;
  uint8_t  reqCh       = SWEEP_CH_OFF;
  uint16_t reqStep     = 0;
  uint8_t  reqLMode    = LIVECAL_MODE_CIE_XY;
  uint8_t  reqLPct     = 50;
  uint16_t reqLX       = 3127;
  uint16_t reqLY       = 3290;
  uint16_t reqLInit[3] = {500, 500, 500};

  portENTER_CRITICAL(&espNowMux);
  if (rxAbortSweepFlag) {
    rxAbortSweepFlag = false;
    rxStepReqFlag    = false;
    rxLiveReqFlag    = false;
    abortReq         = true;
  } else if (rxLiveReqFlag) {
    rxLiveReqFlag = false;
    reqStep       = rxLiveStep;
    reqLMode      = rxLiveMode;
    reqLPct       = rxLiveTargetPct;
    reqLX         = rxLiveTargetX;
    reqLY         = rxLiveTargetY;
    memcpy(reqLInit, rxLiveInitRgb, sizeof(reqLInit));
    liveReq       = true;
  } else if (rxStepReqFlag) {
    rxStepReqFlag = false;
    reqCh         = rxReqChannel;
    reqStep       = rxReqStep;
    stepReq       = true;
  }
  portEXIT_CRITICAL(&espNowMux);

  if (abortReq) {
    sweepInProgressOnProbe = false;
    pMeasState             = PMEAS_IDLE;
    lastSweepCh            = SWEEP_CH_OFF;
    asWriteReg(0x80, 0x01);
    return;
  }

  if (sweepInProgressOnProbe && (now - lastSweepActivityMs > SWEEP_ACTIVITY_TIMEOUT_MS)) {
    sweepInProgressOnProbe = false;
  }

  // --- ŻĄDANIE Z OKNA 5: KALIBRACJA NA ŻYWO BIELI Z RGB (co 0.1% = 1..1000) ---
  if (liveReq) {
    lastSweepActivityMs    = now;
    sweepInProgressOnProbe = true;

    // Retransmisja tego samego kroku w trakcie trwającego pomiaru nie przerywa integracji ADC
    if (pMeasState != PMEAS_IDLE && currMeasIsLive && reqStep == currMeasStep && reqStep != 999) {
      liveReq = false;
    }
  }

  if (liveReq) {
    currMeasIsLive         = true;
    currMeasCh             = SWEEP_CH_RGB_WHITE;
    currMeasStep           = reqStep;

    if (currMeasStep == 999) {
      pMeasState             = PMEAS_IDLE;
      sweepInProgressOnProbe = false;
      sendLiveCalFinalResult();
      if (!liveResultSent) {
        liveResultSent = true;
        startHaptic(HAP_MEASURE_DONE);
        startLedAnim(ANIM_MEASURE_DONE);
      }
      return;
    }

    if (currMeasStep == 0) {
      liveCalModeCur   = reqLMode & 0x01;
      liveTargetPctCur = constrain(reqLPct, (uint8_t)10, (uint8_t)100);
      liveTargetXCur   = (float)reqLX / 10000.0f;
      liveTargetYCur   = (float)reqLY / 10000.0f;

      uint16_t defSt = (uint16_t)liveTargetPctCur * 10;
      for (int i = 0; i < 3; i++) {
        liveRgbCur[i] = (reqLInit[i] >= 1 && reqLInit[i] <= 1000) ? reqLInit[i] : defSt;
        bestRgb[i]    = liveRgbCur[i];
      }

      bestValid      = false;
      bestWasSat     = true;
      bestErrMetric  = 999.0f;
      bestErrX10000  = 9999;
      bestLuxX10     = 0;
      bestCctKelvin  = 0;
      bestMeasX10000 = reqLX;
      bestMeasY10000 = reqLY;
      liveConvStreak = 0;
      liveResultSent = false;
      memset(bestSpec12, 0, sizeof(bestSpec12));

      txPkt.rgbMixLuxX10    = 0;
      txPkt.rgbMixCctKelvin = 0;
      txPkt.targetX10000    = reqLX;
      txPkt.targetY10000    = reqLY;
      txPkt.liveErrX10000   = 9999;

      sensorOk           = initAS7343L();
      txPkt.qualityFlags = sensorOk ? 0 : QF_SENSOR_FAULT;
      pMeasTimer         = millis();
    } else {
      for (int i = 0; i < 3; i++) {
        if (reqLInit[i] >= 1 && reqLInit[i] <= 1000) liveRgbCur[i] = reqLInit[i];
      }
      pMeasTimer = now;
    }

    pMeasState = PMEAS_THERMAL_SOAK;
  }
  // --- ŻĄDANIE Z OKNA 3: KLASYCZNY SKAN 4-KANAŁOWY R, G, B, W (co 0.25% = 1..400) ---
  else if (stepReq) {
    lastSweepActivityMs    = now;
    sweepInProgressOnProbe = true;

    // Retransmisja tego samego kroku w trakcie integracji ADC nie resetuje pomiaru
    if (pMeasState != PMEAS_IDLE && !currMeasIsLive &&
        reqCh == currMeasCh && reqStep == currMeasStep &&
        !(reqCh == SWEEP_CH_OFF && reqStep == 400)) {
      stepReq = false;
    }
  }

  if (stepReq) {
    currMeasIsLive         = false;
    currMeasCh             = reqCh;
    currMeasStep           = reqStep;

    if (currMeasCh == SWEEP_CH_OFF && currMeasStep == 0) {
      memset(chTotalFlux, 0, sizeof(chTotalFlux));
      memset(txPkt.ledSpectrum, 0, sizeof(txPkt.ledSpectrum));
      memset(lastUnsatSpectrum, 0, sizeof(lastUnsatSpectrum));
      for (int i = 0; i < 4; i++) {
        lastUnsatStep[i] = 0;
        chFinalGain[i]   = AS7343_AGAIN_DEFAULT;
      }
      lastSweepCh        = SWEEP_CH_OFF;
      finalResultCached  = false;
      sensorOk           = initAS7343L();
      txPkt.qualityFlags = sensorOk ? 0 : QF_SENSOR_FAULT;
      pMeasTimer         = millis();
    } else if (currMeasCh < 4 && currMeasCh != lastSweepCh) {
      lastSweepCh = currMeasCh;
      if (currentAgainCode != AS7343_AGAIN_DEFAULT) {
        setAS7343Gain(AS7343_AGAIN_DEFAULT);
      }
      pMeasTimer = millis();
    } else {
      pMeasTimer = now;
    }

    if (currMeasCh == SWEEP_CH_OFF && currMeasStep == 400) {
      pMeasState             = PMEAS_IDLE;
      sweepInProgressOnProbe = false;
      if (!finalResultCached) {
        computeAndSendSweepResult();
        finalResultCached = true;
        startHaptic(HAP_MEASURE_DONE);
        startLedAnim(ANIM_MEASURE_DONE);
      } else {
        populatePayloadPowerCurves();
        txPkt.magic        = PROTO_MAGIC;
        txPkt.msgType      = MSG_SPECTRAL_RESULT;
        txPkt.sweepChannel = SWEEP_CH_OFF;
        txPkt.sweepStep    = 400;
        sendPacketToHead(txPkt);
      }
      return;
    }

    pMeasState = PMEAS_THERMAL_SOAK;
  }

  uint32_t nowLoop = millis();
  // Opcja B: 25 ms stabilizacji w oknie 175 ms -> wyzwolenie AS7343L (120.1 ms)
  if (pMeasState == PMEAS_THERMAL_SOAK && (nowLoop - pMeasTimer >= PMEAS_SOAK_MS)) {
    if (!triggerAS7343Start()) {
      txPkt.qualityFlags |= QF_SENSOR_FAULT;
    }
    pMeasState      = PMEAS_WAIT_ADC;
    pMeasTimer      = nowLoop;
    pMeasLastPollMs = nowLoop;
  } else if (pMeasState == PMEAS_WAIT_ADC) {
    uint32_t adcElapsed = nowLoop - pMeasTimer;
    bool     adcTimeout = (adcElapsed >= PMEAS_ADC_TIMEOUT_MS);
    bool     adcReady   = false;
    if (!adcTimeout && adcElapsed >= PMEAS_ADC_POLL_START_MS &&
        (nowLoop - pMeasLastPollMs >= PMEAS_ADC_POLL_STEP_MS)) {
      pMeasLastPollMs = nowLoop;
      adcReady = isAS7343DataReady();
    }
    if (adcReady || adcTimeout) {
      uint16_t raw12[12] = {0};
      uint16_t cal12[12] = {0};
      bool     isSat     = false;
      uint16_t maxRaw    = 0;
      uint16_t maxNetRaw = 0;
      bool     readOk    = fetchAS7343Spectrum12(raw12, cal12, &isSat, &maxRaw, &maxNetRaw);

      if (!readOk) {
        txPkt.qualityFlags |= QF_SENSOR_FAULT;
      } else if (currMeasStep == 0) {
        for (int w = 0; w < 12; w++) darkRawSpectrum[w] = raw12[w];
        if (currMeasIsLive) {
          txPkt.rgbWhitePermille[0] = liveRgbCur[0];
          txPkt.rgbWhitePermille[1] = liveRgbCur[1];
          txPkt.rgbWhitePermille[2] = liveRgbCur[2];
          txPkt.liveCalMode         = liveCalModeCur;
          txPkt.liveTargetPct       = liveTargetPctCur;
          txPkt.liveErrX10000       = 9999;
        }
      } else if (currMeasIsLive) {
        processLiveWhiteCalStep(cal12, isSat, maxRaw, maxNetRaw);
      } else if (currMeasCh < 4 && currMeasStep >= 1 && currMeasStep <= 400) {
        uint8_t measGain = currentAgainCode;
        float   gainNorm = kAs7343GainRatioRel64x[AS7343_AGAIN_DEFAULT] /
                           max(0.001f, kAs7343GainRatioRel64x[measGain]);

        float sumFlux = 0.0f;
        for (int w = 0; w < 12; w++) {
          txPkt.payload.stepSpectrum[w] = cal12[w];
          sumFlux += (float)cal12[w];
        }

        if (isSat) {
          txPkt.qualityFlags |= (uint8_t)(1u << currMeasCh);
          // Punkt nasycony zerujemy, aby repairMissingSweepPoints() go zinterpolował lub ekstrapolował
          chTotalFlux[currMeasCh][currMeasStep] = 0.0f;
          if (currMeasStep <= 8 && lastUnsatStep[currMeasCh] == 0) {
            for (int w = 0; w < 12; w++) txPkt.ledSpectrum[currMeasCh][w] = cal12[w];
            chFinalGain[currMeasCh] = measGain;
          }
        } else {
          // Czysty odczyt po obniżeniu AGAIN zdejmuje flagę chwilowego nasycenia
          txPkt.qualityFlags &= (uint8_t)~(1u << currMeasCh);
          for (int w = 0; w < 12; w++) {
            lastUnsatSpectrum[currMeasCh][w] = cal12[w];
            txPkt.ledSpectrum[currMeasCh][w] = cal12[w];
          }
          lastUnsatStep[currMeasCh]             = currMeasStep;
          chFinalGain[currMeasCh]               = measGain;
          chTotalFlux[currMeasCh][currMeasStep] = sumFlux * gainNorm;
        }

        // Proaktywne lub awaryjne zejście AGAIN (SP_MAN_AZ zakończy się przed kolejnym krokiem)
        if ((isSat || maxRaw >= AS7343_SWEEP_GAIN_DROP) &&
            currentAgainCode > AS7343_AGAIN_LIVE_MIN) {
          setAS7343Gain(currentAgainCode - 1);
        }
      }

      txPkt.magic        = PROTO_MAGIC;
      txPkt.msgType      = MSG_HEAD_STEP_ACK;
      txPkt.sweepChannel = currMeasCh;
      txPkt.sweepStep    = currMeasStep;
      sendPacketToHead(txPkt);

      pMeasState = PMEAS_IDLE;
    }
  }
}

// ============================================================================
// 5. CALLBACK ESP-NOW (SPINLOCK espNowMux MIĘDZY CORE 0 A CORE 1)
// ============================================================================
#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
void onEspNowRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
  const uint8_t* srcMac = info->src_addr;
#else
void onEspNowRecv(const uint8_t* srcMac, const uint8_t* data, int len) {
#endif
  if (len != sizeof(SpectralPacket)) return;
  const SpectralPacket* rx = (const SpectralPacket*)data;
  if (rx->magic != PROTO_MAGIC) return;

  bool isFromHead = (rx->msgType == MSG_HEAD_SET_STEP ||
                     rx->msgType == MSG_HEAD_LIVE_CAL ||
                     rx->msgType == MSG_CMD_START_SWEEP ||
                     rx->msgType == MSG_CMD_ABORT_SWEEP);
  if (!isFromHead) return;

  portENTER_CRITICAL(&espNowMux);
  if (srcMac != NULL && memcmp(srcMac, headPeerMac, 6) != 0) {
    memcpy(headPeerMac, srcMac, 6);
    peerMacDirty = true;
  }

  if (rx->msgType == MSG_HEAD_SET_STEP) {
    rxReqChannel  = rx->sweepChannel;
    rxReqStep     = rx->sweepStep;
    rxStepReqFlag = true;
  } else if (rx->msgType == MSG_HEAD_LIVE_CAL) {
    rxLiveStep      = rx->sweepStep;
    rxLiveMode      = rx->liveCalMode;
    rxLiveTargetPct = rx->liveTargetPct;
    rxLiveTargetX   = rx->targetX10000;
    rxLiveTargetY   = rx->targetY10000;
    memcpy(rxLiveInitRgb, rx->rgbWhitePermille, sizeof(rxLiveInitRgb));
    rxLiveReqFlag   = true;
  } else if (rx->msgType == MSG_CMD_START_SWEEP) {
    rxStartSweepFlag = true;
  } else if (rx->msgType == MSG_CMD_ABORT_SWEEP) {
    rxAbortSweepFlag = true;
  }
  portEXIT_CRITICAL(&espNowMux);
}

void initEspNow() {
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.disconnect(false, true);
  WiFi.setSleep(false);
  esp_wifi_set_ps(WIFI_PS_NONE);
  esp_wifi_set_channel(ESPNOW_WIFI_CH, WIFI_SECOND_CHAN_NONE);
  if (esp_now_init() == ESP_OK) {
    esp_now_register_recv_cb(onEspNowRecv);
    esp_now_peer_info_t peerInfo = {};
    memcpy(peerInfo.peer_addr, broadcastMac, 6);
    peerInfo.channel = ESPNOW_WIFI_CH;
    peerInfo.encrypt = false;
    esp_now_add_peer(&peerInfo);
  }
}

// ============================================================================
// 6. SETUP I LOOP SONDY
// ============================================================================
void setup() {
  pinMode(PIN_LDO_HOLD, OUTPUT);
  digitalWrite(PIN_LDO_HOLD, HIGH);
  bootTimestamp = millis();
  stageTimer    = bootTimestamp;

  initHapticDriver();

  pinMode(PIN_PCA_EN,   OUTPUT); digitalWrite(PIN_PCA_EN,  LOW);
  pinMode(PIN_LDO_1V8,  OUTPUT); digitalWrite(PIN_LDO_1V8, HIGH);
  pinMode(PIN_BTN_IN,   INPUT_PULLUP);
  pinMode(PIN_BQ_GPOUT, INPUT_PULLUP);

  Serial.begin(115200);
  Serial.println(F("========================================"));
  Serial.println(F(DEVICE_NAME));
  Serial.println(F("Firmware v" FW_VERSION " | (C) 2026 Szymon Sobon (GPLv3)"));
  Serial.println(F("Source: " REPO_URL));
  Serial.println(F("========================================"));
}

void loop() {
  uint32_t now = millis();

  if (bootStage == BOOT_STAGE_1V8) {
    if (now - stageTimer >= 12) {
      digitalWrite(PIN_PCA_EN, HIGH);
      stageTimer = now;
      bootStage  = BOOT_STAGE_PCA;
    }
    return;
  } else if (bootStage == BOOT_STAGE_PCA) {
    if (now - stageTimer >= 12) {
      strip.begin();
      forceLedsOffImmediate();
      Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, 400000);
      sensorOk = initAS7343L();
      if (!sensorOk) txPkt.qualityFlags |= QF_SENSOR_FAULT;
      initEspNow();

      startHaptic(HAP_STARTUP);
      startLedAnim(ANIM_STARTUP);

      updateTxBattery();
      SpectralPacket hello = {0};
      hello.magic         = PROTO_MAGIC;
      hello.msgType       = MSG_PROBE_HELLO;
      hello.battSocPct    = txPkt.battSocPct;
      hello.battVoltageMv = txPkt.battVoltageMv;
      hello.qualityFlags  = txPkt.qualityFlags;
      sendPacketToHead(hello);

      bootStage = BOOT_STAGE_RUNNING;
    }
    return;
  }

  checkAndRegisterUnicastPeer();
  updateHapticTask(now);
  updateLedAnimTask(now);
  updateProbeMeasurementTask(now);

  bool startSweepTrig = false;
  portENTER_CRITICAL(&espNowMux);
  if (rxStartSweepFlag) {
    rxStartSweepFlag = false;
    startSweepTrig   = true;
  }
  portEXIT_CRITICAL(&espNowMux);

  if (startSweepTrig) {
    sweepInProgressOnProbe = true;
    lastSweepActivityMs    = now;
  }

  static uint32_t lastHeartbeat = 0;
  if (!sweepInProgressOnProbe && pMeasState == PMEAS_IDLE && !shutdownTrig && (now - lastHeartbeat >= PROBE_HEARTBEAT_MS)) {
    lastHeartbeat = now;
    if (!sensorOk) sensorOk = initAS7343L();
    if (sensorOk) txPkt.qualityFlags &= (uint8_t)~QF_SENSOR_FAULT;
    else          txPkt.qualityFlags |= QF_SENSOR_FAULT;
    updateTxBattery();
    SpectralPacket hello = {0};
    hello.magic         = PROTO_MAGIC;
    hello.msgType       = MSG_PROBE_HELLO;
    hello.battSocPct    = txPkt.battSocPct;
    hello.battVoltageMv = txPkt.battVoltageMv;
    hello.qualityFlags  = txPkt.qualityFlags;
    sendPacketToHead(hello);
  }

  bool isBtnLow = (digitalRead(PIN_BTN_IN) == LOW);

  if (!btnArmed) {
    if ((now - bootTimestamp >= 3000) && !isBtnLow) {
      btnArmed   = true;
      lastBtnLow = false;
    }
    return;
  }

  if (isBtnLow && !lastBtnLow) {
    btnPressStart = now;
  }

  // Przytrzymanie >= 3 s: bezpieczne wyłączenie zasilania (lokalny pakiet cmd)
  if (isBtnLow && !shutdownTrig && (now - btnPressStart >= 3000)) {
    shutdownTrig           = true;
    sweepInProgressOnProbe = false;
    pMeasState             = PMEAS_IDLE;
    asWriteReg(0x80, 0x01);

    SpectralPacket cmd = {0};
    cmd.magic        = PROTO_MAGIC;
    cmd.msgType      = MSG_CMD_ABORT_SWEEP;
    cmd.sweepChannel = SWEEP_CH_OFF;
    cmd.sweepStep    = 0;
    sendPacketToHead(cmd);

    startHaptic(HAP_SHUTDOWN);
    startLedAnim(ANIM_SHUTDOWN);
  }

  // Krótkie kliknięcie: przełącznik START / STOP przez lokalny bufor cmd
  if (!isBtnLow && lastBtnLow && !shutdownTrig) {
    uint32_t pressDur = now - btnPressStart;
    if (pressDur >= 40 && pressDur < 3000) {
      SpectralPacket cmd = {0};
      cmd.magic = PROTO_MAGIC;
      if (sweepInProgressOnProbe || pMeasState != PMEAS_IDLE) {
        sweepInProgressOnProbe = false;
        pMeasState             = PMEAS_IDLE;
        asWriteReg(0x80, 0x01);
        cmd.msgType            = MSG_CMD_ABORT_SWEEP;
        cmd.sweepChannel       = SWEEP_CH_OFF;
        cmd.sweepStep          = 0;
      } else {
        sweepInProgressOnProbe = true;
        lastSweepActivityMs    = now;
        cmd.msgType            = MSG_CMD_START_SWEEP;
      }
      startHaptic(HAP_CLICK_OK);
      sendPacketToHead(cmd);
    }
  }

  lastBtnLow = isBtnLow;
}
