#pragma once

#include <Arduino.h>

#include "adapters/Adapter.h"
#include "logic/IoRoles.h"

#if __has_include("UserConfig.h") && !defined(T4_DEFAULTS)
#include "UserConfig.h"
#else
#include "DefaultConfig.h"
#endif

const int PIN_SDA           = 4;
const int PIN_SCL           = 5;
const int PIN_SDA1          = 6;
const int PIN_SCL1          = 7;
const int PIN_ONEWIRE       = 16;
const int PIN_CHARGE_ENABLE = 17;
const int PIN_BTN           = 18;
const int PIN_BUZZER        = 19;
const int PIN_BYPASS_SENSE  = 11;  // low = bypass closed
const int PIN_IGN_SENSE     = 26;  // ADC0

// hardware2 only
const int PIN_CAN_MISO      = 0;
const int PIN_CAN_CS        = 1;
const int PIN_CAN_SCK       = 2;
const int PIN_CAN_MOSI      = 3;
const int PIN_VE1_TX        = 8;
const int PIN_VE1_RX        = 9;
const int PIN_IO_OUT[]      = {14, 15, 20, 21};   // high = on
const int PIN_IO_IN[]       = {27, 28, 12, 13};   // the first two analog

const float T_ON   = 8.0f;
const float T_OFF  = 5.0f;
const float T_HIGH_ON  = 42.0f;
const float T_HIGH_OFF = 45.0f;

const unsigned long ON_DELAY_MS = 2UL * 60UL * 1000UL;
const unsigned long MIN_OFF_MS  = 5UL * 60UL * 1000UL;

const unsigned long SENSOR_SETTLE_MS = 30UL * 1000UL;

const unsigned long EVENT_SUSTAIN_MS = 10UL * 1000UL;

const int LOG_CAPACITY = 2048;
// 28 B each, one 4 KB flash block per file
const int LOG_SEGMENT_RECORDS = 64;

const int LOG_JSON_MAX_ENTRIES = 20;

// One 4 KB flash block each.
const int DIAG_SEGMENTS = 32;
const int DIAG_SEGMENT_RECORDS = 128;
const int DIAG_SUMMARY_ROWS = 96;
#ifdef T4_FAULTS
// For T3.36 and T3.37.
const int DIAG_BUILDS = 9;
const int DIAG_DETAIL_PER_BOOT = 255;
const uint32_t DIAG_DETAIL_REPEAT_S = 0;
#else
const int DIAG_BUILDS = 8;
const int DIAG_DETAIL_PER_BOOT = 10;
const uint32_t DIAG_DETAIL_REPEAT_S = 3600;
#endif
const uint32_t DIAG_SUMMARY_SAVE_MS = 10UL * 60UL * 1000UL;
const uint32_t DIAG_HEALTH_MS = 60UL * 60UL * 1000UL;
const uint32_t DIAG_STACK_LOW_BYTES = 256;
const uint32_t DIAG_HEAP_LOW_BYTES = 16UL * 1024UL;
const int DIAG_FS_FULL_PERCENT = 80;
const uint32_t DIAG_CLOCK_JUMP_S = 120;

const bool CAPPING_ENABLED = false;

const float SOC_FULL_PERCENT = 100.0f;

const uint8_t INA228_ADDRESS = 0x40;
const uint8_t DS3231_ADDRESS = 0x68;
const uint8_t PCF8563_ADDRESS = 0x51;
const uint8_t RTC_LOOKUP_RETRIES = 6;
const uint32_t RTC_LOOKUP_RETRY_MS = 500;

// ~0.3 V below the Orion's absorption voltage
const float CHARGED_VOLTAGE = 13.9f;
const float TAIL_CURRENT_A  = 0.03f * BATTERY_CAPACITY_AH;
const unsigned long CHARGED_DETECT_MS = 3UL * 60UL * 1000UL;
const float CHARGE_EFFICIENCY = 0.99f;

// A rested full pack reads 13.3-13.4 V.
const float SYNC_MIN_VOLTAGE_V = 13.3f;

