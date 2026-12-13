/*
 * Spectrilux V26-0526 — Head Firmware
 * Copyright (C) 2026 Szymon Soboń — Bobsonic Lab / Bobsonic Photo-Lab
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Additional terms pursuant to GNU GPLv3 Section 7(b), 7(c), and 7(e):
 * - (7b) Preserve reasonable author attribution notices in source code,
 *        splash screen, and device Home/UI header (see head/NOTICE).
 * - (7c) Clearly mark modified versions so they are not misrepresented as
 *        official Bobsonic Lab / Bobsonic Photo-Lab releases.
 * - (7e) No rights are granted to use the "Bobsonic Lab", "Bobsonic Photo-Lab",
 *        or "Spectrilux V26-0526" trade names or copyrighted logos in
 *        commercially distributed forks (see BRAND_AND_COPYRIGHT.md).
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See ../../../LICENSE-GPLv3.txt for details.
 *
 * Build environment (Arduino IDE / PlatformIO):
 * - Target MCU: ESP32-S3-WROOM-1U-N16R2 ("ESP32S3 Dev Module")
 * - Core:       arduino-esp32 2.x or 3.x (LGPL-2.1) / ESP-IDF (Apache 2.0)
 * - Libraries:  Adafruit_GFX (BSD), Adafruit_ST7789 (MIT), AnimatedGIF (Apache-2.0)
 * - Flash/RAM:  16MB Flash, 2MB QSPI PSRAM
 * - Branding:   bobsonic_logo.h / Bobsonic_p_l_s_logo.gif are Copyright All Rights
 *               Reserved and excluded from GPLv3 (see assets/branding/ and BRAND_AND_COPYRIGHT.md).
 * - Repository: https://github.com/BOBSONIC-LAB/Spectrilux/tree/main/head
 */

#include <Arduino.h>
#include <SPI.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <Preferences.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <AnimatedGIF.h>
#include <LittleFS.h>
#include <esp_timer.h>
#include "driver/gpio.h"
#include "esp_efuse.h"
#include "esp_efuse_table.h"

// ============================================================================
// DEVICE IDENTIFICATION & COPYRIGHT NOTICE (GPLv3 SECTION 7b / 7e)
// ============================================================================
// 1 = Official release or personal DIY build (plays animated Bobsonic GIF logo
//     and displays official Spectrilux V26-0526 branding)
// 0 = Commercial fork (disables copyrighted GIF logo and official project names per
//     BRAND_AND_COPYRIGHT.md, keeping required GPLv3 Section 7b text attribution)
#define OFFICIAL_BOBSONIC_BUILD 1

#define FW_VERSION              "2.9-rc1"
#define REPO_URL                "https://github.com/BOBSONIC-LAB/Spectrilux/tree/main/head"

#if OFFICIAL_BOBSONIC_BUILD
  #define DEVICE_NAME           "Spectrilux V26-0526"
  #define SPLASH_TITLE_UI       "SPECTRILUX V26-0526"
  #define HOME_TITLE_UI         "Spectrilux v2.9"
  #define AUTHOR_NOTICE_UI      "(c) 2026 Szymon Sobon / Bobsonic Lab"
#else
  #define DEVICE_NAME           "Open LED Head (based on Spectrilux V26-0526)"
  #define SPLASH_TITLE_UI       "OPEN LED HEAD FORK"
  #define HOME_TITLE_UI         "LED Head v2.9"
  #define AUTHOR_NOTICE_UI      "Orig: (c) 2026 Szymon Sobon (GPLv3)"
#endif

// Auto-detect optional PROGMEM logo header if present in the sketch folder.
// Note: bobsonic_logo.h / Bobsonic_p_l_s_logo.gif are Copyright All Rights Reserved
// and excluded from GNU GPLv3 (see BRAND_AND_COPYRIGHT.md).
#if OFFICIAL_BOBSONIC_BUILD && __has_include("bobsonic_logo.h")
  #include "bobsonic_logo.h"
  #define HAS_PROGMEM_LOGO 1
#else
  #define HAS_PROGMEM_LOGO 0
#endif

// ============================================================================
// UI LANGUAGE SELECTION (PL / EN — SAVED IN NVS, TOGGLED IN WINDOW 4)
// ============================================================================
// 1 = English default (recommended for international release), 0 = Polish default
#define DEFAULT_UI_LANG_EN      1
bool uiLangEn = (DEFAULT_UI_LANG_EN != 0);

// ============================================================================
// OPCJE WYŚWIETLACZA, CZASÓW (OPCJA B: 175 ms) I FLAG JAKOŚCI POMIARU (v2.9)
// ============================================================================
#define USE_SOFTWARE_SPI       0
#define TFT_SPI_MODE           SPI_MODE0
#define TEXT_SPLASH_MS         3000  // Czas wyświetlania ekranu z wersją i licencją (ms)
#define VISIBLE_ROWS           8
#define COL_LABEL_X            18
#define COL_VALUE_X            164
#define ESPNOW_WIFI_CH         1
#define PROTO_MAGIC            0xAA  // v2.9: punkty bieli w skali 1..1000 (co 0.1%)

// Opcja B: 175 ms * 400 kroków (co 0.25%) = 70.0 s na kanał pojedynczy (R, G, B, W)
#define SWEEP_STEP_MS          175
// Krok 0 (tło) z zapasem na initAS7343L() + 18 ms SP_MAN_AZ w sondzie
#define SWEEP_DARK_STEP_MS     220
// 5-sekundowa przerwa między kanałami R -> G -> B -> W
#define SWEEP_COOL_MS          5000
// Maks. 110 kroków * 175 ms = ~19.2 s na kalibrację pojedynczego progu Bieli z RGB (co 0.1%)
#define LIVE_CAL_MAX_STEPS     110
// Maks. liczba kolejnych kroków bez ACK przed przerwaniem komunikatem BRAK SONDY!
#define LIVE_CAL_MAX_NO_ACK    8
#define SWEEP_MAX_NO_ACK       10
#define PROBE_CONN_TIMEOUT_MS  10000

// Flagi jakości pomiaru (identyczne w głowicy i sondzie v2.9)
#define QF_SAT_RED             0x01
#define QF_SAT_GREEN           0x02
#define QF_SAT_BLUE            0x04
#define QF_SAT_WHITE           0x08
#define QF_SAT_ANY             0x0F
#define QF_SENSOR_FAULT        0x10
#define QF_SAT_RGB_WHITE       0x20

// Bity pola liveCalMode (identyczne w sondzie v2.9)
#define LIVECAL_MODE_CIE_XY    0x00
#define LIVECAL_MODE_BAL_RGB   0x01
#define LIVECAL_FLAG_CONVERGED 0x80

// Profile bieli z RGB (9 profili × 10 progów mocy 10..100%)
#define WHITE_PROF_COUNT       9
#define WHITE_TIER_COUNT       10

// Parametry bezpieczeństwa sprzętowego
#define TMC_MAX_STEP_HZ        6000
#define NVS_SAVE_DELAY_MS      1500
#define THERMAL_TRIP_MS        250
#define THERMAL_CLEAR_MS       1000

// ============================================================================
// DEFINICJE PINÓW SKANERO-POWIĘKSZALNIKA (GPIO19/20 nienaruszone dla USB!)
// ============================================================================
#define PIN_LED_WHITE   2
#define PIN_LED_RED     41
#define PIN_LED_BLUE    40
#define PIN_LED_GREEN   39

#define PIN_TFT_CS      10
#define PIN_TFT_MOSI    11
#define PIN_TFT_SCK     12
#define PIN_TFT_DC      13
#define PIN_TFT_RES     14

#define PIN_ENC_A       35
#define PIN_ENC_B       36
#define PIN_ENC_SW1     38
#define PIN_SW2         37

#define PIN_TMC_DIR     4
#define PIN_TMC_STEP    5
#define PIN_TMC_INDEX   6
#define PIN_TMC_DIAG    7
#define PIN_TMC_ENN     15
#define PIN_TMC_TX      17
#define PIN_TMC_RX      18

#define PIN_DRV1        9
#define PIN_DRV2        21

#define PIN_AUX_IO1     1
#define PIN_AUX_IO8     8

#define PIN_TEMP_S      16  // TMP302ADRLR (Open-Drain: LOW = alarm przegrzania)
#define PIN_SHUTTER     42

// ============================================================================
// DEFINICJE TYPÓW (ENUM / STRUCT) — PROTOKÓŁ 0xAA (215 BAJTÓW, ZGODNY Z SONDĄ v2.9)
// ============================================================================
enum EspNowMsgType : uint8_t {
  MSG_PROBE_HELLO     = 1,
  MSG_HEAD_SET_STEP   = 2,
  MSG_HEAD_STEP_ACK   = 3,
  MSG_SPECTRAL_RESULT = 4,
  MSG_CMD_START_SWEEP = 5,
  MSG_CMD_ABORT_SWEEP = 6,
  MSG_HEAD_LIVE_CAL   = 7,
  MSG_LIVE_CAL_RESULT = 8
};

enum SweepChannelOrder : uint8_t {
  SWEEP_CH_RED       = 0,
  SWEEP_CH_GREEN     = 1,
  SWEEP_CH_BLUE      = 2,
  SWEEP_CH_WHITE     = 3,
  SWEEP_CH_RGB_WHITE = 4,
  SWEEP_CH_OFF       = 255
};

enum HeadSweepState : uint8_t {
  SWEEP_IDLE = 0,
  SWEEP_DARK_STEP,
  SWEEP_ACTIVE_STEP,
  SWEEP_COOL_PAUSE,
  SWEEP_WAIT_RESULT
};

enum LiveCalState : uint8_t {
  LCAL_IDLE = 0,
  LCAL_DARK_STEP,
  LCAL_ACTIVE_STEP,
  LCAL_WAIT_RESULT
};

enum AppScreen : uint8_t {
  SCREEN_HOME = 0,
  SCREEN_GENERAL_TEST,  // Okno 1: Test ogólny
  SCREEN_ROLLER_TEST,   // Okno 2: Test rolek
  SCREEN_SPECTRO_TEST,  // Okno 3: Spektrometr R/G/B/W
  SCREEN_POWER_CFG,     // Okno 4: Moc (sufit co 1%) i PWM (30-38 kHz co 100 Hz)
  SCREEN_WHITE_CALIB,   // Okno 5: Kalibracja na żywo Bieli z RGB co 0.1% (9 profili × 10 progów)
  SCREEN_WHITE_USE,     // Okno 6: Roboczy wybór skalibrowanych profili bieli (pomija puste)
  SCREEN_SPECTRUM_PLOT, // Wykresy dla okna 3 (6 widoków R/G/B/W + krzywe)
  SCREEN_GAMUT_INFO,    // Tabele CIE (sRGB / Adobe RGB / DCI-P3) / film / ciemnia (4 strony)
  SCREEN_WHITE_PLOT,    // Wykres widma i zoom CIE dla wybranego profilu bieli (okno 5 i 6)
  SCREEN_CALIB_WIZARD   // Kreator klatki 35mm dla okna 2
};

enum WhiteProfileId : uint8_t {
  WPROF_D50 = 0,
  WPROF_D55,
  WPROF_D65,
  WPROF_D75,
  WPROF_3200K,
  WPROF_2856K,
  WPROF_ILUM_E,
  WPROF_C41_FILM,
  WPROF_BAL_RGB
};

enum TmcContMode : uint8_t { TMC_OFF = 0, TMC_CW, TMC_CCW, TMC_HOLD };
enum StepperEngineState : uint8_t { ENG_IDLE = 0, ENG_CONTINUOUS, ENG_POSITION };
enum BatchState : uint8_t { BATCH_IDLE = 0, BATCH_MOVING_FRAME, BATCH_SHUTTER_PULSE, BATCH_SETTLE_WAIT };
enum CalibWizardStep : uint8_t { CAL_PULL_LEADER = 0, CAL_ALIGN_F1_START, CAL_ALIGN_F1_END, CAL_ALIGN_F2_START, CAL_SUMMARY };

enum HeadBootStage : uint8_t {
  HBOOT_RES_HIGH1 = 0,
  HBOOT_RES_LOW,
  HBOOT_RES_HIGH2,
  HBOOT_PLAY_LOGO,
  HBOOT_LOGO_HOLD,
  HBOOT_TEXT_HOLD,
  HBOOT_RUNNING
};

