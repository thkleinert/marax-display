#include "timer_logic.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "esp_attr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "machine_link.h"
#include "nvs.h"
#include "../src/machine.h" // parser and medianOf3, tested in test/machine_test.cpp
#include "../src/warmup.h"  // end of the warm-up, tested in test/warmup_test.cpp
#include "../src/day_count.h" // when today's count starts again, tested in test/day_count_test.cpp
#include "../src/brew_status.h" // ready or not, tested in test/brew_status_test.cpp
#include "../src/water.h"       // the empty water tank, tested in test/water_test.cpp

static const char *TAG = "timer";

// the same settings as the ESP8266/OLED timer (git tag esp8266-oled)
static const int64_t SCREENSAVER_TIMEOUT = 15LL * 60 * 1000;      // ms without activity until the screensaver
static const uint32_t SCREENSAVER_WAKE_SECONDS = 10;              // shorter pump runs end the screensaver only briefly
static const int64_t SCREENSAVER_SHORT_TIMEOUT = 5LL * 60 * 1000; // ms until it returns after such a short run
static const int64_t DISPLAY_OFF_TIMEOUT = 10LL * 60 * 1000;      // ms without machine data until the display goes off
static const int64_t PUMP_STOP_DELAY = 500;                       // ms the reed switch must be open to count as stopped
static const int64_t MACHINE_TIMEOUT = 5000;                      // ms without a valid line until the data counts as gone
static const int64_t MACHINE_OFF_TIMEOUT = 20000;                 // ms without data until the machine counts as off
static const int64_t BREW_SCREEN_DELAY = 500;                     // ms the pump runs before the brew screen shows
static const uint32_t MIN_SHOT_SECONDS = 20;                      // shorter pump runs are flushes
static const int64_t FLUSH_MIN_MS = 1000;                         // a pump run this long heats the steam boiler
static const int64_t FLUSH_WINDOW = 3LL * 60 * 1000;              // ms after it that steam below its minimum is on its way up
static const int64_t SHOT_HOLD_TIME = 30000;                      // ms the shot screen stays, time to take its suggestion
static const int DEFAULT_BREW_TEMP_MIN = 93;
static const int DEFAULT_BREW_TEMP_MAX = 94;
static const int64_t TREND_SAMPLE_INTERVAL = 5000; // ms between hx samples for the trend
static const int TREND_SAMPLES = 13;               // 13 * 5 s: the last 60 s
static const int TREND_THRESHOLD = 2;              // °C over 60 s that counts as rising
static const uint32_t WARMUP_SECONDS = 30 * 60;    // expected warm-up until a cold start has been measured
static const uint32_t WARMUP_SECONDS_MIN = 15 * 60;
static const uint32_t WARMUP_SECONDS_MAX = 45 * 60;
static const int WARMUP_COLD_TEMP = 40;     // °C, warm-ups starting below this are measured
static const int WARMUP_START_READINGS = 3; // readings whose median decides on a warm-up
static const int64_t HISTORY_INTERVAL = 10000;
static const int HISTORY_SAMPLES = 360; // 360 * 10 s: the last hour
static const int RECENT_SHOTS = 10;
static const uint32_t INITIAL_SHOT_COUNT = 0; // set the machine's count on the web page

static MachineData machine;
static bool data_valid;
static uint32_t readings;
static int64_t last_valid_ms = -1;

static bool pump_running;
static int64_t pump_start_ms, pump_last_active_ms;
static int64_t flush_end_ms = -1; // end of the last pump run of FLUSH_MIN_MS or more
static bool pump_from_flush_first; // the running pump started at FLUSH FIRST (or PREPARING)
static bool preparing;             // that run was a flush: PREPARING until READY
static ui_status_t current_status = UI_STATUS_NO_DATA;
static int64_t last_activity_ms; // end of the last pump run, a wake-up tap, the end of the warm-up, or the start
static bool pump_started_in_screensaver, screensaver_active;
static int64_t screensaver_timeout = SCREENSAVER_TIMEOUT;
static bool shot_held; // the shot screen shows the shot just pulled
static int64_t shot_end_ms;
static uint32_t shot_ms; // the held shot's time