const float REST_CURRENT_A = 0.5f;
const unsigned long REST_FOR_OCV_MS = 2UL * 60UL * 60UL * 1000UL;

const uint32_t SECONDS_PER_DAY = 86400UL;
// Sanity bound for the API.
const int      TRIP_MAX_DAYS   = 365;

const float DAILY_CONSUMPTION_FALLBACK_AH = 20.0f;
const int   DAY_HISTORY_LEN               = 7;

// The controller uses ~0.24 Ah a day.
const float DAILY_PLAUSIBLE_MIN_AH        = 3.0f;

const float STORAGE_HYSTERESIS_PERCENT = 5.0f;
const float STORAGE_HYSTERESIS_DRIVING_PERCENT = 1.0f;
const int   FULL_CHARGE_INTERVAL_DAYS  = 14;
// Later by this in the last days of a trip, so the battery does not come home full.
const int   FULL_CHARGE_GRACE_DAYS     = 3;

// Priors for logic/SocDrift.
const float DRIFT_PRIOR_PERCENT_PER_MONTH  = 3.0f;
const float DRIFT_PRIOR_SPREAD_PERCENT_PER_MONTH = 3.0f;
const float CHARGE_LOSS_PRIOR_SPREAD       = 0.01f;
const float DRIFT_SYNC_NOISE_AH            = 1.5f;   // not verified
const float DRIFT_MAX_PERCENT_PER_MONTH    = 15.0f;
const float CHARGE_LOSS_MAX                = 0.05f;
const int   DRIFT_MIN_DAYS = 7;
const int   DRIFT_SAMPLES  = 12;

// Flat between 20 and 90 %.
const float OCV_TRUST_LOW_V       = 13.05f;
const float OCV_TRUST_HIGH_V      = 13.35f;
const float OCV_TOLERANCE_PERCENT = 20.0f;

const float BP_WARN_MARGIN_V      = 0.3f;
const float BP_WARN_MAX_CURRENT_A = 5.0f;
const uint32_t BP_WARN_SUSTAIN_MS = 60UL * 1000UL;

// Voltage not verified.
const float RESERVE_CLEAR_PERCENT = 2.0f;
const float CUTOFF_CLEAR_V        = 13.2f;
const float CHARGING_A            = 0.5f;   // as on the page
// Longer than a load's surge above the shore charger's current.
const uint32_t UNPLUGGED_AFTER_MS = 10UL * 60UL * 1000UL;

// Voltage and time not verified.
const float    LOADS_HYSTERESIS_PERCENT = 5.0f;
const float    LOADS_ON_V      = 13.2f;
const uint32_t LOADS_ON_MS     = 5UL * 60UL * 1000UL;
const uint32_t LOADS_DECIDE_MS = 30UL * 1000UL;

const float CHARGE_WHILE_BLOCKED_A = 2.0f;

const bool BYPASS_SENSE_INSTALLED = true;

const float    IGN_DIVIDER         = (4700.0f + 470.0f) / 470.0f;
const float    IGN_ADC_VREF        = 3.3f;
const uint32_t IGN_ADC_FULL_SCALE  = 4095;
const int      IGN_ADC_SAMPLES     = 8;
// Running 13.8-14.4 V, cranking down to 9 V.
const float    IGN_ON_V            = 10.0f;
const float    IGN_OFF_V           = 7.0f;
// As the digital inputs IO3 and IO4.
const float    IO_DIVIDER          = 11.0f;
const float    IO_HIGH_V           = 8.1f;
const float    IO_LOW_V            = 3.2f;
const float SOC_LOW_WARN_PERCENT   = 15.0f;
const unsigned long SOC_UNSYNCED_WARN_MS = 7UL * 24UL * 60UL * 60UL * 1000UL;

const uint32_t BUZZER_SHORT_MS = 150;
const uint32_t BUZZER_LONG_MS  = 450;
const uint32_t BUZZER_GAP_MS   = 150;