struct CiePt2D {
  float x;
  float y;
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

// Zapisany w NVS pojedynczy próg mocy (np. D65 @ 20%) — dokładnie 42 bajty (420 B na profil)
struct __attribute__((packed)) WhiteCalSlot {
  uint8_t  valid;      // 1 = skalibrowany, 0 = brak kalibracji
  uint8_t  flags;      // QF_SAT_RGB_WHITE / LIVECAL_FLAG_CONVERGED
  uint16_t rgb[3];     // v2.9: kroki 0.1% (1..1000) dla [R, G, B]
  uint16_t luxX10;     // lx * 10
  uint16_t cctK;       // CCT (K)
  uint16_t measX;      // CIE x * 10000
  uint16_t measY;      // CIE y * 10000
  uint16_t err10k;     // dXY * 10000 (lub błąd balansu * 10000)
  uint16_t spec[12];   // Widmo 12 fal do wykresu w oknie 5 i 6
};

struct AuxPwmChannel {
  uint8_t  pin;
  int32_t  mode;
  int32_t  dutyPct;
  int32_t  freqDeciHz;
  bool     pinState;
  uint64_t onTimeUs;
  uint64_t offTimeUs;
  esp_timer_handle_t timer;
};

// ============================================================================
// DEFINICJE 9 PROFILI BIELI Z RGB (OKNO 5 I OKNO 6)
// ============================================================================
const char* kWhiteProfNamesPl[WHITE_PROF_COUNT] = {
  "D50 (5000K)",
  "D55 (5500K)",
  "D65 (6500K)",
  "D75 (7500K)",
  "3200K TUNG ",
  "2856K IL.A ",
  "ILUM. E    ",
  "C-41 (FILM)",
  "BALANS RGB "
};

const char* kWhiteProfNamesEn[WHITE_PROF_COUNT] = {
  "D50 (5000K)",
  "D55 (5500K)",
  "D65 (6500K)",
  "D75 (7500K)",
  "3200K TUNG ",
  "2856K IL.A ",
  "ILLUM. E   ",
  "C-41 (FILM)",
  "RGB BALANCE"
};



const char* kWhiteProfShort[WHITE_PROF_COUNT] = {
  "D50", "D55", "D65", "D75", "3200K", "2856K", "IL.E", "C-41", "BAL"
};

// Cele CIE 1931 (x*10000, y*10000). Dla C-41: cel neutralny D55 mierzony PRZEZ pusty negatyw C-41!
const uint16_t kWhiteTargetX10k[WHITE_PROF_COUNT] = {
  3457, 3324, 3127, 2990, 4234, 4476, 3333, 3324, 3333
};
const uint16_t kWhiteTargetY10k[WHITE_PROF_COUNT] = {
  3585, 3474, 3290, 3149, 3990, 4074, 3333, 3474, 3333
};
const uint8_t kWhiteProfMode[WHITE_PROF_COUNT] = {
  LIVECAL_MODE_CIE_XY,  // D50
  LIVECAL_MODE_CIE_XY,  // D55
  LIVECAL_MODE_CIE_XY,  // D65
  LIVECAL_MODE_CIE_XY,  // D75
  LIVECAL_MODE_CIE_XY,  // 3200K
  LIVECAL_MODE_CIE_XY,  // 2856K
  LIVECAL_MODE_CIE_XY,  // ILUM. E
  LIVECAL_MODE_CIE_XY,  // C-41 (przez film do D55)
  LIVECAL_MODE_BAL_RGB  // BALANS RGB (równa energia 3 pasm)
};

// ============================================================================
// KONFIGURACJA PWM MATRYCY LED: 11-BIT (0..2047), APB 80 MHz, 30..38 kHz CO 100 Hz
// ============================================================================
#define PWM_RES_BITS    11
#define PWM_MAX_DUTY    ((1 << PWM_RES_BITS) - 1) // 2047
#define PWM_FREQ_MIN    30000
#define PWM_FREQ_MAX    38000
#define PWM_FREQ_STEP   100
#define PWM_FREQ_DEF    35000

const uint8_t ledPins[4] = {PIN_LED_WHITE, PIN_LED_RED, PIN_LED_GREEN, PIN_LED_BLUE};

// Globalne sufity mocy [0]=White, [1]=Red, [2]=Green, [3]=Blue — regulacja co 1% (10..100%)
uint8_t  channelCeilingPct[4]   = {100, 100, 100, 100};
uint16_t channelPowerCeiling[4] = {2047, 2047, 2047, 2047};

int32_t ledPermille[4] = {0, 0, 0, 0}; // [0]=White, [1]=Red, [2]=Green, [3]=Blue (0..400 co 0.25% dla Okna 1 i 3)
int32_t pwmFreqHz      = PWM_FREQ_DEF;
bool    thermalLockout = false;

const uint16_t wavelengthNm[12] = {405, 425, 450, 475, 515, 550, 555, 600, 640, 690, 745, 855};
const char*    waveShortLbl[12] = {"405", "425", "450", "475", "515", "550", "555", "600", "640", "690", "745", "855"};
const uint16_t waveBarColors[12] = {
  0x781F, 0x381F, 0x001F, 0x05FF, 0x07E0, 0x87E0,
  0xFFE0, 0xFD20, 0xF800, 0xC000, 0x8800, 0x9492
};

// Całkowanie trapezowe CIE 1931 2-deg (uwzględnia odstępy dLambda, unormowane na Iluminant E = 0.3333/0.3333)
// Waga FY (w=6, 555nm, FWHM 100nm) = 0.0000f -> identyczne z Sondą v2.9 (eliminuje przesłuch czerwieni do zieleni)
const float kCieWhite_X[10] = {0.0187f, 0.1941f, 0.3375f, 0.1854f, 0.0439f, 0.7397f, 0.0000f, 1.9195f, 0.8093f, 0.0411f};
const float kCieWhite_Y[10] = {0.0005f, 0.0066f, 0.0383f, 0.1474f, 0.9183f, 1.7027f, 0.0000f, 1.1433f, 0.3171f, 0.0149f};
const float kCieWhite_Z[10] = {0.0873f, 0.9256f, 1.7538f, 1.3405f, 0.1659f, 0.0146f, 0.0000f, 0.0014f, 0.0000f, 0.0000f};

const float kCieRgb_X[10]   = {0.0187f, 0.1941f, 0.3375f, 0.1854f, 0.0439f, 0.7397f, 0.0000f, 1.9195f, 0.8093f, 0.0411f};
const float kCieRgb_Y[10]   = {0.0005f, 0.0066f, 0.0383f, 0.1474f, 0.9183f, 1.7027f, 0.0000f, 1.1433f, 0.3171f, 0.0149f};
const float kCieRgb_Z[10]   = {0.0873f, 0.9256f, 1.7538f, 1.3405f, 0.1659f, 0.0146f, 0.0000f, 0.0014f, 0.0000f, 0.0000f};

// ============================================================================
// ZMIENNE GLOBALNE I SPINLOCKI WIELORDZENIOWE (CORE 0 <-> CORE 1 / ISR)
// ============================================================================
portMUX_TYPE tmcMux    = portMUX_INITIALIZER_UNLOCKED;
portMUX_TYPE espNowMux = portMUX_INITIALIZER_UNLOCKED;
portMUX_TYPE encMux    = portMUX_INITIALIZER_UNLOCKED;

SpectralPacket specData         = {0};
uint16_t       liveStepSpec[12] = {0};

// Tabela 9 profili × 10 progów mocy (10..100% co 10%) zapisywana w NVS ("w2p0".."w2p8", skala 0.1%)
WhiteCalSlot whiteCalTbl[WHITE_PROF_COUNT][WHITE_TIER_COUNT] = {{{0}}};

// Stan okna 5 (Kalibracja Bieli z RGB co 0.1%) i okna 6 (Używanie Profili Bieli)
int32_t      wCalProfIdx        = WPROF_D65; // Wybrany profil w oknie 5 (0..8)
int32_t      wCalTierIdx        = 1;         // Wybrany próg mocy w oknie 5 (0=10% .. 9=100%)
LiveCalState liveCalState       = LCAL_IDLE;
uint8_t      liveCalProfRun     = WPROF_D65;
uint8_t      liveCalTierRun     = 1;
uint16_t     liveCalStep        = 0;
uint32_t     liveCalTimer       = 0;
uint32_t     liveCalReqMs       = 0;
bool         liveCalLost        = false;
bool         liveCalNoProbe     = false;
bool         liveCalNoLight     = false;
bool         liveCalSensorFault = false;
uint8_t      liveCalNoAckStreak = 0;
bool         liveCalConverged   = false;
uint16_t     liveWorkRgb[3]     = {200, 200, 200}; // v2.9: skala 1..1000 (co 0.1%)
uint16_t     liveWorkLuxX10     = 0;
uint16_t     liveWorkCctK       = 0;
uint16_t     liveWorkMeasX      = 3127;
uint16_t     liveWorkMeasY      = 3290;
uint16_t     liveWorkErr10k     = 9999;

int32_t      wUseProfIdx      = WPROF_D65; // Wybrany profil w oknie 6 (0..8)
int32_t      wUseTierIdx      = -1;        // -1 = OFF (0%), 0..9 = skalibrowany próg 10..100%
int32_t      whitePlotSubView = 0;         // 0 = Widmo 12 fal, 1 = Zoom CIE 1931
AppScreen    whitePlotReturn  = SCREEN_WHITE_CALIB;

// Bufory odbiorcze ESP-NOW (Core 0 zapisuje -> Core 1 kopiuje pod espNowMux)
SpectralPacket rxResultBuf         = {0};
SpectralPacket rxLiveResultBuf     = {0};
uint16_t       rxAckStepSpec[12]   = {0};
uint16_t       rxAckLedSpec[12]    = {0};
uint8_t        rxAckSweepCh        = SWEEP_CH_OFF;
uint8_t        rxAckQualityFlags   = 0;
uint8_t        rxAckLiveMode       = 0;
uint16_t       rxAckCalPermille[4] = {0};
uint16_t       rxAckRgbwPerm[3]    = {0};
uint16_t       rxAckMixLuxX10      = 0;
uint16_t       rxAckMixCctK        = 0;
uint16_t       rxAckMeasX10k       = 0;
uint16_t       rxAckMeasY10k       = 0;
uint16_t       rxAckErr10k         = 9999;
uint8_t        rxHelloBattSoc      = 0;
uint16_t       rxHelloBattMv       = 0;
bool           rxHelloSensorFault  = false;

volatile bool     probeConnected      = false;
volatile uint32_t lastProbeSeenMs     = 0;
volatile bool     probeStepAcked      = false;
volatile bool     remoteSweepTrig     = false;
volatile bool     remoteAbortTrig     = false;
volatile bool     resultReadyFlag     = false;
volatile bool     liveResultReadyFlag = false;
volatile bool     probeHelloFlag      = false;
volatile bool     liveStepPlotFlag    = false;

uint8_t        broadcastMac[6]  = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
uint8_t        probePeerMac[6]  = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
uint8_t        activePeerMac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
volatile bool  peerMacDirty     = false;
bool           unicastPeerAdded = false;

int32_t  singleChPreview = 0; // Okno 3: 0=OFF, 1=R, 2=G, 3=B, 4=W
int32_t  plotViewMode    = 0; // Okno 3: 0=WSZYSTKIE, 1=R, 2=G, 3=B, 4=W, 5=KRZYWE MOCY
int32_t  gamutPageMode   = 0; // Okno 3: 0=CIE WHITE, 1=CIE RGB (sRGB/aRGB/P3), 2=SKANY FILM, 3=ODBITKI CIEMNIA

HeadSweepState headSweepState   = SWEEP_IDLE;
uint8_t        sweepCh          = SWEEP_CH_RED;
uint16_t       sweepStep        = 1;
uint32_t       sweepStepTimer   = 0;
uint32_t       lastResultReqMs  = 0;
uint32_t       lastCoolUiTickMs = 0;
bool           sweepNoProbe     = false;
uint8_t        sweepNoAckStreak = 0;

AppScreen currentScreen = SCREEN_HOME;
int homeSelection = 0;

bool     shutterIntervalEn = false;
bool     shutterPinActive  = false;
uint32_t shutterPhaseStart = 0;
int32_t  drvMode           = 0;

AuxPwmChannel auxCh[2] = {
  {PIN_AUX_IO1, 0, 50, 10, false, 500000, 500000, NULL},
  {PIN_AUX_IO8, 0, 50, 10, false, 500000, 500000, NULL}
};

bool padJtagEfuseArmed = false;

volatile StepperEngineState engState = ENG_IDLE;
volatile int32_t tmcMode        = TMC_OFF;
int32_t  tmcSpeedHz             = 1200;
int32_t  currentSpeedHz         = 0;
int32_t  tmcStallThresh         = 80;
uint16_t liveSgResult           = 0;
uint8_t  tmcSlaveAddr           = 0;

bool     tmcSgWaitingReply      = false;
uint32_t tmcLastUartActivityMs  = 0;

const uint16_t microstepTable[9] = {1, 2, 4, 8, 16, 32, 64, 128, 256};
const uint8_t  mresRegTable[9]   = {8, 7, 6, 5,  4,  3,  2,   1,   0};
int32_t  mstepIdx                = 3;

volatile int32_t tmcStepCount   = 0;
volatile int32_t tmcTargetSteps = 0;
volatile bool    stepPinState   = false;
volatile bool    filmJammedFlag = false;
int32_t          encSubStepRem  = 0;
bool             encoderJogMode = false;

int32_t  calibratedFrameSteps = 3000;
int32_t  calibratedGapSteps   = 200;
int32_t  calibratedPitchSteps = 3200;
int8_t   calibratedDir        = 1;

const int32_t batchOptions[5] = {1, 6, 12, 24, 36};
int32_t  batchIdx             = 0;

BatchState batchState        = BATCH_IDLE;
int32_t    batchCurrentFrame = 0;
int32_t    batchTotalFrames  = 0;
uint32_t   batchPhaseTimer   = 0;
int32_t    moveStartSteps    = 0;

CalibWizardStep calibStep = CAL_PULL_LEADER;
uint32_t        calibTimer = 0;
int32_t         calibPos1  = 0;
int32_t         calibPos2  = 0;
int32_t         calibPos3  = 0;

uint32_t tmcRampStableTime = 0;
bool     tmcAtTargetSpeed  = false;
esp_timer_handle_t tmcTimer = NULL;
Preferences prefs;

bool     sweepResultLost     = false;
uint16_t savedCalPermille[4] = {300, 300, 300, 320};
bool     nvsDirty            = false;
uint32_t nvsDirtyAt          = 0;
bool     tempBadgeStale      = true;

HeadBootStage headBootStage = HBOOT_RES_HIGH1;
uint32_t      headBootTimer = 0;

AnimatedGIF gif;
File        gifLfsFile;
uint32_t    gifNextFrameMs = 0;
int16_t     gifOffsetX     = 0;
int16_t     gifOffsetY     = 0;

bool     lastBtnState = HIGH;
uint32_t lastBtnTime  = 0;
bool     lastSw2State = HIGH;
uint32_t lastSw2Time  = 0;

// ============================================================================
// ETYKIETY WSZYSTKICH 6 OKIEN MENU
// ============================================================================
enum GeneralMenuItems {
  GEN_WHITE = 0,
  GEN_RED,
  GEN_GREEN,
  GEN_BLUE,
  GEN_SHUTTER,
  GEN_DRV8220,
  GEN_IO1_MODE,
  GEN_IO1_DUTY,
  GEN_IO1_FREQ,
  GEN_IO8_MODE,
  GEN_IO8_DUTY,
  GEN_IO8_FREQ,
  GEN_JTAG_EFUSE,
  GEN_TMC_MODE,
  GEN_ALL_OFF,
  GEN_BACK_HOME,
  GEN_MENU_COUNT
};

const char* genLabelsPl[GEN_MENU_COUNT] = {
  "WHITE CRI  ",
  "RED        ",
  "GREEN      ",
  "BLUE       ",
  "MIGAWKA    ",
  "DRV8220    ",
  "IO1 TRYB   ",
  "IO1 WYPEL. ",
  "IO1 FREQ   ",
  "IO8 TRYB   ",
  "IO8 WYPEL. ",
  "IO8 FREQ   ",
  "JTAG EFUSE ",
  "TMC RUCH   ",
  "[ZERUJ LED]",
  "[<< POWROT]"
};

const char* genLabelsEn[GEN_MENU_COUNT] = {
  "WHITE CRI  ",
  "RED        ",
  "GREEN      ",
  "BLUE       ",
  "SHUTTER    ",
  "DRV8220    ",
  "IO1 MODE   ",
  "IO1 DUTY   ",
  "IO1 FREQ   ",
  "IO8 MODE   ",
  "IO8 DUTY   ",
  "IO8 FREQ   ",
  "JTAG EFUSE ",
  "TMC MOVE   ",
  "[LEDS OFF] ",
  "[<< BACK]  "
};

enum RollerMenuItems {
  ROL_JOG_HANDWHEEL = 0, ROL_MICROSTEPS, ROL_SPEED, ROL_STALLGUARD,
  ROL_CALIB_WIZARD, ROL_FRAME_WIDTH, ROL_GAP_WIDTH, ROL_TOTAL_PITCH,
  ROL_BATCH_COUNT, ROL_START_BATCH, ROL_CONT_MOVE, ROL_BACK_HOME, ROL_MENU_COUNT
};

const char* rolLabelsPl[ROL_MENU_COUNT] = {
  "ENKODER 18*", "MIKROKROKI ", "PREDKOSC   ", "STALLGUARD ",
  "[KALIBRUJ] ", "SZER.KLATKI", "SZER.SZCZEL", "SKOK RAZEM ",
  "SERIA KLAT.", "[START SKN]", "RUCH CIAGLY", "[<< POWROT]"
};

const char* rolLabelsEn[ROL_MENU_COUNT] = {
  "JOG 18 DEG ", "MICROSTEPS ", "SPEED      ", "STALLGUARD ",
  "[CALIBRATE]", "FRAME WIDTH", "GAP WIDTH  ", "TOTAL PITCH",
  "BATCH COUNT", "[START SCN]", "CONT. MOVE ", "[<< BACK]  "
};

enum SpectroMenuItems {
  SPC_PROBE_STATUS = 0,
  SPC_START_SWEEP,
  SPC_OPEN_GRAPH,
  SPC_OPEN_GAMUT,
  SPC_SINGLE_TEST,
  SPC_CALC_RGB_BAL,
  SPC_CALC_WHITE,
  SPC_WHITE_LUX_CCT,
  SPC_BACK_HOME,
  SPC_MENU_COUNT
};

const char* spcLabelsPl[SPC_MENU_COUNT] = {
  "SONDA STAN ",
  "[START POM]",
  "[WYKRES WID]",
  "[TABELE CIE]",
  "TEST KANALU",
  "BALANS RGB ",
  "MOC WHITE  ",
  "WHITE LX/K ",
  "[<< POWROT]"
};

const char* spcLabelsEn[SPC_MENU_COUNT] = {
  "PROBE STAT ",
  "[START SWP]",
  "[SPECTRUM] ",
  "[CIE TABLE]",
  "CH PREVIEW ",
  "RGB BALANCE",
  "WHITE PWR  ",
  "WHITE LX/K ",
  "[<< BACK]  "
};

enum PowerMenuItems {
  PWR_PWM_FREQ = 0,
  PWR_CEIL_WHITE,
  PWR_CEIL_RED,
  PWR_CEIL_GREEN,
  PWR_CEIL_BLUE,
  PWR_LANGUAGE,
  PWR_RESET_100,
  PWR_SAVE_NOW,
  PWR_BACK_HOME,
  PWR_MENU_COUNT
};

const char* pwrLabelsPl[PWR_MENU_COUNT] = {
  "PWM 30-38k ",
  "SUFIT WHITE",
  "SUFIT RED  ",
  "SUFIT GREEN",
  "SUFIT BLUE ",
  "JEZYK UI   ",
  "[RESET 100]",
  "[ZAPIS NVS]",
  "[<< POWROT]"
};

const char* pwrLabelsEn[PWR_MENU_COUNT] = {
  "PWM 30-38k ",
  "LIMIT WHITE",
  "LIMIT RED  ",
  "LIMIT GREEN",
  "LIMIT BLUE ",
  "UI LANGUAGE",
  "[RESET 100]",
  "[SAVE NVS] ",
  "[<< BACK]  "
};

enum WhiteCalMenuItems {
  WCL_PROBE_STATUS = 0,
  WCL_PROFILE,
  WCL_POWER_TIER,
  WCL_START_CAL,
  WCL_OPEN_PLOT,
  WCL_RES_RGB,
  WCL_RES_INFO,
  WCL_DEL_TIER,
  WCL_BACK_HOME,
  WCL_MENU_COUNT
};

const char* wclLabelsPl[WCL_MENU_COUNT] = {
  "SONDA STAN ",
  "PROFIL     ",
  "MOC PROGU  ",
  "[KALIBRUJ] ",
  "[WYKRES/CIE]",
  "WYNIK RGB  ",
  "CCT/LX/dXY ",
  "[USUN PROG]",
  "[<< POWROT]"
};

const char* wclLabelsEn[WCL_MENU_COUNT] = {
  "PROBE STAT ",
  "PROFILE    ",
  "POWER TIER ",
  "[CALIBRATE]",
  "[PLOT / CIE]",
  "RGB RESULT ",
  "CCT/LX/dXY ",
  "[DEL TIER] ",
  "[<< BACK]  "
};

enum WhiteUseMenuItems {
  WUS_PROFILE = 0,
  WUS_POWER_STEP,
  WUS_ACTIVE_RGB,
  WUS_ACTIVE_INFO,
  WUS_CAL_MAP,
  WUS_OPEN_PLOT,
  WUS_LED_OFF,
  WUS_BACK_HOME,
  WUS_MENU_COUNT
};

const char* wusLabelsPl[WUS_MENU_COUNT] = {
  "PROFIL BIEL",
  "MOC CO 10% ",
  "AKTYW. RGB ",
  "CCT/LX/dXY ",
  "PROGI SKAL.",
  "[WYKRES/CIE]",
  "[WYLACZ LED]",
  "[<< POWROT]"
};

const char* wusLabelsEn[WUS_MENU_COUNT] = {
  "WHITE PROF ",
  "PWR 10% ST ",
  "ACTIVE RGB ",
  "CCT/LX/dXY ",
  "CAL. TIERS ",
  "[PLOT / CIE]",
  "[LEDS OFF] ",
  "[<< BACK]  "
};

int  currentMenu  = 0;
int  menuTopIndex = 0;
bool editMode     = false;
bool lastTempOk   = true;

volatile int32_t encDelta = 0;
volatile uint8_t encPrevState = 0;
const int8_t encTable[16] = { 0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0 };

#if USE_SOFTWARE_SPI
  Adafruit_ST7789 tft = Adafruit_ST7789(PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_MOSI, PIN_TFT_SCK, PIN_TFT_RES);
#else
  Adafruit_ST7789 tft = Adafruit_ST7789(&SPI, PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RES);
#endif

// Deklaracje wyprzedzające
void drawFullScreen();
void drawMenuRow(int idx);
void drawStatusFooter(bool forceRedraw);
void drawSpectrumGraphScreen(bool fullClear);
void drawGamutInfoScreen(bool fullClear);
void drawWhitePlotScreen(bool fullClear);
void updateTmcHardware(bool fullRestart = true);
void configureTmcRegisters();
float cieCross2D(const CiePt2D& a, const CiePt2D& b, const CiePt2D& p);
float ciePolyArea(const CiePt2D* pts, int n);
void computeGamutMetrics(const CiePt2D ledTriIn[3], const CiePt2D refTri[3],
                         float* outAreaRatioPct, float* outCoveragePct);

// ============================================================================
// WCZESNA INICJALIZACJA GPIO PRZED STARTEM FREERTOS I SETUP()
// (Umieszczona po definicjach struct/enum, aby preprocesor Arduino wstawiał
//  automatyczne prototypy funkcji już po deklaracji typu CiePt2D)
// ============================================================================
__attribute__((constructor(101))) void preInitForceLedsLow() {
  const gpio_num_t pins[5] = {
    (gpio_num_t)PIN_LED_WHITE,
    (gpio_num_t)PIN_LED_RED,
    (gpio_num_t)PIN_LED_GREEN,
    (gpio_num_t)PIN_LED_BLUE,
    (gpio_num_t)PIN_SHUTTER
  };
  for (int i = 0; i < 5; i++) {
    gpio_reset_pin(pins[i]);
    gpio_set_pull_mode(pins[i], GPIO_PULLDOWN_ONLY);
    gpio_set_direction(pins[i], GPIO_MODE_OUTPUT);
    gpio_set_level(pins[i], 0);
  }
}

// ============================================================================
// FUNKCJE POMOCNICZE JĘZYKA UI (PL / EN) — PO DEFINICJACH WSZYSTKICH STRUKTUR
// ============================================================================
inline const char* tr(const char* pl, const char* en) {
  return uiLangEn ? en : pl;
}

inline const char* getWhiteProfName(uint8_t idx) {
  if (idx >= WHITE_PROF_COUNT) idx = 0;
  return uiLangEn ? kWhiteProfNamesEn[idx] : kWhiteProfNamesPl[idx];
}

// ============================================================================
// OBSŁUGA ANIMACJI STARTOWEJ GIF (Bobsonic_p_l_s_logo.gif - TYLKO 1 RAZ)
// ============================================================================
void GIFDraw(GIFDRAW *pDraw) {
  uint8_t  *s;
  uint16_t *d, *usPalette, usTemp[320];
  int x, y, iWidth;

  iWidth = pDraw->iWidth;
  if (iWidth + pDraw->iX > 320) iWidth = 320 - pDraw->iX;
  usPalette = pDraw->pPalette;
  y = pDraw->iY + pDraw->y + gifOffsetY;
  if (y < 0 || y >= 240 || iWidth <= 0) return;

  x = pDraw->iX + gifOffsetX;
  if (x < 0) {
    iWidth += x;
    x = 0;
    if (iWidth <= 0) return;
  }
  if (x + iWidth > 320) iWidth = 320 - x;

  s = pDraw->pPixels;
  if (pDraw->ucDisposalMethod == 2) {
    for (int i = 0; i < iWidth; i++) {
      if (s[i] == pDraw->ucTransparent) s[i] = pDraw->ucBackground;
    }
    pDraw->ucHasTransparency = 0;
  }

  tft.startWrite();
  if (pDraw->ucHasTransparency) {
    uint8_t c, ucTransparent = pDraw->ucTransparent;
    int iCount = 0;
    for (int i = 0; i < iWidth; i++) {
      c = *s++;
      if (c == ucTransparent) {
        if (iCount > 0) {
          tft.setAddrWindow(x + i - iCount, y, iCount, 1);
          tft.writePixels(usTemp, iCount);
          iCount = 0;
        }
      } else {
        usTemp[iCount++] = usPalette[c];
      }
    }
    if (iCount > 0) {
      tft.setAddrWindow(x + iWidth - iCount, y, iCount, 1);
      tft.writePixels(usTemp, iCount);
    }
  } else {
    d = usTemp;
    for (int i = 0; i < iWidth; i++) *d++ = usPalette[*s++];
    tft.setAddrWindow(x, y, iWidth, 1);
    tft.writePixels(usTemp, iWidth);
  }
  tft.endWrite();
}

void* gifOpenLfs(const char *fname, int32_t *pSize) {
  gifLfsFile = LittleFS.open(fname, "r");
  if (!gifLfsFile) return NULL;
  *pSize = gifLfsFile.size();
  return (void*)&gifLfsFile;
}

void gifCloseLfs(void *pHandle) {
  File *f = static_cast<File*>(pHandle);
  if (f != NULL) f->close();
}

int32_t gifReadLfs(GIFFILE *pFile, uint8_t *pBuf, int32_t iLen) {
  File *f = static_cast<File*>(pFile->fHandle);
  int32_t bytesRead = f->read(pBuf, iLen);
  pFile->iPos = f->position();
  return bytesRead;
}

int32_t gifSeekLfs(GIFFILE *pFile, int32_t iPosition) {
  File *f = static_cast<File*>(pFile->fHandle);
  f->seek(iPosition);
  pFile->iPos = (int32_t)f->position();
  return pFile->iPos;
}

bool startBootLogoGif() {
#if !OFFICIAL_BOBSONIC_BUILD
  return false;
#else
  tft.fillScreen(ST77XX_BLACK);
  tft.enableDisplay(true);

  gif.begin(LITTLE_ENDIAN_PIXELS);
  bool opened = false;

#if HAS_PROGMEM_LOGO
  opened = gif.open((uint8_t*)bobsonic_gif, bobsonic_gif_len, GIFDraw);
#endif

  if (!opened) {
    if (LittleFS.begin(false)) {
      opened = gif.open("/Bobsonic_p_l_s_logo.gif", gifOpenLfs, gifCloseLfs, gifReadLfs, gifSeekLfs, GIFDraw);
    }
  }

  if (!opened) return false;

  gifOffsetX     = max(0, (320 - gif.getCanvasWidth()) / 2);
  gifOffsetY     = max(0, (240 - gif.getCanvasHeight()) / 2);
  gifNextFrameMs = millis();
  return true;
#endif
}

// Ekran startowy z tekstową notą autorską (GPLv3 Sekcja 7b) gdy brak GIF lub OFFICIAL_BOBSONIC_BUILD == 0
void drawTextSplashScreen() {
  tft.fillScreen(ST77XX_BLACK);
  tft.drawRoundRect(14, 42, 292, 138, 8, 0x10A2);
  tft.setTextSize(2);
  tft.setTextColor(ST77XX_CYAN);
  tft.setCursor(46, 66);
  tft.print(SPLASH_TITLE_UI);

  tft.setTextSize(1);
  tft.setTextColor(ST77XX_WHITE);
  tft.setCursor(73, 102);
  tft.print("Firmware v" FW_VERSION " (GNU GPLv3)");

  tft.setTextColor(ST77XX_YELLOW);
  tft.setCursor(52, 128);
  tft.print(AUTHOR_NOTICE_UI);

  tft.setTextColor(0xBDF7);
  tft.setCursor(58, 152);
  tft.print("github.com/BOBSONIC-LAB/Spectrilux");

  tft.setTextColor(0x7BEF);
  tft.setCursor(112, 216);
  tft.print(tr("SW1 / SW2: Pomin", "SW1 / SW2: Skip"));
}

bool isPadJtagEfuseBurned() {
  return esp_efuse_read_field_bit(ESP_EFUSE_DIS_PAD_JTAG);
}

bool burnPadJtagEfuseOnly() {
  if (isPadJtagEfuseBurned()) return true;
  esp_err_t err = esp_efuse_write_field_bit(ESP_EFUSE_DIS_PAD_JTAG);
  return (err == ESP_OK) && isPadJtagEfuseBurned();
}

// ============================================================================
// STEROWANIE PWM MATRYCY LED: 11-BIT (0..2047), APB 80 MHz, 30..38 kHz + SUFIT 1%
// ============================================================================
void syncCeilingPctToDuty(uint8_t chIdx) {
  if (chIdx >= 4) return;
  channelCeilingPct[chIdx]   = constrain(channelCeilingPct[chIdx], (uint8_t)10, (uint8_t)100);
  channelPowerCeiling[chIdx] = (uint16_t)(((uint32_t)channelCeilingPct[chIdx] * PWM_MAX_DUTY + 50) / 100);
}

// Skala 0.25% (0..400) -> 11-bit duty (Okno 1 i Okno 3)
uint32_t permilleToDuty(uint8_t chIdx, int32_t steps025) {
  if (steps025 <= 0) return 0;
  uint32_t ceiling = (chIdx < 4) ? channelPowerCeiling[chIdx] : PWM_MAX_DUTY;
  if (steps025 >= 400) return ceiling;
  uint32_t d = (uint32_t)(((uint32_t)steps025 * ceiling + 200) / 400);
  return (d == 0) ? 1 : d;
}

// v2.9: Skala 0.1% (0..1000) -> 11-bit duty (Okno 5 i Okno 6 — punkty bieli z RGB)
uint32_t permille01ToDuty(uint8_t chIdx, int32_t steps01) {
  if (steps01 <= 0) return 0;
  uint32_t ceiling = (chIdx < 4) ? channelPowerCeiling[chIdx] : PWM_MAX_DUTY;
  if (steps01 >= 1000) return ceiling;
  uint32_t d = (uint32_t)(((uint32_t)steps01 * ceiling + 500) / 1000);
  return (d == 0) ? 1 : d;
}

void writeChannelRawDuty(uint8_t ch, uint32_t duty) {
#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
  ledcWrite(ledPins[ch], duty);
#else
  ledcWrite(ch, duty);
#endif
}

int32_t calcEncoderPermilleDelta(int32_t steps) {
  int32_t a = abs(steps);
  if (a <= 1) return steps;       // 1 klik = 0.25%
  if (a == 2) return steps * 2;   // 2 kliki = 0.50%
  return steps * 4;               // Szybki obrót = kroki co 1.00% na impuls
}

void initPWM() {
  pwmFreqHz = constrain(pwmFreqHz, PWM_FREQ_MIN, PWM_FREQ_MAX);
#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
  // Przełącz źródło zegara LEDC z 40 MHz XTAL na 80 MHz APB (odblokowuje 30..38 kHz @ 11-bit!)
  ledcSetClockSource(LEDC_USE_APB_CLK);
#endif
  for (int i = 0; i < 4; i++) {
#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
    ledcAttach(ledPins[i], (uint32_t)pwmFreqHz, PWM_RES_BITS);
    ledcWrite(ledPins[i], 0);
#else
    ledcSetup(i, (double)pwmFreqHz, PWM_RES_BITS);
    ledcAttachPin(ledPins[i], i);
    ledcWrite(i, 0);
#endif
  }
}

void updateChannelPWM(uint8_t ch) {
  uint32_t duty = thermalLockout ? 0 : permilleToDuty(ch, ledPermille[ch]);
  writeChannelRawDuty(ch, duty);
}

void updateFrequencyPWM() {
  pwmFreqHz = constrain(pwmFreqHz, PWM_FREQ_MIN, PWM_FREQ_MAX);
  for (int i = 0; i < 4; i++) {
    uint32_t duty = thermalLockout ? 0 : permilleToDuty(i, ledPermille[i]);
#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
    ledcChangeFrequency(ledPins[i], (uint32_t)pwmFreqHz, PWM_RES_BITS);
    ledcWrite(ledPins[i], duty);
#else
    ledcSetup(i, (double)pwmFreqHz, PWM_RES_BITS);
    ledcWrite(i, duty);
#endif
  }
}

void setExclusiveChannelPermille(uint8_t chOrder, uint16_t steps025) {
  ledPermille[0] = 0; // White Bridgelux (IO2)
  ledPermille[1] = 0; // Red (IO41)
  ledPermille[2] = 0; // Green (IO39)
  ledPermille[3] = 0; // Blue (IO40)

  if (!thermalLockout) {
    uint16_t clamped = constrain(steps025, (uint16_t)0, (uint16_t)400);
    if (chOrder == SWEEP_CH_RED)        ledPermille[1] = clamped;
    else if (chOrder == SWEEP_CH_GREEN) ledPermille[2] = clamped;
    else if (chOrder == SWEEP_CH_BLUE)  ledPermille[3] = clamped;
    else if (chOrder == SWEEP_CH_WHITE) ledPermille[0] = clamped;
  }

  for (int i = 0; i < 4; i++) updateChannelPWM(i);
}

// v2.9: Wystawienie Bieli z RGB w skali 0.1% (0..1000) bezpośrednio na 11-bit PWM
void setRgbMixWhitePermille(uint16_t r01, uint16_t g01, uint16_t b01) {
  for (int i = 0; i < 4; i++) ledPermille[i] = 0;
  writeChannelRawDuty(0, 0); // White Bridgelux OFF
  writeChannelRawDuty(1, thermalLockout ? 0 : permille01ToDuty(1, constrain(r01, (uint16_t)0, (uint16_t)1000)));
  writeChannelRawDuty(2, thermalLockout ? 0 : permille01ToDuty(2, constrain(g01, (uint16_t)0, (uint16_t)1000)));
  writeChannelRawDuty(3, thermalLockout ? 0 : permille01ToDuty(3, constrain(b01, (uint16_t)0, (uint16_t)1000)));
}

// ============================================================================
// ZARZĄDZANIE TABLICĄ 9 PROFILI × 10 PROGÓW BIELI Z RGB W NVS ("w2p0".."w2p8")
// ============================================================================
void saveWhiteProfileToNVS(uint8_t profIdx) {
  if (profIdx >= WHITE_PROF_COUNT) return;
  char key[8];
  snprintf(key, sizeof(key), "w2p%u", profIdx);
  prefs.putBytes(key, whiteCalTbl[profIdx], sizeof(whiteCalTbl[profIdx]));
}

void loadAllWhiteProfilesFromNVS() {
  for (uint8_t p = 0; p < WHITE_PROF_COUNT; p++) {
    char key[8];
    snprintf(key, sizeof(key), "w2p%u", p);
    size_t got = prefs.getBytes(key, whiteCalTbl[p], sizeof(whiteCalTbl[p]));
    if (got != sizeof(whiteCalTbl[p])) {
      memset(whiteCalTbl[p], 0, sizeof(whiteCalTbl[p]));
    }
  }
}

uint8_t countCalibratedTiers(uint8_t profIdx) {
  if (profIdx >= WHITE_PROF_COUNT) return 0;
  uint8_t cnt = 0;
  for (int t = 0; t < WHITE_TIER_COUNT; t++) {
    if (whiteCalTbl[profIdx][t].valid) cnt++;
  }
  return cnt;
}

// Zwraca kolejny skalibrowany próg (-1 = OFF, 0..9 = 10%..100%) z pomijaniem pustych
int32_t stepWhiteUseTier(uint8_t profIdx, int32_t curTier, int32_t dir) {
  if (profIdx >= WHITE_PROF_COUNT) return -1;
  if (dir > 0) {
    for (int32_t t = curTier + 1; t < WHITE_TIER_COUNT; t++) {
      if (whiteCalTbl[profIdx][t].valid) return t;
    }
    return curTier;
  } else {
    for (int32_t t = curTier - 1; t >= 0; t--) {
      if (whiteCalTbl[profIdx][t].valid) return t;
    }
    return -1;
  }
}

int32_t findNearestCalibratedTier(uint8_t profIdx, int32_t targetTier) {
  if (profIdx >= WHITE_PROF_COUNT || targetTier < 0) return -1;
  if (targetTier < WHITE_TIER_COUNT && whiteCalTbl[profIdx][targetTier].valid) return targetTier;
  for (int d = 1; d < WHITE_TIER_COUNT; d++) {
    if (targetTier - d >= 0 && whiteCalTbl[profIdx][targetTier - d].valid) return targetTier - d;
    if (targetTier + d < WHITE_TIER_COUNT && whiteCalTbl[profIdx][targetTier + d].valid) return targetTier + d;
  }
  return -1;
}

void applyWhiteUseOutput() {
  if (wUseTierIdx < 0 || wUseTierIdx >= WHITE_TIER_COUNT ||
      !whiteCalTbl[wUseProfIdx][wUseTierIdx].valid) {
    setExclusiveChannelPermille(SWEEP_CH_OFF, 0);
    return;
  }
  const WhiteCalSlot& s = whiteCalTbl[wUseProfIdx][wUseTierIdx];
  setRgbMixWhitePermille(s.rgb[0], s.rgb[1], s.rgb[2]);
}

// ============================================================================
// OBLICZENIA KOLORYMETRYCZNE CIE 1931 I GEOMETRIA POKRYCIA GAMUTU (v2.9)
// ============================================================================
uint16_t fluxFractionToPermille(uint8_t chIdx, float targetFraction) {
  targetFraction = constrain(targetFraction, 0.0f, 1.0f);
  if (targetFraction <= 0.001f) return 0;

  uint8_t maxCurveVal = specData.payload.powerCurve[chIdx][19];
  if (maxCurveVal < 20) {
    return (uint16_t)constrain((int)(targetFraction * 400.0f + 0.5f), 1, 400);
  }

  float targetCurve = targetFraction * (float)maxCurveVal;
  float prevVal = 0.0f;
  for (int p = 0; p < 20; p++) {
    float curVal = (float)specData.payload.powerCurve[chIdx][p];
    if (curVal >= targetCurve) {
      float span = max(1.0f, curVal - prevVal);
      float fracInBin = constrain((targetCurve - prevVal) / span, 0.0f, 1.0f);
      float step025 = (float)(p * 20) + fracInBin * 20.0f;
      return (uint16_t)constrain((int)(step025 + 0.5f), 1, 400);
    }
    prevVal = curVal;
  }
  return 400;
}

float permilleToFluxFraction(uint8_t chIdx, uint16_t steps025) {
  if (steps025 == 0) return 0.0f;
  uint8_t maxCurveVal = specData.payload.powerCurve[chIdx][19];
  if (maxCurveVal < 20) return (float)steps025 / 400.0f;

  int bin = (steps025 - 1) / 20;
  bin = constrain(bin, 0, 19);
  float lowVal  = (bin == 0) ? 0.0f : (float)specData.payload.powerCurve[chIdx][bin - 1];
  float highVal = (float)specData.payload.powerCurve[chIdx][bin];
  float rem     = (float)(steps025 - bin * 20) / 20.0f;
  float interp  = lowVal + rem * (highVal - lowVal);
  return constrain(interp / (float)maxCurveVal, 0.001f, 1.0f);
}

void computeSpectrumCieXY(const uint16_t* spec12, bool isContWhite,
                          float* outX, float* outY, float* outSumY, uint8_t defIdx = 3) {
  const float* tabX = isContWhite ? kCieWhite_X : kCieRgb_X;
  const float* tabY = isContWhite ? kCieWhite_Y : kCieRgb_Y;
  const float* tabZ = isContWhite ? kCieWhite_Z : kCieRgb_Z;

  uint16_t maxV = 0;
  for (int w = 0; w < 10; w++) {
    if (spec12[w] > maxV) maxV = spec12[w];
  }
  uint16_t noiseFloor = isContWhite ? 0 : (maxV / 50);

  float X = 0.0f, Y = 0.0f, Z = 0.0f;
  for (int w = 0; w < 10; w++) {
    uint16_t rawV = spec12[w];
    float v = (rawV > noiseFloor) ? (float)(rawV - noiseFloor) : 0.0f;
    X += v * tabX[w];
    Y += v * tabY[w];
    Z += v * tabZ[w];
  }

  if (outSumY) *outSumY = max(1.0f, Y);
  float sum = X + Y + Z;
  if (sum > 0.01f) {
    *outX = X / sum;
    *outY = Y / sum;
  } else {
    const float defX[5] = {0.692f, 0.170f, 0.148f, 0.328f, 0.3127f};
    const float defY[5] = {0.305f, 0.745f, 0.042f, 0.344f, 0.3290f};
    uint8_t di = (defIdx < 5) ? defIdx : 3;
    *outX = defX[di];
    *outY = defY[di];
  }
}

void computeChannelCieXY(uint8_t chIdx, float* outX, float* outY, float* outSumY) {
  if (chIdx > 3) chIdx = 3;
  uint16_t specAligned[12];
  memcpy(specAligned, specData.ledSpectrum[chIdx], sizeof(specAligned));
  computeSpectrumCieXY(specAligned, (chIdx == 3), outX, outY, outSumY, chIdx);
}

uint16_t computeCctKelvinFromXY(float x, float y) {
  float denom = 0.1858f - y;
  if (fabsf(denom) < 1e-4f) denom = 1e-4f;
  float n   = (x - 0.3320f) / denom;
  float cct = 449.0f * n * n * n + 3525.0f * n * n + 6823.3f * n + 5520.33f;
  return (uint16_t)constrain((int)(cct + 0.5f), 1800, 15000);
}

uint16_t findChannelPeakNm(uint8_t chIdx, float* outPurityPct) {
  if (chIdx > 3) chIdx = 3;
  uint16_t maxV = 0;
  uint8_t  bestW = 0;
  for (int w = 0; w < 12; w++) {
    uint16_t v = specData.ledSpectrum[chIdx][w];
    if (v > maxV) { maxV = v; bestW = w; }
  }
  uint16_t noiseFloor = maxV / 40;
  uint32_t sumAll = 0;
  for (int w = 0; w < 12; w++) {
    uint16_t v = specData.ledSpectrum[chIdx][w];
    if (v > noiseFloor) sumAll += (v - noiseFloor);
  }
  if (sumAll == 0) {
    if (outPurityPct) *outPurityPct = 0.0f;
    const uint16_t defNm[4] = {640, 515, 450, 555};
    return defNm[chIdx];
  }
  uint32_t bandSum = (specData.ledSpectrum[chIdx][bestW] > noiseFloor) ? (specData.ledSpectrum[chIdx][bestW] - noiseFloor) : 0;
  if (bestW > 0  && specData.ledSpectrum[chIdx][bestW - 1] > noiseFloor) bandSum += (specData.ledSpectrum[chIdx][bestW - 1] - noiseFloor);
  if (bestW < 11 && specData.ledSpectrum[chIdx][bestW + 1] > noiseFloor) bandSum += (specData.ledSpectrum[chIdx][bestW + 1] - noiseFloor);
  if (outPurityPct) *outPurityPct = constrain((float)bandSum * 100.0f / (float)sumAll, 0.0f, 100.0f);
  return wavelengthNm[bestW];
}

// Geometria Sutherlanda-Hodgmana: dokładne pole (Area Ratio) i pokrycie (Coverage) dla sRGB / Adobe RGB / DCI-P3
float cieCross2D(const CiePt2D& a, const CiePt2D& b, const CiePt2D& p) {
  return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
}

float ciePolyArea(const CiePt2D* pts, int n) {
  if (n < 3) return 0.0f;
  float s = 0.0f;
  for (int i = 0; i < n; i++) {
    int j = (i + 1) % n;
    s += pts[i].x * pts[j].y - pts[j].x * pts[i].y;
  }
  return 0.5f * fabsf(s);
}

void computeGamutMetrics(const CiePt2D ledTriIn[3], const CiePt2D refTri[3],
                         float* outAreaRatioPct, float* outCoveragePct) {
  CiePt2D poly[12], outPoly[12];
  int n = 3;
  poly[0] = ledTriIn[0];
  poly[1] = ledTriIn[1];
  poly[2] = ledTriIn[2];
  if (cieCross2D(poly[0], poly[1], poly[2]) < 0.0f) {
    CiePt2D tmp = poly[1]; poly[1] = poly[2]; poly[2] = tmp;
  }

  float areaLed = ciePolyArea(poly, 3);
  float areaRef = max(1e-6f, ciePolyArea(refTri, 3));

  for (int e = 0; e < 3; e++) {
    CiePt2D A = refTri[e];
    CiePt2D B = refTri[(e + 1) % 3];
    int outN = 0;
    if (n == 0) break;
    for (int i = 0; i < n; i++) {
      CiePt2D S = poly[i];
      CiePt2D E = poly[(i + 1) % n];
      float dS  = cieCross2D(A, B, S);
      float dE  = cieCross2D(A, B, E);
      bool inS  = (dS >= 0.0f);
      bool inE  = (dE >= 0.0f);

      if (inS && inE) {
        if (outN < 12) outPoly[outN++] = E;
      } else if (inS && !inE) {
        float denom = dS - dE;
        if (fabsf(denom) > 1e-7f && outN < 12) {
          float t = dS / denom;
          outPoly[outN++] = {S.x + t * (E.x - S.x), S.y + t * (E.y - S.y)};
        }
      } else if (!inS && inE) {
        float denom = dS - dE;
        if (fabsf(denom) > 1e-7f && outN < 12) {
          float t = dS / denom;
          outPoly[outN++] = {S.x + t * (E.x - S.x), S.y + t * (E.y - S.y)};
        }
        if (outN < 12) outPoly[outN++] = E;
      }
    }
    n = outN;
    for (int i = 0; i < n; i++) poly[i] = outPoly[i];
  }

  float areaInter = ciePolyArea(poly, n);
  if (outAreaRatioPct) *outAreaRatioPct = (areaLed / areaRef) * 100.0f;
  if (outCoveragePct)  *outCoveragePct  = constrain((areaInter / areaRef) * 100.0f, 0.0f, 100.0f);
}

// ============================================================================
// KOMUNIKACJA ESP-NOW (SKAN 4x70s OKNO 3 + KALIBRACJA BIELI CO 0.1% OKNO 5)
// ============================================================================
const uint8_t* getTargetMac() {
  return unicastPeerAdded ? activePeerMac : broadcastMac;
}

void sendPacketToProbe(const SpectralPacket& pkt) {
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
    memcpy(newMac, probePeerMac, 6);
    peerMacDirty = false;
    dirty = true;
  }
  portEXIT_CRITICAL(&espNowMux);