static uint32_t shot_count, last_shot_seconds, warmup_seconds = WARMUP_SECONDS;
static int brew_min = DEFAULT_BREW_TEMP_MIN, brew_max = DEFAULT_BREW_TEMP_MAX;
static int steam_min; // °C the steam boiler needs for READY, 0: off
static uint32_t shots_today;
static uint32_t shots_since_start; // for the shots widget while the clock is unknown, not stored
static int32_t today; // yyyymmdd the count is for, 0 while the clock is unknown

static bool warming_up, warmup_from_cold, warmup_decided;
static water::Watch water_watch;
static bool warmup_without_water; // the tank ran dry during this warm-up: don't learn its time
static warmup::Tracker tracker;
static int64_t warmup_start_ms;
static uint8_t warmup_samples[UI_WARMUP_SAMPLES];
static uint16_t warmup_sample_count, warmup_sample_interval; // s
static int64_t warmup_next_sample_ms;

static int hx_trend[TREND_SAMPLES];
static int hx_trend_count, hx_trend_next;

static uint8_t hx_history[HISTORY_SAMPLES], steam_history[HISTORY_SAMPLES]; // 0: no data at the time
static int history_count, history_next;

// The recent shots are kept in flash with the time they ended, so the bars, the average and
// how long ago survive a restart. end_ms is this run's clock, -1 for a shot from before the
// restart; unix_s the wall clock, 0 while it wasn't known yet.
struct Shot {
  int64_t end_ms;
  int64_t unix_s;
  uint32_t seconds;
};
static Shot recent[RECENT_SHOTS];
static int recent_count, recent_next;
struct StoredShot { // as in flash, oldest first
  int64_t unix_s;
  uint32_t seconds;
};

// A running warm-up survives a restart of the display (an update, a crash), not a power cut.
struct RtcWarmup {
  uint32_t magic, warming_up, from_cold, peaked, elapsed_ms, without_water, checksum;
};
static RTC_NOINIT_ATTR RtcWarmup rtc;
static const uint32_t RTC_MAGIC = 0x4D525858; // "MRXX", one more since without_water

static int64_t now_ms(void) {
  return esp_timer_get_time() / 1000;
}

static uint32_t rtc_checksum(const RtcWarmup &r) {
  const uint32_t *words = (const uint32_t *)&r;
  uint32_t sum = 0x5A17C0DE;
  for (size_t i = 0; i < offsetof(RtcWarmup, checksum) / sizeof(uint32_t); i++) sum = ((sum << 5) | (sum >> 27)) ^ words[i];
  return sum;
}

static void save_rtc(void) {
  rtc = {RTC_MAGIC, warming_up, warmup_from_cold, tracker.peaked,
         warming_up ? (uint32_t)(now_ms() - warmup_start_ms) : 0, warmup_without_water, 0};
  rtc.checksum = rtc_checksum(rtc);
}

static void clear_rtc(void) {
  memset(&rtc, 0, sizeof(rtc));
}

static int32_t local_date(void);

/** The wall clock once it's set (from NTP), else 0. */
static int64_t wall_clock(void) {
  return local_date() ? (int64_t)time(NULL) : 0;
}

/** Seconds since the shot ended, -1 if unknown: from before a restart, with no wall clock then or now. */
static int64_t shot_age(const Shot &shot, int64_t now) {
  if (shot.end_ms >= 0) return (now - shot.end_ms) / 1000;
  int64_t wall = wall_clock();
  if (shot.unix_s > 0 && wall >= shot.unix_s) return wall - shot.unix_s;
  return -1;
}

static const Shot &recent_shot(int i) { // 0: the oldest kept
  return recent[(recent_next + RECENT_SHOTS - recent_count + i) % RECENT_SHOTS];
}

/** A shot from this run that doesn't have its wall-clock time yet, though the clock is set now. */
static bool shot_to_stamp(void) {
  if (!wall_clock()) return false;
  for (int i = 0; i < recent_count; i++) {
    if (recent_shot(i).unix_s == 0 && recent_shot(i).end_ms >= 0) return true;
  }
  return false;
}

