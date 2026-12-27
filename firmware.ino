#include <Arduino.h>
#include <Wire.h>
#include <EEPROM.h>
#include <RTClib.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

// ---------- settings ----------
const uint8_t RELAY_PIN = 2;
const uint8_t LED_PIN = 13;              // on-board LED of the Nano
const uint8_t RTC_ADDR = 0x68;

const float LATITUDE  = 28.6139f;        // New Delhi, change to your site, + = north
const float LONGITUDE = 77.2090f;        // + = east
const int   TZ_MINUTES = 330;            // IST = UTC + 5:30
const float ZENITH = 96.0f;              // 96 = civil twilight, 90.833 = sunset/sunrise
// Allowance in minutes, index = month (1..12, entry 0 unused): ON earlier and OFF later.
//                               -  Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec
const uint8_t WX_BIAS_MIN[13] = { 0, 10,  5,  0,  0,  0,  0,  5,  5,  0,  0, 10, 10 };

const bool  LIGHT_ON_IF_RTC_FAILS = false;  // true = street-light style fail-safe ON
const uint8_t UPLOAD_DELAY_S = 12;       // compile -> first boot delay, added to PC time
const uint8_t FAIL_LIMIT = 3;            // consecutive bad reads before acting on a fault
const uint32_t FROZEN_MS = 5000;         // seconds register unchanged this long = frozen
const uint32_t STATUS_MS = 10000;
const uint8_t RAM_MARK_REG = 0x08;       // first byte of the DS1307 battery-backed RAM
const uint8_t RAM_MARK[4] = { 0x54, 0x57, 0x33, 0x31 };
const int     EE_MARK_ADDR = 4;          // EEPROM 0-3 = build stamp, 4 = "RAM mark was written"
const uint8_t EE_MARK_SET = 0xA5;

// ---------- state ----------
enum RtcStatus : uint8_t { RTC_OK, RTC_NO_RESPONSE, RTC_STOPPED, RTC_BAD_TIME, RTC_FROZEN };
enum Mode : uint8_t { MODE_AUTO, MODE_ON, MODE_OFF };
enum Backup : uint8_t { BACKUP_UNKNOWN, BACKUP_HELD, BACKUP_LOST };

RtcStatus rtcStatus = RTC_NO_RESPONSE;
Mode mode = MODE_AUTO;
Backup backup = BACKUP_UNKNOWN;          // did the DS1307 keep its memory until this boot?
bool relayOn = false;
bool haveTime = false;
DateTime now;
uint8_t failCount = FAIL_LIMIT;          // start as "fault" until the first good read
uint8_t lastSecond = 255;
uint32_t lastTickMs = 0;
uint32_t lastPollMs = 0, lastStatusMs = 0;
uint16_t scheduleDay = 0;
int dawnMin = -1, duskMin = -1;

// ---------- small helpers ----------
void setRelay(bool on) {
  digitalWrite(RELAY_PIN, on ? HIGH : LOW);
  relayOn = on;
}

uint8_t bcd2bin(uint8_t b) {
  if ((b & 0x0F) > 9 || (b >> 4) > 9) return 255;
  return (b >> 4) * 10 + (b & 0x0F);
}
uint8_t bin2bcd(uint8_t n) { return ((n / 10) << 4) | (n % 10); }

bool validFields(int y, int mo, int d, int h, int mi, int s) {
  if (y < 2024 || y > 2099 || mo < 1 || mo > 12 || d < 1 || d > 31 ||
      h < 0 || h > 23 || mi < 0 || mi > 59 || s < 0 || s > 59) return false;
  return DateTime(y, mo, d, h, mi, s).isValid();
}

void startBus() {
  Wire.begin();
  Wire.setClock(100000UL);
  Wire.setWireTimeout(25000UL, true);   // never hang if SDA/SCL is stuck
}