const uint32_t BUZZER_INTERVAL_MS      = 30UL * 1000UL;
const uint32_t BUZZER_INTERVAL_LATE_MS = 5UL * 60UL * 1000UL;
const int BUZZER_URGENT_REPEATS = 10;
const uint32_t BUZZER_BYPASS_SAFE_INTERVAL_MS = 15UL * 60UL * 1000UL;
const uint32_t BUZZER_FAULT_INTERVAL_MS       = 60UL * 60UL * 1000UL;

const int  WIFI_PASS_MIN_LEN = 8;                    // WPA2
const int  WIFI_PASS_MAX_LEN = 63;
const uint32_t PORTAL_TIMEOUT_MS    = 5UL * 60UL * 1000UL;
const uint32_t PIN_RESET_HOLD_MS    = 10UL * 1000UL;
const uint8_t  LOG_CLEAR_PRESSES    = 3;
const uint32_t LOG_CLEAR_WINDOW_MS  = 10UL * 1000UL;
const uint32_t LOG_CLEAR_TIMEOUT_MS = 120UL * 1000UL;
const uint32_t WIPE_RESTART_MS = 3000;

// Stands in for the ignition when it is not wired.
const int           PIN_MIN_LEN    = 4;
const int           PIN_MAX_LEN    = 8;
const int           PIN_MAX_TRIES  = 5;
const unsigned long PIN_LOCKOUT_MS = 60UL * 1000UL;
const float         PIN_RESET_MAX_CHARGE_A = 0.5f;

const float SOC_PERSIST_MIN_DELTA_PERCENT = 1.0f;
const unsigned long SOC_PERSIST_MIN_INTERVAL_MS = 10UL * 60UL * 1000UL;

const float HANDOFF_MAX_CURRENT_A = 220.0f;

// RP2350 maximum: 16.7 s
const uint32_t WDT_TIMEOUT_MS        = 8000;
const uint32_t WDT_FEED_MS           = 1000;
const uint32_t WDT_BEAT_CHARGE_MS    = 60000;
const uint32_t WDT_BEAT_BATTERY_MS   = 60000;
const uint32_t WDT_BEAT_PORTAL_MS    = 60000;    // softAP start, CSV download
const uint32_t WDT_BEAT_SERIAL_MS    = 60000;    // restart handoff waits 15 s
const uint32_t WDT_BEAT_FLASHLOG_MS  = 60000;
const uint32_t WDT_BEAT_PORTS_MS     = 60000;
const uint32_t RESET_LOG_REPEAT_S    = 3600;

const uint8_t  FW_ALARM_STREAK       = 3;
const uint32_t FW_ALARM_STABLE_MS    = 3600000;
const uint16_t FW_ALARM_ENTRIES      = 3;
const uint32_t FW_ALARM_WINDOW_S     = 7UL * 86400UL;
const uint8_t  FW_ALARM_URGENT       = 6;
#ifdef T4_FAULTS   // T3.29 in minutes
const uint32_t FW_ALARM_INTERVAL_MS  = 20000;
const uint32_t FW_ALARM_LATE_MS      = 40000;
#else
const uint32_t FW_ALARM_INTERVAL_MS  = 5UL * 60000UL;
const uint32_t FW_ALARM_LATE_MS      = 10UL * 60000UL;
#endif

const uint32_t TICK_CHARGE_ACTIVE_MS = 300;
const uint32_t TICK_CHARGE_IDLE_MS   = 10000;
const uint32_t TICK_BATT_ACTIVE_MS   = 1000;
const uint32_t TICK_BATT_IDLE_MS     = 10000;
const uint32_t TICK_PORTAL_ACTIVE_MS = 20;
const uint32_t TICK_PORTAL_IDLE_MS   = 50;
const uint32_t TICK_PORTS_ACTIVE_MS  = 50;
const uint32_t TICK_PORTS_IDLE_MS    = 10000;
const size_t   PORT_FIFO_BYTES       = 1024;       // 89 ms at 115200 baud

const bool CHARGE_ENABLE_ACTIVE_LOW = false;