static void save(void) {
  // shots pulled before the clock was known get their time once it is, in memory even if
  // flash can't be opened, so this isn't tried again every frame
  int64_t wall = wall_clock(), now = now_ms();
  StoredShot stored[RECENT_SHOTS];
  memset(stored, 0, sizeof(stored)); // no stray padding bytes in flash
  for (int i = 0; i < recent_count; i++) {
    Shot &shot = recent[(recent_next + RECENT_SHOTS - recent_count + i) % RECENT_SHOTS];
    if (shot.unix_s == 0 && wall && shot.end_ms >= 0) shot.unix_s = wall - (now - shot.end_ms) / 1000;
    stored[i] = {shot.unix_s, shot.seconds};
  }
  nvs_handle_t nvs;
  if (nvs_open("timer", NVS_READWRITE, &nvs) != ESP_OK) return;
  if (recent_count > 0) nvs_set_blob(nvs, "recent", stored, sizeof(StoredShot) * recent_count);
  nvs_set_u32(nvs, "shots", shot_count);
  nvs_set_u32(nvs, "last_shot", last_shot_seconds);
  nvs_set_u32(nvs, "warmup_s", warmup_seconds);
  nvs_set_i32(nvs, "brew_min", brew_min);
  nvs_set_i32(nvs, "brew_max", brew_max);
  nvs_set_i32(nvs, "steam_min", steam_min);
  nvs_set_i32(nvs, "today", today);
  nvs_set_u32(nvs, "shots_today", shots_today);
  if (nvs_commit(nvs) != ESP_OK) ESP_LOGW(TAG, "saving failed");
  nvs_close(nvs);
}

static void load(void) {
  shot_count = INITIAL_SHOT_COUNT;
  nvs_handle_t nvs;
  if (nvs_open("timer", NVS_READONLY, &nvs) == ESP_OK) {
    int32_t i;
    nvs_get_u32(nvs, "shots", &shot_count);
    nvs_get_u32(nvs, "last_shot", &last_shot_seconds);
    nvs_get_u32(nvs, "warmup_s", &warmup_seconds);
    if (nvs_get_i32(nvs, "brew_min", &i) == ESP_OK) brew_min = i;
    if (nvs_get_i32(nvs, "brew_max", &i) == ESP_OK) brew_max = i;
    if (nvs_get_i32(nvs, "steam_min", &i) == ESP_OK) steam_min = i;
    nvs_get_i32(nvs, "today", &today);
    nvs_get_u32(nvs, "shots_today", &shots_today);
    StoredShot stored[RECENT_SHOTS];
    size_t size = sizeof(stored);
    if (nvs_get_blob(nvs, "recent", stored, &size) == ESP_OK && size % sizeof(StoredShot) == 0) {
      recent_count = (int)(size / sizeof(StoredShot));
      for (int i = 0; i < recent_count; i++) recent[i] = {-1, stored[i].unix_s, stored[i].seconds};
      recent_next = recent_count % RECENT_SHOTS;
    }
    nvs_close(nvs);
  }
  if (warmup_seconds < WARMUP_SECONDS_MIN || warmup_seconds > WARMUP_SECONDS_MAX) warmup_seconds = WARMUP_SECONDS;
  if (steam_min != 0 && (steam_min < TIMER_STEAM_MIN_LIMIT_MIN || steam_min > TIMER_STEAM_MIN_LIMIT_MAX)) steam_min = 0;
  ESP_LOGI(TAG, "shot count %lu, brew range %d-%d C, steam minimum %d C, warm-up %lu s", (unsigned long)shot_count,
           brew_min, brew_max, steam_min, (unsigned long)warmup_seconds);
}

/** yyyymmdd of the local date, 0 while the clock isn't set. */
static int32_t local_date(void) {
  time_t t = time(NULL);
  struct tm tm;
  localtime_r(&t, &tm);
  if (tm.tm_year + 1900 < 2025) return 0;
  return (tm.tm_year + 1900) * 10000 + (tm.tm_mon + 1) * 100 + tm.tm_mday;
}

/**
 * Starts a new day's count once the date is known and has moved forward. A date up to two
 * days before the count's (a time zone further west set on the web page, just after
 * midnight) keeps the count and its date: it's still that day's, and it rolls when the date
 * passes it. Further back, the count's date was wrong and the new date starts a new day.
 */
static void roll_day(void) {
  int32_t date = local_date();
  if (date == 0 || date == today) return;
  if (today == 0) { // a count from before the clock was known stays with the first day
    today = date;
    save();
    return;
  }
  if (!day_count::new_day(today, date)) return;
  shots_today = 0;
  today = date;
  save();
}

static void start_warmup_samples(int64_t now) {
  warmup_sample_count = 0;
  warmup_sample_interval = warmup_seconds / UI_WARMUP_SAMPLES;
  if (warmup_sample_interval < 1) warmup_sample_interval = 1;
  warmup_next_sample_ms = now;
}