// ---------- DS1307 ----------
RtcStatus readRtc(DateTime &out) {
  Wire.clearWireTimeoutFlag();
  Wire.beginTransmission(RTC_ADDR);
  Wire.write((uint8_t)0);
  if (Wire.endTransmission() != 0) return RTC_NO_RESPONSE;
  if (Wire.requestFrom(RTC_ADDR, (uint8_t)7) != 7 || Wire.getWireTimeoutFlag()) return RTC_NO_RESPONSE;
  uint8_t r[7];
  uint8_t ones = 0;
  for (uint8_t i = 0; i < 7; i++) { r[i] = Wire.read(); if (r[i] == 0xFF) ones++; }
  if (ones == 7) return RTC_NO_RESPONSE;               // SDA stuck high, not a real CH bit

  if (r[0] & 0x80) return RTC_STOPPED;                 // CH bit: oscillator off
  int hour;
  if (r[2] & 0x40) {                                   // 12-hour mode
    int h12 = bcd2bin(r[2] & 0x1F);
    if (h12 < 1 || h12 > 12) return RTC_BAD_TIME;
    hour = (h12 % 12) + ((r[2] & 0x20) ? 12 : 0);
  } else {
    hour = bcd2bin(r[2] & 0x3F);
  }
  int s = bcd2bin(r[0] & 0x7F), mi = bcd2bin(r[1] & 0x7F);
  int d = bcd2bin(r[4] & 0x3F), mo = bcd2bin(r[5] & 0x1F), y = 2000 + bcd2bin(r[6]);
  if (!validFields(y, mo, d, hour, mi, s)) return RTC_BAD_TIME;
  out = DateTime(y, mo, d, hour, mi, s);
  return RTC_OK;
}

void writeRamMark() {
  Wire.beginTransmission(RTC_ADDR);
  Wire.write(RAM_MARK_REG);
  Wire.write(RAM_MARK, sizeof(RAM_MARK));
  if (Wire.endTransmission() == 0) EEPROM.update(EE_MARK_ADDR, EE_MARK_SET);
}

// Call once at boot, before anything writes to the DS1307.
Backup checkBackup() {
  if (EEPROM.read(EE_MARK_ADDR) != EE_MARK_SET) return BACKUP_UNKNOWN;   // never marked yet
  Wire.beginTransmission(RTC_ADDR);
  Wire.write(RAM_MARK_REG);
  if (Wire.endTransmission() != 0) return BACKUP_UNKNOWN;
  if (Wire.requestFrom(RTC_ADDR, (uint8_t)sizeof(RAM_MARK)) != sizeof(RAM_MARK)) return BACKUP_UNKNOWN;
  bool same = true;
  for (uint8_t i = 0; i < sizeof(RAM_MARK); i++) if (Wire.read() != RAM_MARK[i]) same = false;
  return same ? BACKUP_HELD : BACKUP_LOST;
}

bool writeRtc(const DateTime &t) {
  // One burst: clears CH (starts oscillator), 24-hour mode, leaves control/RAM alone.
  const uint8_t regs[8] = {
    0, bin2bcd(t.second()), bin2bcd(t.minute()), bin2bcd(t.hour()),
    (uint8_t)(t.dayOfTheWeek() + 1), bin2bcd(t.day()), bin2bcd(t.month()),
    bin2bcd(t.year() - 2000)
  };
  Wire.clearWireTimeoutFlag();
  Wire.beginTransmission(RTC_ADDR);
  Wire.write(regs, sizeof(regs));
  if (Wire.endTransmission() != 0 || Wire.getWireTimeoutFlag()) return false;
  DateTime check;
  if (readRtc(check) != RTC_OK) return false;
  if (check.unixtime() - t.unixtime() > 2UL) return false;
  writeRamMark();
  return true;
}

// ---------- auto-set from PC time, once per upload ----------
uint32_t buildStamp() {                                // FNV-1a of "__DATE__ __TIME__"
  const char *s = __DATE__ " " __TIME__;
  uint32_t h = 2166136261UL;
  while (*s) { h ^= (uint8_t)*s++; h *= 16777619UL; }
  return h;
}

void autoSetOnFirstBoot() {
  uint32_t stored;
  EEPROM.get(0, stored);
  const uint32_t stamp = buildStamp();
  if (stored == stamp) return;                         // already done for this upload
  const DateTime pcTime = DateTime(F(__DATE__), F(__TIME__)) + TimeSpan(UPLOAD_DELAY_S);
  bool ok = false;
  for (uint8_t i = 0; i < 3 && !ok; i++) { ok = writeRtc(pcTime); if (!ok) delay(50); }
  EEPROM.put(0, stamp);                                // never reuse an old build time later
  Serial.println(ok ? F("New upload: RTC set from PC time.")
                    : F("New upload: RTC write FAILED (check DS1307 wiring). Use SET."));
}