  if (!dirty) return;

  uint32_t now = millis();
  if (lastRetryMs != 0 && (now - lastRetryMs < 200)) {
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

void sendProbeStepPacket(uint8_t ch, uint16_t stepIdx) {
  SpectralPacket pkt = {0};
  pkt.magic        = PROTO_MAGIC;
  pkt.msgType      = MSG_HEAD_SET_STEP;
  pkt.sweepChannel = ch;
  pkt.sweepStep    = stepIdx;
  portENTER_CRITICAL(&espNowMux);
  probeStepAcked   = false;
  portEXIT_CRITICAL(&espNowMux);
  sendPacketToProbe(pkt);
}

void sendLiveCalPacket(uint16_t stepIdx) {
  SpectralPacket pkt = {0};
  pkt.magic               = PROTO_MAGIC;
  pkt.msgType             = MSG_HEAD_LIVE_CAL;
  pkt.sweepChannel        = SWEEP_CH_RGB_WHITE;
  pkt.sweepStep           = stepIdx;
  pkt.liveCalMode         = kWhiteProfMode[liveCalProfRun];
  pkt.liveTargetPct       = (uint8_t)((liveCalTierRun + 1) * 10);
  pkt.targetX10000        = kWhiteTargetX10k[liveCalProfRun];
  pkt.targetY10000        = kWhiteTargetY10k[liveCalProfRun];
  pkt.rgbWhitePermille[0] = liveWorkRgb[0];
  pkt.rgbWhitePermille[1] = liveWorkRgb[1];
  pkt.rgbWhitePermille[2] = liveWorkRgb[2];
  portENTER_CRITICAL(&espNowMux);
  probeStepAcked = false;
  portEXIT_CRITICAL(&espNowMux);
  sendPacketToProbe(pkt);
}

void sendCommandToProbe(uint8_t msgType) {
  SpectralPacket pkt = {0};
  pkt.magic   = PROTO_MAGIC;
  pkt.msgType = msgType;
  sendPacketToProbe(pkt);
}

void abortLiveCal() {
  if (liveCalState == LCAL_IDLE) return;
  liveCalState = LCAL_IDLE;
  setExclusiveChannelPermille(SWEEP_CH_OFF, 0);
  sendCommandToProbe(MSG_CMD_ABORT_SWEEP);
  if (currentScreen == SCREEN_WHITE_CALIB) {
    drawMenuRow(WCL_START_CAL);
    drawMenuRow(WCL_RES_RGB);
    drawMenuRow(WCL_RES_INFO);
  } else if (currentScreen == SCREEN_WHITE_PLOT) {
    drawWhitePlotScreen(false);
  }
}

void startLiveWhiteCal(uint8_t profIdx, uint8_t tierIdx) {
  if (thermalLockout || profIdx >= WHITE_PROF_COUNT || tierIdx >= WHITE_TIER_COUNT) return;
  if (headSweepState != SWEEP_IDLE) {
    headSweepState = SWEEP_IDLE;
  }

  liveCalProfRun     = profIdx;
  liveCalTierRun     = tierIdx;
  liveCalLost        = false;
  liveCalNoProbe     = false;
  liveCalNoLight     = false;
  liveCalSensorFault = false;
  liveCalNoAckStreak = 0;
  liveCalConverged   = false;
  liveCalStep        = 0;
  liveCalTimer       = millis();

  liveWorkLuxX10  = 0;
  liveWorkCctK    = 0;
  liveWorkMeasX   = kWhiteTargetX10k[profIdx];
  liveWorkMeasY   = kWhiteTargetY10k[profIdx];
  liveWorkErr10k  = 9999;
  specData.qualityFlags &= (uint8_t)~QF_SAT_RGB_WHITE;
  memset(liveStepSpec, 0, sizeof(liveStepSpec));

  // v2.9: skala 1..1000 (np. próg 20% -> 200 kroków co 0.1%)
  uint16_t initSt = (uint16_t)((tierIdx + 1) * 100);
  if (whiteCalTbl[profIdx][tierIdx].valid) {
    liveWorkRgb[0] = whiteCalTbl[profIdx][tierIdx].rgb[0];
    liveWorkRgb[1] = whiteCalTbl[profIdx][tierIdx].rgb[1];
    liveWorkRgb[2] = whiteCalTbl[profIdx][tierIdx].rgb[2];
  } else {
    liveWorkRgb[0] = initSt;
    liveWorkRgb[1] = initSt;
    liveWorkRgb[2] = initSt;
  }

  liveCalState = LCAL_DARK_STEP;
  setExclusiveChannelPermille(SWEEP_CH_OFF, 0);
  sendLiveCalPacket(0); // Krok 0: pomiar tła z ciemną matrycą LED

  if (currentScreen == SCREEN_WHITE_CALIB) {
    drawMenuRow(WCL_START_CAL);
    drawMenuRow(WCL_RES_RGB);
    drawMenuRow(WCL_RES_INFO);
  }
}

void updateLiveCalTask(uint32_t now) {
  if (liveCalState == LCAL_IDLE) return;

  if (liveCalState == LCAL_DARK_STEP) {
    if (now - liveCalTimer >= SWEEP_DARK_STEP_MS) {
      bool acked = false;
      portENTER_CRITICAL(&espNowMux);
      acked = probeStepAcked;
      portEXIT_CRITICAL(&espNowMux);
      liveCalNoAckStreak = acked ? 0 : (uint8_t)(liveCalNoAckStreak + 1);

      liveCalTimer = now;
      liveCalState = LCAL_ACTIVE_STEP;
      liveCalStep  = 1;
      setRgbMixWhitePermille(liveWorkRgb[0], liveWorkRgb[1], liveWorkRgb[2]);
      sendLiveCalPacket(liveCalStep);
      if (currentScreen == SCREEN_WHITE_CALIB) {
        drawMenuRow(WCL_START_CAL);
        drawMenuRow(WCL_RES_RGB);
      }
    }
  } else if (liveCalState == LCAL_ACTIVE_STEP) {
    if (now - liveCalTimer >= SWEEP_STEP_MS) {
      bool acked = false;
      portENTER_CRITICAL(&espNowMux);
      acked = probeStepAcked;
      portEXIT_CRITICAL(&espNowMux);

      if (acked) {
        liveCalNoAckStreak = 0;
      } else {
        liveCalNoAckStreak++;
        if (liveCalNoAckStreak >= LIVE_CAL_MAX_NO_ACK) {
          liveCalState   = LCAL_IDLE;
          liveCalNoProbe = true;
          setExclusiveChannelPermille(SWEEP_CH_OFF, 0);
          sendCommandToProbe(MSG_CMD_ABORT_SWEEP);
          if (currentScreen == SCREEN_WHITE_CALIB) {
            drawMenuRow(WCL_START_CAL);
            drawMenuRow(WCL_RES_RGB);
            drawMenuRow(WCL_RES_INFO);
          } else if (currentScreen == SCREEN_WHITE_PLOT) {
            drawWhitePlotScreen(false);
          }
          return;
        }
      }

      if ((liveCalConverged && liveCalStep >= 24) || liveCalStep >= LIVE_CAL_MAX_STEPS) {
        setExclusiveChannelPermille(SWEEP_CH_OFF, 0);
        sendLiveCalPacket(999);
        liveCalState = LCAL_WAIT_RESULT;
        liveCalTimer = now;
        liveCalReqMs = now;
        if (currentScreen == SCREEN_WHITE_CALIB) drawMenuRow(WCL_START_CAL);
      } else {
        liveCalTimer = now;
        liveCalStep++;
        setRgbMixWhitePermille(liveWorkRgb[0], liveWorkRgb[1], liveWorkRgb[2]);
        sendLiveCalPacket(liveCalStep);
        if (currentScreen == SCREEN_WHITE_CALIB && (liveCalStep % 2 == 0)) {
          drawMenuRow(WCL_START_CAL);
          drawMenuRow(WCL_RES_RGB);
          drawMenuRow(WCL_RES_INFO);
        }
      }
    }
  } else if (liveCalState == LCAL_WAIT_RESULT) {
    if (now - liveCalReqMs >= 300 && (now - liveCalTimer < 2000)) {
      liveCalReqMs = now;
      sendLiveCalPacket(999);
    } else if (now - liveCalTimer >= 2000) {
      liveCalState = LCAL_IDLE;
      liveCalLost  = true;
      if (currentScreen == SCREEN_WHITE_CALIB) {
        drawMenuRow(WCL_START_CAL);
        drawMenuRow(WCL_RES_RGB);
        drawMenuRow(WCL_RES_INFO);
      }
    }
  }
}

void startNonBlockingSweep() {
  if (thermalLockout) return;
  if (liveCalState != LCAL_IDLE) abortLiveCal();
  sweepResultLost  = false;
  sweepNoProbe     = false;
  sweepNoAckStreak = 0;
  singleChPreview  = 0;
  headSweepState   = SWEEP_DARK_STEP;
  sweepCh          = SWEEP_CH_OFF;
  sweepStep        = 0;
  sweepStepTimer   = millis();

  setExclusiveChannelPermille(SWEEP_CH_OFF, 0);
  sendProbeStepPacket(SWEEP_CH_OFF, 0);
  if (currentScreen == SCREEN_SPECTRO_TEST) drawMenuRow(SPC_START_SWEEP);
}

void abortSweep() {
  headSweepState  = SWEEP_IDLE;
  singleChPreview = 0;
  if (liveCalState != LCAL_IDLE) liveCalState = LCAL_IDLE;
  setExclusiveChannelPermille(SWEEP_CH_OFF, 0);
  sendCommandToProbe(MSG_CMD_ABORT_SWEEP);
  if (currentScreen == SCREEN_SPECTRO_TEST) {
    drawMenuRow(SPC_START_SWEEP);
  } else if (currentScreen == SCREEN_WHITE_CALIB) {
    drawMenuRow(WCL_START_CAL);
    drawMenuRow(WCL_RES_RGB);
    drawMenuRow(WCL_RES_INFO);
  }
}

// Klasyczny skan 4-kanałowy R -> G -> B -> W (Okno 3) z kontrolą obecności sondy
void updateHeadSweepTask(uint32_t now) {
  if (headSweepState == SWEEP_IDLE) return;

  if (headSweepState == SWEEP_DARK_STEP) {
    if (now - sweepStepTimer >= SWEEP_DARK_STEP_MS) {
      bool acked = false;
      portENTER_CRITICAL(&espNowMux);
      acked = probeStepAcked;
      portEXIT_CRITICAL(&espNowMux);
      sweepNoAckStreak = acked ? 0 : (uint8_t)(sweepNoAckStreak + 1);

      sweepStepTimer = now;
      headSweepState = SWEEP_ACTIVE_STEP;
      sweepCh        = SWEEP_CH_RED;
      sweepStep      = 1;
      setExclusiveChannelPermille(sweepCh, sweepStep);
      sendProbeStepPacket(sweepCh, sweepStep);
      if (currentScreen == SCREEN_SPECTRO_TEST) drawMenuRow(SPC_START_SWEEP);
    }
  } else if (headSweepState == SWEEP_ACTIVE_STEP) {
    if (now - sweepStepTimer >= SWEEP_STEP_MS) {
      bool acked = false;
      portENTER_CRITICAL(&espNowMux);
      acked = probeStepAcked;
      portEXIT_CRITICAL(&espNowMux);

      if (acked) {
        sweepNoAckStreak = 0;
      } else {
        sweepNoAckStreak++;
        if (sweepNoAckStreak >= SWEEP_MAX_NO_ACK) {
          headSweepState = SWEEP_IDLE;
          sweepNoProbe   = true;
          setExclusiveChannelPermille(SWEEP_CH_OFF, 0);
          sendCommandToProbe(MSG_CMD_ABORT_SWEEP);
          if (currentScreen == SCREEN_SPECTRO_TEST) drawMenuRow(SPC_START_SWEEP);
          else if (currentScreen == SCREEN_SPECTRUM_PLOT) drawSpectrumGraphScreen(false);
          return;
        }
      }

      sweepStep++;
      if (sweepStep > 400) {
        sweepStep = 1;
        sweepCh++;
        setExclusiveChannelPermille(SWEEP_CH_OFF, 0);

        if (sweepCh > SWEEP_CH_WHITE) {
          sendProbeStepPacket(SWEEP_CH_OFF, 400);
          headSweepState  = SWEEP_WAIT_RESULT;
          sweepStepTimer  = now;
          lastResultReqMs = now;
        } else {
          headSweepState   = SWEEP_COOL_PAUSE;
          sweepStepTimer   = now;
          lastCoolUiTickMs = now;
        }
        if (currentScreen == SCREEN_SPECTRO_TEST) drawMenuRow(SPC_START_SWEEP);
        else if (currentScreen == SCREEN_SPECTRUM_PLOT) drawSpectrumGraphScreen(false);
      } else {
        sweepStepTimer = now;
        setExclusiveChannelPermille(sweepCh, sweepStep);
        sendProbeStepPacket(sweepCh, sweepStep);
        if (currentScreen == SCREEN_SPECTRO_TEST && (sweepStep % 2 == 0)) {
          drawMenuRow(SPC_START_SWEEP);
        }
      }
    }
  } else if (headSweepState == SWEEP_COOL_PAUSE) {
    if (now - sweepStepTimer >= SWEEP_COOL_MS) {
      sweepStepTimer   = now;
      sweepNoAckStreak = 0;
      headSweepState   = SWEEP_ACTIVE_STEP;
      setExclusiveChannelPermille(sweepCh, sweepStep);
      sendProbeStepPacket(sweepCh, sweepStep);
      if (currentScreen == SCREEN_SPECTRO_TEST) drawMenuRow(SPC_START_SWEEP);
      else if (currentScreen == SCREEN_SPECTRUM_PLOT) drawSpectrumGraphScreen(false);
    } else if (now - lastCoolUiTickMs >= 500) {
      lastCoolUiTickMs = now;
      if (currentScreen == SCREEN_SPECTRO_TEST) drawMenuRow(SPC_START_SWEEP);
      else if (currentScreen == SCREEN_SPECTRUM_PLOT) drawSpectrumGraphScreen(false);
    }
  } else if (headSweepState == SWEEP_WAIT_RESULT) {
    if (now - lastResultReqMs >= 300 && (now - sweepStepTimer < 2000)) {
      lastResultReqMs = now;
      sendProbeStepPacket(SWEEP_CH_OFF, 400);
    } else if (now - sweepStepTimer >= 2000) {
      headSweepState  = SWEEP_IDLE;
      sweepResultLost = true;
      if (currentScreen == SCREEN_SPECTRO_TEST) drawMenuRow(SPC_START_SWEEP);
    }
  }
}

#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
void onEspNowRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
  const uint8_t* srcMac = info->src_addr;
#else
void onEspNowRecv(const uint8_t* srcMac, const uint8_t* data, int len) {
#endif
  if (len != sizeof(SpectralPacket)) return;
  const SpectralPacket* rx = (const SpectralPacket*)data;
  if (rx->magic != PROTO_MAGIC) return;

  bool isFromProbe = (rx->msgType == MSG_PROBE_HELLO ||
                      rx->msgType == MSG_HEAD_STEP_ACK ||
                      rx->msgType == MSG_CMD_START_SWEEP ||
                      rx->msgType == MSG_CMD_ABORT_SWEEP ||
                      rx->msgType == MSG_SPECTRAL_RESULT ||
                      rx->msgType == MSG_LIVE_CAL_RESULT);
  if (!isFromProbe) return;

  portENTER_CRITICAL(&espNowMux);
  if (srcMac != NULL && memcmp(srcMac, probePeerMac, 6) != 0) {
    memcpy(probePeerMac, srcMac, 6);
    peerMacDirty = true;
  }

  probeConnected  = true;
  lastProbeSeenMs = millis();

  if (rx->msgType == MSG_PROBE_HELLO) {
    rxHelloBattSoc     = rx->battSocPct;
    rxHelloBattMv      = rx->battVoltageMv;
    rxHelloSensorFault = (rx->qualityFlags & QF_SENSOR_FAULT) != 0;
    probeHelloFlag     = true;
  } else if (rx->msgType == MSG_HEAD_STEP_ACK) {
    probeStepAcked    = true;
    rxAckQualityFlags = rx->qualityFlags;
    rxAckSweepCh      = rx->sweepChannel;
    rxAckLiveMode     = rx->liveCalMode;
    rxAckMixLuxX10    = rx->rgbMixLuxX10;
    rxAckMixCctK      = rx->rgbMixCctKelvin;
    rxAckMeasX10k     = rx->targetX10000;
    rxAckMeasY10k     = rx->targetY10000;
    rxAckErr10k       = rx->liveErrX10000;
    memcpy(rxAckStepSpec,    rx->payload.stepSpectrum, sizeof(rxAckStepSpec));
    memcpy(rxAckCalPermille, rx->calPermille,          sizeof(rxAckCalPermille));
    memcpy(rxAckRgbwPerm,    rx->rgbWhitePermille,     sizeof(rxAckRgbwPerm));
    if (rx->sweepChannel < 4) {
      memcpy(rxAckLedSpec, rx->ledSpectrum[rx->sweepChannel], sizeof(rxAckLedSpec));
    }
    liveStepPlotFlag = true;
  } else if (rx->msgType == MSG_CMD_START_SWEEP) {
    remoteSweepTrig = true;
  } else if (rx->msgType == MSG_CMD_ABORT_SWEEP) {
    remoteAbortTrig = true;
  } else if (rx->msgType == MSG_SPECTRAL_RESULT) {
    memcpy(&rxResultBuf, rx, sizeof(SpectralPacket));
    resultReadyFlag = true;
  } else if (rx->msgType == MSG_LIVE_CAL_RESULT) {
    memcpy(&rxLiveResultBuf, rx, sizeof(SpectralPacket));
    liveResultReadyFlag = true;
  }
  portEXIT_CRITICAL(&espNowMux);
}

void initEspNowHead() {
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
// EKRAN: [TABELE CIE] DLA OKNA 3 (4 STRONY: WHITE, RGB + GAMUT, FILM, CIEMNIA)
// ============================================================================
void drawGamutInfoScreen(bool fullClear) {
  if (fullClear) tft.fillScreen(ST77XX_BLACK);

  const char* pageTitlesPl[4] = {
    "1/4 CIE 1931: KANAL WHITE",
    "2/4 CIE 1931: MATRYCA RGB",
    "3/4 DANE DO SKANOW FILM",
    "4/4 ODBITKI / CIEMNIA"
  };
  const char* pageTitlesEn[4] = {
    "1/4 CIE 1931: WHITE CH.",
    "2/4 CIE 1931: RGB MATRIX",
    "3/4 FILM SCANNING DATA",
    "4/4 DARKROOM / PRINTS"
  };
  const char** pageTitles = uiLangEn ? pageTitlesEn : pageTitlesPl;

  tft.fillRect(0, 0, 320, 28, 0x10A2);
  tft.setCursor(8, 6);
  tft.setTextSize(2);
  tft.setTextColor(ST77XX_CYAN);
  tft.print(pageTitles[gamutPageMode]);

  tft.fillRect(0, 30, 320, 190, ST77XX_BLACK);

  float xR, yR, Y_R, xG, yG, Y_G, xB, yB, Y_B, xW, yW, Y_W;
  computeChannelCieXY(0, &xR, &yR, &Y_R);
  computeChannelCieXY(1, &xG, &yG, &Y_G);
  computeChannelCieXY(2, &xB, &yB, &Y_B);
  computeChannelCieXY(3, &xW, &yW, &Y_W);

  if (gamutPageMode == 0) {
    const int dx = 12, dy = 36, dw = 124, dh = 148;
    tft.drawRect(dx, dy, dw, dh, 0x4208);

    for (int i = 1; i <= 3; i++) {
      int gx = dx + (i * dw) / 4;
      int gy = dy + dh - (i * dh) / 4;
      tft.drawFastVLine(gx, dy + 1, dh - 2, 0x1082);
      tft.drawFastHLine(dx + 1, gy, dw - 2, 0x1082);
    }

    auto mapZoomX = [&](float x) -> int { return dx + constrain((int)((x - 0.24f) / 0.22f * dw), 3, dw - 3); };
    auto mapZoomY = [&](float y) -> int { return dy + dh - constrain((int)((y - 0.24f) / 0.22f * dh), 3, dh - 3); };

    const float bbX[6] = {0.4476f, 0.3804f, 0.3457f, 0.3324f, 0.3127f, 0.2937f};
    const float bbY[6] = {0.4074f, 0.3768f, 0.3585f, 0.3474f, 0.3290f, 0.3092f};
    for (int i = 0; i < 5; i++) {
      tft.drawLine(mapZoomX(bbX[i]), mapZoomY(bbY[i]),
                   mapZoomX(bbX[i + 1]), mapZoomY(bbY[i + 1]), 0x52AA);
    }

    int pD50x = mapZoomX(0.3457f), pD50y = mapZoomY(0.3585f);
    int pD55x = mapZoomX(0.3324f), pD55y = mapZoomY(0.3474f);
    int pD65x = mapZoomX(0.3127f), pD65y = mapZoomY(0.3290f);

    tft.fillCircle(pD50x, pD50y, 2, ST77XX_ORANGE);
    tft.fillCircle(pD55x, pD55y, 2, ST77XX_GREEN);
    tft.fillCircle(pD65x, pD65y, 2, ST77XX_CYAN);

    tft.setTextSize(1);
    tft.setTextColor(ST77XX_ORANGE); tft.setCursor(pD50x + 4, pD50y - 3); tft.print("D50");
    tft.setTextColor(ST77XX_GREEN);  tft.setCursor(pD55x + 4, pD55y - 3); tft.print("D55");
    tft.setTextColor(ST77XX_CYAN);   tft.setCursor(pD65x - 18, pD65y - 8); tft.print("D65");

    int lWx = mapZoomX(xW), lWy = mapZoomY(yW);
    tft.drawCircle(lWx, lWy, 5, ST77XX_WHITE);
    tft.drawFastHLine(lWx - 7, lWy, 15, ST77XX_YELLOW);
    tft.drawFastVLine(lWx, lWy - 7, 15, ST77XX_YELLOW);

    tft.setTextColor(0x7BEF);
    tft.setCursor(dx, dy + dh + 5);
    tft.print(tr("+:Pomiar White na tle D", "+:White meas. vs CIE D"));

    uint16_t cctW = (specData.calcCctKelvin > 0) ? specData.calcCctKelvin : computeCctKelvinFromXY(xW, yW);
    float duv  = (yW - (0.329f + 0.8f * (xW - 0.313f))) * 1000.0f;
    float dD65 = hypotf(xW - 0.3127f, yW - 0.3290f);
    float dD55 = hypotf(xW - 0.3324f, yW - 0.3474f);
    float dD50 = hypotf(xW - 0.3457f, yW - 0.3585f);

    int rx = 142;
    tft.setCursor(rx, 35);
    tft.setTextColor(ST77XX_WHITE);
    tft.print(tr("TABELA CIE 1931 WHITE:", "CIE 1931 WHITE TABLE:"));

    tft.setCursor(rx, 49);
    tft.setTextColor(ST77XX_YELLOW);
    tft.printf(tr("Punkt W: x=%.4f y=%.4f", "White  : x=%.4f y=%.4f"), xW, yW);

    tft.setCursor(rx, 62);
    tft.setTextColor(ST77XX_CYAN);
    tft.printf("CCT: %u K | Duv:%+.1f", cctW, duv);

    tft.setCursor(rx, 75);
    tft.setTextColor(0xBDF7);
    tft.printf(tr("Nat:%u.%ulx | PWM:%u.%02u%%", "Lux:%u.%ulx | PWM:%u.%02u%%"),
               specData.calcLuxX10 / 10, specData.calcLuxX10 % 10,
               specData.calPermille[3] / 4, (specData.calPermille[3] % 4) * 25);

    tft.drawFastHLine(rx, 88, 174, 0x4208);

    tft.setCursor(rx, 94);
    tft.setTextColor(ST77XX_WHITE);
    tft.print(tr("PUNKTY ILUMINANTOW CIE D:", "CIE D ILLUMINANT POINTS:"));

    tft.setCursor(rx, 108);
    tft.setTextColor(ST77XX_CYAN);
    tft.printf("D65(.313,.329) dXY=%.4f", dD65);

    tft.setCursor(rx, 122);
    tft.setTextColor(ST77XX_GREEN);
    tft.printf("D55(.332,.347) dXY=%.4f", dD55);

    tft.setCursor(rx, 136);
    tft.setTextColor(ST77XX_ORANGE);
    tft.printf("D50(.346,.359) dXY=%.4f", dD50);

    tft.drawFastHLine(rx, 150, 174, 0x4208);

    float wDeepRed = (float)specData.ledSpectrum[3][8] + specData.ledSpectrum[3][9];
    float wPeak555 = max(1.0f, (float)specData.ledSpectrum[3][6]);
    float criR9Pct = constrain((wDeepRed / wPeak555) * 92.0f, 0.0f, 100.0f);

    tft.setCursor(rx, 158);
    tft.setTextColor(criR9Pct >= 75.0f ? ST77XX_GREEN : ST77XX_ORANGE);
    tft.printf(tr("Pasmo R9 (640-690): %.0f%%", "R9 Band (640-690): %.0f%%"), criR9Pct);

    tft.setCursor(rx, 172);
    tft.setTextColor(0xBDF7);
    const char* closestD = (dD65 <= dD55 && dD65 <= dD50) ? tr("Blisko D65 (6500K)", "Near D65 (6500K)") :
                           ((dD55 <= dD50) ? tr("Blisko D55 (5500K)", "Near D55 (5500K)") : tr("Blisko D50 (5000K)", "Near D50 (5000K)"));
    tft.printf(tr("Profil: %s", "Match : %s"), closestD);

  } else if (gamutPageMode == 1) {
    // v2.9: Diagram CIE z sRGB, Adobe RGB oraz pełna tabela POLE / POKRYCIE (sRGB, Adobe RGB, DCI-P3)
    const int dx = 12, dy = 36, dw = 124, dh = 148;
    tft.drawRect(dx, dy, dw, dh, 0x4208);

    for (int i = 1; i <= 3; i++) {
      int gx = dx + (i * dw) / 4;
      int gy = dy + dh - (i * dh) / 4;
      tft.drawFastVLine(gx, dy + 1, dh - 2, 0x1082);
      tft.drawFastHLine(dx + 1, gy, dw - 2, 0x1082);
    }

    auto mapCieX = [&](float x) -> int { return dx + constrain((int)(x / 0.80f * dw), 2, dw - 2); };
    auto mapCieY = [&](float y) -> int { return dy + dh - constrain((int)(y / 0.90f * dh), 2, dh - 2); };

    // Trójkąt Adobe RGB (ciemnozielony)
    int aRx = mapCieX(0.640f), aRy = mapCieY(0.330f);
    int aGx = mapCieX(0.210f), aGy = mapCieY(0.710f);
    int aBx = mapCieX(0.150f), aBy = mapCieY(0.060f);
    tft.drawLine(aRx, aRy, aGx, aGy, 0x03E0);
    tft.drawLine(aGx, aGy, aBx, aBy, 0x03E0);
    tft.drawLine(aBx, aBy, aRx, aRy, 0x03E0);

    // Trójkąt sRGB (szary)
    int sRx = mapCieX(0.640f), sRy = mapCieY(0.330f);
    int sGx = mapCieX(0.300f), sGy = mapCieY(0.600f);
    int sBx = mapCieX(0.150f), sBy = mapCieY(0.060f);
    tft.drawLine(sRx, sRy, sGx, sGy, 0x52AA);
    tft.drawLine(sGx, sGy, sBx, sBy, 0x52AA);
    tft.drawLine(sBx, sBy, sRx, sRy, 0x52AA);

    // Trójkąt matrycy LED RGB
    int lRx = mapCieX(xR), lRy = mapCieY(yR);
    int lGx = mapCieX(xG), lGy = mapCieY(yG);
    int lBx = mapCieX(xB), lBy = mapCieY(yB);
    tft.drawLine(lRx, lRy, lGx, lGy, ST77XX_YELLOW);
    tft.drawLine(lGx, lGy, lBx, lBy, ST77XX_CYAN);
    tft.drawLine(lBx, lBy, lRx, lRy, ST77XX_MAGENTA);

    tft.fillCircle(lRx, lRy, 3, ST77XX_RED);
    tft.fillCircle(lGx, lGy, 3, ST77XX_GREEN);
    tft.fillCircle(lBx, lBy, 3, 0x5DFF);

    tft.setTextSize(1);
    tft.setTextColor(0x7BEF);
    tft.setCursor(dx, dy + dh + 5);
    tft.print(tr("Szary:sRGB Ziel:aRGB", "Gray:sRGB Grn:aRGB"));
    tft.setCursor(dx, dy + dh + 15);
    tft.setTextColor(0xBDF7);
    tft.print(tr("Kolor:Matryca LED", "Color:LED Matrix"));

    const CiePt2D ledTri[3]  = {{xR, yR}, {xG, yG}, {xB, yB}};
    const CiePt2D srgbTri[3] = {{0.640f, 0.330f}, {0.300f, 0.600f}, {0.150f, 0.060f}};
    const CiePt2D argbTri[3] = {{0.640f, 0.330f}, {0.210f, 0.710f}, {0.150f, 0.060f}};
    const CiePt2D p3Tri[3]   = {{0.680f, 0.320f}, {0.265f, 0.690f}, {0.150f, 0.060f}};

    float srgbArea, srgbCov, argbArea, argbCov, p3Area, p3Cov;
    computeGamutMetrics(ledTri, srgbTri, &srgbArea, &srgbCov);
    computeGamutMetrics(ledTri, argbTri, &argbArea, &argbCov);
    computeGamutMetrics(ledTri, p3Tri,   &p3Area,   &p3Cov);

    float sumLumY = max(1.0f, Y_R + Y_G + Y_B);
    float purR, purG, purB;
    uint16_t pkR = findChannelPeakNm(0, &purR);
    uint16_t pkG = findChannelPeakNm(1, &purG);
    uint16_t pkB = findChannelPeakNm(2, &purB);

    int rx = 142;
    tft.setCursor(rx, 34);
    tft.setTextColor(ST77XX_WHITE);
    tft.print(tr("CIE 1931 KANALY RGB (LumY%):", "CIE 1931 RGB CH. (LumY%):"));

    tft.setCursor(rx, 46);
    tft.setTextColor(ST77XX_RED);
    tft.printf("R:%.3f,%.3f %4.1f%% %3unm", xR, yR, (Y_R * 100.0f) / sumLumY, pkR);

    tft.setCursor(rx, 57);
    tft.setTextColor(ST77XX_GREEN);
    tft.printf("G:%.3f,%.3f %4.1f%% %3unm", xG, yG, (Y_G * 100.0f) / sumLumY, pkG);

    tft.setCursor(rx, 68);
    tft.setTextColor(0x5DFF);
    tft.printf("B:%.3f,%.3f %4.1f%% %3unm", xB, yB, (Y_B * 100.0f) / sumLumY, pkB);

    tft.drawFastHLine(rx, 79, 174, 0x4208);

    tft.setCursor(rx, 84);
    tft.setTextColor(0xBDF7);
    tft.print(tr("GAMUT     | POLE  | POKRYC.", "GAMUT     | AREA  | COVER."));

    tft.setCursor(rx, 96);
    tft.setTextColor(ST77XX_CYAN);
    tft.printf("sRGB      |%5.1f%% |%5.1f%%", srgbArea, srgbCov);

    tft.setCursor(rx, 108);
    tft.setTextColor(ST77XX_GREEN);
    tft.printf("Adobe RGB |%5.1f%% |%5.1f%%", argbArea, argbCov);

    tft.setCursor(rx, 120);
    tft.setTextColor(ST77XX_YELLOW);
    tft.printf("DCI-P3    |%5.1f%% |%5.1f%%", p3Area, p3Cov);

    tft.drawFastHLine(rx, 132, 174, 0x4208);

    tft.setCursor(rx, 138);
    tft.setTextColor(ST77XX_WHITE);
    tft.print(tr("CZYSTOSC WIDMA:", "SPECTRAL PURITY:"));

    tft.setCursor(rx, 149);
    tft.setTextColor(ST77XX_RED);   tft.printf("R:%3.0f%% ", purR);
    tft.setTextColor(ST77XX_GREEN); tft.printf("G:%3.0f%% ", purG);
    tft.setTextColor(0x5DFF);       tft.printf("B:%3.0f%%",  purB);

    tft.drawFastHLine(rx, 161, 174, 0x4208);
    tft.setCursor(rx, 167);
    tft.setTextColor(0xBDF7);
    tft.print(tr("BALANS STRUMIENIA 85%:", "85% FLUX BALANCE:"));
    tft.setCursor(rx, 179);
    tft.setTextColor(ST77XX_WHITE);
    tft.printf("R:%u.%02u G:%u.%02u B:%u.%02u",
               specData.calPermille[0] / 4, (specData.calPermille[0] % 4) * 25,
               specData.calPermille[1] / 4, (specData.calPermille[1] % 4) * 25,
               specData.calPermille[2] / 4, (specData.calPermille[2] % 4) * 25);

  } else if (gamutPageMode == 2) {
    float purR, purG, purB;
    uint16_t pkR = findChannelPeakNm(0, &purR);
    uint16_t pkG = findChannelPeakNm(1, &purG);
    uint16_t pkB = findChannelPeakNm(2, &purB);

    float wBlueSum  = (float)specData.ledSpectrum[3][1] + specData.ledSpectrum[3][2] + specData.ledSpectrum[3][3];
    float wGreenSum = (float)specData.ledSpectrum[3][4] + specData.ledSpectrum[3][5] + specData.ledSpectrum[3][6];
    float wRedSum   = (float)specData.ledSpectrum[3][7] + specData.ledSpectrum[3][8] + specData.ledSpectrum[3][9];
    float wbMulR    = (wRedSum > 1.0f)  ? (wGreenSum / wRedSum)  : 1.00f;
    float wbMulB    = (wBlueSum > 1.0f) ? (wGreenSum / wBlueSum) : 1.00f;

    float relTimeR  = Y_G / max(1.0f, Y_R);
    float relTimeB  = Y_G / max(1.0f, Y_B);

    tft.setTextSize(1);
    tft.setCursor(10, 35);
    tft.setTextColor(ST77XX_YELLOW);
    tft.print(tr("1. SEPARACJA BARWNIKOW FILMU (SKAN 3-PASS RGB):", "1. FILM DYE SEPARATION (3-PASS RGB SCAN):"));

    tft.setCursor(14, 49);
    tft.setTextColor(ST77XX_RED);
    tft.printf(tr("RED   Pik:%3unm | Czyst:%4.1f%% | Bal:%3u.%02u%%", "RED   Pk:%3unm  | Pur:%4.1f%%   | Bal:%3u.%02u%%"),
               pkR, purR, specData.calPermille[0] / 4, (specData.calPermille[0] % 4) * 25);

    tft.setCursor(14, 62);
    tft.setTextColor(ST77XX_GREEN);
    tft.printf(tr("GREEN Pik:%3unm | Czyst:%4.1f%% | Bal:%3u.%02u%%", "GREEN Pk:%3unm  | Pur:%4.1f%%   | Bal:%3u.%02u%%"),
               pkG, purG, specData.calPermille[1] / 4, (specData.calPermille[1] % 4) * 25);

    tft.setCursor(14, 75);
    tft.setTextColor(0x5DFF);
    tft.printf(tr("BLUE  Pik:%3unm | Czyst:%4.1f%% | Bal:%3u.%02u%%", "BLUE  Pk:%3unm  | Pur:%4.1f%%   | Bal:%3u.%02u%%"),
               pkB, purB, specData.calPermille[2] / 4, (specData.calPermille[2] % 4) * 25);

    tft.setCursor(14, 89);
    tft.setTextColor(0xBDF7);
    tft.printf(tr("Mnoznik czasu (100%% PWM): R=%.2fx G=1.00x B=%.2fx", "Exposure mult (100%% PWM): R=%.2fx G=1.00x B=%.2fx"), relTimeR, relTimeB);

    tft.drawFastHLine(10, 102, 300, 0x4208);

    tft.setCursor(10, 108);
    tft.setTextColor(ST77XX_YELLOW);
    tft.print(tr("2. KANAL WHITE BRIDGELUX (SKAN 1-PASS):", "2. WHITE BRIDGELUX CH. (1-PASS SCAN):"));

    tft.setCursor(14, 122);
    tft.setTextColor(ST77XX_WHITE);
    tft.printf("WB: R=%.2f G=1.00 B=%.2f | %uK | %u.%ulx",
               wbMulR, wbMulB, specData.calcCctKelvin,
               specData.calcLuxX10 / 10, specData.calcLuxX10 % 10);

    tft.drawFastHLine(10, 138, 300, 0x4208);
    tft.setCursor(10, 146);
    tft.setTextColor(ST77XX_CYAN);
    tft.print(tr("3. PROFILE BIELI Z RGB (OKNO 5 i 6, 0.1%):", "3. RGB WHITE PROFILES (WIN 5 & 6, 0.1%):"));
    tft.setCursor(14, 162);
    tft.setTextColor(0xBDF7);
    tft.printf("D50:%u/10  D55:%u/10  D65:%u/10  D75:%u/10",
               countCalibratedTiers(WPROF_D50), countCalibratedTiers(WPROF_D55),
               countCalibratedTiers(WPROF_D65), countCalibratedTiers(WPROF_D75));
    tft.setCursor(14, 178);
    tft.printf("3200K:%u/10  2856K:%u/10  C-41:%u/10  BAL:%u/10",
               countCalibratedTiers(WPROF_3200K), countCalibratedTiers(WPROF_2856K),
               countCalibratedTiers(WPROF_C41_FILM), countCalibratedTiers(WPROF_BAL_RGB));

  } else {
    float actBlueMax  = (float)specData.ledSpectrum[2][0] + specData.ledSpectrum[2][1] +
                        specData.ledSpectrum[2][2] + specData.ledSpectrum[2][3];
    float actGreenMax = (float)specData.ledSpectrum[1][4] + specData.ledSpectrum[1][5] +
                        specData.ledSpectrum[1][6];
    actBlueMax  = max(1.0f, actBlueMax);
    actGreenMax = max(1.0f, actGreenMax);

    uint16_t redPeak = 0;
    for (int w = 0; w < 12; w++) if (specData.ledSpectrum[0][w] > redPeak) redPeak = specData.ledSpectrum[0][w];
    uint16_t redFloor = redPeak / 22;

    float redLeakBlueGreen = 0.0f, redTotal = 1.0f;
    for (int w = 0; w < 12; w++) {
      uint16_t rv = specData.ledSpectrum[0][w];
      float cleanV = (rv > redFloor) ? (float)(rv - redFloor) : 0.0f;
      redTotal += cleanV;
      if (w <= 5) redLeakBlueGreen += cleanV;
    }
    float leakPct = (redLeakBlueGreen * 100.0f) / redTotal;

    tft.setTextSize(1);
    tft.setCursor(10, 36);
    tft.setTextColor(ST77XX_YELLOW);
    tft.printf(tr("TABELA MULTIGRADE B&W (Stosunek B/G = %.2f):", "MULTIGRADE B&W TABLE (B/G Ratio = %.2f):"), actBlueMax / actGreenMax);

    tft.setCursor(10, 50);
    tft.setTextColor(0xBDF7);
    tft.print(tr("Gradacja | GREEN (Miekki 0.25%)| BLUE (Twardy 0.25%)", "Grade    | GREEN (Soft 0.25%)  | BLUE (Hard 0.25%)"));
    tft.drawFastHLine(10, 60, 300, 0x4208);

    const char* gNamesPl[6] = {"Grad 00", "Grad  1", "Grad  2", "Grad  3", "Grad  4", "Grad  5"};
    const char* gNamesEn[6] = {"Grade00", "Grade 1", "Grade 2", "Grade 3", "Grade 4", "Grade 5"};
    const char** gNames = uiLangEn ? gNamesEn : gNamesPl;
    const float blueFrac[6] = {0.00f,     0.18f,     0.38f,     0.58f,     0.78f,     1.00f};

    float refActinic = min(actBlueMax, actGreenMax) * 0.90f;
    for (int g = 0; g < 6; g++) {
      float reqFluxFracB = constrain((refActinic * blueFrac[g]) / actBlueMax, 0.0f, 1.0f);
      float reqFluxFracG = constrain((refActinic * (1.0f - blueFrac[g])) / actGreenMax, 0.0f, 1.0f);

      uint16_t linPermB = (blueFrac[g] <= 0.001f) ? 0 : fluxFractionToPermille(2, reqFluxFracB);
      uint16_t linPermG = (blueFrac[g] >= 0.999f) ? 0 : fluxFractionToPermille(1, reqFluxFracG);

      int ry = 65 + g * 16;
      tft.setCursor(12, ry);
      tft.setTextColor(ST77XX_WHITE);
      tft.print(gNames[g]);

      tft.setCursor(82, ry);
      tft.setTextColor(ST77XX_GREEN);
      tft.printf("G: %3u.%02u%%", linPermG / 4, (linPermG % 4) * 25);

      tft.setCursor(195, ry);
      tft.setTextColor(0x5DFF);
      tft.printf("B: %3u.%02u%%", linPermB / 4, (linPermB % 4) * 25);
    }

    tft.drawFastHLine(10, 164, 300, 0x4208);
    tft.setCursor(10, 172);
    tft.setTextColor(ST77XX_CYAN);
    tft.print(tr("TEST KANALU RED JAKO LAMPY CIEMNIOWEJ B&W:", "RED CHANNEL SAFELIGHT TEST (B&W PAPER):"));

    tft.setCursor(12, 188);
    if (leakPct < 1.5f) {
      tft.setTextColor(ST77XX_GREEN);
      tft.printf(tr("Pasmo <550nm: %.2f%% -> BEZPIECZNY DLA PAPIERU", "Band <550nm: %.2f%% -> SAFE FOR B&W PAPER"), leakPct);
    } else {
      tft.setTextColor(ST77XX_RED);
      tft.printf(tr("Pasmo <550nm: %.2f%% -> ZASLON DIODY STATUSU!", "Band <550nm: %.2f%% -> MASK STATUS LEDS!"), leakPct);
    }
  }

  tft.drawFastHLine(0, 222, 320, 0x4208);
  tft.fillRect(0, 224, 320, 16, ST77XX_BLACK);
  tft.setCursor(6, 227);
  tft.setTextSize(1);
  tft.setTextColor(0x7BEF, ST77XX_BLACK);
  tft.print(tr("Enkoder: Strona (1-4) | SW1/SW2: Powrot", "Encoder: Page (1-4) | SW1/SW2: Back"));
}

// ============================================================================
// EKRAN WYKRESU WIDMA DLA OKNA 3 (6 WIDOKÓW: WSZYSTKIE, R, G, B, W, KRZYWE)
// ============================================================================
void drawSingleChannelBarsAndCurve(uint8_t chIdx, uint16_t lineCol) {
  const int gx = 28, gy = 38, gw = 280, gh = 148;
  bool useLive = (headSweepState == SWEEP_ACTIVE_STEP) && (chIdx == sweepCh);
  uint16_t srcSpec[12];
  if (useLive) memcpy(srcSpec, liveStepSpec, sizeof(srcSpec));
  else         memcpy(srcSpec, specData.ledSpectrum[chIdx], sizeof(srcSpec));

  uint16_t maxVal = 10;
  for (int w = 0; w < 12; w++) {
    if (srcSpec[w] > maxVal) maxVal = srcSpec[w];
  }

  int prevX = -1, prevY = -1;
  uint8_t peakWaveIdx = 0;
  uint16_t peakCounts = 0;

  for (int w = 0; w < 12; w++) {
    uint16_t val = srcSpec[w];
    if (val > peakCounts) { peakCounts = val; peakWaveIdx = w; }

    int cx = gx + 12 + w * 23;
    int barH = (int)(((uint32_t)val * (uint32_t)(gh - 12)) / maxVal);
    int cy = (gy + gh) - barH;

    if (barH > 0) {
      tft.fillRect(cx - 5, cy, 10, barH, waveBarColors[w]);
      tft.drawRect(cx - 5, cy, 10, barH, ST77XX_WHITE);
    }

    if (prevX >= 0) {
      tft.drawLine(prevX, prevY, cx, cy, lineCol);
      tft.drawLine(prevX, prevY - 1, cx, cy - 1, lineCol);
    }
    prevX = cx;
    prevY = cy;
  }

  tft.setCursor(gx + 6, gy + 4);
  tft.setTextSize(1);
  bool chSat = (specData.qualityFlags & (1u << chIdx)) != 0;
  tft.setTextColor(chSat ? ST77XX_RED : ST77XX_WHITE, ST77XX_BLACK);
  char infoBuf[48];
  snprintf(infoBuf, sizeof(infoBuf), tr("%sPik:%unm (%u) Skala:0..%u %s", "%sPeak:%unm (%u) Scale:0..%u %s"),
           useLive ? "[LIVE] " : "", wavelengthNm[peakWaveIdx], peakCounts, maxVal, chSat ? "[SAT!]" : "");
  tft.print(infoBuf);
}

void drawAllFourChannelsOverlay() {
  const int gx = 28, gy = 38, gw = 280, gh = 148;
  uint16_t maxVal = 10;
  for (int c = 0; c < 4; c++) {
    for (int w = 0; w < 12; w++) {
      if (specData.ledSpectrum[c][w] > maxVal) maxVal = specData.ledSpectrum[c][w];
    }
  }

  const uint16_t chCols[4] = {ST77XX_RED, ST77XX_GREEN, 0x5DFF, ST77XX_WHITE};
  for (int c = 0; c < 4; c++) {
    int prevX = -1, prevY = -1;
    for (int w = 0; w < 12; w++) {
      uint16_t val = specData.ledSpectrum[c][w];
      int cx = gx + 12 + w * 23;
      int barH = (int)(((uint32_t)val * (uint32_t)(gh - 12)) / maxVal);
      int cy = (gy + gh) - barH;

      tft.fillCircle(cx, cy, 2, chCols[c]);
      if (prevX >= 0) {
        tft.drawLine(prevX, prevY, cx, cy, chCols[c]);
        tft.drawLine(prevX, prevY + 1, cx, cy + 1, chCols[c]);
      }
      prevX = cx;
      prevY = cy;
    }
  }

  tft.setCursor(gx + 6, gy + 4);
  tft.setTextSize(1);
  if (specData.qualityFlags & QF_SAT_ANY) {
    tft.setTextColor(ST77XX_RED, ST77XX_BLACK);
    tft.print(tr("Nasycenie ADC - zrekonstruowano z kroku lin.", "ADC saturation - reconstructed from lin. step"));
  } else {
    tft.setTextColor(0xBDF7, ST77XX_BLACK);
    tft.print(tr("Legenda: RED, GREEN, BLUE, WHITE (Bridgelux)", "Legend: RED, GREEN, BLUE, WHITE (Bridgelux)"));
  }
}

void drawThermalPowerCurves() {
  const int gx = 28, gy = 38, gw = 280, gh = 148;
  const uint16_t chCols[4] = {ST77XX_RED, ST77XX_GREEN, 0x5DFF, ST77XX_WHITE};

  for (int c = 0; c < 4; c++) {
    int prevX = gx;
    int prevY = gy + gh;
    for (int p = 0; p < 20; p++) {
      uint8_t v = specData.payload.powerCurve[c][p];
      int cx = gx + ((p + 1) * (gw - 10)) / 20;
      int cy = (gy + gh) - (((int)v * (gh - 14)) / 255);
      tft.drawLine(prevX, prevY, cx, cy, chCols[c]);
      tft.fillCircle(cx, cy, 2, chCols[c]);
      prevX = cx;
      prevY = cy;
    }
  }

  tft.setCursor(gx + 6, gy + 4);
  tft.setTextSize(1);
  tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
  tft.print(tr("Liniowosc i dryft (0.25->100%, 70s/kan)", "Linearity & drift (0.25->100%, 70s/ch)"));
}

void drawSpectrumGraphScreen(bool fullClear) {
  if (fullClear) tft.fillScreen(ST77XX_BLACK);

  const char* viewTitlesPl[6] = {
    "WIDMO: WSZYSTKIE 4 LED",
    "WIDMO: KANAL RED",
    "WIDMO: KANAL GREEN",
    "WIDMO: KANAL BLUE",
    "WIDMO: WHITE BRIDGELUX",
    "KRZYWE MOCY 0-100% (70s)"
  };
  const char* viewTitlesEn[6] = {
    "SPECTRUM: ALL 4 LEDS",
    "SPECTRUM: RED CHANNEL",
    "SPECTRUM: GREEN CH.",
    "SPECTRUM: BLUE CHANNEL",
    "SPECTRUM: WHITE CRI",
    "POWER CURVES 0-100% 70s"
  };
  const char** viewTitles = uiLangEn ? viewTitlesEn : viewTitlesPl;
  tft.fillRect(0, 0, 320, 28, 0x10A2);
  tft.setCursor(8, 6);
  tft.setTextSize(2);
  tft.setTextColor(ST77XX_CYAN);
  tft.print(viewTitles[plotViewMode]);

  const int gx = 28, gy = 38, gw = 280, gh = 148;
  tft.fillRect(0, gy, gx, gh, ST77XX_BLACK);
  tft.fillRect(gx + gw, gy, 320 - (gx + gw), gh, ST77XX_BLACK);
  tft.fillRect(gx, gy, gw, gh, ST77XX_BLACK);
  tft.drawRect(gx, gy, gw, gh, 0x4208);

  for (int s = 1; s <= 3; s++) {
    int sy = gy + (gh * s) / 4;
    for (int x = gx + 4; x < gx + gw - 4; x += 6) {
      tft.drawPixel(x, sy, 0x2104);
    }
  }

  tft.setTextSize(1);
  tft.setTextColor(0x7BEF);
  tft.setCursor(2, gy + 2);          tft.print("100");
  tft.setCursor(8, gy + gh / 2 - 3); tft.print("50");
  tft.setCursor(14, gy + gh - 7);    tft.print("0");

  tft.fillRect(0, gy + gh + 2, 320, 32, ST77XX_BLACK);
  if (plotViewMode < 5) {
    for (int w = 0; w < 12; w++) {
      int cx = gx + 12 + w * 23;
      tft.drawFastVLine(cx, gy + gh, 3, waveBarColors[w]);
      int ly = (w % 2 == 0) ? (gy + gh + 5) : (gy + gh + 15);
      tft.setCursor(cx - 8, ly);
      tft.setTextColor(waveBarColors[w]);
      tft.print(waveShortLbl[w]);
    }
  } else {
    for (int p = 0; p <= 100; p += 20) {
      int cx = gx + (p * (gw - 10)) / 100;
      tft.setCursor(cx - 6, gy + gh + 6);
      tft.setTextColor(0xBDF7);
      tft.printf("%d%%", p);
    }
  }

  if (plotViewMode == 0)      drawAllFourChannelsOverlay();
  else if (plotViewMode == 1) drawSingleChannelBarsAndCurve(0, ST77XX_RED);
  else if (plotViewMode == 2) drawSingleChannelBarsAndCurve(1, ST77XX_GREEN);
  else if (plotViewMode == 3) drawSingleChannelBarsAndCurve(2, 0x5DFF);
  else if (plotViewMode == 4) drawSingleChannelBarsAndCurve(3, ST77XX_WHITE);
  else if (plotViewMode == 5) drawThermalPowerCurves();

  tft.drawFastHLine(0, 222, 320, 0x4208);
  tft.fillRect(0, 224, 320, 16, ST77XX_BLACK);
  tft.setCursor(6, 227);
  tft.setTextSize(1);
  const char* chN[] = {"RED", "GRN", "BLU", "WHT"};
  if (headSweepState == SWEEP_COOL_PAUSE) {
    uint32_t el = millis() - sweepStepTimer;
    uint32_t remSec = (el < SWEEP_COOL_MS) ? ((SWEEP_COOL_MS - el + 999) / 1000) : 0;
    tft.setTextColor(ST77XX_CYAN, ST77XX_BLACK);
    tft.printf(tr("CHLODZENIE LED -> %s za %lus | SW1:Powrot",
                  "LED COOLDOWN -> %s in %lus | SW1:Back"),
               sweepCh < 4 ? chN[sweepCh] : tr("KONIEC", "END"), remSec);
  } else if (headSweepState != SWEEP_IDLE) {
    tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
    tft.printf(tr("POMIAR: %s %u.%02u%% | Enk:Widok | SW1:Wroc",
                  "SWEEP: %s %u.%02u%% | Enc:View | SW1:Back"),
               sweepCh < 4 ? chN[sweepCh] : tr("TLO", "DARK"), sweepStep / 4, (sweepStep % 4) * 25);
  } else if (sweepNoProbe) {
    tft.setTextColor(ST77XX_RED, ST77XX_BLACK);
    tft.print(tr("PRZERWANO: BRAK SONDY! | SW1/SW2: Powrot",
                 "ABORTED: NO PROBE! | SW1/SW2: Back"));
  } else {
    tft.setTextColor(0x7BEF, ST77XX_BLACK);
    tft.print(tr("Enkoder: Widok (1-6) | SW1/SW2: Powrot",
                 "Encoder: View (1-6) | SW1/SW2: Back"));
  }
}

// ============================================================================
// DEDYKOWANY WYKRES WIDMA I ZOOM CIE 1931 DLA PROFILI BIELI Z RGB (v2.9: 0.1%)
// ============================================================================
void drawWhitePlotScreen(bool fullClear) {
  if (fullClear) tft.fillScreen(ST77XX_BLACK);

  uint8_t pIdx = (whitePlotReturn == SCREEN_WHITE_USE) ? (uint8_t)wUseProfIdx : (uint8_t)wCalProfIdx;
  int32_t tSel = (whitePlotReturn == SCREEN_WHITE_USE) ? wUseTierIdx : wCalTierIdx;
  if (tSel < 0) tSel = findNearestCalibratedTier(pIdx, 0);
  if (tSel < 0) tSel = 0;
  uint8_t tIdx = (uint8_t)constrain(tSel, (int32_t)0, (int32_t)(WHITE_TIER_COUNT - 1));

  bool isLiveNow = (liveCalState == LCAL_ACTIVE_STEP) &&
                   (pIdx == liveCalProfRun) && (tIdx == liveCalTierRun);
  const WhiteCalSlot& slot = whiteCalTbl[pIdx][tIdx];
  bool hasData = isLiveNow || (slot.valid != 0);

  tft.fillRect(0, 0, 320, 28, 0x10A2);
  tft.setCursor(8, 6);
  tft.setTextSize(2);
  tft.setTextColor(ST77XX_CYAN);
  char hdr[34];
  snprintf(hdr, sizeof(hdr), "%s %u%% %s",
           kWhiteProfShort[pIdx], (unsigned)((tIdx + 1) * 10),
           (whitePlotSubView == 0) ? tr("[WIDMO 1/2]", "[SPEC 1/2]") : "[CIE 2/2]");
  tft.print(hdr);

  tft.fillRect(0, 30, 320, 190, ST77XX_BLACK);

  if (!hasData) {
    tft.setCursor(32, 95);
    tft.setTextSize(2);
    tft.setTextColor(ST77XX_YELLOW);
    tft.print(tr("PROG NIEKALIBROWANY", "TIER NOT CALIBRATED"));
    tft.setCursor(36, 125);
    tft.setTextSize(1);
    tft.setTextColor(0xBDF7);
    tft.print(tr("Uruchom [KALIBRUJ] w oknie 5, aby zapisac.",
                 "Run [CALIBRATE] in Window 5 to save."));
  } else if (whitePlotSubView == 0) {
    // WIDOK 1/2: 12-KANAŁOWE WIDMO BIELI Z RGB
    const int gx = 28, gy = 38, gw = 280, gh = 148;
    tft.drawRect(gx, gy, gw, gh, 0x4208);

    for (int s = 1; s <= 3; s++) {
      int sy = gy + (gh * s) / 4;
      for (int x = gx + 4; x < gx + gw - 4; x += 6) tft.drawPixel(x, sy, 0x2104);
    }

    tft.setTextSize(1);
    tft.setTextColor(0x7BEF);
    tft.setCursor(2, gy + 2);          tft.print("100");
    tft.setCursor(8, gy + gh / 2 - 3); tft.print("50");
    tft.setCursor(14, gy + gh - 7);    tft.print("0");

    uint16_t srcSpec[12];
    if (isLiveNow) memcpy(srcSpec, liveStepSpec, sizeof(srcSpec));
    else           memcpy(srcSpec, slot.spec, sizeof(srcSpec));
    uint16_t maxVal = 10;
    for (int w = 0; w < 12; w++) if (srcSpec[w] > maxVal) maxVal = srcSpec[w];

    int prevX = -1, prevY = -1;
    for (int w = 0; w < 12; w++) {
      int cx = gx + 12 + w * 23;
      int barH = (int)(((uint32_t)srcSpec[w] * (uint32_t)(gh - 14)) / maxVal);
      int cy = (gy + gh) - barH;
      if (barH > 0) {
        tft.fillRect(cx - 5, cy, 10, barH, waveBarColors[w]);
        tft.drawRect(cx - 5, cy, 10, barH, ST77XX_WHITE);
      }
      if (prevX >= 0) {
        tft.drawLine(prevX, prevY, cx, cy, ST77XX_CYAN);
        tft.drawLine(prevX, prevY - 1, cx, cy - 1, ST77XX_CYAN);
      }
      prevX = cx;
      prevY = cy;

      tft.drawFastVLine(cx, gy + gh, 3, waveBarColors[w]);
      int ly = (w % 2 == 0) ? (gy + gh + 5) : (gy + gh + 15);
      tft.setCursor(cx - 8, ly);
      tft.setTextColor(waveBarColors[w]);
      tft.print(waveShortLbl[w]);
    }

    uint16_t rgbShow[3];
    if (isLiveNow) memcpy(rgbShow, liveWorkRgb, sizeof(rgbShow));
    else           memcpy(rgbShow, slot.rgb, sizeof(rgbShow));
    uint16_t cctShow = isLiveNow ? liveWorkCctK   : slot.cctK;
    uint16_t luxShow = isLiveNow ? liveWorkLuxX10 : slot.luxX10;
    uint16_t errShow = isLiveNow ? liveWorkErr10k : slot.err10k;
    bool satShow     = isLiveNow ? ((specData.qualityFlags & QF_SAT_RGB_WHITE) != 0)
                                 : ((slot.flags & QF_SAT_RGB_WHITE) != 0);

    tft.setCursor(gx + 4, gy + 4);
    tft.setTextColor(satShow ? ST77XX_RED : ST77XX_WHITE, ST77XX_BLACK);
    if (isLiveNow && cctShow == 0) {
      tft.print(tr("[LIVE] DOSTRAJANIE GAIN / BRAK SYGN.", "[LIVE] TUNING GAIN / NO SIGNAL"));
    } else if (kWhiteProfMode[pIdx] == LIVECAL_MODE_BAL_RGB) {
      tft.printf(tr("%sR%u.%u G%u.%u B%u.%u Bl:%u.%u%% %s", "%sR%u.%u G%u.%u B%u.%u Er:%u.%u%% %s"),
                 isLiveNow ? "[LIVE]" : "",
                 rgbShow[0] / 10, rgbShow[0] % 10,
                 rgbShow[1] / 10, rgbShow[1] % 10,
                 rgbShow[2] / 10, rgbShow[2] % 10,
                 errShow / 100, (errShow % 100) / 10,
                 satShow ? "[SAT!]" : "");
    } else {
      tft.printf("%s%uK %u.%ulx dXY=.%04u %s",
                 isLiveNow ? "[LIVE] " : "", cctShow, luxShow / 10, luxShow % 10,
                 errShow, satShow ? "[SAT!]" : "");
    }
  } else {
    // WIDOK 2/2: ZOOM CIE 1931 (0.22..0.48) Z PUNKTEM CELU I ZMIERZONYM (SKALA 0.1%)
    const int dx = 12, dy = 36, dw = 124, dh = 148;
    tft.drawRect(dx, dy, dw, dh, 0x4208);

    for (int i = 1; i <= 3; i++) {
      int gx = dx + (i * dw) / 4;
      int gy = dy + dh - (i * dh) / 4;
      tft.drawFastVLine(gx, dy + 1, dh - 2, 0x1082);
      tft.drawFastHLine(dx + 1, gy, dw - 2, 0x1082);
    }

    auto mapZ_X = [&](float x) -> int { return dx + constrain((int)((x - 0.22f) / 0.26f * dw), 3, dw - 3); };
    auto mapZ_Y = [&](float y) -> int { return dy + dh - constrain((int)((y - 0.22f) / 0.26f * dh), 3, dh - 3); };

    const float bbX[6] = {0.4476f, 0.4234f, 0.3457f, 0.3324f, 0.3127f, 0.2990f};
    const float bbY[6] = {0.4074f, 0.3990f, 0.3585f, 0.3474f, 0.3290f, 0.3149f};
    for (int i = 0; i < 5; i++) {
      tft.drawLine(mapZ_X(bbX[i]), mapZ_Y(bbY[i]), mapZ_X(bbX[i + 1]), mapZ_Y(bbY[i + 1]), 0x52AA);
    }

    float tx = (float)kWhiteTargetX10k[pIdx] / 10000.0f;
    float ty = (float)kWhiteTargetY10k[pIdx] / 10000.0f;
    float mx = (float)(isLiveNow ? liveWorkMeasX : slot.measX) / 10000.0f;
    float my = (float)(isLiveNow ? liveWorkMeasY : slot.measY) / 10000.0f;

    int pTx = mapZ_X(tx), pTy = mapZ_Y(ty);
    int pMx = mapZ_X(mx), pMy = mapZ_Y(my);

    tft.drawRect(pTx - 4, pTy - 4, 9, 9, ST77XX_YELLOW);
    tft.drawFastHLine(pMx - 6, pMy, 13, ST77XX_CYAN);
    tft.drawFastVLine(pMx, pMy - 6, 13, ST77XX_CYAN);
    tft.fillCircle(pMx, pMy, 2, ST77XX_WHITE);

    tft.setTextSize(1);
    tft.setTextColor(0x7BEF);
    tft.setCursor(dx, dy + dh + 5);
    tft.print(tr("Zolty:Cel | Cyjan:Pom", "Yel:Target | Cyn:Meas"));

    uint16_t rgbShow[3];
    if (isLiveNow) memcpy(rgbShow, liveWorkRgb, sizeof(rgbShow));
    else           memcpy(rgbShow, slot.rgb, sizeof(rgbShow));
    uint16_t cctShow = isLiveNow ? liveWorkCctK   : slot.cctK;
    uint16_t luxShow = isLiveNow ? liveWorkLuxX10 : slot.luxX10;
    uint16_t errShow = isLiveNow ? liveWorkErr10k : slot.err10k;
    bool satShow     = isLiveNow ? ((specData.qualityFlags & QF_SAT_RGB_WHITE) != 0)
                                 : ((slot.flags & QF_SAT_RGB_WHITE) != 0);

    int rx = 142;
    tft.setCursor(rx, 36);
    tft.setTextColor(ST77XX_WHITE);
    tft.printf(tr("PROFIL: %s", "PROFILE: %s"), getWhiteProfName(pIdx));

    tft.setCursor(rx, 50);
    tft.setTextColor(ST77XX_YELLOW);
    tft.printf(tr("Cel: x=%.4f y=%.4f", "Tgt: x=%.4f y=%.4f"), tx, ty);

    tft.setCursor(rx, 63);
    tft.setTextColor(ST77XX_CYAN);
    tft.printf(tr("Pom: x=%.4f y=%.4f", "Mes: x=%.4f y=%.4f"), mx, my);

    tft.setCursor(rx, 77);
    bool errOk = (kWhiteProfMode[pIdx] == LIVECAL_MODE_BAL_RGB) ? (errShow <= 200) : (errShow <= 40);
    tft.setTextColor(satShow ? ST77XX_RED : (errOk ? ST77XX_GREEN : ST77XX_ORANGE));
    if (satShow) {
      tft.print(tr("UWAGA: NASYCENIE [SAT!]", "WARN: SATURATION [SAT!]"));
    } else if (kWhiteProfMode[pIdx] == LIVECAL_MODE_BAL_RGB) {
      tft.printf(tr("Blad balansu: %u.%02u%%", "Balance err : %u.%02u%%"), errShow / 100, errShow % 100);
    } else {
      tft.printf(tr("Odchylka dXY: %.4f", "Error dXY   : %.4f"), (float)errShow / 10000.0f);
    }

    tft.drawFastHLine(rx, 90, 174, 0x4208);

    tft.setCursor(rx, 97);
    tft.setTextColor(ST77XX_WHITE);
    tft.printf("CCT: %u K | %u.%u lx", cctShow, luxShow / 10, luxShow % 10);

    tft.setCursor(rx, 113);
    tft.setTextColor(ST77XX_RED);
    tft.printf("RED  : %3u.%u%% (11b:%lu)", rgbShow[0] / 10, rgbShow[0] % 10, permille01ToDuty(1, rgbShow[0]));

    tft.setCursor(rx, 127);
    tft.setTextColor(ST77XX_GREEN);
    tft.printf("GREEN: %3u.%u%% (11b:%lu)", rgbShow[1] / 10, rgbShow[1] % 10, permille01ToDuty(2, rgbShow[1]));

    tft.setCursor(rx, 141);
    tft.setTextColor(0x5DFF);
    tft.printf("BLUE : %3u.%u%% (11b:%lu)", rgbShow[2] / 10, rgbShow[2] % 10, permille01ToDuty(3, rgbShow[2]));

    tft.drawFastHLine(rx, 155, 174, 0x4208);
    float avgPct = (float)(rgbShow[0] + rgbShow[1] + rgbShow[2]) / 30.0f;
    tft.setCursor(rx, 163);
    tft.setTextColor(0xBDF7);
    tft.printf(tr("Srednia RGB: %.1f%% (Cel %u%%)", "Avg RGB: %.1f%% (Tgt %u%%)"), avgPct, (unsigned)((tIdx + 1) * 10));

    tft.setCursor(rx, 177);
    tft.setTextColor(0x7BEF);
    tft.printf(tr("Sufit R:%u%% G:%u%% B:%u%%", "Limit R:%u%% G:%u%% B:%u%%"), channelCeilingPct[1], channelCeilingPct[2], channelCeilingPct[3]);
  }

  tft.drawFastHLine(0, 222, 320, 0x4208);
  tft.fillRect(0, 224, 320, 16, ST77XX_BLACK);
  tft.setCursor(6, 227);
  tft.setTextSize(1);
  if (isLiveNow) {
    tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
    tft.printf(tr("KALIBRACJA 0.1%%: %u/%u | Enk:Widok | SW1:Wroc",
                  "CALIB 0.1%%: %u/%u | Enc:View | SW1:Back"), liveCalStep, LIVE_CAL_MAX_STEPS);
  } else if (liveCalNoProbe) {
    tft.setTextColor(ST77XX_RED, ST77XX_BLACK);
    tft.print(tr("PRZERWANO: BRAK SONDY! | SW1/SW2: Powrot",
                 "ABORTED: NO PROBE! | SW1/SW2: Back"));
  } else if (liveCalSensorFault) {
    tft.setTextColor(ST77XX_RED, ST77XX_BLACK);
    tft.print(tr("PRZERWANO: BLAD CZUJNIKA | SW1/SW2: Powrot",
                 "ABORTED: SENSOR FAULT! | SW1/SW2: Back"));
  } else if (liveCalNoLight) {
    tft.setTextColor(ST77XX_RED, ST77XX_BLACK);
    tft.print(tr("PRZERWANO: BRAK SWIATLA! | SW1/SW2: Powrot",
                 "ABORTED: NO LIGHT! | SW1/SW2: Back"));
  } else {
    tft.setTextColor(0x7BEF, ST77XX_BLACK);
    tft.print(tr("Enkoder: Widmo / CIE | SW1/SW2: Powrot",
                 "Encoder: Spectrum / CIE | SW1/SW2: Back"));
  }
}

// ============================================================================
// FUNKCJE PERYFERIÓW, PAMIĘCI NVS I ARBITRAŻU UART TMC2209
// ============================================================================
void recalcTotalPitch() {
  calibratedPitchSteps = calibratedFrameSteps + calibratedGapSteps;
  if (calibratedPitchSteps < 10) calibratedPitchSteps = 10;
}

int32_t calcOptimalSpeedForPitch(int32_t pitchSteps) {
  int32_t targetHz  = (pitchSteps * 10) / 11;
  int32_t maxSafeHz = min((int32_t)TMC_MAX_STEP_HZ, (int32_t)microstepTable[mstepIdx] * 650L);
  int32_t minSafeHz = max((int32_t)150,             (int32_t)microstepTable[mstepIdx] * 35L);
  minSafeHz = min(minSafeHz, maxSafeHz);
  return constrain(targetHz, minSafeHz, maxSafeHz);
}

void saveCalibrationToNVS() {
  recalcTotalPitch();
  prefs.putInt("frameSteps",  calibratedFrameSteps);
  prefs.putInt("gapSteps",    calibratedGapSteps);
  prefs.putInt("pitchSteps",  calibratedPitchSteps);
  prefs.putChar("frameDir",   calibratedDir);
  prefs.putInt("speedHz",     tmcSpeedHz);
  prefs.putUChar("mstep",     (uint8_t)mstepIdx);
  prefs.putInt("pwmFreq",     pwmFreqHz);
  prefs.putUChar("ceilPctW",  channelCeilingPct[0]);
  prefs.putUChar("ceilPctR",  channelCeilingPct[1]);
  prefs.putUChar("ceilPctG",  channelCeilingPct[2]);
  prefs.putUChar("ceilPctB",  channelCeilingPct[3]);
  prefs.putBool("langEn",     uiLangEn);
  nvsDirty = false;
}

void markCalibDirty() {
  nvsDirty   = true;
  nvsDirtyAt = millis();
}

void IRAM_ATTR onAuxPwmTimer(void* arg) {
  AuxPwmChannel* ch = (AuxPwmChannel*)arg;
  if (ch->mode != 2) return;
  ch->pinState = !ch->pinState;
  digitalWrite(ch->pin, ch->pinState ? HIGH : LOW);
  uint64_t nextDelay = ch->pinState ? ch->onTimeUs : ch->offTimeUs;
  if (nextDelay < 20) nextDelay = 20;
  esp_timer_start_once(ch->timer, nextDelay);
}

void updateAuxChannel(int idx) {
  AuxPwmChannel* ch = &auxCh[idx];
  esp_timer_stop(ch->timer);
  if (ch->mode == 0 || (ch->mode == 2 && ch->dutyPct <= 0)) {
    ch->pinState = false;
    digitalWrite(ch->pin, LOW);
  } else if (ch->mode == 1 || (ch->mode == 2 && ch->dutyPct >= 100)) {
    ch->pinState = true;
    digitalWrite(ch->pin, HIGH);
  } else {
    uint64_t periodUs = 10000000ULL / (uint64_t)ch->freqDeciHz;
    ch->onTimeUs  = (periodUs * (uint64_t)ch->dutyPct) / 100ULL;
    ch->offTimeUs = periodUs - ch->onTimeUs;
    if (ch->onTimeUs < 20)  ch->onTimeUs = 20;
    if (ch->offTimeUs < 20) ch->offTimeUs = 20;
    ch->pinState = true;
    digitalWrite(ch->pin, HIGH);
    esp_timer_start_once(ch->timer, ch->onTimeUs);
  }
}

void updateDrv8220() {
  switch (drvMode) {
    case 0: digitalWrite(PIN_DRV1, LOW);  digitalWrite(PIN_DRV2, LOW);  break;
    case 1: digitalWrite(PIN_DRV1, HIGH); digitalWrite(PIN_DRV2, LOW);  break;
    case 2: digitalWrite(PIN_DRV1, LOW);  digitalWrite(PIN_DRV2, HIGH); break;
    case 3: digitalWrite(PIN_DRV1, HIGH); digitalWrite(PIN_DRV2, HIGH); break;
  }
}

uint8_t tmcCalcCRC(uint8_t* data, uint8_t len) {
  uint8_t crc = 0;
  for (uint8_t i = 0; i < len; i++) {
    uint8_t cur = data[i];
    for (uint8_t j = 0; j < 8; j++) {
      if ((crc >> 7) ^ (cur & 0x01)) crc = (crc << 1) ^ 0x07;
      else                           crc = (crc << 1);
      cur >>= 1;
    }
  }
  return crc;
}

void tmcWriteRegister(uint8_t reg, uint32_t val) {
  tmcSgWaitingReply     = false;
  tmcLastUartActivityMs = millis();

  uint8_t frame[8] = {0x05, tmcSlaveAddr, (uint8_t)(reg | 0x80),
                      (uint8_t)((val >> 24) & 0xFF), (uint8_t)((val >> 16) & 0xFF),
                      (uint8_t)((val >> 8) & 0xFF),  (uint8_t)(val & 0xFF), 0};
  frame[7] = tmcCalcCRC(frame, 7);
  Serial1.write(frame, 8);
}

void updateTmcSgNonBlockingPoll(uint32_t now, bool motorMoving) {
  if (!motorMoving) {
    tmcSgWaitingReply = false;
    while (Serial1.available()) Serial1.read();
    return;
  }

  if (!tmcSgWaitingReply && (now - tmcLastUartActivityMs >= 90)) {
    while (Serial1.available()) Serial1.read();
    uint8_t req[4] = {0x05, tmcSlaveAddr, 0x41, 0};
    req[3] = tmcCalcCRC(req, 3);
    Serial1.write(req, 4);
    tmcLastUartActivityMs = now;
    tmcSgWaitingReply     = true;
  } else if (tmcSgWaitingReply && (now - tmcLastUartActivityMs >= 8)) {
    uint8_t buf[24];
    int count = 0;
    while (Serial1.available() && count < (int)sizeof(buf)) {
      buf[count++] = (uint8_t)Serial1.read();
    }
    tmcSgWaitingReply     = false;
    tmcLastUartActivityMs = now;

    for (int i = 0; i <= count - 8; i++) {
      if (buf[i] == 0x05 && buf[i + 1] == 0xFF && buf[i + 2] == 0x41) {
        if (tmcCalcCRC(&buf[i], 7) == buf[i + 7]) {
          uint32_t val = ((uint32_t)buf[i + 3] << 24) | ((uint32_t)buf[i + 4] << 16) |
                         ((uint32_t)buf[i + 5] << 8)  |  (uint32_t)buf[i + 6];
          uint16_t newSg = (uint16_t)(val & 0x03FF);
          if (newSg != liveSgResult) {
            liveSgResult = newSg;
            if (currentScreen == SCREEN_ROLLER_TEST) drawMenuRow(ROL_STALLGUARD);
          }
          break;
        }
      }
    }
  }
}

void configureTmcRegisters() {
  tmcWriteRegister(0x00, 0x000001C1);
  uint32_t chop = (0x10000053UL & ~(0x0FUL << 24)) | ((uint32_t)mresRegTable[mstepIdx] << 24);
  tmcWriteRegister(0x6C, chop);
  tmcWriteRegister(0x10, (6UL << 16) | (31UL << 8) | 16UL);
  tmcWriteRegister(0x13, 0x00000000);
  tmcWriteRegister(0x14, 0x000FFFFF);
  tmcWriteRegister(0x70, 0xC10D0024);
  tmcWriteRegister(0x40, (uint32_t)tmcStallThresh);
}

void initTmcUART() {
  tmcSlaveAddr = 0;
  Serial1.begin(57600, SERIAL_8N1, PIN_TMC_RX, PIN_TMC_TX);
  configureTmcRegisters();
}

void IRAM_ATTR onTmcTimer(void* arg) {
  bool writeDir  = false;
  bool dirLevel  = false;
  bool writeStep = false;
  bool stepLevel = false;

  portENTER_CRITICAL_ISR(&tmcMux);
  StepperEngineState st = engState;
  int32_t mode = tmcMode;

  if (st == ENG_CONTINUOUS) {
    if (mode == TMC_CW || mode == TMC_CCW) {
      stepPinState = !stepPinState;
      writeStep    = true;
      stepLevel    = stepPinState;
      if (stepPinState) {
        if (mode == TMC_CW) tmcStepCount++;
        else                tmcStepCount--;
      }
    }
  } else if (st == ENG_POSITION) {
    int32_t diff = tmcTargetSteps - tmcStepCount;
    if (diff == 0) {
      if (stepPinState) {
        stepPinState = false;
        writeStep    = true;
        stepLevel    = false;
      }
    } else if (!stepPinState) {
      bool dirCw   = (diff > 0);
      writeDir     = true;
      dirLevel     = dirCw;
      stepPinState = true;
      writeStep    = true;
      stepLevel    = true;
      if (dirCw) tmcStepCount++;
      else       tmcStepCount--;
    } else {
      stepPinState = false;
      writeStep    = true;
      stepLevel    = false;
    }
  }
  portEXIT_CRITICAL_ISR(&tmcMux);

  if (writeDir)  digitalWrite(PIN_TMC_DIR,  dirLevel ? HIGH : LOW);
  if (writeStep) digitalWrite(PIN_TMC_STEP, stepLevel ? HIGH : LOW);
}

void applyStepTimerPeriod(int32_t speedHz) {
  speedHz = constrain(speedHz, 40, TMC_MAX_STEP_HZ);
  uint64_t periodUs = 1000000ULL / ((uint64_t)speedHz * 2ULL);
  if (periodUs < 80) periodUs = 80;
  esp_timer_stop(tmcTimer);
  esp_timer_start_periodic(tmcTimer, periodUs);
}

void startPositionMoveTo(int32_t newTarget) {
  if (engState != ENG_POSITION) {
    esp_timer_stop(tmcTimer);
    digitalWrite(PIN_TMC_STEP, LOW);
    digitalWrite(PIN_TMC_ENN, LOW);
    configureTmcRegisters();
    currentSpeedHz = 300;
  }
  portENTER_CRITICAL(&tmcMux);
  stepPinState   = false;
  engState       = ENG_POSITION;
  moveStartSteps = tmcStepCount;
  tmcTargetSteps = newTarget;
  portEXIT_CRITICAL(&tmcMux);

  tmcRampStableTime = millis();
  applyStepTimerPeriod(currentSpeedHz);
}

void updateTmcHardware(bool fullRestart) {
  if (tmcMode == TMC_OFF) {
    esp_timer_stop(tmcTimer);
    portENTER_CRITICAL(&tmcMux);
    engState     = ENG_IDLE;
    stepPinState = false;
    portEXIT_CRITICAL(&tmcMux);
    digitalWrite(PIN_TMC_STEP, LOW);
    currentSpeedHz   = 0;
    tmcAtTargetSpeed = false;
    digitalWrite(PIN_TMC_ENN, HIGH);
  } else if (tmcMode == TMC_HOLD) {
    esp_timer_stop(tmcTimer);
    portENTER_CRITICAL(&tmcMux);
    engState     = ENG_IDLE;
    stepPinState = false;
    portEXIT_CRITICAL(&tmcMux);
    digitalWrite(PIN_TMC_STEP, LOW);
    currentSpeedHz   = 0;
    tmcAtTargetSpeed = false;
    digitalWrite(PIN_TMC_ENN, LOW);
    configureTmcRegisters();
  } else {
    digitalWrite(PIN_TMC_DIR, (tmcMode == TMC_CW) ? HIGH : LOW);
    if (fullRestart) {
      esp_timer_stop(tmcTimer);
      digitalWrite(PIN_TMC_STEP, LOW);
      digitalWrite(PIN_TMC_ENN, LOW);
      configureTmcRegisters();
      currentSpeedHz    = min((int32_t)400, tmcSpeedHz);
      tmcAtTargetSpeed  = (currentSpeedHz == tmcSpeedHz);
      tmcRampStableTime = millis();
      portENTER_CRITICAL(&tmcMux);
      stepPinState = false;
      engState     = ENG_CONTINUOUS;
      portEXIT_CRITICAL(&tmcMux);
      applyStepTimerPeriod(currentSpeedHz);
    }
  }
}

void addEncoderShaftSteps(int32_t encClicks) {
  int32_t msteps = microstepTable[mstepIdx];
  int32_t totalHalfSteps = encClicks * msteps + encSubStepRem;
  int32_t stepsToAdd     = totalHalfSteps / 2;
  encSubStepRem          = totalHalfSteps % 2;
  portENTER_CRITICAL(&tmcMux);
  tmcTargetSteps += stepsToAdd;
  portEXIT_CRITICAL(&tmcMux);
}

void stopAllOutputs() {
  abortSweep();
  wUseTierIdx       = -1;
  padJtagEfuseArmed = false;
  shutterIntervalEn = false;
  shutterPinActive  = false;
  digitalWrite(PIN_SHUTTER, LOW);
  drvMode = 0;
  updateDrv8220();
  auxCh[0].mode = 0; updateAuxChannel(0);
  auxCh[1].mode = 0; updateAuxChannel(1);
  batchState     = BATCH_IDLE;
  encoderJogMode = false;
  tmcMode        = TMC_OFF;
  updateTmcHardware(true);
}

void thermalProtectionTask(uint32_t now) {
  static bool     badSeen = false, goodSeen = false;
  static uint32_t badSince = 0, goodSince = 0;
  bool ok = (digitalRead(PIN_TEMP_S) == HIGH);

  if (!ok) {
    goodSeen = false;
    if (!badSeen) { badSeen = true; badSince = now; }
    if (!thermalLockout && (now - badSince >= THERMAL_TRIP_MS)) {
      thermalLockout = true;
      tempBadgeStale = true;
      if (headSweepState != SWEEP_IDLE) abortSweep();
      if (liveCalState   != LCAL_IDLE)  abortLiveCal();
      singleChPreview = 0;
      wUseTierIdx     = -1;
      setExclusiveChannelPermille(SWEEP_CH_OFF, 0);
      if (currentScreen == SCREEN_GENERAL_TEST) for (int i = 0; i < 4; i++) drawMenuRow(i);
      if (currentScreen == SCREEN_SPECTRO_TEST) drawMenuRow(SPC_SINGLE_TEST);
      if (currentScreen == SCREEN_WHITE_USE)    { drawMenuRow(WUS_POWER_STEP); drawMenuRow(WUS_ACTIVE_RGB); }
    }
  } else {
    badSeen = false;
    if (thermalLockout) {
      if (!goodSeen) { goodSeen = true; goodSince = now; }
      if (now - goodSince >= THERMAL_CLEAR_MS) {
        thermalLockout = false;
        tempBadgeStale = true;
      }
    }
  }
}

void IRAM_ATTR readEncoderISR() {
  uint8_t a = digitalRead(PIN_ENC_A);
  uint8_t b = digitalRead(PIN_ENC_B);
  uint8_t currState = (a << 1) | b;
  portENTER_CRITICAL_ISR(&encMux);
  uint8_t idx = (encPrevState << 2) | currState;
  encDelta += encTable[idx];
  encPrevState = currState;
  portEXIT_CRITICAL_ISR(&encMux);
}

void initSafeHardwareState() {
  pinMode(PIN_LED_WHITE, OUTPUT); digitalWrite(PIN_LED_WHITE, LOW);
  pinMode(PIN_LED_RED,   OUTPUT); digitalWrite(PIN_LED_RED,   LOW);
  pinMode(PIN_LED_GREEN, OUTPUT); digitalWrite(PIN_LED_GREEN, LOW);
  pinMode(PIN_LED_BLUE,  OUTPUT); digitalWrite(PIN_LED_BLUE,  LOW);
  pinMode(PIN_SHUTTER,   OUTPUT); digitalWrite(PIN_SHUTTER,   LOW);
  pinMode(PIN_DRV1,      OUTPUT); digitalWrite(PIN_DRV1,      LOW);
  pinMode(PIN_DRV2,      OUTPUT); digitalWrite(PIN_DRV2,      LOW);
  pinMode(PIN_AUX_IO1,   OUTPUT); digitalWrite(PIN_AUX_IO1,   LOW);
  pinMode(PIN_AUX_IO8,   OUTPUT); digitalWrite(PIN_AUX_IO8,   LOW);
  pinMode(PIN_TMC_ENN,   OUTPUT); digitalWrite(PIN_TMC_ENN,   HIGH);
  pinMode(PIN_TMC_DIR,   OUTPUT); digitalWrite(PIN_TMC_DIR,   LOW);
  pinMode(PIN_TMC_STEP,  OUTPUT); digitalWrite(PIN_TMC_STEP,  LOW);
  pinMode(PIN_TMC_INDEX, INPUT);
  pinMode(PIN_TMC_DIAG,  INPUT_PULLDOWN);
  pinMode(PIN_TEMP_S,    INPUT_PULLUP);
  pinMode(PIN_ENC_A,     INPUT_PULLUP);
  pinMode(PIN_ENC_B,     INPUT_PULLUP);
  pinMode(PIN_ENC_SW1,   INPUT_PULLUP);
  pinMode(PIN_SW2,       INPUT_PULLUP);

  encPrevState = (digitalRead(PIN_ENC_A) << 1) | digitalRead(PIN_ENC_B);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_A), readEncoderISR, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_B), readEncoderISR, CHANGE);
}