static void record_warmup_sample(int64_t now) {
  if (!warming_up || now < warmup_next_sample_ms) return;
  if (warmup_sample_count == UI_WARMUP_SAMPLES) { // full: keep every second sample at twice the spacing
    for (int i = 0; i < UI_WARMUP_SAMPLES / 2; i++) warmup_samples[i] = warmup_samples[2 * i];
    warmup_sample_count = UI_WARMUP_SAMPLES / 2;
    warmup_sample_interval *= 2;
  }
  int t = machine.hxTemp < 0 ? 0 : machine.hxTemp > 255 ? 255 : machine.hxTemp;
  warmup_samples[warmup_sample_count++] = (uint8_t)t;
  warmup_next_sample_ms = warmup_start_ms + (int64_t)warmup_sample_count * warmup_sample_interval * 1000;
}

static void restore_warmup(void) {
  if (rtc.magic != RTC_MAGIC || rtc.checksum != rtc_checksum(rtc)) {
    ESP_LOGI(TAG, "started, the first readings decide on a warm-up");
    return;
  }
  warmup_decided = true;
  if (rtc.warming_up) {
    warming_up = true;
    warmup_from_cold = rtc.from_cold;
    tracker.reset();
    tracker.peaked = rtc.peaked;
    warmup_without_water = rtc.without_water;
    warmup_start_ms = now_ms() - rtc.elapsed_ms;
    start_warmup_samples(now_ms()); // the curve before the restart is lost, it fills from now
    ESP_LOGI(TAG, "restarted during the warm-up, resuming it");
  }
}

void timer_start(void) {
  load();
  restore_warmup();
  last_activity_ms = now_ms();
}

static void read_machine(int64_t now) {
  int64_t at_us;
  machine_reading(machine, readings, at_us);
  if (at_us >= 0) last_valid_ms = at_us / 1000;
  data_valid = last_valid_ms >= 0 && now - last_valid_ms < MACHINE_TIMEOUT;
  bool was_empty = water_watch.empty();
  if (!data_valid || machine_pump_running()) {
    water_watch.reset();
  } else if (water_watch.update(machine.steamTemp, machine.targetSteamTemp, machine.heating, (unsigned long)now) &&
             warming_up) {
    warmup_without_water = true;
  }
  if (was_empty && !water_watch.empty() && data_valid) {
    last_activity_ms = now; // refilled: READY for a while, not straight back to the screensaver
    screensaver_timeout = SCREENSAVER_TIMEOUT;
  }
}

static void update_pump(int64_t now) {
  if (machine_pump_running()) {
    pump_last_active_ms = now;
    if (!pump_running) {
      pump_running = true;
      pump_start_ms = now;
      pump_started_in_screensaver = screensaver_active;
      pump_from_flush_first = current_status == UI_STATUS_FLUSH_FIRST || current_status == UI_STATUS_PREPARING;
      shot_held = false;
    }
    return;
  }
  if (!pump_running || now - pump_last_active_ms <= PUMP_STOP_DELAY) return;
  pump_running = false;
  uint32_t ms = (uint32_t)(pump_last_active_ms - pump_start_ms);
  uint32_t seconds = ms / 1000;
  ESP_LOGI(TAG, "pump stopped after %lu ms", (unsigned long)ms);
  if (seconds >= SCREENSAVER_WAKE_SECONDS) {
    screensaver_timeout = SCREENSAVER_TIMEOUT;
  } else if (pump_started_in_screensaver) {
    screensaver_timeout = SCREENSAVER_SHORT_TIMEOUT; // a refill or a flush: back to the screensaver sooner
  }
  last_activity_ms = pump_last_active_ms;
  if (ms >= FLUSH_MIN_MS) flush_end_ms = pump_last_active_ms;
  if (ms >= FLUSH_MIN_MS && pump_from_flush_first) preparing = seconds < MIN_SHOT_SECONDS; // a shot isn't a flush
  if (seconds < MIN_SHOT_SECONDS) return;

  last_shot_seconds = seconds;
  shot_ms = ms;
  shot_held = true;
  shot_end_ms = now;
  shot_count++;
  roll_day();
  shots_today++;
  shots_since_start++;
  recent[recent_next] = {pump_last_active_ms, 0, seconds}; // save() puts the wall clock on it
  recent_next = (recent_next + 1) % RECENT_SHOTS;
  if (recent_count < RECENT_SHOTS) recent_count++;
  save();
  ESP_LOGI(TAG, "shot %lu: %lu s", (unsigned long)shot_count, (unsigned long)seconds);
}