// ---------- sun times (NOAA approximation) ----------
int eventMinute(int dayOfYear, int yearLen, bool evening) {
  const float rad = PI / 180.0f;
  const float g = 2.0f * PI / yearLen * (dayOfYear - 1 + (evening ? 0.25f : -0.25f));
  const float eqTime = 229.18f * (0.000075f + 0.001868f * cosf(g) - 0.032077f * sinf(g)
                       - 0.014615f * cosf(2 * g) - 0.040849f * sinf(2 * g));
  const float decl = 0.006918f - 0.399912f * cosf(g) + 0.070257f * sinf(g)
                   - 0.006758f * cosf(2 * g) + 0.000907f * sinf(2 * g)
                   - 0.002697f * cosf(3 * g) + 0.00148f * sinf(3 * g);
  const float lat = LATITUDE * rad;
  const float c = (cosf(ZENITH * rad) - sinf(lat) * sinf(decl)) / (cosf(lat) * cosf(decl));
  if (!(c >= -1.0f && c <= 1.0f)) return -1;
  const float noon = 720.0f - 4.0f * LONGITUDE - eqTime + TZ_MINUTES;
  const float half = 4.0f * acosf(c) / rad;
  return (int)lroundf(evening ? noon + half : noon - half);
}

void updateSchedule(const DateTime &t) {
  const uint16_t day = t.unixtime() / 86400UL;
  if (day == scheduleDay && dawnMin >= 0) return;
  const uint16_t jan1 = DateTime(t.year(), 1, 1).unixtime() / 86400UL;
  const int doy = day - jan1 + 1;
  const int ylen = (t.year() % 4 == 0) ? 366 : 365;    // fine until 2099
  dawnMin = eventMinute(doy, ylen, false);
  duskMin = eventMinute(doy, ylen, true);
  if (dawnMin < 180 || dawnMin > 600) dawnMin = 360;   // sanity fallback 06:00
  if (duskMin < 900 || duskMin > 1260) duskMin = 1080; // sanity fallback 18:00
  dawnMin += WX_BIAS_MIN[t.month()];                   // dawnMin = OFF time from here on
  duskMin -= WX_BIAS_MIN[t.month()];                   // duskMin = ON time from here on
  scheduleDay = day;
}

// ---------- status printing ----------
void two(int v) { if (v < 10) Serial.print('0'); Serial.print(v); }
void hm(int m) { two(m / 60); Serial.print(':'); two(m % 60); }

void printStatus() {
  lastStatusMs = millis();
  Serial.print(F("RTC "));
  switch (rtcStatus) {
    case RTC_OK:          Serial.print(F("OK")); break;
    case RTC_NO_RESPONSE: Serial.print(F("NOT FOUND - check DS1307 5V/GND, A4=SDA(pin5), A5=SCL(pin6), R1/R3")); break;
    case RTC_STOPPED:     Serial.print(F("STOPPED - send SET")); break;
    case RTC_BAD_TIME:    Serial.print(F("BAD/OLD TIME - send SET")); break;
    case RTC_FROZEN:      Serial.print(F("NOT TICKING - check Y1 crystal solder, BT1 cell (2.0-3.5 V)")); break;
  }
  if (haveTime) {
    Serial.print(F(" | ")); Serial.print(now.year()); Serial.print('-');
    two(now.month()); Serial.print('-'); two(now.day()); Serial.print(' ');
    two(now.hour()); Serial.print(':'); two(now.minute()); Serial.print(':'); two(now.second());
    Serial.print(F(" | OFF ")); hm(dawnMin); Serial.print(F(" ON ")); hm(duskMin);
  }
  Serial.print(F(" | mode "));
  Serial.print(mode == MODE_AUTO ? F("AUTO") : mode == MODE_ON ? F("FORCED ON") : F("FORCED OFF"));
  Serial.println(relayOn ? F(" | BULB ON") : F(" | BULB OFF"));
  if (backup == BACKUP_LOST)
    Serial.println(F("  ! CR2032 did NOT hold the clock. Mains + USB off, measure U2 pin3-pin4: need 2.0-3.5 V"));
}