// ============================================================================
// INTERFEJS GRAFICZNY: MENU GŁÓWNE (SIATKA 2×3 = 6 OKIENEK) I 6 PODMENU
// ============================================================================
void drawHomeCard(int i, bool sel) {
  const char* titlesPl[6] = {
    "1.OGOLNY",
    "2.ROLKI",
    "3.SPEKTR",
    "4.MOC/PWM",
    "5.KAL.BIE",
    "6.PROFILE"
  };
  const char* titlesEn[6] = {
    "1.GENERAL",
    "2.ROLLERS",
    "3.SPECTRO",
    "4.PWR/CFG",
    "5.W.CALIB",
    "6.PROFILE"
  };
  const char* sub1Pl[6] = {
    "LED W+RGB, Migawka",
    "Enkoder 18st, 1-36kl",
    "Skan 4x70s R/G/B/W",
    "Sufit 1%, Jezyk PL/EN",
    "9 profili x 10-100%",
    "D50/D55/D65/C-41..."
  };
  const char* sub1En[6] = {
    "LED W+RGB, Shutter",
    "Jog 18deg, 1-36 frm",
    "4x70s R/G/B/W Sweep",
    "Limit 1%, Lang PL/EN",
    "9 profiles x 10-100%",
    "D50/D55/D65/C-41..."
  };
  const char* sub2Pl[6] = {
    "IO1/IO8, DRV, TMC",
    "Kreator klatki 35mm",
    "Wykresy + Gamut CIE",
    "PWM 11b 30-38kHz NVS",
    "Kalibr. 0.1% + CIE",
    "Skalibrowane co 10%"
  };
  const char* sub2En[6] = {
    "IO1/IO8, DRV, TMC",
    "35mm Frame Wizard",
    "Plots + CIE Gamut",
    "PWM 11b 30-38kHz NVS",
    "0.1% Calib + CIE",
    "Calibrated 10% steps"
  };
  const char** titles = uiLangEn ? titlesEn : titlesPl;
  const char** sub1   = uiLangEn ? sub1En   : sub1Pl;
  const char** sub2   = uiLangEn ? sub2En   : sub2Pl;
  const uint16_t cols[6] = {
    ST77XX_CYAN, ST77XX_ORANGE, ST77XX_GREEN,
    ST77XX_YELLOW, ST77XX_MAGENTA, 0x5DFF
  };

  int col = i % 2;
  int row = i / 2;
  int x   = 6 + col * 157;
  int y   = 32 + row * 62;
  int w   = 151;
  int h   = 56;

  uint16_t bgCol  = sel ? 0x2104 : ST77XX_BLACK;
  uint16_t brdCol = sel ? cols[i] : 0x4208;

  tft.fillRoundRect(x, y, w, h, 5, bgCol);
  tft.drawRoundRect(x, y, w, h, 5, brdCol);
  if (sel) tft.drawRoundRect(x + 1, y + 1, w - 2, h - 2, 4, brdCol);

  tft.setCursor(x + 6, y + 6);
  tft.setTextSize(2);
  tft.setTextColor(sel ? cols[i] : ST77XX_WHITE, bgCol);
  tft.print(sel ? ">" : " ");
  tft.print(titles[i]);

  tft.setTextSize(1);
  tft.setTextColor(0xBDF7, bgCol);
  tft.setCursor(x + 8, y + 27);
  tft.print(sub1[i]);
  tft.setCursor(x + 8, y + 40);
  tft.print(sub2[i]);
}