static void record_trend(int64_t now) {
  static int64_t last;
  if (!data_valid) {
    hx_trend_count = 0;
    return;
  }
  if (hx_trend_count > 0 && now - last < TREND_SAMPLE_INTERVAL) return;
  last = now;
  hx_trend[hx_trend_next] = machine.hxTemp;
  hx_trend_next = (hx_trend_next + 1) % TREND_SAMPLES;
  if (hx_trend_count < TREND_SAMPLES) hx_trend_count++;
}

static void record_history(int64_t now) {
  static int64_t last;
  if (history_count > 0 && now - last < HISTORY_INTERVAL) return;
  last = now;
  auto clamp = [](int t) { return (uint8_t)(t < 1 ? 1 : t > 255 ? 255 : t); };
  hx_history[history_next] = data_valid ? clamp(machine.hxTemp) : 0;
  steam_history[history_next] = data_valid ? clamp(machine.steamTemp) : 0;
  history_next = (history_next + 1) % HISTORY_SAMPLES;
  if (history_count < HISTORY_SAMPLES) history_count++;
}

static ui_status_t status(int64_t now) {
  if (!data_valid || warming_up || water_watch.empty()) preparing = false;
  if (!data_valid) return UI_STATUS_NO_DATA;
  // the machine stopped heating for want of water: that comes before anything else
  if (water_watch.empty()) return UI_STATUS_NO_WATER;
  // HEATING is the warm-up's alone: once warm, off the range is settling, both ways
  if (warming_up) return tracker.peaked ? UI_STATUS_COOLING : UI_STATUS_HEATING;
  // the first readings, before they decide on a warm-up: below the range is still heating
  if (!warmup_decided && machine.hxTemp < brew_min) return UI_STATUS_HEATING;
  // rising while the trend is still unknown, so a fresh start doesn't claim READY too early
  bool rising = hx_trend_count < TREND_SAMPLES || machine.hxTemp - hx_trend[hx_trend_next] >= TREND_THRESHOLD;
  bool was_ready = current_status == UI_STATUS_READY || current_status == UI_STATUS_FLUSH_FIRST;
  bool flushing = pump_running && now - pump_start_ms >= FLUSH_MIN_MS;
  bool flushed = flushing || (flush_end_ms >= 0 && now - flush_end_ms < FLUSH_WINDOW);
  // PREPARING lasts as long as a flush counts; past that, FLUSH FIRST or SETTLING say what's missing
  if (preparing && !pump_running && !flushed) preparing = false;
  bool preparing_now = preparing || (flushing && pump_from_flush_first);
  switch (brew_status::decide(machine.hxTemp, rising, was_ready, flushed, preparing_now, brew_min, brew_max,
                              machine.steamTemp, steam_min)) {
  case brew_status::SETTLING: return UI_STATUS_COOLING;
  case brew_status::FLUSH_FIRST: return UI_STATUS_FLUSH_FIRST;
  case brew_status::PREPARING: return UI_STATUS_PREPARING;
  case brew_status::READY: break;
  }
  if (!pump_running) preparing = false; // got there
  return UI_STATUS_READY;
}