// ---------- main control ----------
void pollRtc(uint32_t ms) {
  DateTime t;
  RtcStatus st = readRtc(t);

  if (st == RTC_OK) {
    if (t.second() != lastSecond) { lastSecond = t.second(); lastTickMs = ms; }
    else if (ms - lastTickMs > FROZEN_MS) st = RTC_FROZEN;
  } else if (st == RTC_NO_RESPONSE) {
    Wire.end(); startBus();                            // try to free a stuck bus
  }

  if (st == RTC_OK) {
    failCount = 0;
    now = t;
    haveTime = true;
    updateSchedule(now);
  } else if (failCount < 255) {
    failCount++;
  }
  // Ignore short glitches: keep the last good status for a few reads.
  if (st == RTC_OK || failCount >= FAIL_LIMIT) {
    rtcStatus = st;
    if (st != RTC_OK) haveTime = false;
  }

  bool want;
  if (mode == MODE_ON) want = true;
  else if (mode == MODE_OFF) want = false;
  else if (rtcStatus == RTC_OK) {
    const int m = now.hour() * 60 + now.minute();
    want = (m < dawnMin) || (m >= duskMin);
  } else want = LIGHT_ON_IF_RTC_FAILS;
  setRelay(want);
}

// ---------- serial commands ----------
void handleCommand(char *line) {
  for (char *p = line; *p; p++) if (*p >= 'a' && *p <= 'z') *p -= 32;
  while (*line == ' ') line++;

  if (!strcmp(line, "?") || !strcmp(line, "STATUS")) { printStatus(); return; }
  if (!strcmp(line, "ON"))   { mode = MODE_ON;   Serial.println(F("Forced ON"));  lastPollMs = 0; return; }
  if (!strcmp(line, "OFF"))  { mode = MODE_OFF;  Serial.println(F("Forced OFF")); lastPollMs = 0; return; }
  if (!strcmp(line, "AUTO")) { mode = MODE_AUTO; Serial.println(F("Auto mode"));  lastPollMs = 0; return; }

  int y, mo, d, h, mi, s;
  if (!strncmp(line, "SET", 3) &&
      sscanf(line + 3, " %d-%d-%d %d:%d:%d", &y, &mo, &d, &h, &mi, &s) == 6) {
    if (!validFields(y, mo, d, h, mi, s)) { Serial.println(F("Date/time out of range (2024-2099).")); return; }
    if (writeRtc(DateTime(y, mo, d, h, mi, s))) {
      Serial.println(F("RTC set OK."));
      failCount = 0; lastSecond = 255; scheduleDay = 0;
      backup = BACKUP_UNKNOWN;                         // proved again at the next power cut
    } else {
      Serial.println(F("RTC write FAILED - DS1307 not answering."));
    }
    lastPollMs = 0;
    return;
  }
  Serial.println(F("Commands: ?  |  SET YYYY-MM-DD HH:MM:SS  |  ON  |  OFF  |  AUTO"));
}

void pollSerial(uint32_t ms) {
  static char buf[32];
  static uint8_t len = 0;
  static uint32_t lastCharMs = 0;
  while (Serial.available()) {
    char c = Serial.read();
    lastCharMs = ms;
    if (c == '\n' || c == '\r') {
      if (len) { buf[len] = 0; handleCommand(buf); len = 0; }
    } else if (len < sizeof(buf) - 1 && c >= ' ' && c <= '~') {
      buf[len++] = c;
    }
  }
  // "No line ending" in Serial Monitor: run the command after 300 ms of silence.
  if (len && ms - lastCharMs > 300) { buf[len] = 0; handleCommand(buf); len = 0; }
}

void updateLed(uint32_t ms) {
  const bool ok = (rtcStatus == RTC_OK);
  const bool lit = ok ? (ms % 1000 < 80) : ((ms / 100) & 1);
  digitalWrite(LED_PIN, lit ? HIGH : LOW);
}

void setup() {
  digitalWrite(RELAY_PIN, LOW);
  pinMode(RELAY_PIN, OUTPUT);
  pinMode(LED_PIN, OUTPUT);
  Serial.begin(9600);
  startBus();
  delay(100);                                          // let the DS1307 power up
  Serial.println(F("\nTwilight 3.2 | NSUT Delhi IST | ? SET ON OFF AUTO"));
  backup = checkBackup();
  if (backup == BACKUP_HELD) Serial.println(F("DS1307 memory intact at boot."));
  autoSetOnFirstBoot();
  lastTickMs = millis();
  lastPollMs = 0;
}

void loop() {
  const uint32_t ms = millis();
  pollSerial(ms);
  updateLed(ms);
  if (lastPollMs != 0 && ms - lastPollMs < 1000) return;
  lastPollMs = ms ? ms : 1;

  const RtcStatus oldStatus = rtcStatus;
  const bool oldRelay = relayOn;
  pollRtc(ms);
  if (rtcStatus != oldStatus || relayOn != oldRelay || millis() - lastStatusMs >= STATUS_MS) printStatus();
}