void drawHomeScreen() {
  tft.fillScreen(ST77XX_BLACK);
  tft.fillRect(0, 0, 320, 28, 0x10A2);
  tft.setCursor(8, 6);
  tft.setTextSize(2);
  tft.setTextColor(ST77XX_WHITE);
  tft.print(tr("MENU GLOWNE (1-6)", "MAIN MENU (1-6)"));

  tft.setTextSize(1);
  tft.setTextColor(ST77XX_CYAN);
  tft.setCursor(220, 5);
  tft.print(HOME_TITLE_UI);
  tft.setTextColor(0xBDF7);
  tft.setCursor(220, 15);
  tft.print("(c)2026 S.Sobon");

  for (int i = 0; i < 6; i++) {
    drawHomeCard(i, homeSelection == i);
  }

  tft.setCursor(8, 224);
  tft.setTextSize(1);
  tft.setTextColor(0x7BEF);
  tft.printf(tr("PWM:%ld.%ldkHz | Sufit W%u R%u G%u B%u%%", "PWM:%ld.%ldkHz | Limit W%u R%u G%u B%u%%"),
             pwmFreqHz / 1000, (pwmFreqHz % 1000) / 100,
             channelCeilingPct[0], channelCeilingPct[1],
             channelCeilingPct[2], channelCeilingPct[3]);
}