static void update_warmup(int64_t now) {
  static uint32_t last_reading;
  static int start_temps[WARMUP_START_READINGS];
  static int start_count;
  static int64_t last_rtc_save;
  if (!data_valid) {
    if ((warmup_decided || start_count > 0) && (last_valid_ms < 0 || now - last_valid_ms > MACHINE_OFF_TIMEOUT)) {
      warmup_decided = false; // switched off: the next start decides again
      start_count = 0;
      warming_up = false;
      clear_rtc();
    }
    return;
  }
  if (readings == last_reading) return;
  last_reading = readings;

  if (!warmup_decided) {
    start_temps[start_count++] = machine.hxTemp;
    if (start_count < WARMUP_START_READINGS) return;
    start_count = 0;
    warmup_decided = true;
    int hx = medianOf3(start_temps[0], start_temps[1], start_temps[2]);
    if (hx < brew_min) {
      warming_up = true;
      warmup_from_cold = hx < WARMUP_COLD_TEMP;
      tracker.reset();
      warmup_start_ms = now;
      warmup_without_water = false;
      start_warmup_samples(now);
      ESP_LOGI(TAG, "warm-up started at %d C", hx);
    }
    save_rtc();
    last_rtc_save = now;
  }
  if (!warming_up) return;

  record_warmup_sample(now);
  if (tracker.update(machine.hxTemp, brew_min, brew_max + 1, (unsigned long)now)) {
    warming_up = false;
    save_rtc();
    last_activity_ms = now; // show READY for a while instead of going straight to the screensaver
    screensaver_timeout = SCREENSAVER_TIMEOUT;
    uint32_t seconds = (uint32_t)((now - warmup_start_ms) / 1000);
    ESP_LOGI(TAG, "warm-up took %lu s", (unsigned long)seconds);
    if (warmup_from_cold && tracker.peaked && !warmup_without_water && seconds >= WARMUP_SECONDS_MIN &&
        seconds <= WARMUP_SECONDS_MAX) {
      warmup_seconds = seconds;
      save();
    }
  } else if (now - last_rtc_save >= 5000) {
    save_rtc();
    last_rtc_save = now;
  }
}

timer_screen_t timer_update(ui_model_t *m, uint32_t inactive_ms) {
  int64_t now = now_ms();
  read_machine(now);
  update_pump(now);
  record_trend(now);
  record_history(now);
  update_warmup(now);
  roll_day();
  if (shot_to_stamp()) save(); // the clock just came: the shots before it get their time

  // a tap counts as activity like a pump run
  if (now - inactive_ms > last_activity_ms) {
    last_activity_ms = now - inactive_ms;
    screensaver_timeout = SCREENSAVER_TIMEOUT;
  }

  current_status = status(now); // once a round: it goes by the last one
  m->status = current_status;
  if (data_valid) {
    m->hx_temp = machine.hxTemp;
    m->steam_temp = machine.steamTemp;
    m->heating = machine.heating;
  }
  m->brew_min = brew_min;
  m->brew_max = brew_max;
  m->steam_min = steam_min;
  m->last_shot = (int)last_shot_seconds;
  m->shot_count = shot_count;
  m->shots_today = (uint16_t)shots_today;
  m->warmup_elapsed = warming_up ? (uint32_t)((now - warmup_start_ms) / 1000) : 0;
  m->warmup_total = warmup_seconds;
  memcpy(m->warmup_samples, warmup_samples, warmup_sample_count);
  m->warmup_sample_count = warmup_sample_count;
  m->warmup_sample_interval = warmup_sample_interval;
  int n = recent_count < UI_RECENT_SHOTS ? recent_count : UI_RECENT_SHOTS;
  for (int i = 0; i < n; i++) {
    uint32_t s = recent_shot(recent_count - n + i).seconds;
    m->recent_shots[i] = (uint8_t)(s > 255 ? 255 : s);
  }
  m->recent_count = (uint8_t)n;
  m->shots_since_start = shots_since_start;
  m->last_shot_ago = recent_count ? (int32_t)shot_age(recent_shot(recent_count - 1), now) : -1;
  m->shot_number = shot_count;

  bool brewing = pump_running && now - pump_start_ms >= BREW_SCREEN_DELAY;
  if (shot_held && now - shot_end_ms >= SHOT_HOLD_TIME) shot_held = false;
  bool holding = !pump_running && shot_held;
  bool screensaver = !brewing && !holding && !warming_up && now - last_activity_ms > screensaver_timeout;
  screensaver_active = screensaver;
  bool off = !pump_running && inactive_ms > 60000 && (last_valid_ms < 0 || now - last_valid_ms > DISPLAY_OFF_TIMEOUT) &&
             now > DISPLAY_OFF_TIMEOUT;

  if (brewing) {
    m->brew_ms = (uint32_t)(pump_last_active_ms - pump_start_ms);
    return TIMER_BREWING;
  }
  if (holding) {
    m->brew_ms = shot_ms;
    m->hold_left = (uint8_t)(100 - (now - shot_end_ms) * 100 / SHOT_HOLD_TIME);
    return TIMER_SHOT_DONE;
  }
  if (off) return TIMER_OFF;
  if (current_status == UI_STATUS_NO_WATER) return TIMER_NO_WATER;
  if (warming_up && data_valid) return TIMER_WARMUP;
  if (current_status == UI_STATUS_PREPARING) return TIMER_PREPARING;
  if (screensaver) return TIMER_SCREENSAVER;
  if (data_valid && (machine.hxTemp < brew_min || machine.hxTemp > brew_max)) return TIMER_OUT_OF_RANGE;
  return TIMER_READY;
}