void drawHeaderBanner() {
  if (filmJammedFlag) {
    tft.fillRect(0, 0, 320, 30, ST77XX_RED);
    tft.setCursor(8, 7);
    tft.setTextSize(2);
    tft.setTextColor(ST77XX_WHITE);
    tft.print(tr("! ZACIECIE FILMU (STALL) !", "! FILM JAMMED (STALL) !"));
    return;
  }
  if (batchState != BATCH_IDLE) {
    tft.fillRect(0, 0, 320, 30, 0x0320);
    tft.setCursor(8, 7);
    tft.setTextSize(2);
    tft.setTextColor(ST77XX_WHITE);
    char bBuf[28];
    snprintf(bBuf, sizeof(bBuf), tr("SKAN: KLATKA %ld/%ld", "SCAN: FRAME %ld/%ld"), batchCurrentFrame, batchTotalFrames);
    tft.print(bBuf);
    return;
  }

  tft.fillRect(0, 0, 320, 30, 0x10A2);
  tft.setCursor(8, 7);
  tft.setTextSize(2);
  tft.setTextColor(ST77XX_WHITE);
  if (currentScreen == SCREEN_GENERAL_TEST)      tft.print(tr("1. TEST OGOLNY",   "1. GENERAL TEST"));
  else if (currentScreen == SCREEN_ROLLER_TEST)  tft.print(tr("2. TEST ROLEK",    "2. ROLLER TEST"));
  else if (currentScreen == SCREEN_SPECTRO_TEST) tft.print(tr("3. SPEKTROMETR",   "3. SPECTROMETER"));
  else if (currentScreen == SCREEN_POWER_CFG)    tft.print(tr("4. MOC I PWM LED", "4. PWR / CONFIG"));
  else if (currentScreen == SCREEN_WHITE_CALIB)  tft.print(tr("5. KALIBR. BIELI", "5. WHITE CALIB"));
  else if (currentScreen == SCREEN_WHITE_USE)    tft.print(tr("6. PROFILE BIELI", "6. WHITE PROF."));
  tempBadgeStale = true;
}

void drawProbeStatusValue(int y, uint16_t bgColor) {
  char buf[30];
  if (!probeConnected) {
    tft.setTextColor(ST77XX_YELLOW, bgColor);
    tft.print(tr("SZUKAM...", "SEARCHING"));
  } else {
    bool sensorFault = (specData.qualityFlags & QF_SENSOR_FAULT) != 0;
    tft.setTextColor(sensorFault ? ST77XX_RED : ST77XX_GREEN, bgColor);
    if (sensorFault) snprintf(buf, sizeof(buf), tr("CZUJNIK! %u%% (%umV)", "SENSOR! %u%% (%umV)"), specData.battSocPct, specData.battVoltageMv);
    else             snprintf(buf, sizeof(buf), "OK %u%% (%umV)", specData.battSocPct, specData.battVoltageMv);
    tft.setTextSize(1);
    tft.setCursor(COL_VALUE_X, y + 7);
    tft.print(buf);
  }
}

void drawSpectroRowValue(int idx, int y, uint16_t bgColor) {
  char buf[30];
  switch (idx) {
    case SPC_PROBE_STATUS:
      drawProbeStatusValue(y, bgColor);
      break;
    case SPC_START_SWEEP:
      if (headSweepState == SWEEP_COOL_PAUSE) {
        const char* chNames[] = {"R", "G", "B", "W"};
        const char* nextName = (sweepCh < 4) ? chNames[sweepCh] : "END";
        uint32_t el = millis() - sweepStepTimer;
        uint32_t coolSec = (el < SWEEP_COOL_MS) ? ((SWEEP_COOL_MS - el + 999) / 1000) : 0;
        snprintf(buf, sizeof(buf), tr("CHLODZ->%s (%lus)", "COOL->%s (%lus)"), nextName, coolSec);
        tft.setTextSize(1);
        tft.setCursor(COL_VALUE_X, y + 7);
        tft.setTextColor(ST77XX_CYAN, bgColor);
        tft.print(buf);
      } else if (headSweepState != SWEEP_IDLE) {
        const char* chNames[] = {"R", "G", "B", "W"};
        const char* cName = (sweepCh < 4) ? chNames[sweepCh] : "0";
        uint32_t remSec = ((400 - sweepStep) * SWEEP_STEP_MS) / 1000;
        snprintf(buf, sizeof(buf), "%s:%u.%02u%% (%lus)",
                 cName, sweepStep / 4, (sweepStep % 4) * 25, remSec);
        tft.setTextSize(1);
        tft.setCursor(COL_VALUE_X, y + 7);
        tft.setTextColor(ST77XX_YELLOW, bgColor);
        tft.print(buf);
      } else {
        if (sweepNoProbe) {
          tft.setTextColor(ST77XX_RED, bgColor);
          tft.print(tr("BRAK SONDY!", "NO PROBE!"));
        } else if (sweepResultLost) {
          tft.setTextColor(ST77XX_RED, bgColor);
          tft.print(tr("BRAK WYNIKU!", "NO RESULT!"));
        } else if (specData.qualityFlags & QF_SENSOR_FAULT) {
          tft.setTextColor(ST77XX_RED, bgColor);
          tft.print(tr("BLAD CZUJNIKA", "SENSOR FAULT!"));
        } else if (specData.qualityFlags & QF_SAT_ANY) {
          snprintf(buf, sizeof(buf), tr("REKONSTR:%s%s%s%s", "RECONSTR:%s%s%s%s"),
                   (specData.qualityFlags & QF_SAT_RED)   ? "R" : "",
                   (specData.qualityFlags & QF_SAT_GREEN) ? "G" : "",
                   (specData.qualityFlags & QF_SAT_BLUE)  ? "B" : "",
                   (specData.qualityFlags & QF_SAT_WHITE) ? "W" : "");
          tft.setTextSize(1);
          tft.setCursor(COL_VALUE_X, y + 7);
          tft.setTextColor(ST77XX_YELLOW, bgColor);
          tft.print(buf);
        } else {
          tft.setTextColor(ST77XX_GREEN, bgColor);
          tft.print("[4x70s RGBW]");
        }
      }
      break;
    case SPC_OPEN_GRAPH:
      tft.setTextColor(ST77XX_CYAN, bgColor);
      tft.print(tr("[6 WYKRESOW]", "[6 PLOTS]"));
      break;
    case SPC_OPEN_GAMUT:
      tft.setTextColor(ST77XX_YELLOW, bgColor);
      tft.print(tr("[4 TABELE]", "[4 TABLES]"));
      break;
    case SPC_SINGLE_TEST: {
      const char* sNamesPl[5] = {
        "WYLACZONE  ",
        "TYLKO RED  ",
        "TYLKO GREEN",
        "TYLKO BLUE ",
        "TYLKO WHITE"
      };
      const char* sNamesEn[5] = {
        "OFF        ",
        "RED ONLY   ",
        "GREEN ONLY ",
        "BLUE ONLY  ",
        "WHITE ONLY "
      };
      tft.setTextColor(singleChPreview == 0 ? 0x7BEF : ST77XX_YELLOW, bgColor);
      tft.print(uiLangEn ? sNamesEn[singleChPreview] : sNamesPl[singleChPreview]);
      break;
    }
    case SPC_CALC_RGB_BAL:
      snprintf(buf, sizeof(buf), "R:%u.%02u G:%u.%02u B:%u.%02u",
               specData.calPermille[0] / 4, (specData.calPermille[0] % 4) * 25,
               specData.calPermille[1] / 4, (specData.calPermille[1] % 4) * 25,
               specData.calPermille[2] / 4, (specData.calPermille[2] % 4) * 25);
      tft.setTextSize(1);
      tft.setCursor(COL_VALUE_X, y + 7);
      tft.setTextColor(ST77XX_CYAN, bgColor);
      tft.print(buf);
      break;
    case SPC_CALC_WHITE:
      snprintf(buf, sizeof(buf), "W:%u.%02u%% (11b:%lu)",
               specData.calPermille[3] / 4, (specData.calPermille[3] % 4) * 25,
               permilleToDuty(0, specData.calPermille[3]));
      tft.setTextSize(1);
      tft.setCursor(COL_VALUE_X, y + 7);
      tft.setTextColor(ST77XX_WHITE, bgColor);
      tft.print(buf);
      break;
    case SPC_WHITE_LUX_CCT:
      snprintf(buf, sizeof(buf), "%u.%u lx | %u K",
               specData.calcLuxX10 / 10, specData.calcLuxX10 % 10, specData.calcCctKelvin);
      tft.setTextSize(1);
      tft.setCursor(COL_VALUE_X, y + 7);
      tft.setTextColor(ST77XX_YELLOW, bgColor);
      tft.print(buf);
      break;
  }
}

void drawGeneralRowValue(int idx, int y, uint16_t bgColor) {
  char buf[30];
  const char* drvNamesPl[] = {"OFF (0/0)  ", "PRZOD (1/0)", "TYL (0/1)  ", "HAMUL.(1/1)"};
  const char* drvNamesEn[] = {"OFF (0/0)  ", "FWD (1/0)  ", "REV (0/1)  ", "BRAKE (1/1)"};
  const char* auxModesPl[] = {"OFF (LOW)  ", "ON (HIGH)  ", "PWM AKTYWNY"};
  const char* auxModesEn[] = {"OFF (LOW)  ", "ON (HIGH)  ", "PWM ACTIVE "};
  const char** drvNames = uiLangEn ? drvNamesEn : drvNamesPl;
  const char** auxModes = uiLangEn ? auxModesEn : auxModesPl;
  switch (idx) {
    case GEN_WHITE:
    case GEN_RED:
    case GEN_GREEN:
    case GEN_BLUE:
      snprintf(buf, sizeof(buf), "%3ld.%02ld%% (%4lu)",
               ledPermille[idx] / 4, (ledPermille[idx] % 4) * 25, permilleToDuty(idx, ledPermille[idx]));
      tft.setTextSize(1);
      tft.setCursor(COL_VALUE_X, y + 7);
      tft.print(buf);
      break;
    case GEN_SHUTTER:
      tft.setTextColor(shutterIntervalEn ? (shutterPinActive ? ST77XX_GREEN : ST77XX_YELLOW) : 0x7BEF, bgColor);
      tft.print(!shutterIntervalEn ? tr("WYLACZONA  ", "OFF        ") : (shutterPinActive ? tr("1s ON (AKT)", "1s ON (ACT)") : tr("5s PRZERWA.", "5s PAUSE   ")));
      break;
    case GEN_DRV8220:
      tft.setTextColor(drvMode == 0 ? 0x7BEF : ST77XX_GREEN, bgColor);
      tft.print(drvNames[drvMode]);
      break;
    case GEN_IO1_MODE:
      tft.setTextColor(auxCh[0].mode == 0 ? 0x7BEF : ST77XX_GREEN, bgColor);
      tft.print(auxModes[auxCh[0].mode]);
      break;
    case GEN_IO1_DUTY:
      snprintf(buf, sizeof(buf), "%3ld %%", auxCh[0].dutyPct);
      tft.print(buf);
      break;
    case GEN_IO1_FREQ:
      snprintf(buf, sizeof(buf), "%ld.%ld Hz", auxCh[0].freqDeciHz / 10, auxCh[0].freqDeciHz % 10);
      tft.print(buf);
      break;
    case GEN_IO8_MODE:
      tft.setTextColor(auxCh[1].mode == 0 ? 0x7BEF : ST77XX_GREEN, bgColor);
      tft.print(auxModes[auxCh[1].mode]);
      break;
    case GEN_IO8_DUTY:
      snprintf(buf, sizeof(buf), "%3ld %%", auxCh[1].dutyPct);
      tft.print(buf);
      break;
    case GEN_IO8_FREQ:
      snprintf(buf, sizeof(buf), "%ld.%ld Hz", auxCh[1].freqDeciHz / 10, auxCh[1].freqDeciHz % 10);
      tft.print(buf);
      break;
    case GEN_JTAG_EFUSE:
      tft.setTextSize(1);
      tft.setCursor(COL_VALUE_X, y + 7);
      if (isPadJtagEfuseBurned()) {
        tft.setTextColor(ST77XX_GREEN, bgColor);
        tft.print(tr("WYPALONY (IO39-42)", "BURNED (IO39-42)"));
      } else if (padJtagEfuseArmed) {
        tft.setTextColor(ST77XX_RED, bgColor);
        tft.print(tr("[SW1=POTWIERDZ!]", "[SW1=CONFIRM!]"));
      } else {
        tft.setTextColor(ST77XX_YELLOW, bgColor);
        tft.print(tr("[WYPAL DIS_PAD_JTAG]", "[BURN DIS_PAD_JTAG]"));
      }
      break;
    case GEN_TMC_MODE: {
      const char* modeStrPl[] = {"WYL. (FREE)", "PRAWO (CW) ", "LEWO (CCW) ", "TRZYMAJ    "};
      const char* modeStrEn[] = {"OFF (FREE) ", "RIGHT (CW) ", "LEFT (CCW) ", "HOLD       "};
      tft.setTextColor((tmcMode == TMC_OFF) ? 0x7BEF : ST77XX_GREEN, bgColor);
      tft.print(uiLangEn ? modeStrEn[tmcMode] : modeStrPl[tmcMode]);
      break;
    }
  }
}

void drawPowerRowValue(int idx, int y, uint16_t bgColor) {
  char buf[30];
  switch (idx) {
    case PWR_PWM_FREQ:
      snprintf(buf, sizeof(buf), "%5ld Hz", pwmFreqHz);
      tft.setTextColor(ST77XX_YELLOW, bgColor);
      tft.print(buf);
      break;
    case PWR_CEIL_WHITE:
    case PWR_CEIL_RED:
    case PWR_CEIL_GREEN:
    case PWR_CEIL_BLUE: {
      uint8_t cIdx = (uint8_t)(idx - PWR_CEIL_WHITE);
      snprintf(buf, sizeof(buf), "%3u%% (Max:%4u)", channelCeilingPct[cIdx], channelPowerCeiling[cIdx]);
      tft.setTextSize(1);
      tft.setCursor(COL_VALUE_X, y + 7);
      tft.setTextColor(channelCeilingPct[cIdx] < 100 ? ST77XX_ORANGE : ST77XX_GREEN, bgColor);
      tft.print(buf);
      break;
    }
    case PWR_LANGUAGE:
      tft.setTextColor(ST77XX_YELLOW, bgColor);
      tft.print(uiLangEn ? "[ENGLISH]" : "[POLSKI] ");
      break;
    case PWR_RESET_100:
      tft.setTextColor(ST77XX_CYAN, bgColor);
      tft.print("[RESET 100%]");
      break;
    case PWR_SAVE_NOW:
      tft.setTextColor(nvsDirty ? ST77XX_YELLOW : ST77XX_GREEN, bgColor);
      tft.print(nvsDirty ? tr("[ZAPISZ NVS]", "[SAVE NVS]") : tr("ZAPISANO OK", "SAVED OK"));
      break;
  }
}

void drawWhiteCalRowValue(int idx, int y, uint16_t bgColor) {
  char buf[34];
  bool isLiveThis = (liveCalState != LCAL_IDLE) &&
                    (wCalProfIdx == liveCalProfRun) && (wCalTierIdx == liveCalTierRun);
  const WhiteCalSlot& slot = whiteCalTbl[wCalProfIdx][wCalTierIdx];

  switch (idx) {
    case WCL_PROBE_STATUS:
      drawProbeStatusValue(y, bgColor);
      break;
    case WCL_PROFILE:
      tft.setTextSize(1);
      tft.setCursor(COL_VALUE_X, y + 7);
      tft.setTextColor(ST77XX_YELLOW, bgColor);
      snprintf(buf, sizeof(buf), "%s (%u/10)", kWhiteProfShort[wCalProfIdx], countCalibratedTiers(wCalProfIdx));
      tft.print(buf);
      break;
    case WCL_POWER_TIER:
      tft.setTextSize(1);
      tft.setCursor(COL_VALUE_X, y + 7);
      tft.setTextColor(slot.valid ? ST77XX_GREEN : ST77XX_ORANGE, bgColor);
      snprintf(buf, sizeof(buf), "%3ld%% [%s]", (wCalTierIdx + 1) * 10L,
               slot.valid ? tr("SKALIBR.", "CALIB.") : tr("BRAK", "EMPTY"));
      tft.print(buf);
      break;
    case WCL_START_CAL:
      tft.setTextSize(1);
      tft.setCursor(COL_VALUE_X, y + 7);
      if (liveCalState == LCAL_DARK_STEP) {
        tft.setTextColor(ST77XX_CYAN, bgColor);
        tft.print(tr("POMIAR TLA...", "DARK FRAME..."));
      } else if (liveCalState == LCAL_ACTIVE_STEP) {
        tft.setTextColor(ST77XX_YELLOW, bgColor);
        snprintf(buf, sizeof(buf), tr("KROK %u/%u [STOP]", "STEP %u/%u [STOP]"), liveCalStep, LIVE_CAL_MAX_STEPS);
        tft.print(buf);
      } else if (liveCalState == LCAL_WAIT_RESULT) {
        tft.setTextColor(ST77XX_CYAN, bgColor);
        tft.print(tr("ODBIOR WYNIKU...", "WAIT RESULT..."));
      } else if (liveCalNoProbe) {
        tft.setTextColor(ST77XX_RED, bgColor);
        tft.print(tr("BRAK SONDY!", "NO PROBE!"));
      } else if (liveCalSensorFault) {
        tft.setTextColor(ST77XX_RED, bgColor);
        tft.print(tr("BLAD CZUJNIKA", "SENSOR FAULT!"));
      } else if (liveCalNoLight) {
        tft.setTextColor(ST77XX_RED, bgColor);
        tft.print(tr("BRAK SWIATLA!", "NO LIGHT!"));
      } else if (liveCalLost) {
        tft.setTextColor(ST77XX_RED, bgColor);
        tft.print(tr("BRAK WYNIKU!", "NO RESULT!"));
      } else {
        tft.setTextColor(ST77XX_GREEN, bgColor);
        tft.print(wCalProfIdx == WPROF_C41_FILM ? tr("[START Z FILMEM]", "[START W/ FILM]")
                                                : tr("[START KAL.0.1%]", "[START CAL 0.1%]"));
      }
      break;
    case WCL_OPEN_PLOT:
      tft.setTextColor(ST77XX_CYAN, bgColor);
      tft.print(tr("[WIDMO / CIE]", "[SPEC / CIE]"));
      break;
    case WCL_RES_RGB:
      tft.setTextSize(1);
      tft.setCursor(COL_VALUE_X, y + 7);
      if (isLiveThis || slot.valid) {
        uint16_t r[3];
        if (isLiveThis) memcpy(r, liveWorkRgb, sizeof(r));
        else            memcpy(r, slot.rgb, sizeof(r));
        tft.setTextColor(ST77XX_WHITE, bgColor);
        snprintf(buf, sizeof(buf), "R%u.%u G%u.%u B%u.%u",
                 r[0] / 10, r[0] % 10, r[1] / 10, r[1] % 10, r[2] / 10, r[2] % 10);
        tft.print(buf);
      } else {
        tft.setTextColor(0x7BEF, bgColor);
        tft.print("---");
      }
      break;
    case WCL_RES_INFO:
      tft.setTextSize(1);
      tft.setCursor(COL_VALUE_X, y + 7);
      if (isLiveThis || slot.valid) {
        if (isLiveThis && liveWorkCctK == 0) {
          tft.setTextColor(ST77XX_YELLOW, bgColor);
          tft.print(tr("DOSTRAJANIE...", "TUNING..."));
        } else {
          uint16_t cct = isLiveThis ? liveWorkCctK   : slot.cctK;
          uint16_t lux = isLiveThis ? liveWorkLuxX10 : slot.luxX10;
          uint16_t err = isLiveThis ? liveWorkErr10k : slot.err10k;
          bool isSat   = isLiveThis ? ((specData.qualityFlags & QF_SAT_RGB_WHITE) != 0)
                                    : ((slot.flags & QF_SAT_RGB_WHITE) != 0);
          bool isBal   = (kWhiteProfMode[wCalProfIdx] == LIVECAL_MODE_BAL_RGB);
          tft.setTextColor(isSat ? ST77XX_RED : ST77XX_CYAN, bgColor);
          if (isSat) {
            if (isBal) snprintf(buf, sizeof(buf), "%uK B%u.%u%% SAT!", cct, err / 100, (err % 100) / 10);
            else       snprintf(buf, sizeof(buf), "%uK d.%04u SAT!", cct, err);
          } else {
            if (isBal) snprintf(buf, sizeof(buf), "%uK %u.%ulx B%u.%u%%", cct, lux / 10, lux % 10, err / 100, (err % 100) / 10);
            else       snprintf(buf, sizeof(buf), "%uK %u.%ulx d.%04u", cct, lux / 10, lux % 10, err);
          }
          tft.print(buf);
        }
      } else {
        tft.setTextColor(0x7BEF, bgColor);
        tft.print(tr("NIEKALIBROWANY", "NOT CALIBRATED"));
      }
      break;
    case WCL_DEL_TIER:
      tft.setTextColor(slot.valid ? ST77XX_RED : 0x7BEF, bgColor);
      tft.print(slot.valid ? tr("[KASUJ PROG]", "[DEL TIER]") : tr("PUSTY", "EMPTY"));
      break;
  }
}

void drawWhiteUseRowValue(int idx, int y, uint16_t bgColor) {
  char buf[34];
  uint8_t calCnt = countCalibratedTiers(wUseProfIdx);
  bool activeOn  = (wUseTierIdx >= 0 && wUseTierIdx < WHITE_TIER_COUNT &&
                    whiteCalTbl[wUseProfIdx][wUseTierIdx].valid);

  switch (idx) {
    case WUS_PROFILE:
      tft.setTextSize(1);
      tft.setCursor(COL_VALUE_X, y + 7);
      tft.setTextColor(ST77XX_YELLOW, bgColor);
      snprintf(buf, sizeof(buf), "%s (%u/10)", getWhiteProfName(wUseProfIdx), calCnt);
      tft.print(buf);
      break;
    case WUS_POWER_STEP:
      if (calCnt == 0) {
        tft.setTextSize(1);
        tft.setCursor(COL_VALUE_X, y + 7);
        tft.setTextColor(ST77XX_RED, bgColor);
        tft.print(tr("BRAK KALIBRACJI!", "NOT CALIBRATED!"));
      } else if (!activeOn) {
        tft.setTextColor(0x7BEF, bgColor);
        tft.print("OFF (0%)   ");
      } else {
        tft.setTextColor(ST77XX_GREEN, bgColor);
        snprintf(buf, sizeof(buf), "%3ld%% [ON]", (wUseTierIdx + 1) * 10L);
        tft.print(buf);
      }
      break;
    case WUS_ACTIVE_RGB:
      tft.setTextSize(1);
      tft.setCursor(COL_VALUE_X, y + 7);
      if (activeOn) {
        const WhiteCalSlot& s = whiteCalTbl[wUseProfIdx][wUseTierIdx];
        tft.setTextColor(ST77XX_WHITE, bgColor);
        snprintf(buf, sizeof(buf), "R%u.%u G%u.%u B%u.%u",
                 s.rgb[0] / 10, s.rgb[0] % 10,
                 s.rgb[1] / 10, s.rgb[1] % 10,
                 s.rgb[2] / 10, s.rgb[2] % 10);
        tft.print(buf);
      } else {
        tft.setTextColor(0x7BEF, bgColor);
        tft.print("R0.0 G0.0 B0.0");
      }
      break;
    case WUS_ACTIVE_INFO:
      tft.setTextSize(1);
      tft.setCursor(COL_VALUE_X, y + 7);
      if (activeOn) {
        const WhiteCalSlot& s = whiteCalTbl[wUseProfIdx][wUseTierIdx];
        bool isSat = (s.flags & QF_SAT_RGB_WHITE) != 0;
        bool isBal = (kWhiteProfMode[wUseProfIdx] == LIVECAL_MODE_BAL_RGB);
        tft.setTextColor(isSat ? ST77XX_RED : ST77XX_CYAN, bgColor);
        if (isSat) {
          if (isBal) snprintf(buf, sizeof(buf), "%uK B%u.%u%% SAT!", s.cctK, s.err10k / 100, (s.err10k % 100) / 10);
          else       snprintf(buf, sizeof(buf), "%uK d.%04u SAT!", s.cctK, s.err10k);
        } else {
          if (isBal) snprintf(buf, sizeof(buf), "%uK %u.%ulx B%u.%u%%", s.cctK, s.luxX10 / 10, s.luxX10 % 10, s.err10k / 100, (s.err10k % 100) / 10);
          else       snprintf(buf, sizeof(buf), "%uK %u.%ulx d.%04u", s.cctK, s.luxX10 / 10, s.luxX10 % 10, s.err10k);
        }
        tft.print(buf);
      } else {
        tft.setTextColor(0x7BEF, bgColor);
        tft.print("---");
      }
      break;
    case WUS_CAL_MAP: {
      tft.setTextSize(1);
      tft.setCursor(COL_VALUE_X, y + 7);
      char m[22];
      const char sym[10] = {'1', '2', '3', '4', '5', '6', '7', '8', '9', '0'};
      int pos = 0;
      for (int t = 0; t < WHITE_TIER_COUNT; t++) {
        m[pos++] = whiteCalTbl[wUseProfIdx][t].valid ? sym[t] : '-';
        if (t < 9) m[pos++] = ' ';
      }
      m[pos] = '\0';
      tft.setTextColor(calCnt > 0 ? ST77XX_GREEN : 0x7BEF, bgColor);
      tft.print(m);
      break;
    }
    case WUS_OPEN_PLOT:
      tft.setTextColor(ST77XX_CYAN, bgColor);
      tft.print(tr("[WIDMO / CIE]", "[SPEC / CIE]"));
      break;
    case WUS_LED_OFF:
      tft.setTextColor(activeOn ? ST77XX_RED : 0x7BEF, bgColor);
      tft.print(activeOn ? tr("[ZGAS LED]", "[TURN OFF]") : tr("WYLACZONE", "OFF"));
      break;
  }
}

void drawRollerRowValue(int idx, int y, uint16_t bgColor) {
  char buf[24];
  switch (idx) {
    case ROL_JOG_HANDWHEEL:
      tft.setTextColor(encoderJogMode ? ST77XX_GREEN : 0x7BEF, bgColor);
      tft.print(encoderJogMode ? tr("AKTYWNY 18*", "ACTIVE 18*") : tr("WYL (KLIK) ", "OFF (CLICK)"));
      break;
    case ROL_MICROSTEPS:
      snprintf(buf, sizeof(buf), tr("1/%-3u kr.", "1/%-3u st."), microstepTable[mstepIdx]);
      tft.setTextColor(ST77XX_YELLOW, bgColor);
      tft.print(buf);
      break;
    case ROL_SPEED:
      snprintf(buf, sizeof(buf), "%5ld Hz", tmcSpeedHz);
      tft.print(buf);
      break;
    case ROL_STALLGUARD:
      if (tmcStallThresh == 0) snprintf(buf, sizeof(buf), tr("WYL SG:%-4u", "OFF SG:%-4u"), liveSgResult);
      else                     snprintf(buf, sizeof(buf), tr("P:%-3ld SG:%-3u", "T:%-3ld SG:%-3u"), tmcStallThresh * 2, liveSgResult);
      tft.print(buf);
      break;
    case ROL_CALIB_WIZARD:
      tft.setTextColor(ST77XX_CYAN, bgColor);
      tft.print(tr("[3-PKT KREAT]", "[3-PT WIZARD]"));
      break;
    case ROL_FRAME_WIDTH:
      snprintf(buf, sizeof(buf), tr("%ld kr.", "%ld st."), calibratedFrameSteps);
      tft.setTextColor(ST77XX_GREEN, bgColor);
      tft.print(buf);
      break;
    case ROL_GAP_WIDTH:
      snprintf(buf, sizeof(buf), tr("%ld kr.", "%ld st."), calibratedGapSteps);
      tft.setTextColor(ST77XX_CYAN, bgColor);
      tft.print(buf);
      break;
    case ROL_TOTAL_PITCH:
      snprintf(buf, sizeof(buf), tr("%ld kr.", "%ld st."), calibratedPitchSteps);
      tft.setTextColor(ST77XX_WHITE, bgColor);
      tft.print(buf);
      break;
    case ROL_BATCH_COUNT:
      snprintf(buf, sizeof(buf), tr("%ld kl. 35mm", "%ld fr. 35mm"), batchOptions[batchIdx]);
      tft.setTextColor(ST77XX_YELLOW, bgColor);
      tft.print(buf);
      break;
    case ROL_START_BATCH:
      tft.setTextColor(batchState != BATCH_IDLE ? ST77XX_RED : ST77XX_GREEN, bgColor);
      tft.print(batchState != BATCH_IDLE ? tr("[STOP SKAN]", "[STOP SCAN]") : tr("[START SKN]", "[START SCN]"));
      break;
    case ROL_CONT_MOVE: {
      const char* modeStrPl[] = {"WYL. (FREE)", "PRAWO (CW) ", "LEWO (CCW) ", "TRZYMAJ    "};
      const char* modeStrEn[] = {"OFF (FREE) ", "RIGHT (CW) ", "LEFT (CCW) ", "HOLD       "};
      tft.setTextColor((tmcMode == TMC_OFF) ? 0x7BEF : ST77XX_GREEN, bgColor);
      tft.print(uiLangEn ? modeStrEn[tmcMode] : modeStrPl[tmcMode]);
      break;
    }
  }
}

void drawMenuRow(int idx) {
  if (currentScreen == SCREEN_HOME || currentScreen == SCREEN_CALIB_WIZARD ||
      currentScreen == SCREEN_SPECTRUM_PLOT || currentScreen == SCREEN_GAMUT_INFO ||
      currentScreen == SCREEN_WHITE_PLOT) return;
  if (idx < menuTopIndex || idx >= menuTopIndex + VISIBLE_ROWS) return;

  int visRow = idx - menuTopIndex;
  int y = 33 + visRow * 23;
  bool selected = (idx == currentMenu);

  uint16_t bgColor = selected ? (editMode ? 0x4208 : 0x2104) : ST77XX_BLACK;
  tft.fillRect(0, y - 1, 320, 22, bgColor);

  tft.setCursor(4, y + 3);
  tft.setTextSize(2);
  tft.setTextColor(selected ? (editMode ? ST77XX_GREEN : ST77XX_WHITE) : ST77XX_BLACK, bgColor);
  tft.print(selected ? (editMode ? "*" : ">") : " ");

  tft.setCursor(COL_LABEL_X, y + 3);
  if (currentScreen == SCREEN_GENERAL_TEST) {
    uint16_t col = ST77XX_WHITE;
    if (idx == GEN_RED) col = ST77XX_RED;
    else if (idx == GEN_GREEN) col = ST77XX_GREEN;
    else if (idx == GEN_BLUE) col = 0x5DFF;
    else if (idx >= GEN_IO1_MODE && idx <= GEN_IO8_FREQ) col = ST77XX_YELLOW;
    else if (idx == GEN_JTAG_EFUSE) col = ST77XX_CYAN;
    else if (idx >= GEN_ALL_OFF) col = ST77XX_MAGENTA;
    tft.setTextColor(col, bgColor);
    tft.print(uiLangEn ? genLabelsEn[idx] : genLabelsPl[idx]);
    tft.setCursor(COL_VALUE_X, y + 3);
    drawGeneralRowValue(idx, y, bgColor);
  } else if (currentScreen == SCREEN_ROLLER_TEST) {
    uint16_t col = (idx == ROL_CALIB_WIZARD || idx == ROL_START_BATCH) ? ST77XX_CYAN :
                   (idx == ROL_BACK_HOME ? ST77XX_MAGENTA : 0xFD20);
    tft.setTextColor(col, bgColor);
    tft.print(uiLangEn ? rolLabelsEn[idx] : rolLabelsPl[idx]);
    tft.setCursor(COL_VALUE_X, y + 3);
    drawRollerRowValue(idx, y, bgColor);
  } else if (currentScreen == SCREEN_SPECTRO_TEST) {
    uint16_t col = (idx == SPC_BACK_HOME) ? ST77XX_MAGENTA :
                   ((idx == SPC_START_SWEEP || idx == SPC_OPEN_GRAPH || idx == SPC_OPEN_GAMUT) ? ST77XX_GREEN : ST77XX_CYAN);
    tft.setTextColor(col, bgColor);
    tft.print(uiLangEn ? spcLabelsEn[idx] : spcLabelsPl[idx]);
    tft.setCursor(COL_VALUE_X, y + 3);
    drawSpectroRowValue(idx, y, bgColor);
  } else if (currentScreen == SCREEN_POWER_CFG) {
    uint16_t col = ST77XX_WHITE;
    if (idx == PWR_PWM_FREQ) col = ST77XX_YELLOW;
    else if (idx == PWR_CEIL_WHITE) col = ST77XX_ORANGE;
    else if (idx == PWR_CEIL_RED)   col = ST77XX_RED;
    else if (idx == PWR_CEIL_GREEN) col = ST77XX_GREEN;
    else if (idx == PWR_CEIL_BLUE)  col = 0x5DFF;
    else if (idx == PWR_LANGUAGE || idx == PWR_RESET_100 || idx == PWR_SAVE_NOW) col = ST77XX_CYAN;
    else if (idx == PWR_BACK_HOME)  col = ST77XX_MAGENTA;
    tft.setTextColor(col, bgColor);
    tft.print(uiLangEn ? pwrLabelsEn[idx] : pwrLabelsPl[idx]);
    tft.setCursor(COL_VALUE_X, y + 3);
    drawPowerRowValue(idx, y, bgColor);
  } else if (currentScreen == SCREEN_WHITE_CALIB) {
    uint16_t col = ST77XX_CYAN;
    if (idx == WCL_START_CAL || idx == WCL_OPEN_PLOT) col = ST77XX_GREEN;
    else if (idx == WCL_PROFILE || idx == WCL_POWER_TIER) col = ST77XX_YELLOW;
    else if (idx == WCL_DEL_TIER)  col = ST77XX_RED;
    else if (idx == WCL_BACK_HOME) col = ST77XX_MAGENTA;
    tft.setTextColor(col, bgColor);
    tft.print(uiLangEn ? wclLabelsEn[idx] : wclLabelsPl[idx]);
    tft.setCursor(COL_VALUE_X, y + 3);
    drawWhiteCalRowValue(idx, y, bgColor);
  } else if (currentScreen == SCREEN_WHITE_USE) {
    uint16_t col = 0x5DFF;
    if (idx == WUS_PROFILE || idx == WUS_POWER_STEP) col = ST77XX_YELLOW;
    else if (idx == WUS_OPEN_PLOT) col = ST77XX_GREEN;
    else if (idx == WUS_LED_OFF)   col = ST77XX_ORANGE;
    else if (idx == WUS_BACK_HOME) col = ST77XX_MAGENTA;
    tft.setTextColor(col, bgColor);
    tft.print(uiLangEn ? wusLabelsEn[idx] : wusLabelsPl[idx]);
    tft.setCursor(COL_VALUE_X, y + 3);
    drawWhiteUseRowValue(idx, y, bgColor);
  }
}

int getActiveMenuCount() {
  if (currentScreen == SCREEN_GENERAL_TEST) return GEN_MENU_COUNT;
  if (currentScreen == SCREEN_ROLLER_TEST)  return ROL_MENU_COUNT;
  if (currentScreen == SCREEN_SPECTRO_TEST) return SPC_MENU_COUNT;
  if (currentScreen == SCREEN_POWER_CFG)    return PWR_MENU_COUNT;
  if (currentScreen == SCREEN_WHITE_CALIB)  return WCL_MENU_COUNT;
  if (currentScreen == SCREEN_WHITE_USE)    return WUS_MENU_COUNT;
  return 1;
}

void drawStatusFooter(bool forceRedraw) {
  if (currentScreen == SCREEN_HOME || currentScreen == SCREEN_CALIB_WIZARD ||
      currentScreen == SCREEN_SPECTRUM_PLOT || currentScreen == SCREEN_GAMUT_INFO ||
      currentScreen == SCREEN_WHITE_PLOT) return;

  static int32_t lastStepShown = -999999;
  bool tempOk = !thermalLockout && (digitalRead(PIN_TEMP_S) == HIGH);

  if (!filmJammedFlag && batchState == BATCH_IDLE && (forceRedraw || tempBadgeStale || tempOk != lastTempOk)) {
    lastTempOk     = tempOk;
    tempBadgeStale = false;
    tft.fillRect(212, 5, 103, 20, tempOk ? 0x0320 : ST77XX_RED);
    tft.setCursor(218, 9);
    tft.setTextSize(1);
    tft.setTextColor(ST77XX_WHITE);
    tft.print(tempOk ? "TMP302: OK" : "TMP302: ALARM!");
  }

  int32_t currSteps = tmcStepCount;
  if (forceRedraw || currSteps != lastStepShown) {
    lastStepShown = currSteps;
    tft.setCursor(6, 226);
    tft.setTextSize(1);
    tft.setTextColor(0x7BEF, ST77XX_BLACK);
    char sBuf[56];
    int totalItems = getActiveMenuCount();
    snprintf(sBuf, sizeof(sBuf), tr("Poz:%2d/%2d | PWM:%ld.%ldkHz 11b | Kr:%-7ld", "Pos:%2d/%2d | PWM:%ld.%ldkHz 11b | St:%-7ld"),
             currentMenu + 1, totalItems, pwmFreqHz / 1000, (pwmFreqHz % 1000) / 100, currSteps);
    tft.print(sBuf);
  }
}

void drawCalibWizardScreen() {
  tft.fillScreen(ST77XX_BLACK);
  tft.fillRect(0, 0, 320, 34, 0x10A2);
  tft.setCursor(10, 9);
  tft.setTextSize(2);
  tft.setTextColor(ST77XX_CYAN);
  tft.print(tr("KALIBRACJA KLATKI 35MM", "35MM FRAME CALIBRATION"));

  if (calibStep == CAL_PULL_LEADER) {
    tft.setTextSize(2);
    tft.setCursor(12, 58);
    tft.setTextColor(ST77XX_YELLOW);
    tft.print(tr("WCIAGANIE FILMU...", "PULLING LEADER..."));
    tft.setTextSize(1);
    tft.setCursor(12, 92);
    tft.setTextColor(ST77XX_WHITE);
    tft.print(tr("Silnik obraca rolki przez 2 sekundy.", "Motor advances rollers for 2 seconds."));
  } else if (calibStep == CAL_ALIGN_F1_START) {
    tft.setTextSize(2);
    tft.setCursor(10, 46);
    tft.setTextColor(ST77XX_GREEN);
    tft.print(tr("KROK 1/3: POCZ. KL. 1", "STEP 1/3: FR. 1 START"));
    tft.setTextSize(1);
    tft.setTextColor(ST77XX_WHITE);
    tft.setCursor(10, 76);
    tft.print(tr("Wyrownaj POCZATEK 1. KLATKI do PRAWEJ", "Align START of FRAME 1 to the RIGHT"));
    tft.setCursor(10, 90);
    tft.print(tr("krawedzi okienka i kliknij SW1.", "edge of the gate and press SW1."));
  } else if (calibStep == CAL_ALIGN_F1_END) {
    tft.setTextSize(2);
    tft.setCursor(10, 46);
    tft.setTextColor(ST77XX_ORANGE);
    tft.print(tr("KROK 2/3: KONIEC KL. 1", "STEP 2/3: FR. 1 END"));
    tft.setTextSize(1);
    tft.setTextColor(ST77XX_WHITE);
    tft.setCursor(10, 76);
    tft.print(tr("Wyrownaj KONIEC 1. KLATKI do LEWEJ", "Align END of FRAME 1 to the LEFT"));
    tft.setCursor(10, 90);
    tft.print(tr("krawedzi okienka i kliknij SW1.", "edge of the gate and press SW1."));
  } else if (calibStep == CAL_ALIGN_F2_START) {
    tft.setTextSize(2);
    tft.setCursor(10, 46);
    tft.setTextColor(ST77XX_CYAN);
    tft.print(tr("KROK 3/3: POCZ. KL. 2", "STEP 3/3: FR. 2 START"));
    tft.setTextSize(1);
    tft.setTextColor(ST77XX_WHITE);
    tft.setCursor(10, 76);
    tft.print(tr("Przewin przez szczeline do POCZATKU", "Advance across the gap to the START"));
    tft.setCursor(10, 90);
    tft.print(tr("2. KLATKI z PRAWEJ strony i kliknij SW1.", "of FRAME 2 on RIGHT edge and press SW1."));
  } else if (calibStep == CAL_SUMMARY) {
    tft.setTextSize(2);
    tft.setCursor(10, 44);
    tft.setTextColor(ST77XX_GREEN);
    tft.print(tr("KALIBRACJA GOTOWA!", "CALIBRATION DONE!"));
    char buf[44];
    tft.setTextSize(1);
    tft.setTextColor(ST77XX_WHITE);
    tft.setCursor(12, 76);  snprintf(buf, sizeof(buf), tr("Klatka: %ld kr. | Szczelina: %ld kr.", "Frame: %ld st. | Gap: %ld st."), calibratedFrameSteps, calibratedGapSteps); tft.print(buf);
    tft.setCursor(12, 96);  snprintf(buf, sizeof(buf), tr("PELNY SKOK: %ld kr. (%ld Hz)", "TOTAL PITCH: %ld st. (%ld Hz)"), calibratedPitchSteps, tmcSpeedHz); tft.print(buf);
    tft.setCursor(12, 175); tft.setTextColor(ST77XX_GREEN); tft.print(tr("SW1: Cofnij na 1. klatke i zakoncz", "SW1: Rewind to frame 1 and finish"));
    tft.setCursor(12, 195); tft.setTextColor(0xBDF7);       tft.print(tr("SW2: Zostan na 2. klatce i zakoncz", "SW2: Stay on frame 2 and finish"));
  }
}

void updateCalibLiveCounter() {
  if (currentScreen != SCREEN_CALIB_WIZARD || calibStep == CAL_SUMMARY || calibStep == CAL_PULL_LEADER) return;
  tft.setCursor(10, 132);
  tft.setTextSize(2);
  tft.setTextColor(ST77XX_CYAN, ST77XX_BLACK);
  char buf[28];
  if (calibStep == CAL_ALIGN_F1_START)      snprintf(buf, sizeof(buf), tr("Poz: %-9ld kr.", "Pos: %-9ld st."), tmcStepCount);
  else if (calibStep == CAL_ALIGN_F1_END)   snprintf(buf, sizeof(buf), tr("Klatka: %-6ld kr.", "Frame : %-6ld st."), abs(tmcStepCount - calibPos1));
  else if (calibStep == CAL_ALIGN_F2_START) snprintf(buf, sizeof(buf), tr("Szczel: %-6ld kr.", "Gap   : %-6ld st."), abs(tmcStepCount - calibPos2));
  tft.print(buf);
}

void drawFullScreen() {
  if (currentScreen == SCREEN_HOME)          { drawHomeScreen(); return; }
  if (currentScreen == SCREEN_CALIB_WIZARD)  { drawCalibWizardScreen(); updateCalibLiveCounter(); return; }
  if (currentScreen == SCREEN_SPECTRUM_PLOT) { drawSpectrumGraphScreen(true); return; }
  if (currentScreen == SCREEN_GAMUT_INFO)    { drawGamutInfoScreen(true); return; }
  if (currentScreen == SCREEN_WHITE_PLOT)    { drawWhitePlotScreen(true); return; }

  tft.fillScreen(ST77XX_BLACK);
  drawHeaderBanner();
  int totalItems = getActiveMenuCount();
  for (int i = menuTopIndex; i < min(totalItems, menuTopIndex + VISIBLE_ROWS); i++) {
    drawMenuRow(i);
  }
  tft.drawFastHLine(0, 220, 320, 0x4208);
  drawStatusFooter(true);
}

void navigateMenu(int32_t deltaSteps) {
  padJtagEfuseArmed = false;
  int totalItems = getActiveMenuCount();
  int prevMenu = currentMenu;
  int prevTop  = menuTopIndex;

  currentMenu += (deltaSteps > 0) ? 1 : -1;
  if (currentMenu < 0) currentMenu = totalItems - 1;
  if (currentMenu >= totalItems) currentMenu = 0;

  if (currentMenu < menuTopIndex) menuTopIndex = currentMenu;
  else if (currentMenu >= menuTopIndex + VISIBLE_ROWS) menuTopIndex = currentMenu - VISIBLE_ROWS + 1;

  if (menuTopIndex != prevTop) {
    for (int i = menuTopIndex; i < min(totalItems, menuTopIndex + VISIBLE_ROWS); i++) drawMenuRow(i);
  } else {
    drawMenuRow(prevMenu);
    drawMenuRow(currentMenu);
  }
  drawStatusFooter(true);
}

void triggerFilmJam(const char* reason) {
  batchState     = BATCH_IDLE;
  encoderJogMode = false;
  editMode       = false;
  tmcMode        = TMC_OFF;
  filmJammedFlag = true;
  updateTmcHardware(true);
  if (currentScreen == SCREEN_CALIB_WIZARD) currentScreen = SCREEN_ROLLER_TEST;
  drawFullScreen();
}

// ============================================================================
// SETUP & LOOP
// ============================================================================
void setup() {
  initSafeHardwareState();
  Serial.begin(115200);
  Serial.println(F("========================================"));
  Serial.println(F(DEVICE_NAME " — Head Firmware v" FW_VERSION));
  Serial.println(F("Copyright (C) 2026 Szymon Sobon — Bobsonic Lab / Bobsonic Photo-Lab"));
  Serial.println(F("License: GNU GPLv3 | " REPO_URL));
  Serial.println(F("========================================"));

  prefs.begin("scanner", false);
  mstepIdx             = constrain((int32_t)prefs.getUChar("mstep", 3), 0, 8);
  calibratedFrameSteps = prefs.getInt("frameSteps", 3000);
  calibratedGapSteps   = prefs.getInt("gapSteps",   200);
  calibratedPitchSteps = prefs.getInt("pitchSteps", 3200);
  calibratedDir        = prefs.getChar("frameDir",  1);
  tmcSpeedHz           = constrain(prefs.getInt("speedHz", 1200), 50, TMC_MAX_STEP_HZ);
  pwmFreqHz            = constrain(prefs.getInt("pwmFreq", PWM_FREQ_DEF), PWM_FREQ_MIN, PWM_FREQ_MAX);
  uiLangEn             = prefs.getBool("langEn", DEFAULT_UI_LANG_EN != 0);

  // Globalne sufity mocy (skala 10..100% co 1%)
  channelCeilingPct[0] = constrain(prefs.getUChar("ceilPctW", 100), (uint8_t)10, (uint8_t)100);
  channelCeilingPct[1] = constrain(prefs.getUChar("ceilPctR", 100), (uint8_t)10, (uint8_t)100);
  channelCeilingPct[2] = constrain(prefs.getUChar("ceilPctG", 100), (uint8_t)10, (uint8_t)100);
  channelCeilingPct[3] = constrain(prefs.getUChar("ceilPctB", 100), (uint8_t)10, (uint8_t)100);
  for (uint8_t c = 0; c < 4; c++) syncCeilingPctToDuty(c);

  // Odczyt skanu 4-kanałowego (R, G, B, W)
  specData.calPermille[0] = constrain(prefs.getUShort("calStR", 300), (uint16_t)1, (uint16_t)400);
  specData.calPermille[1] = constrain(prefs.getUShort("calStG", 300), (uint16_t)1, (uint16_t)400);
  specData.calPermille[2] = constrain(prefs.getUShort("calStB", 300), (uint16_t)1, (uint16_t)400);
  specData.calPermille[3] = constrain(prefs.getUShort("calStW", 320), (uint16_t)1, (uint16_t)400);
  specData.calcLuxX10     = prefs.getUShort("calLux", 0);
  specData.calcCctKelvin  = prefs.getUShort("calCct", 0);
  prefs.getBytes("ledSpec4", specData.ledSpectrum, sizeof(specData.ledSpectrum));
  prefs.getBytes("pwrCrv",   specData.payload.powerCurve, sizeof(specData.payload.powerCurve));
  for (int i = 0; i < 4; i++) savedCalPermille[i] = specData.calPermille[i];

  // Odczyt wszystkich 9 profili Bieli z RGB (każdy po 10 progów 10..100%, v2.9: skala 0.1%)
  loadAllWhiteProfilesFromNVS();
  recalcTotalPitch();

  initPWM();

  const esp_timer_create_args_t tmcTimerArgs = { .callback = &onTmcTimer, .name = "tmc_step" };
  esp_timer_create(&tmcTimerArgs, &tmcTimer);

  const esp_timer_create_args_t io1TimerArgs = { .callback = &onAuxPwmTimer, .arg = &auxCh[0], .name = "io1_pwm" };
  esp_timer_create(&io1TimerArgs, &auxCh[0].timer);

  const esp_timer_create_args_t io8TimerArgs = { .callback = &onAuxPwmTimer, .arg = &auxCh[1], .name = "io8_pwm" };
  esp_timer_create(&io8TimerArgs, &auxCh[1].timer);

  initTmcUART();
  initEspNowHead();

  pinMode(PIN_TFT_CS, OUTPUT);  digitalWrite(PIN_TFT_CS, HIGH);
  pinMode(PIN_TFT_DC, OUTPUT);  digitalWrite(PIN_TFT_DC, HIGH);
  pinMode(PIN_TFT_RES, OUTPUT); digitalWrite(PIN_TFT_RES, HIGH);
  headBootTimer = millis();
}