void timer_dismiss_shot(void) {
  shot_held = false;
}

void timer_status_json(char *json, size_t size) {
  int64_t now = now_ms();
  ui_status_t s = current_status;
  const char *text = s == UI_STATUS_READY         ? "READY"
                     : s == UI_STATUS_FLUSH_FIRST ? "FLUSH FIRST"
                     : s == UI_STATUS_PREPARING   ? "PREPARING"
                     : s == UI_STATUS_NO_WATER    ? "NO WATER"
                     : s == UI_STATUS_HEATING     ? "HEATING"
                     : s == UI_STATUS_COOLING     ? "COOLING"
                                                  : "NO DATA";
  snprintf(json, size,
           "{\"status\":\"%s\",\"hxTemp\":%d,\"steamTemp\":%d,\"targetSteamTemp\":%d,\"heating\":%s,\"mode\":\"%c\","
           "\"pumpRunning\":%s,\"brewMillis\":%lu,\"lastShotSeconds\":%lu,\"shotCount\":%lu,\"shotsSinceStart\":%lu,"
           "\"warmingUp\":%s,\"warmupElapsed\":%lu,\"warmupSeconds\":%lu,\"uptime\":%lu,"
           "\"brewTempMin\":%d,\"brewTempMax\":%d,\"steamTempMin\":%d,\"targetShotMin\":25,\"targetShotMax\":35,\"progressBarSeconds\":40}",
           text, machine.hxTemp, machine.steamTemp, machine.targetSteamTemp, machine.heating ? "true" : "false",
           s == UI_STATUS_NO_DATA ? '-' : machine.mode, pump_running ? "true" : "false",
           pump_running ? (unsigned long)(now - pump_start_ms) : 0UL, (unsigned long)last_shot_seconds,
           (unsigned long)shot_count, (unsigned long)shots_today, warming_up ? "true" : "false",
           warming_up ? (unsigned long)((now - warmup_start_ms) / 1000) : 0UL, (unsigned long)warmup_seconds,
           (unsigned long)(now / 1000), brew_min, brew_max, steam_min);
}

void timer_history_json(char *json, size_t size) {
  int64_t now = now_ms();
  size_t used = 0;
#define ADD(...) used += snprintf(json + used, used < size ? size - used : 0, __VA_ARGS__)
  ADD("{\"interval\":%d,\"samples\":%d", (int)(HISTORY_INTERVAL / 1000), HISTORY_SAMPLES);
  for (int which = 0; which < 2; which++) {
    const uint8_t *samples = which == 0 ? hx_history : steam_history;
    ADD(which == 0 ? ",\"hx\":[" : ",\"steam\":[");
    for (int i = 0; i < history_count; i++) {
      ADD("%s%u", i ? "," : "", samples[(history_next + HISTORY_SAMPLES - history_count + i) % HISTORY_SAMPLES]);
    }
    ADD("]");
  }
  ADD(",\"shots\":[");
  bool first = true;
  for (int i = 0; i < recent_count; i++) { // a shot whose time isn't known isn't on the chart
    int64_t age = shot_age(recent_shot(i), now);
    if (age < 0) continue;
    ADD("%s{\"age\":%lu,\"seconds\":%lu}", first ? "" : ",", (unsigned long)age, (unsigned long)recent_shot(i).seconds);
    first = false;
  }
  ADD("]}");
#undef ADD
}

bool timer_set_shot_count(uint32_t count) {
  if (count > 999999999) return false;
  shot_count = count;
  save();
  ESP_LOGI(TAG, "shot count set to %lu", (unsigned long)count);
  return true;
}

bool timer_set_brew_range(int low, int high) {
  if (low < TIMER_BREW_TEMP_LIMIT_MIN || high > TIMER_BREW_TEMP_LIMIT_MAX || low > high) return false;
  brew_min = low;
  brew_max = high;
  save();
  return true;
}

bool timer_set_steam_min(int temp) {
  if (temp != 0 && (temp < TIMER_STEAM_MIN_LIMIT_MIN || temp > TIMER_STEAM_MIN_LIMIT_MAX)) return false;
  steam_min = temp;
  save();
  return true;
}