void loop() {
  uint32_t now = millis();

  if (headBootStage != HBOOT_RUNNING) {
    checkAndRegisterUnicastPeer();
    thermalProtectionTask(now);

    if (headBootStage == HBOOT_RES_HIGH1 && (now - headBootTimer >= 50)) {
      digitalWrite(PIN_TFT_RES, LOW);
      headBootTimer = now;
      headBootStage = HBOOT_RES_LOW;
    } else if (headBootStage == HBOOT_RES_LOW && (now - headBootTimer >= 50)) {
      digitalWrite(PIN_TFT_RES, HIGH);
      headBootTimer = now;
      headBootStage = HBOOT_RES_HIGH2;
    } else if (headBootStage == HBOOT_RES_HIGH2 && (now - headBootTimer >= 150)) {
#if !USE_SOFTWARE_SPI
      SPI.begin(PIN_TFT_SCK, -1, PIN_TFT_MOSI, PIN_TFT_CS);
#endif
      tft.init(240, 320, TFT_SPI_MODE);
      tft.enableDisplay(false);
#if !USE_SOFTWARE_SPI
      tft.setSPISpeed(40000000);
#endif
      tft.setRotation(1);
      tft.setTextWrap(false);

      if (startBootLogoGif()) {
        headBootStage = HBOOT_PLAY_LOGO;
      } else {
        drawTextSplashScreen();
        tft.enableDisplay(true);
        gifNextFrameMs = millis() + TEXT_SPLASH_MS;
        headBootStage  = HBOOT_TEXT_HOLD;
      }
    } else if (headBootStage == HBOOT_PLAY_LOGO) {
      bool skipLogo = (digitalRead(PIN_ENC_SW1) == LOW) || (digitalRead(PIN_SW2) == LOW);
      if (skipLogo) {
        gif.close();
        portENTER_CRITICAL(&encMux); encDelta = 0; portEXIT_CRITICAL(&encMux);
        lastBtnState = LOW; lastBtnTime = now;
        lastSw2State = LOW; lastSw2Time = now;
        drawFullScreen();
        headBootStage = HBOOT_RUNNING;
      } else if ((int32_t)(now - gifNextFrameMs) >= 0) {
        int delayMs = 0;
        int res = gif.playFrame(false, &delayMs);
        if (res > 0) {
          gifNextFrameMs = millis() + (uint32_t)constrain(delayMs, 10, 500);
        } else {
          gif.close();
          gifNextFrameMs = millis() + (uint32_t)max(300, constrain(delayMs, 0, 600));
          headBootStage  = HBOOT_LOGO_HOLD;
        }
      }
    } else if (headBootStage == HBOOT_LOGO_HOLD) {
      bool skipHold = (digitalRead(PIN_ENC_SW1) == LOW) || (digitalRead(PIN_SW2) == LOW);
      if (skipHold) {
        portENTER_CRITICAL(&encMux); encDelta = 0; portEXIT_CRITICAL(&encMux);
        lastBtnState = LOW; lastBtnTime = now;
        lastSw2State = LOW; lastSw2Time = now;
        drawFullScreen();
        headBootStage = HBOOT_RUNNING;
      } else if ((int32_t)(now - gifNextFrameMs) >= 0) {
        drawTextSplashScreen();
        gifNextFrameMs = millis() + TEXT_SPLASH_MS;
        headBootStage  = HBOOT_TEXT_HOLD;
      }
    } else if (headBootStage == HBOOT_TEXT_HOLD) {
      bool skipText = (digitalRead(PIN_ENC_SW1) == LOW) || (digitalRead(PIN_SW2) == LOW);
      if (skipText || (int32_t)(now - gifNextFrameMs) >= 0) {
        portENTER_CRITICAL(&encMux); encDelta = 0; portEXIT_CRITICAL(&encMux);
        lastBtnState = digitalRead(PIN_ENC_SW1); lastBtnTime = now;
        lastSw2State = digitalRead(PIN_SW2);     lastSw2Time = now;
        drawFullScreen();
        headBootStage = HBOOT_RUNNING;
      }
    }
    return;
  }

  checkAndRegisterUnicastPeer();
  thermalProtectionTask(now);

  // Bezpieczny odbiór danych z Core 0 (ESP-NOW) pod spinlockiem espNowMux
  bool     doProbeHello  = false;
  bool     doRemSweep    = false;
  bool     doRemAbort    = false;
  bool     doLivePlot    = false;
  bool     doLivePlotRgb = false;
  bool     doResult      = false;
  bool     doLiveResult  = false;
  bool     connSnapshot  = false;
  uint32_t seenSnapshot  = 0;
  SpectralPacket liveResCopy = {0};

  portENTER_CRITICAL(&espNowMux);
  connSnapshot = probeConnected;
  seenSnapshot = lastProbeSeenMs;
  if (probeHelloFlag) {
    probeHelloFlag         = false;
    specData.battSocPct    = rxHelloBattSoc;
    specData.battVoltageMv = rxHelloBattMv;
    if (rxHelloSensorFault) specData.qualityFlags |= QF_SENSOR_FAULT;
    else                    specData.qualityFlags &= (uint8_t)~QF_SENSOR_FAULT;
    doProbeHello = true;
  }
  if (remoteSweepTrig) { remoteSweepTrig = false; doRemSweep = true; }
  if (remoteAbortTrig) { remoteAbortTrig = false; doRemAbort = true; }
  if (liveStepPlotFlag) {
    liveStepPlotFlag      = false;
    specData.qualityFlags = rxAckQualityFlags;
    memcpy(liveStepSpec, rxAckStepSpec, sizeof(liveStepSpec));
    if (rxAckSweepCh == SWEEP_CH_RGB_WHITE) {
      memcpy(liveWorkRgb, rxAckRgbwPerm, sizeof(liveWorkRgb));
      liveWorkLuxX10   = rxAckMixLuxX10;
      liveWorkCctK     = rxAckMixCctK;
      liveWorkMeasX    = rxAckMeasX10k;
      liveWorkMeasY    = rxAckMeasY10k;
      liveWorkErr10k   = rxAckErr10k;
      liveCalConverged = (rxAckLiveMode & LIVECAL_FLAG_CONVERGED) != 0;
      doLivePlotRgb    = true;
    } else {
      memcpy(specData.calPermille, rxAckCalPermille, sizeof(specData.calPermille));
      if (rxAckSweepCh < 4) {
        memcpy(specData.ledSpectrum[rxAckSweepCh], rxAckLedSpec, sizeof(liveStepSpec));
      }
      doLivePlot = true;
    }
  }
  if (resultReadyFlag) {
    resultReadyFlag = false;
    memcpy(&specData, &rxResultBuf, sizeof(SpectralPacket));
    doResult = true;
  }
  if (liveResultReadyFlag) {
    liveResultReadyFlag = false;
    memcpy(&liveResCopy, &rxLiveResultBuf, sizeof(SpectralPacket));
    doLiveResult = true;
  }
  portEXIT_CRITICAL(&espNowMux);

  // Porównanie z bieżącym millis() (signed) eliminuje wyścig Core 0 <-> Core 1,
  // w którym now < lastProbeSeenMs powodowało niedomiar uint32_t (0xFFFFFFFF > 8000) i fałszywe rozłączenie!
  static bool lastUiProbeConnected = false;
  uint32_t nowConn = millis();
  bool probeTimedOut = false;
  if (connSnapshot && ((int32_t)(nowConn - seenSnapshot) > PROBE_CONN_TIMEOUT_MS)) {
    portENTER_CRITICAL(&espNowMux);
    if (probeConnected && lastProbeSeenMs == seenSnapshot) {
      probeConnected = false;
      probeTimedOut  = true;
    }
    portEXIT_CRITICAL(&espNowMux);
  }
  bool uiConnNow = connSnapshot && !probeTimedOut;
  if (doProbeHello || uiConnNow != lastUiProbeConnected) {
    lastUiProbeConnected = uiConnNow;
    if (currentScreen == SCREEN_SPECTRO_TEST) drawMenuRow(SPC_PROBE_STATUS);
    if (currentScreen == SCREEN_WHITE_CALIB)  drawMenuRow(WCL_PROBE_STATUS);
  }
  if (doRemSweep) {
    if (currentScreen == SCREEN_WHITE_CALIB ||
        (currentScreen == SCREEN_WHITE_PLOT && whitePlotReturn == SCREEN_WHITE_CALIB)) {
      editMode = false;
      startLiveWhiteCal((uint8_t)wCalProfIdx, (uint8_t)wCalTierIdx);
    } else if (currentScreen == SCREEN_SPECTRO_TEST ||
               currentScreen == SCREEN_SPECTRUM_PLOT ||
               currentScreen == SCREEN_GAMUT_INFO) {
      editMode = false;
      startNonBlockingSweep();
    } else {
      sendCommandToProbe(MSG_CMD_ABORT_SWEEP);
    }
  }
  if (doRemAbort) {
    abortSweep();
    if (currentScreen == SCREEN_SPECTRUM_PLOT) drawSpectrumGraphScreen(false);
    else if (currentScreen == SCREEN_WHITE_PLOT) drawWhitePlotScreen(false);
  }

  // Świeży millis() zapobiega niedomiarowi (now - timer) tuż po startNonBlockingSweep/startLiveWhiteCal
  uint32_t nowSweep = millis();
  updateHeadSweepTask(nowSweep);
  updateLiveCalTask(nowSweep);

  if (doLivePlot) {
    if (currentScreen == SCREEN_SPECTRUM_PLOT && (sweepStep % 4 == 0)) {
      drawSpectrumGraphScreen(false);
    }
  }
  if (doLivePlotRgb) {
    if (currentScreen == SCREEN_WHITE_PLOT && liveCalState == LCAL_ACTIVE_STEP && (liveCalStep % 2 == 0)) {
      drawWhitePlotScreen(false);
    }
  }
  if (doResult) {
    sweepResultLost = false;
    sweepNoProbe    = false;
    headSweepState  = SWEEP_IDLE;
    setExclusiveChannelPermille(SWEEP_CH_OFF, 0);

    if (specData.qualityFlags & QF_SENSOR_FAULT) {
      for (int i = 0; i < 4; i++) specData.calPermille[i] = savedCalPermille[i];
    } else {
      for (int i = 0; i < 4; i++) savedCalPermille[i] = specData.calPermille[i];
      prefs.putUShort("calStR",  specData.calPermille[0]);
      prefs.putUShort("calStG",  specData.calPermille[1]);
      prefs.putUShort("calStB",  specData.calPermille[2]);
      prefs.putUShort("calStW",  specData.calPermille[3]);
      prefs.putUShort("calLux",  specData.calcLuxX10);
      prefs.putUShort("calCct",  specData.calcCctKelvin);
      prefs.putBytes("ledSpec4", specData.ledSpectrum, sizeof(specData.ledSpectrum));
      prefs.putBytes("pwrCrv",   specData.payload.powerCurve, sizeof(specData.payload.powerCurve));
    }

    if (currentScreen == SCREEN_SPECTRO_TEST) {
      for (int i = menuTopIndex; i < min((int)SPC_MENU_COUNT, menuTopIndex + VISIBLE_ROWS); i++) drawMenuRow(i);
    } else if (currentScreen == SCREEN_SPECTRUM_PLOT) {
      drawSpectrumGraphScreen(true);
    } else if (currentScreen == SCREEN_GAMUT_INFO) {
      drawGamutInfoScreen(false);
    }
  }
  if (doLiveResult) {
    liveCalLost        = false;
    liveCalNoProbe     = false;
    liveCalNoLight     = false;
    liveCalSensorFault = false;
    liveCalState       = LCAL_IDLE;
    setExclusiveChannelPermille(SWEEP_CH_OFF, 0);

    if (liveResCopy.qualityFlags & QF_SENSOR_FAULT) {
      liveCalSensorFault = true;
      specData.qualityFlags |= QF_SENSOR_FAULT;
    } else if (liveResCopy.rgbMixLuxX10 == 0 || liveResCopy.liveErrX10000 >= 9999) {
      liveCalNoLight = true;
    } else if (liveCalProfRun < WHITE_PROF_COUNT && liveCalTierRun < WHITE_TIER_COUNT) {
      WhiteCalSlot& slot = whiteCalTbl[liveCalProfRun][liveCalTierRun];
      slot.valid  = 1;
      slot.flags  = (liveResCopy.qualityFlags & QF_SAT_RGB_WHITE) | (liveResCopy.liveCalMode & LIVECAL_FLAG_CONVERGED);
      // v2.9: zapis w skali 1..1000 (co 0.1%)
      slot.rgb[0] = constrain(liveResCopy.rgbWhitePermille[0], (uint16_t)1, (uint16_t)1000);
      slot.rgb[1] = constrain(liveResCopy.rgbWhitePermille[1], (uint16_t)1, (uint16_t)1000);
      slot.rgb[2] = constrain(liveResCopy.rgbWhitePermille[2], (uint16_t)1, (uint16_t)1000);
      slot.luxX10 = liveResCopy.rgbMixLuxX10;
      slot.cctK   = liveResCopy.rgbMixCctKelvin;
      slot.measX  = liveResCopy.targetX10000;
      slot.measY  = liveResCopy.targetY10000;
      slot.err10k = liveResCopy.liveErrX10000;
      memcpy(slot.spec, liveResCopy.payload.stepSpectrum, sizeof(slot.spec));
      saveWhiteProfileToNVS(liveCalProfRun);
    }

    if (currentScreen == SCREEN_WHITE_CALIB) {
      for (int i = menuTopIndex; i < min((int)WCL_MENU_COUNT, menuTopIndex + VISIBLE_ROWS); i++) drawMenuRow(i);
    } else if (currentScreen == SCREEN_WHITE_PLOT) {
      drawWhitePlotScreen(true);
    }
  }

  // Obsługa rampy i stanów silnika krokowego TMC2209
  static uint32_t lastRampTick = 0;
  if (now - lastRampTick >= 10) {
    lastRampTick = now;
    if (engState == ENG_CONTINUOUS && (tmcMode == TMC_CW || tmcMode == TMC_CCW)) {
      if (currentSpeedHz != tmcSpeedHz) {
        tmcAtTargetSpeed = false;
        currentSpeedHz += constrain(tmcSpeedHz - currentSpeedHz, -250, 120);
        applyStepTimerPeriod(currentSpeedHz);
        if (currentSpeedHz == tmcSpeedHz) { tmcAtTargetSpeed = true; tmcRampStableTime = now; }
      }
    } else if (engState == ENG_POSITION) {
      int32_t rem = abs(tmcTargetSteps - tmcStepCount);
      if (rem > 0) {
        int32_t maxAllowed = encoderJogMode ? max((int32_t)1200, tmcSpeedHz) : tmcSpeedHz;
        int32_t decelZone  = max((int32_t)80, calibratedPitchSteps / 4);
        int32_t desiredHz  = (rem < decelZone) ? map(rem, 0, decelZone, 140, maxAllowed) : maxAllowed;
        if (desiredHz > currentSpeedHz) currentSpeedHz = min(desiredHz, currentSpeedHz + max((int32_t)40, maxAllowed / 18));
        else                            currentSpeedHz = desiredHz;
        applyStepTimerPeriod(currentSpeedHz);
        tmcAtTargetSpeed = (currentSpeedHz >= (maxAllowed * 8) / 10);
      } else {
        currentSpeedHz = 180;
        tmcAtTargetSpeed = false;
      }
    }
  }

  if (currentScreen == SCREEN_CALIB_WIZARD && calibStep == CAL_PULL_LEADER && (now - calibTimer >= 2000)) {
    calibStep = CAL_ALIGN_F1_START;
    calibPos1 = tmcStepCount;
    encoderJogMode = true;
    startPositionMoveTo(tmcStepCount);
    drawCalibWizardScreen();
    updateCalibLiveCounter();
  }

  if (batchState != BATCH_IDLE) {
    if (batchState == BATCH_MOVING_FRAME && tmcStepCount == tmcTargetSteps) {
      batchState = BATCH_SHUTTER_PULSE;
      batchPhaseTimer = now;
      digitalWrite(PIN_SHUTTER, HIGH);
    } else if (batchState == BATCH_SHUTTER_PULSE && (now - batchPhaseTimer >= 1000)) {
      digitalWrite(PIN_SHUTTER, LOW);
      batchState = BATCH_SETTLE_WAIT;
      batchPhaseTimer = now;
    } else if (batchState == BATCH_SETTLE_WAIT && (now - batchPhaseTimer >= 400)) {
      if (batchCurrentFrame < batchTotalFrames) {
        batchCurrentFrame++;
        batchState = BATCH_MOVING_FRAME;
        drawHeaderBanner();
        startPositionMoveTo(tmcStepCount + (calibratedPitchSteps * calibratedDir));
      } else {
        batchState = BATCH_IDLE;
        tmcMode = TMC_HOLD;
        updateTmcHardware(true);
        drawHeaderBanner();
        drawMenuRow(ROL_START_BATCH);
        drawMenuRow(ROL_CONT_MOVE);
      }
    }
  }

  bool motorMoving = (engState == ENG_CONTINUOUS && (tmcMode == TMC_CW || tmcMode == TMC_CCW)) ||
                     (engState == ENG_POSITION && abs(tmcTargetSteps - tmcStepCount) > 20);
  updateTmcSgNonBlockingPoll(now, motorMoving);

  bool sgArmed = motorMoving && (tmcStallThresh > 0) && tmcAtTargetSpeed && (now - tmcRampStableTime > 200);
  if (sgArmed && (digitalRead(PIN_TMC_DIAG) == HIGH || (liveSgResult > 0 && liveSgResult < (uint16_t)(tmcStallThresh * 2)))) {
    triggerFilmJam("STALLGUARD");
  }

  if (shutterIntervalEn && batchState == BATCH_IDLE) {
    uint32_t elapsed = now - shutterPhaseStart;
    if (shutterPinActive && elapsed >= 1000) {
      shutterPinActive = false;
      shutterPhaseStart = now;
      digitalWrite(PIN_SHUTTER, LOW);
      if (currentScreen == SCREEN_GENERAL_TEST) drawMenuRow(GEN_SHUTTER);
    } else if (!shutterPinActive && elapsed >= 5000) {
      shutterPinActive = true;
      shutterPhaseStart = now;
      digitalWrite(PIN_SHUTTER, HIGH);
      if (currentScreen == SCREEN_GENERAL_TEST) drawMenuRow(GEN_SHUTTER);
    }
  }

  // Odczyt enkodera pod spinlockiem encMux
  int32_t steps = 0;
  portENTER_CRITICAL(&encMux);
  if (abs(encDelta) >= 4) { steps = encDelta / 4; encDelta %= 4; }
  portEXIT_CRITICAL(&encMux);

  if (steps != 0) {
    if (currentScreen == SCREEN_HOME) {
      int prevSel = homeSelection;
      homeSelection = (homeSelection + (steps > 0 ? 1 : 5)) % 6;
      if (prevSel != homeSelection) {
        drawHomeCard(prevSel, false);
        drawHomeCard(homeSelection, true);
      }
    } else if (currentScreen == SCREEN_SPECTRUM_PLOT) {
      plotViewMode = (plotViewMode + (steps > 0 ? 1 : 5)) % 6;
      drawSpectrumGraphScreen(false);
    } else if (currentScreen == SCREEN_GAMUT_INFO) {
      gamutPageMode = (gamutPageMode + (steps > 0 ? 1 : 3)) % 4;
      drawGamutInfoScreen(false);
    } else if (currentScreen == SCREEN_WHITE_PLOT) {
      whitePlotSubView = (whitePlotSubView + 1) % 2;
      drawWhitePlotScreen(false);
    } else if (currentScreen == SCREEN_CALIB_WIZARD) {
      if (calibStep >= CAL_ALIGN_F1_START && calibStep <= CAL_ALIGN_F2_START) {
        addEncoderShaftSteps(steps);
        updateCalibLiveCounter();
      }
    } else if (currentScreen == SCREEN_ROLLER_TEST && encoderJogMode) {
      addEncoderShaftSteps(steps);
    } else if (!editMode) {
      navigateMenu(steps);
    } else if (currentScreen == SCREEN_GENERAL_TEST) {
      int32_t deltaSteps025 = calcEncoderPermilleDelta(steps);
      switch (currentMenu) {
        case GEN_WHITE:
        case GEN_RED:
        case GEN_GREEN:
        case GEN_BLUE:
          ledPermille[currentMenu] = constrain(ledPermille[currentMenu] + deltaSteps025, (int32_t)0, (int32_t)400);
          updateChannelPWM(currentMenu);
          break;
        case GEN_SHUTTER:
          shutterIntervalEn = !shutterIntervalEn;
          shutterPinActive  = shutterIntervalEn;
          shutterPhaseStart = now;
          digitalWrite(PIN_SHUTTER, shutterPinActive ? HIGH : LOW);
          break;
        case GEN_DRV8220: drvMode = (drvMode + (steps > 0 ? 1 : 3)) % 4; updateDrv8220(); break;
        case GEN_IO1_MODE: auxCh[0].mode = (auxCh[0].mode + (steps > 0 ? 1 : 2)) % 3; updateAuxChannel(0); break;
        case GEN_IO1_DUTY: auxCh[0].dutyPct = constrain(auxCh[0].dutyPct + steps, 0, 100); updateAuxChannel(0); break;
        case GEN_IO1_FREQ: {
          int32_t fStep = (auxCh[0].freqDeciHz < 20) ? 1 : ((auxCh[0].freqDeciHz < 100) ? 5 : ((auxCh[0].freqDeciHz < 1000) ? 50 : 500));
          auxCh[0].freqDeciHz = constrain(auxCh[0].freqDeciHz + steps * fStep, 1, 10000);
          updateAuxChannel(0);
          break;
        }
        case GEN_IO8_MODE: auxCh[1].mode = (auxCh[1].mode + (steps > 0 ? 1 : 2)) % 3; updateAuxChannel(1); break;
        case GEN_IO8_DUTY: auxCh[1].dutyPct = constrain(auxCh[1].dutyPct + steps, 0, 100); updateAuxChannel(1); break;
        case GEN_IO8_FREQ: {
          int32_t fStep = (auxCh[1].freqDeciHz < 20) ? 1 : ((auxCh[1].freqDeciHz < 100) ? 5 : ((auxCh[1].freqDeciHz < 1000) ? 50 : 500));
          auxCh[1].freqDeciHz = constrain(auxCh[1].freqDeciHz + steps * fStep, 1, 10000);
          updateAuxChannel(1);
          break;
        }
        case GEN_TMC_MODE: tmcMode = (tmcMode + (steps > 0 ? 1 : 3)) % 4; updateTmcHardware(true); break;
      }
      drawMenuRow(currentMenu);
    } else if (currentScreen == SCREEN_ROLLER_TEST) {
      switch (currentMenu) {
        case ROL_MICROSTEPS: {
          uint16_t oldM = microstepTable[mstepIdx];
          mstepIdx = constrain(mstepIdx + (steps > 0 ? 1 : -1), 0, 8);
          uint16_t newM = microstepTable[mstepIdx];
          calibratedFrameSteps = max((int32_t)10, (calibratedFrameSteps * (int32_t)newM) / (int32_t)oldM);
          calibratedGapSteps   = max((int32_t)0,  (calibratedGapSteps   * (int32_t)newM) / (int32_t)oldM);
          recalcTotalPitch();
          tmcSpeedHz = calcOptimalSpeedForPitch(calibratedPitchSteps);
          configureTmcRegisters();
          markCalibDirty();
          drawMenuRow(ROL_SPEED); drawMenuRow(ROL_FRAME_WIDTH); drawMenuRow(ROL_GAP_WIDTH); drawMenuRow(ROL_TOTAL_PITCH);
          break;
        }
        case ROL_SPEED:
          tmcSpeedHz = constrain(tmcSpeedHz + steps * ((tmcSpeedHz < 500) ? 25 : 100), 50, TMC_MAX_STEP_HZ);
          markCalibDirty();
          break;
        case ROL_STALLGUARD:
          tmcStallThresh = constrain(tmcStallThresh + (steps * 5), 0, 250);
          tmcWriteRegister(0x40, (uint32_t)tmcStallThresh);
          break;
        case ROL_FRAME_WIDTH:
          calibratedFrameSteps = constrain(calibratedFrameSteps + (steps * 10), 10, 500000);
          recalcTotalPitch(); markCalibDirty(); drawMenuRow(ROL_TOTAL_PITCH);
          break;
        case ROL_GAP_WIDTH:
          calibratedGapSteps = constrain(calibratedGapSteps + (steps * 5), 0, 100000);
          recalcTotalPitch(); markCalibDirty(); drawMenuRow(ROL_TOTAL_PITCH);
          break;
        case ROL_TOTAL_PITCH:
          calibratedGapSteps = constrain(calibratedPitchSteps + (steps * 10), calibratedFrameSteps, 600000) - calibratedFrameSteps;
          recalcTotalPitch(); markCalibDirty(); drawMenuRow(ROL_GAP_WIDTH);
          break;
        case ROL_BATCH_COUNT: batchIdx = (batchIdx + (steps > 0 ? 1 : 4)) % 5; break;
        case ROL_CONT_MOVE:   tmcMode = (tmcMode + (steps > 0 ? 1 : 3)) % 4; updateTmcHardware(true); break;
      }
      drawMenuRow(currentMenu);
    } else if (currentScreen == SCREEN_SPECTRO_TEST) {
      if (currentMenu == SPC_SINGLE_TEST && headSweepState == SWEEP_IDLE) {
        singleChPreview = (singleChPreview + (steps > 0 ? 1 : 4)) % 5;
        if (singleChPreview == 0)      setExclusiveChannelPermille(SWEEP_CH_OFF, 0);
        else if (singleChPreview == 1) setExclusiveChannelPermille(SWEEP_CH_RED,   specData.calPermille[0] > 0 ? specData.calPermille[0] : 300);
        else if (singleChPreview == 2) setExclusiveChannelPermille(SWEEP_CH_GREEN, specData.calPermille[1] > 0 ? specData.calPermille[1] : 300);
        else if (singleChPreview == 3) setExclusiveChannelPermille(SWEEP_CH_BLUE,  specData.calPermille[2] > 0 ? specData.calPermille[2] : 300);
        else if (singleChPreview == 4) setExclusiveChannelPermille(SWEEP_CH_WHITE, specData.calPermille[3] > 0 ? specData.calPermille[3] : 320);
        drawMenuRow(SPC_SINGLE_TEST);
      }
    } else if (currentScreen == SCREEN_POWER_CFG) {
      switch (currentMenu) {
        case PWR_PWM_FREQ:
          pwmFreqHz = constrain(pwmFreqHz + (steps * PWM_FREQ_STEP), PWM_FREQ_MIN, PWM_FREQ_MAX);
          updateFrequencyPWM();
          markCalibDirty();
          drawStatusFooter(true);
          drawMenuRow(PWR_SAVE_NOW);
          break;
        case PWR_CEIL_WHITE:
        case PWR_CEIL_RED:
        case PWR_CEIL_GREEN:
        case PWR_CEIL_BLUE: {
          uint8_t cIdx = (uint8_t)(currentMenu - PWR_CEIL_WHITE);
          int32_t dPct = (abs(steps) >= 3) ? (steps * 5) : steps; // Skok 1% (szybki obrót 5%)
          int32_t newP = (int32_t)channelCeilingPct[cIdx] + dPct;
          channelCeilingPct[cIdx] = (uint8_t)constrain(newP, (int32_t)10, (int32_t)100);
          syncCeilingPctToDuty(cIdx);
          updateChannelPWM(cIdx);
          markCalibDirty();
          drawMenuRow(PWR_SAVE_NOW);
          break;
        }
      }
      drawMenuRow(currentMenu);
    } else if (currentScreen == SCREEN_WHITE_CALIB) {
      if (liveCalState == LCAL_IDLE) {
        if (currentMenu == WCL_PROFILE) {
          liveCalNoProbe     = false;
          liveCalLost        = false;
          liveCalNoLight     = false;
          liveCalSensorFault = false;
          wCalProfIdx = (wCalProfIdx + (steps > 0 ? 1 : (WHITE_PROF_COUNT - 1))) % WHITE_PROF_COUNT;
          for (int i = WCL_PROFILE; i <= WCL_DEL_TIER; i++) drawMenuRow(i);
        } else if (currentMenu == WCL_POWER_TIER) {
          liveCalNoProbe     = false;
          liveCalLost        = false;
          liveCalNoLight     = false;
          liveCalSensorFault = false;
          wCalTierIdx = constrain(wCalTierIdx + (steps > 0 ? 1 : -1), (int32_t)0, (int32_t)(WHITE_TIER_COUNT - 1));
          for (int i = WCL_POWER_TIER; i <= WCL_DEL_TIER; i++) drawMenuRow(i);
        }
      }
    } else if (currentScreen == SCREEN_WHITE_USE) {
      if (currentMenu == WUS_PROFILE) {
        wUseProfIdx = (wUseProfIdx + (steps > 0 ? 1 : (WHITE_PROF_COUNT - 1))) % WHITE_PROF_COUNT;
        if (wUseTierIdx >= 0) {
          wUseTierIdx = findNearestCalibratedTier((uint8_t)wUseProfIdx, wUseTierIdx);
        }
        applyWhiteUseOutput();
        for (int i = WUS_PROFILE; i <= WUS_LED_OFF; i++) drawMenuRow(i);
      } else if (currentMenu == WUS_POWER_STEP) {
        wUseTierIdx = stepWhiteUseTier((uint8_t)wUseProfIdx, wUseTierIdx, (steps > 0 ? 1 : -1));
        applyWhiteUseOutput();
        for (int i = WUS_POWER_STEP; i <= WUS_LED_OFF; i++) drawMenuRow(i);
      }
    }
  }

  // Obsługa przycisku enkodera SW1
  bool btnState = digitalRead(PIN_ENC_SW1);
  if (btnState == LOW && lastBtnState == HIGH && (now - lastBtnTime > 180)) {
    lastBtnTime = now;
    if (filmJammedFlag) {
      filmJammedFlag = false;
      drawFullScreen();
    } else if (currentScreen == SCREEN_SPECTRUM_PLOT || currentScreen == SCREEN_GAMUT_INFO) {
      currentScreen = SCREEN_SPECTRO_TEST;
      drawFullScreen();
    } else if (currentScreen == SCREEN_WHITE_PLOT) {
      currentScreen = whitePlotReturn;
      drawFullScreen();
    } else if (currentScreen == SCREEN_HOME) {
      currentMenu  = 0;
      menuTopIndex = 0;
      editMode     = false;
      if (homeSelection == 0)      currentScreen = SCREEN_GENERAL_TEST;
      else if (homeSelection == 1) currentScreen = SCREEN_ROLLER_TEST;
      else if (homeSelection == 2) currentScreen = SCREEN_SPECTRO_TEST;
      else if (homeSelection == 3) currentScreen = SCREEN_POWER_CFG;
      else if (homeSelection == 4) currentScreen = SCREEN_WHITE_CALIB;
      else                         { wUseTierIdx = -1; currentScreen = SCREEN_WHITE_USE; }
      drawFullScreen();
    } else if (currentScreen == SCREEN_CALIB_WIZARD) {
      if (calibStep == CAL_PULL_LEADER) calibTimer = now - 2500;
      else if (calibStep == CAL_ALIGN_F1_START) { calibPos1 = tmcStepCount; calibStep = CAL_ALIGN_F1_END; drawCalibWizardScreen(); updateCalibLiveCounter(); }
      else if (calibStep == CAL_ALIGN_F1_END) {
        calibPos2 = tmcStepCount;
        int32_t fd = calibPos2 - calibPos1;
        if (abs(fd) >= 10) { calibratedFrameSteps = abs(fd); calibratedDir = (fd >= 0) ? 1 : -1; }
        calibStep = CAL_ALIGN_F2_START; drawCalibWizardScreen(); updateCalibLiveCounter();
      } else if (calibStep == CAL_ALIGN_F2_START) {
        calibPos3 = tmcStepCount;
        calibratedGapSteps = abs(calibPos3 - calibPos2);
        recalcTotalPitch();
        tmcSpeedHz = calcOptimalSpeedForPitch(calibratedPitchSteps);
        saveCalibrationToNVS();
        encoderJogMode = false;
        calibStep = CAL_SUMMARY;
        drawCalibWizardScreen();
      } else if (calibStep == CAL_SUMMARY) {
        startPositionMoveTo(calibPos2);
        currentScreen = SCREEN_ROLLER_TEST;
        drawFullScreen();
      }
    } else if (currentScreen == SCREEN_GENERAL_TEST) {
      if (currentMenu == GEN_JTAG_EFUSE) {
        if (!isPadJtagEfuseBurned()) {
          if (!padJtagEfuseArmed) padJtagEfuseArmed = true;
          else { burnPadJtagEfuseOnly(); padJtagEfuseArmed = false; }
        }
        drawMenuRow(GEN_JTAG_EFUSE);
      } else if (currentMenu == GEN_ALL_OFF) {
        stopAllOutputs();
        drawFullScreen();
      } else if (currentMenu == GEN_BACK_HOME) {
        stopAllOutputs();
        currentScreen = SCREEN_HOME;
        drawFullScreen();
      } else {
        editMode = !editMode;
        drawMenuRow(currentMenu);
      }
    } else if (currentScreen == SCREEN_ROLLER_TEST) {
      if (currentMenu == ROL_JOG_HANDWHEEL) {
        encoderJogMode = !encoderJogMode; editMode = encoderJogMode;
        if (encoderJogMode) { batchState = BATCH_IDLE; startPositionMoveTo(tmcStepCount); }
        else { tmcMode = TMC_HOLD; updateTmcHardware(true); }
        drawMenuRow(ROL_JOG_HANDWHEEL); drawMenuRow(ROL_CONT_MOVE);
      } else if (currentMenu == ROL_CALIB_WIZARD) {
        batchState = BATCH_IDLE; encoderJogMode = false; editMode = false;
        currentScreen = SCREEN_CALIB_WIZARD; calibStep = CAL_PULL_LEADER; calibTimer = now;
        tmcMode = (calibratedDir >= 0) ? TMC_CW : TMC_CCW; updateTmcHardware(true);
        drawCalibWizardScreen();
      } else if (currentMenu == ROL_START_BATCH) {
        if (batchState != BATCH_IDLE) {
          batchState = BATCH_IDLE; digitalWrite(PIN_SHUTTER, LOW); tmcMode = TMC_HOLD; updateTmcHardware(true);
        } else {
          if (nvsDirty) saveCalibrationToNVS();
          encoderJogMode = false; editMode = false; recalcTotalPitch();
          batchTotalFrames = batchOptions[batchIdx]; batchCurrentFrame = 1; batchState = BATCH_MOVING_FRAME;
          startPositionMoveTo(tmcStepCount + (calibratedPitchSteps * calibratedDir));
        }
        drawHeaderBanner(); drawMenuRow(ROL_START_BATCH);
      } else if (currentMenu == ROL_BACK_HOME) {
        if (nvsDirty) saveCalibrationToNVS();
        stopAllOutputs(); currentScreen = SCREEN_HOME; drawFullScreen();
      } else { editMode = !editMode; drawMenuRow(currentMenu); }
    } else if (currentScreen == SCREEN_SPECTRO_TEST) {
      if (currentMenu == SPC_START_SWEEP) {
        if (headSweepState != SWEEP_IDLE) {
          abortSweep();
        } else {
          if (nvsDirty) saveCalibrationToNVS();
          editMode = false;
          startNonBlockingSweep();
        }
      } else if (currentMenu == SPC_OPEN_GRAPH) {
        currentScreen = SCREEN_SPECTRUM_PLOT;
        drawSpectrumGraphScreen(true);
      } else if (currentMenu == SPC_OPEN_GAMUT) {
        currentScreen = SCREEN_GAMUT_INFO;
        drawGamutInfoScreen(true);
      } else if (currentMenu == SPC_BACK_HOME) {
        if (nvsDirty) saveCalibrationToNVS();
        stopAllOutputs(); currentScreen = SCREEN_HOME; drawFullScreen();
      } else if (currentMenu == SPC_SINGLE_TEST) {
        if (headSweepState == SWEEP_IDLE) {
          editMode = !editMode;
          drawMenuRow(currentMenu);
        }
      }
    } else if (currentScreen == SCREEN_POWER_CFG) {
      if (currentMenu == PWR_LANGUAGE) {
        uiLangEn = !uiLangEn;
        prefs.putBool("langEn", uiLangEn);
        drawFullScreen();
      } else if (currentMenu == PWR_RESET_100) {
        for (uint8_t c = 0; c < 4; c++) {
          channelCeilingPct[c] = 100;
          syncCeilingPctToDuty(c);
          updateChannelPWM(c);
        }
        saveCalibrationToNVS();
        drawFullScreen();
      } else if (currentMenu == PWR_SAVE_NOW) {
        saveCalibrationToNVS();
        drawMenuRow(PWR_SAVE_NOW);
      } else if (currentMenu == PWR_BACK_HOME) {
        if (nvsDirty) saveCalibrationToNVS();
        editMode = false;
        currentScreen = SCREEN_HOME;
        drawFullScreen();
      } else {
        editMode = !editMode;
        if (!editMode && nvsDirty) saveCalibrationToNVS();
        drawMenuRow(currentMenu);
        drawMenuRow(PWR_SAVE_NOW);
      }
    } else if (currentScreen == SCREEN_WHITE_CALIB) {
      if (currentMenu == WCL_START_CAL) {
        if (liveCalState != LCAL_IDLE) {
          abortLiveCal();
        } else {
          if (nvsDirty) saveCalibrationToNVS();
          editMode = false;
          startLiveWhiteCal((uint8_t)wCalProfIdx, (uint8_t)wCalTierIdx);
        }
      } else if (currentMenu == WCL_OPEN_PLOT) {
        whitePlotReturn  = SCREEN_WHITE_CALIB;
        whitePlotSubView = 0;
        currentScreen    = SCREEN_WHITE_PLOT;
        drawWhitePlotScreen(true);
      } else if (currentMenu == WCL_DEL_TIER) {
        if (liveCalState == LCAL_IDLE && whiteCalTbl[wCalProfIdx][wCalTierIdx].valid) {
          memset(&whiteCalTbl[wCalProfIdx][wCalTierIdx], 0, sizeof(WhiteCalSlot));
          saveWhiteProfileToNVS((uint8_t)wCalProfIdx);
          for (int i = WCL_PROFILE; i <= WCL_DEL_TIER; i++) drawMenuRow(i);
        }
      } else if (currentMenu == WCL_BACK_HOME) {
        abortLiveCal();
        stopAllOutputs();
        editMode      = false;
        currentScreen = SCREEN_HOME;
        drawFullScreen();
      } else if (currentMenu == WCL_PROFILE || currentMenu == WCL_POWER_TIER) {
        if (liveCalState == LCAL_IDLE) {
          editMode = !editMode;
          drawMenuRow(currentMenu);
        }
      }
    } else if (currentScreen == SCREEN_WHITE_USE) {
      if (currentMenu == WUS_OPEN_PLOT) {
        whitePlotReturn  = SCREEN_WHITE_USE;
        whitePlotSubView = 0;
        currentScreen    = SCREEN_WHITE_PLOT;
        drawWhitePlotScreen(true);
      } else if (currentMenu == WUS_LED_OFF) {
        wUseTierIdx = -1;
        editMode    = false;
        applyWhiteUseOutput();
        for (int i = WUS_POWER_STEP; i <= WUS_LED_OFF; i++) drawMenuRow(i);
      } else if (currentMenu == WUS_BACK_HOME) {
        stopAllOutputs();
        editMode      = false;
        currentScreen = SCREEN_HOME;
        drawFullScreen();
      } else if (currentMenu == WUS_PROFILE || currentMenu == WUS_POWER_STEP) {
        editMode = !editMode;
        drawMenuRow(currentMenu);
      }
    }
  }
  lastBtnState = btnState;

  // Obsługa przycisku SW2 (szybki powrót / awaryjny STOP)
  bool sw2State = digitalRead(PIN_SW2);
  if (sw2State == LOW && lastSw2State == HIGH && (now - lastSw2Time > 180)) {
    lastSw2Time = now;
    if (currentScreen == SCREEN_SPECTRUM_PLOT || currentScreen == SCREEN_GAMUT_INFO) {
      currentScreen = SCREEN_SPECTRO_TEST;
      drawFullScreen();
    } else if (currentScreen == SCREEN_WHITE_PLOT) {
      currentScreen = whitePlotReturn;
      drawFullScreen();
    } else if (currentScreen == SCREEN_CALIB_WIZARD && calibStep == CAL_SUMMARY) {
      tmcMode = TMC_HOLD; updateTmcHardware(true); currentScreen = SCREEN_ROLLER_TEST; drawFullScreen();
    } else {
      if (nvsDirty) saveCalibrationToNVS();
      portENTER_CRITICAL(&tmcMux);
      tmcStepCount   = 0;
      tmcTargetSteps = 0;
      portEXIT_CRITICAL(&tmcMux);
      filmJammedFlag = false;
      stopAllOutputs();
      drawFullScreen();
    }
  }
  lastSw2State = sw2State;

  // Opóźniony zapis NVS po zmianach (gdy nic nie pracuje)
  if (nvsDirty && ((int32_t)(millis() - nvsDirtyAt) >= NVS_SAVE_DELAY_MS) &&
      headSweepState == SWEEP_IDLE && liveCalState == LCAL_IDLE && batchState == BATCH_IDLE &&
      (engState == ENG_IDLE || (engState == ENG_POSITION && tmcTargetSteps == tmcStepCount))) {
    saveCalibrationToNVS();
    if (currentScreen == SCREEN_POWER_CFG) drawMenuRow(PWR_SAVE_NOW);
  }

  static uint32_t lastFooterUpdate = 0;
  if (now - lastFooterUpdate >= 100) {
    lastFooterUpdate = now;
    if (currentScreen == SCREEN_CALIB_WIZARD) updateCalibLiveCounter();
    else drawStatusFooter(false);
  }
}