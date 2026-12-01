#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <SPI.h>
#include <Wire.h>
#include <sys/time.h>
#include <Preferences.h>
#if defined(ARDUINO_ARCH_ESP32)
#include <esp_system.h>
#endif
#include <time.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>
#include <XPT2046_Touchscreen.h>

const char* WIFI_SSID = "udah 2026 masih miskin kuota";
const char* WIFI_PASS = "#belikuotasendirii";

#define TZ_STRING     "WIB-7"
#define TZ_OFFSET_SEC (7L * 3600L)

#define TFT_CS    5
#define TFT_DC    2
#define TFT_RST   4

#define MADCTL_VALUE 0x40

#define TFT_CS    5
#define TFT_DC    2
#define TFT_RST   4

#define USE_SOUND   1
#define BUZZER_PIN  16
#define BUZZER_ACTIVE_LOW 0

#define NET_SAFE_MODE 1
#define SNOOZE_SEC  300
#define RING_MAX    90000

#define USE_HEAD_SENSOR 1
#define HEAD_PIN  13

#define TOUCH_CLK 25
#define TOUCH_CS  33
#define TOUCH_DIN 32
#define TOUCH_DO  39

#define RTC_SDA   21
#define RTC_SCL   22
#define RTC_ADDR  0x68

#define TOUCH_DEBUG false
#define TS_MINX 200
#define TS_MAXX 3700
#define TS_MINY 240
#define TS_MAXY 3800
#define TS_SWAP_XY false
#define TS_FLIP_X  false
#define TS_FLIP_Y  false

#define RUB_HYST      18
#define SWIPE_MIN     70
#define SWIPE_MIN_V   60
#define TAP_MAX_EXT   24
#define TAP_GAP       800
#define FACE_TIMEOUT  20000
#define SCREEN_TIMEOUT 60000

#define SWAP_RB 0
#if SWAP_RB
#define RGB565(r,g,b) ((uint16_t)((((b) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((r) >> 3)))
#else
#define RGB565(r,g,b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))
#endif
const uint16_t C_BG    = RGB565(255, 245, 238);
const uint16_t C_EDGE  = RGB565(238, 205, 215);
const uint16_t C_INK   = RGB565(70, 50, 60);
const uint16_t C_PINK  = RGB565(255, 175, 190);
const uint16_t C_BTN   = RGB565(236, 122, 152);
const uint16_t C_BTN2  = RGB565(125, 150, 225);
const uint16_t C_OK    = RGB565(70, 180, 110);
const uint16_t C_BAD   = RGB565(220, 70, 70);
const uint16_t C_GRAY  = RGB565(150, 150, 160);
const uint16_t C_WHITE = RGB565(255, 255, 255);
const uint16_t C_TEAR  = RGB565(120, 190, 255);
const uint16_t C_ANGRY = RGB565(255, 150, 140);

enum Screen { SCR_CLOCK, SCR_FACE, SCR_KURS, SCR_ALARM, SCR_RING };
enum Mood { M_NEUTRAL, M_HAPPY, M_SAD, M_CONFUSED, M_ANGRY };
enum Gesture { G_NONE, G_TAP, G_SWIPE_R, G_SWIPE_L, G_SWIPE_U, G_SWIPE_D };
enum TimeSrc { SRC_BUILD, SRC_RTC, SRC_NTP };
struct Btn { int16_t x, y, w, h; const char* label; uint16_t bg; };
enum Snd { SND_NONE, SND_BOOT, SND_CLICK, SND_HAPPY, SND_SAD, SND_CONFUSED, SND_ANGRY, SND_ALARM, SND_ALARM1 };

struct Beep { uint16_t on, off; };
struct Seq { const Beep* n; uint8_t len; bool loop; };
struct TouchEvt {
  bool down; bool pressed; bool released;
  int x; int y;
  int sx; int sy;
  int strokes;
  Gesture gesture;
};
struct Targ { float tired, angry, happy, sL, sR, liftL, liftR, tiltL, tiltR; };

Adafruit_ILI9341 panel(TFT_CS, TFT_DC, TFT_RST);

class RawTFT : public Adafruit_GFX {
 public:
  RawTFT() : Adafruit_GFX(320, 240) {}
  void begin() {
    panel.begin();
    uint8_t madctl = MADCTL_VALUE;
    panel.sendCommand(0x36, &madctl, 1);
  }
  void setRotation(uint8_t) {}
  void drawPixel(int16_t x, int16_t y, uint16_t c) override {
    if (x < 0 || y < 0 || x >= 320 || y >= 240) return;
    panel.startWrite();
    panel.setAddrWindow(x, y, 1, 1);
    panel.writeColor(c, 1);
    panel.endWrite();
  }
  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) override {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > 320) w = 320 - x;
    if (y + h > 240) h = 240 - y;
    if (w <= 0 || h <= 0) return;
    panel.startWrite();
    panel.setAddrWindow(x, y, w, h);
    panel.writeColor(c, (uint32_t)w * h);
    panel.endWrite();
  }
  void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t c) override { fillRect(x, y, w, 1, c); }
  void drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t c) override { fillRect(x, y, 1, h, c); }
  void drawRGBBitmap(int16_t x, int16_t y, uint16_t* buf, int16_t w, int16_t h) {
    if (x < 0 || y < 0 || x + w > 320 || y + h > 240 || w <= 0 || h <= 0) return;
    panel.startWrite();
    panel.setAddrWindow(x, y, w, h);
    panel.writePixels(buf, (uint32_t)w * h);
    panel.endWrite();
  }
};
RawTFT tft;
SPIClass touchSPI(HSPI);
XPT2046_Touchscreen ts(TOUCH_CS);

const int EYE_X0 = 32, EYE_Y0 = 14, EYE_CW = 256, EYE_CH = 136, EYE_BAND = 34;
const int MOUTH_X0 = 80, MOUTH_Y0 = 170, MOUTH_CW = 160, MOUTH_CH = 64, MOUTH_BAND = 32;
const int EYE_LCX = 63, EYE_RCX = 193, EYE_CY = 62, EYE_W0 = 64, EYE_H0 = 70;

int imin(int a, int b);
int imax(int a, int b);

class BandCanvas : public GFXcanvas16 {
 public:
  int oy;
  BandCanvas(uint16_t w, uint16_t h) : GFXcanvas16(w, h), oy(0) {}
  void drawPixel(int16_t x, int16_t y, uint16_t c) override { GFXcanvas16::drawPixel(x, y - oy, c); }
  void fillScreen(uint16_t c) override {
    uint16_t* b = getBuffer();
    long n = (long)width() * height();
    for (long i = 0; i < n; i++) b[i] = c;
  }
  void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t c) override {
    int ly = y - oy;
    if (ly < 0 || ly >= height()) return;
    int x0 = imax(x, 0), x1 = imin(x + w, (int)width());
    for (int xx = x0; xx < x1; xx++) GFXcanvas16::drawPixel(xx, ly, c);
  }
  void drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t c) override {
    if (x < 0 || x >= width()) return;
    int y0 = imax(y, oy), y1 = imin(y + h, oy + (int)height());
    for (int yy = y0; yy < y1; yy++) GFXcanvas16::drawPixel(x, yy - oy, c);
  }
  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) override {
    int y0 = imax(y, oy), y1 = imin(y + h, oy + (int)height());
    int x0 = imax(x, 0), x1 = imin(x + w, (int)width());
    for (int yy = y0; yy < y1; yy++)
      for (int xx = x0; xx < x1; xx++) GFXcanvas16::drawPixel(xx, yy - oy, c);
  }
};

BandCanvas eyesCv(EYE_CW, EYE_BAND);
BandCanvas mouthCv(MOUTH_CW, MOUTH_BAND);

Screen screen = SCR_CLOCK;
Mood mood = M_NEUTRAL;
uint32_t lastTouchAt = 0;
bool fingerOnFace = false, rubFired = false;
bool headDown = false, headPressed = false, headReleased = false;
uint32_t headSince = 0;

uint8_t aH = 6, aM = 0;
bool aOn = false;
bool ringing = false, alarmIgnoreRelease = false;
uint32_t ringStart = 0, ringFlashAt = 0;
uint8_t ringPhase = 0;
time_t snoozeAt = 0;
int lastFireKey = -1;

bool ensureWiFi();
void openClock();
void openFace();
void openKurs();
void openAlarm();
void alarmLoad();

int imin(int a, int b) { return a < b ? a : b; }
int imax(int a, int b) { return a > b ? a : b; }
float fclamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

void drawCenter(const String& s, int xCenter, int y, uint8_t size, uint16_t color) {
  int16_t x1, y1; uint16_t w, h;
  tft.setTextSize(size);
  tft.getTextBounds(s.c_str(), 0, 0, &x1, &y1, &w, &h);
  tft.setTextColor(color);
  tft.setCursor(xCenter - (int)w / 2 - x1, y);
  tft.print(s);
}

void drawRight(const String& s, int xRight, int y, uint8_t size, uint16_t color) {
  int16_t x1, y1; uint16_t w, h;
  tft.setTextSize(size);
  tft.getTextBounds(s.c_str(), 0, 0, &x1, &y1, &w, &h);
  tft.setTextColor(color);
  tft.setCursor(xRight - (int)w - x1, y);
  tft.print(s);
}

void drawBtnSz(const Btn& b, uint8_t size) {
  tft.fillRoundRect(b.x, b.y, b.w, b.h, 8, b.bg);
  int16_t x1, y1; uint16_t w, h;
  tft.setTextSize(size);
  tft.getTextBounds(b.label, 0, 0, &x1, &y1, &w, &h);
  tft.setTextColor(C_WHITE);
  tft.setCursor(b.x + (b.w - (int)w) / 2 - x1, b.y + (b.h - (int)h) / 2 - y1);
  tft.print(b.label);
}

void drawBtn(const Btn& b) {
  drawBtnSz(b, 2);
}

bool hit(const Btn& b, int x, int y) {
  return x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h;
}

#define SEQ(a, lp) { a, (uint8_t)(sizeof(a) / sizeof(a[0])), lp }
const Beep B_BOOT[]  = {{80, 70}, {80, 0}};
const Beep B_CLICK[] = {{18, 0}};
const Beep B_HAPPY[] = {{60, 70}, {60, 70}, {60, 70}, {60, 70}, {60, 70}, {100, 0}};
const Beep B_SAD[]   = {{400, 220}, {650, 0}};
const Beep B_CONF[]  = {{80, 230}, {80, 230}, {160, 0}};
const Beep B_ANGRY[] = {{35, 35}, {35, 35}, {35, 35}, {35, 35}, {35, 35}, {35, 35}, {35, 35}, {35, 35}, {250, 0}};
const Beep B_ALARM[] = {{110, 90}, {110, 90}, {110, 90}, {110, 90}, {0, 500}};
const Seq SEQS[] = {
  {NULL, 0, false},
  SEQ(B_BOOT, false), SEQ(B_CLICK, false), SEQ(B_HAPPY, false), SEQ(B_SAD, false),
  SEQ(B_CONF, false), SEQ(B_ANGRY, false), SEQ(B_ALARM, true), SEQ(B_ALARM, false)
};

int lastSnd = SND_NONE, sndCount = 0;
static const Seq* sqCur = NULL;
static uint8_t sqIdx = 0, sqPhase = 0;
static uint32_t sqNext = 0;

void buzzerWrite(bool on) {
#if USE_SOUND
  digitalWrite(BUZZER_PIN, (on != (BUZZER_ACTIVE_LOW != 0)) ? HIGH : LOW);
#else
  (void)on;
#endif
}

static void sqEnter(uint32_t now) {
  const Beep& b = sqCur->n[sqIdx];
  if (b.on) { buzzerWrite(true); sqPhase = 0; sqNext = now + b.on; }
  else      { buzzerWrite(false); sqPhase = 1; sqNext = now + b.off; }
}

void soundPump(uint32_t now) {
  while (sqCur && (int32_t)(now - sqNext) >= 0) {
    const Beep& b = sqCur->n[sqIdx];
    if (sqPhase == 0) {
      buzzerWrite(false);
      sqPhase = 1;
      sqNext += b.off;
    } else {
      sqIdx++;
      if (sqIdx >= sqCur->len) {
        if (sqCur->loop) sqIdx = 0;
        else { sqCur = NULL; buzzerWrite(false); return; }
      }
      sqEnter(sqNext);
    }
  }
}

void sndPlay(int id) {
  lastSnd = id;
  sndCount++;
  if (!USE_SOUND || id <= SND_NONE || id > SND_ALARM1) { sqCur = NULL; buzzerWrite(false); return; }
  sqCur = &SEQS[id];
  sqIdx = 0;
  sqEnter(millis());
}

void sndStop() { sqCur = NULL; buzzerWrite(false); lastSnd = SND_NONE; }

void soundBegin() {
#if USE_SOUND
  pinMode(BUZZER_PIN, OUTPUT);
#endif
  buzzerWrite(false);
}

void moodSound(Mood m) {
  if (m == M_HAPPY) sndPlay(SND_HAPPY);
  else if (m == M_SAD) sndPlay(SND_SAD);
  else if (m == M_CONFUSED) sndPlay(SND_CONFUSED);
  else if (m == M_ANGRY) sndPlay(SND_ANGRY);
}

void mapTouch(const TS_Point& p, int& sx, int& sy) {
  int rx = p.x, ry = p.y;
  if (TS_SWAP_XY) { int t = rx; rx = ry; ry = t; }
  sx = map(rx, TS_MINX, TS_MAXX, 0, 319);
  sy = map(ry, TS_MINY, TS_MAXY, 0, 239);
  if (TS_FLIP_X) sx = 319 - sx;
  if (TS_FLIP_Y) sy = 239 - sy;
  sx = constrain(sx, 0, 319);
  sy = constrain(sy, 0, 239);
}

void stepAxis(int v, int origin, int& dir, int& ext, int& strokes) {
  if (dir == 0) {
    if (v - origin >= RUB_HYST)      { dir = 1;  ext = v; strokes = 1; }
    else if (origin - v >= RUB_HYST) { dir = -1; ext = v; strokes = 1; }
  } else if (dir > 0) {
    if (v > ext) ext = v;
    else if (ext - v >= RUB_HYST) { dir = -1; ext = v; strokes++; }
  } else {
    if (v < ext) ext = v;
    else if (v - ext >= RUB_HYST) { dir = 1; ext = v; strokes++; }
  }
}

TouchEvt pollTouch(uint32_t now) {
  static bool wasDown = false;
  static uint32_t lastDownAt = 0, startT = 0;
  static int lx = 0, ly = 0, sx = 0, sy = 0;
  static int minX = 0, maxX = 0, minY = 0, maxY = 0;
  static int dirX = 0, extX = 0, strX = 0, dirY = 0, extY = 0, strY = 0;

  bool raw = ts.touched();
  if (raw) {
    if (!wasDown) delay(3);
    TS_Point p = ts.getPoint();
    mapTouch(p, lx, ly);
    lastDownAt = now;
    if (!wasDown) {
      sx = lx; sy = ly; startT = now;
      minX = maxX = lx; minY = maxY = ly;
      dirX = dirY = 0; extX = lx; extY = ly; strX = strY = 0;
    } else {
      if (lx < minX) minX = lx;
      if (lx > maxX) maxX = lx;
      if (ly < minY) minY = ly;
      if (ly > maxY) maxY = ly;
    }
    stepAxis(lx, sx, dirX, extX, strX);
    stepAxis(ly, sy, dirY, extY, strY);
    if (TOUCH_DEBUG && !wasDown) Serial.printf("raw x=%d y=%d z=%d  ->  layar %d,%d\n", p.x, p.y, p.z, lx, ly);
  }
  bool d = raw || (wasDown && now - lastDownAt < 60);

  TouchEvt e;
  e.down = d;
  e.pressed = d && !wasDown;
  e.released = !d && wasDown;
  e.x = lx; e.y = ly; e.sx = sx; e.sy = sy;
  e.strokes = imax(strX, strY);
  e.gesture = G_NONE;

  if (e.released) {
    int dx = lx - sx, dy = ly - sy;
    uint32_t dur = lastDownAt - startT;
    int ext = imax(maxX - minX, maxY - minY);
    int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    if (e.strokes <= 1 && adx >= SWIPE_MIN && adx * 2 > ady * 3 && dur < 1000) e.gesture = dx > 0 ? G_SWIPE_R : G_SWIPE_L;
    else if (e.strokes <= 1 && ady >= SWIPE_MIN_V && ady * 2 > adx * 3 && dur < 1000) e.gesture = dy > 0 ? G_SWIPE_D : G_SWIPE_U;
    else if (dur < 500 && ext < TAP_MAX_EXT) e.gesture = G_TAP;
  }
  wasDown = d;
  return e;
}

TimeSrc timeSrc = SRC_BUILD;
bool haveRtc = false;

uint8_t bcd2bin(uint8_t v) { return v - 6 * (v >> 4); }
uint8_t bin2bcd(uint8_t v) { return v + 6 * (v / 10); }

long long daysFromCivil(int y, int m, int d) {
  y -= (m <= 2) ? 1 : 0;
  long long era = (y >= 0 ? y : y - 399) / 400;
  long long yoe = y - era * 400;
  long long doy = (153LL * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  long long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

void setSystemTimeLocal(const struct tm& t) {
  long long days = daysFromCivil(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
  long long secs = days * 86400LL + t.tm_hour * 3600LL + t.tm_min * 60LL + t.tm_sec - TZ_OFFSET_SEC;
  struct timeval tv;
  tv.tv_sec = (time_t)secs;
  tv.tv_usec = 0;
  settimeofday(&tv, NULL);
}

bool rtcProbe() {
  Wire.beginTransmission(RTC_ADDR);
  return Wire.endTransmission() == 0;
}

bool rtcReadTm(struct tm& t) {
  Wire.beginTransmission(RTC_ADDR);
  Wire.write((uint8_t)0);
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom((uint8_t)RTC_ADDR, (uint8_t)7) != 7) return false;
  uint8_t s = Wire.read();
  uint8_t mi = Wire.read();
  uint8_t h = Wire.read();
  Wire.read();
  uint8_t d = Wire.read();
  uint8_t mo = Wire.read();
  uint8_t y = Wire.read();
  if (s & 0x80) return false;
  int sec = bcd2bin(s & 0x7F), mn = bcd2bin(mi & 0x7F), hr;
  if (h & 0x40) {
    hr = bcd2bin(h & 0x1F);
    if (hr == 12) hr = 0;
    if (h & 0x20) hr += 12;
  } else {
    hr = bcd2bin(h & 0x3F);
  }
  int day = bcd2bin(d & 0x3F), mon = bcd2bin(mo & 0x1F), yr = 2000 + bcd2bin(y);
  if (sec > 59 || mn > 59 || hr > 23 || day < 1 || day > 31 || mon < 1 || mon > 12 || yr < 2024 || yr > 2099) return false;
  memset(&t, 0, sizeof(t));
  t.tm_sec = sec; t.tm_min = mn; t.tm_hour = hr;
  t.tm_mday = day; t.tm_mon = mon - 1; t.tm_year = yr - 1900;
  return true;
}

bool rtcWriteTm(const struct tm& t) {
  Wire.beginTransmission(RTC_ADDR);
  Wire.write((uint8_t)0);
  Wire.write(bin2bcd(t.tm_sec));
  Wire.write(bin2bcd(t.tm_min));
  Wire.write(bin2bcd(t.tm_hour));
  Wire.write(bin2bcd(t.tm_wday + 1));
  Wire.write(bin2bcd(t.tm_mday));
  Wire.write(bin2bcd(t.tm_mon + 1));
  Wire.write(bin2bcd((t.tm_year + 1900) - 2000));
  return Wire.endTransmission() == 0;
}

void parseBuildTime(struct tm& t) {
  const char* months = "JanFebMarAprMayJunJulAugSepOctNovDec";
  char mon[4] = "Jan";
  int d = 1, y = 2026, hh = 0, mm = 0, ss = 0;
  sscanf(__DATE__, "%3s %d %d", mon, &d, &y);
  sscanf(__TIME__, "%d:%d:%d", &hh, &mm, &ss);
  const char* p = strstr(months, mon);
  int m = p ? (int)((p - months) / 3) : 0;
  memset(&t, 0, sizeof(t));
  t.tm_sec = ss; t.tm_min = mm; t.tm_hour = hh;
  t.tm_mday = d; t.tm_mon = m; t.tm_year = y - 1900;
}

bool wifiConfigured() {
  return strcmp(WIFI_SSID, "NAMA_WIFI") != 0 && strlen(WIFI_SSID) > 0;
}

void timeInit() {
  setenv("TZ", TZ_STRING, 1);
  tzset();
  Wire.begin(RTC_SDA, RTC_SCL);
  Wire.setClock(100000);
  haveRtc = rtcProbe();
  struct tm t;
  if (haveRtc && rtcReadTm(t)) {
    setSystemTimeLocal(t);
    timeSrc = SRC_RTC;
  } else {
    parseBuildTime(t);
    setSystemTimeLocal(t);
    timeSrc = SRC_BUILD;
  }
}

bool syncNtp() {
  if (!ensureWiFi()) return false;
  time_t prev = time(NULL);
  struct timeval z;
  z.tv_sec = 0; z.tv_usec = 0;
  settimeofday(&z, NULL);
  uint32_t t1 = millis();
  configTzTime(TZ_STRING, "pool.ntp.org", "time.google.com", "id.pool.ntp.org");
  bool ok = false;
  while (millis() - t1 < 10000) {
    if (time(NULL) > 1700000000L) { ok = true; break; }
    delay(200);
    soundPump(millis());
  }
  if (!ok) {
    struct timeval tv;
    tv.tv_sec = prev + (time_t)((millis() - t1) / 1000);
    tv.tv_usec = 0;
    settimeofday(&tv, NULL);
    return false;
  }
  time_t nowT = time(NULL);
  struct tm t;
  localtime_r(&nowT, &t);
  if (haveRtc) rtcWriteTm(t);
  timeSrc = SRC_NTP;
  return true;
}

const char* DAY_NAMES[7] = {"Minggu", "Senin", "Selasa", "Rabu", "Kamis", "Jumat", "Sabtu"};
const char* MON_NAMES[12] = {"Jan", "Feb", "Mar", "Apr", "Mei", "Jun", "Jul", "Agu", "Sep", "Okt", "Nov", "Des"};
char clkHM[6] = "";
int clkSec = -1, clkDateKey = -1;

const int BAR_X = 40, BAR_Y = 140, BAR_W = 240, BAR_H = 12;

Btn bAlarmChip = {6, 160, 112, 30, "", C_BTN2};
void drawAlarmChip() {
  tft.fillRoundRect(bAlarmChip.x, bAlarmChip.y, bAlarmChip.w, bAlarmChip.h, 8, aOn ? C_BTN2 : C_EDGE);
  tft.setTextColor(aOn ? C_WHITE : C_GRAY);
  tft.setTextSize(1);
  tft.setCursor(bAlarmChip.x + 8, bAlarmChip.y + 11);
  tft.print("Alarm");
  char b[8];
  if (aOn) snprintf(b, sizeof(b), "%02d:%02d", aH, aM);
  else strcpy(b, "mati");
  tft.setTextSize(2);
  tft.setCursor(bAlarmChip.x + 44, bAlarmChip.y + 8);
  tft.print(b);
}

void drawClockFooter() {
  drawAlarmChip();
  drawCenter("Usap-usap layar untuk memanggil Mochi", 160, 228, 1, C_GRAY);
  tft.setTextSize(1);
  tft.setTextColor(C_GRAY);
  tft.setCursor(6, 214);
  tft.print("<< Kurs");
  drawRight("Alarm >>", 314, 214, 1, C_GRAY);
  const char* src = "waktu: internet (NTP)";
  if (timeSrc == SRC_RTC) src = "waktu: modul RTC";
  if (timeSrc == SRC_BUILD) src = "waktu perkiraan - sambungkan WiFi atau RTC";
  drawCenter(src, 160, 196, 1, timeSrc == SRC_BUILD ? C_BAD : C_GRAY);
}

void updateClock(bool force) {
  time_t tt = time(NULL);
  struct tm tm1;
  localtime_r(&tt, &tm1);
  if (!force && tm1.tm_sec == clkSec) return;
  clkSec = tm1.tm_sec;

  int dateKey = tm1.tm_mday + 40 * tm1.tm_mon;
  if (force || dateKey != clkDateKey) {
    clkDateKey = dateKey;
    tft.fillRect(0, 12, 320, 28, C_BG);
    String s = String(DAY_NAMES[tm1.tm_wday % 7]) + ", " + String(tm1.tm_mday) + " " + String(MON_NAMES[tm1.tm_mon % 12]) + " " + String(tm1.tm_year + 1900);
    drawCenter(s, 160, 18, 2, C_INK);
  }

  char hm[6];
  snprintf(hm, sizeof(hm), "%02d:%02d", tm1.tm_hour, tm1.tm_min);
  if (tm1.tm_sec % 2) hm[2] = ' ';
  for (int i = 0; i < 5; i++) {
    if (force || hm[i] != clkHM[i]) {
      tft.setTextSize(8);
      tft.setTextColor(i == 2 ? C_BTN : C_INK, C_BG);
      tft.setCursor(40 + i * 48, 56);
      tft.print(hm[i]);
    }
  }
  memcpy(clkHM, hm, sizeof(hm));

  if (force || tm1.tm_sec == 0) tft.fillRoundRect(BAR_X, BAR_Y, BAR_W, BAR_H, 6, C_EDGE);
  int fw = imax(BAR_H, (BAR_W * (tm1.tm_sec + 1)) / 60);
  tft.fillRoundRect(BAR_X, BAR_Y, fw, BAR_H, 6, C_BTN);

  char sb[4];
  snprintf(sb, sizeof(sb), "%02d", tm1.tm_sec);
  tft.setTextSize(3);
  tft.setTextColor(C_GRAY, C_BG);
  tft.setCursor(142, 164);
  tft.print(sb);
}

void openClock() {
  screen = SCR_CLOCK;
  tft.fillScreen(C_BG);
  clkHM[0] = 0;
  clkSec = -1;
  clkDateKey = -1;
  drawClockFooter();
  updateClock(true);
}

void drawSparkle(Adafruit_GFX& g, int x, int y, int r, uint16_t col) {
  g.drawLine(x - r, y, x + r, y, col);
  g.drawLine(x, y - r, x, y + r, col);
  g.drawLine(x - r / 2, y - r / 2, x + r / 2, y + r / 2, col);
  g.drawLine(x - r / 2, y + r / 2, x + r / 2, y - r / 2, col);
}

void drawThickLine(Adafruit_GFX& g, int x0, int y0, int x1, int y1, int t, uint16_t col) {
  for (int d = 0; d < t; d++) g.drawLine(x0, y0 + d - t / 2, x1, y1 + d - t / 2, col);
}

void drawCurve(Adafruit_GFX& g, int cx, int cy, int halfW, float curve, int thick, uint16_t col) {
  int px = cx - halfW, py = cy;
  for (int x = -halfW + 2; x <= halfW; x += 2) {
    float u = (float)x / halfW;
    int y = cy + (int)(curve * (1.0f - u * u));
    int xx = cx + x;
    drawThickLine(g, px, py, xx, y, thick, col);
    px = xx;
    py = y;
  }
}

float lidTired = 0, lidAngry = 0, lidHappy = 0, angryEff = 0, sclL = 1, sclR = 1;
float bLiftL = -4, bLiftR = -4, bTiltL = 0, bTiltR = 0;
float lookX = 0, lookY = 0, lookTX = 0, lookTY = 0, poke = 0, petProg = 0;

uint32_t moodStart = 0, moodEnd = 0;
uint32_t blinkStart = 0, nextBlink = 0, nextLook = 0, lastTapAt = 0;
int tapCount = 0;

const int BROW_GAP = 9, BROW_T = 6;

Targ moodTarget(Mood m) {
  Targ t = {0, 0, 0, 1.0f, 1.0f, -4, -4, 0, 0};
  switch (m) {
    case M_HAPPY:    t.happy = 1.0f; t.liftL = -9; t.liftR = -9; break;
    case M_SAD:      t.tired = 0.95f; t.liftL = 0; t.liftR = 0; t.tiltL = -5; t.tiltR = -5; break;
    case M_ANGRY:    t.angry = 1.0f; t.liftL = 0; t.liftR = 0; break;
    case M_CONFUSED: t.sL = 1.08f; t.sR = 0.84f; t.liftL = -13; t.tiltL = -4; t.liftR = 1; t.tiltR = 7; break;
    default: break;
  }
  return t;
}

void drawBlush() {
  uint16_t c = C_BG;
  if (mood == M_HAPPY) c = C_PINK;
  if (mood == M_ANGRY) c = C_ANGRY;
  tft.fillCircle(48, 178, 13, c);
  tft.fillCircle(272, 178, 13, c);
}

void updateDecor(uint32_t now, bool force) {
  static int lastKey = -1;
  int key = (mood == M_ANGRY) ? 1 + (int)((now / 180) % 2) : 0;
  if (force) lastKey = -1;
  if (key == lastKey) return;
  lastKey = key;
  tft.fillRect(290, 14, 30, 44, C_BG);
  if (!key) return;
  int o = 7 + key * 2;
  int vx = 304, vy = 36;
  for (int sx = -1; sx <= 1; sx += 2) {
    for (int sy = -1; sy <= 1; sy += 2) {
      for (int d = 0; d < 2; d++) {
        tft.drawLine(vx + sx * o, vy + sy * 3 + d, vx + sx * 3, vy + sy * 3 + d, C_BAD);
        tft.drawLine(vx + sx * 3 + d, vy + sy * 3, vx + sx * 3 + d, vy + sy * o, C_BAD);
      }
    }
  }
}

void setMood(Mood m, uint32_t dur) {
  uint32_t now = millis();
  if (m != mood) { moodStart = now; moodSound(m); }
  mood = m;
  moodEnd = dur ? now + dur : 0;
  drawBlush();
}

float blinkFactor(uint32_t now) {
  if (blinkStart == 0) {
    if (now >= nextBlink) blinkStart = now;
    else return 1.0f;
  }
  uint32_t dt = now - blinkStart;
  if (dt < 70) return 1.0f - 0.93f * dt / 70.0f;
  if (dt < 170) return 0.07f + 0.93f * (dt - 70) / 100.0f;
  blinkStart = 0;
  nextBlink = now + ((random(0, 100) < 20) ? 200 : random(2200, 5500));
  return 1.0f;
}

void drawBrow(int cx, int cy, int w, int hNom, bool left, float bf, uint32_t now) {
  int x0 = cx - w / 2;
  int y0 = cy - hNom / 2;
  int dT = (int)(hNom * 0.55f * lidTired);
  int dA = (int)(hNom * 0.50f * angryEff);
  float lift = left ? bLiftL : bLiftR;
  float tilt = left ? bTiltL : bTiltR;
  int twitch = (mood == M_ANGRY) ? (((now / 70) % 2) ? 2 : 0) : 0;
  int dip = (int)((1.0f - bf) * 4.0f);
  int pinch = (int)(4.0f * lidAngry);
  int xOut = left ? x0 - 3 : x0 + w + 3;
  int xIn  = left ? x0 + w + 3 - pinch : x0 - 3 + pinch;
  int yOut = y0 - BROW_GAP + dT + (int)lift + dip;
  int yIn  = y0 - BROW_GAP + dA + (int)(lift + tilt) + twitch + dip;
  drawThickLine(eyesCv, xOut, yOut, xIn, yIn, BROW_T, C_INK);
  eyesCv.fillCircle(xOut, yOut, BROW_T / 2, C_INK);
  eyesCv.fillCircle(xIn, yIn, BROW_T / 2, C_INK);
}

void drawEye(int cx, int cy, int w, int h, int hNom, bool left, float bf, uint32_t now) {
  Adafruit_GFX& g = eyesCv;
  int x0 = cx - w / 2, y0 = cy - h / 2;
  int r = (int)(imin(w, h) * 0.42f);
  if (r > h / 2) r = h / 2;
  if (r < 1) r = 1;
  g.fillRoundRect(x0, y0, w, h, r, C_INK);

  if (h > 14) {
    int dT = (int)(h * 0.55f * lidTired);
    int dA = (int)(h * 0.50f * angryEff);
    int dl = left ? dT : dA;
    int dr = left ? dA : dT;

    if (h > 26) {
      int hr = imax(3, (int)(w * 0.11f));
      int depth = (int)(dl * 0.68f + dr * 0.32f);
      int hy = imax((int)(h * 0.28f) + (int)(lookY * 4), depth + hr + 3);
      int hx = x0 + (int)(w * 0.32f) + (int)(lookX * 5);
      if (hy < (int)(h * 0.72f)) g.fillCircle(hx, y0 + hy, hr, C_WHITE);
      if (lidHappy < 0.3f) g.fillCircle(x0 + (int)(w * 0.70f) + (int)(lookX * 3), y0 + (int)(h * 0.64f), imax(2, (int)(w * 0.06f)), C_WHITE);
    }
    if (lidTired > 0.02f) {
      if (left) g.fillTriangle(x0 - 1, y0 - 1, x0 + w + 1, y0 - 1, x0 - 1, y0 + dT, C_BG);
      else      g.fillTriangle(x0 - 1, y0 - 1, x0 + w + 1, y0 - 1, x0 + w + 1, y0 + dT, C_BG);
    }
    if (angryEff > 0.02f) {
      if (left) g.fillTriangle(x0 - 1, y0 - 1, x0 + w + 1, y0 - 1, x0 + w + 1, y0 + dA, C_BG);
      else      g.fillTriangle(x0 - 1, y0 - 1, x0 + w + 1, y0 - 1, x0 - 1, y0 + dA, C_BG);
    }

    if (lidHappy > 0.02f) {
      int rr = (int)(w * 0.55f);
      int c0 = y0 + h + rr;
      int c1 = y0 + (int)(h * 0.95f);
      int cyc = c0 + (int)((c1 - c0) * lidHappy);
      g.fillCircle(cx, cyc, rr, C_BG);
    }
  }
  drawBrow(cx, cy, w, hNom, left, bf, now);
}

void drawExtras(uint32_t now, int cy, int dx, int hNom) {
  switch (mood) {
    case M_HAPPY: {
      bool a = ((now / 250) % 2) == 0;
      drawSparkle(eyesCv, a ? 14 : 24, a ? 14 : 22, a ? 7 : 4, C_BTN);
      drawSparkle(eyesCv, a ? 240 : 230, a ? 112 : 104, a ? 4 : 7, C_BTN);
      break;
    }
    case M_SAD: {
      int ybot = cy + hNom / 2;
      int ew = (int)(EYE_W0 * 0.22f);
      for (int e = 0; e < 2; e++) {
        bool left = (e == 0);
        int ex = (left ? EYE_LCX - ew : EYE_RCX + ew) + dx;
        int y0 = ybot - 8;
        int total = EYE_CH - y0;
        for (int i = 0; i < 2; i++) {
          float ph = fmodf(now / 1500.0f + i * 0.5f + (left ? 0.0f : 0.23f), 1.0f);
          float grow = ph / 0.28f;
          if (grow > 1.0f) grow = 1.0f;
          int rr = 2 + (int)(grow * 4);
          float fall = (ph > 0.28f) ? (ph - 0.28f) / 0.72f : 0.0f;
          int yy = y0 + (int)(total * fall * fall);
          if (fall > 0.0f) {
            int ys = imax(y0, yy - 24);
            eyesCv.fillRect(ex - 1, ys, 3, yy - ys, C_TEAR);
          }
          eyesCv.fillCircle(ex, yy, rr, C_TEAR);
          eyesCv.fillTriangle(ex - rr, yy - 1, ex + rr, yy - 1, ex, yy - rr * 2 - 1, C_TEAR);
        }
      }
      break;
    }
    case M_CONFUSED: {
      int qx = (EYE_LCX + EYE_RCX) / 2 + dx - 9;
      int qy = 2 + (int)(sinf(now / 260.0f) * 3);
      eyesCv.setTextColor(C_BTN2);
      eyesCv.setTextSize(3);
      eyesCv.setCursor(qx, qy);
      eyesCv.print("?");
      break;
    }
    default: break;
  }
}

void drawLaughMouth(int cx, int cy, int halfW, int H) {
  for (int yy = 0; yy <= H; yy++) {
    float u = (float)yy / H;
    int hw = (int)(halfW * sqrtf(1.0f - u * u));
    if (hw < 1) continue;
    mouthCv.drawFastHLine(cx - hw, cy + yy, 2 * hw + 1, C_INK);
    if (H >= 12 && yy < 5 && hw > 4) mouthCv.drawFastHLine(cx - hw + 2, cy + yy, 2 * hw - 3, C_WHITE);
    if (yy > H * 0.5f) {
      int tw = (int)(hw * 0.62f);
      if (tw > 0) mouthCv.drawFastHLine(cx - tw, cy + yy, 2 * tw + 1, C_PINK);
    }
  }
}

void drawMouth(uint32_t now, float bob) {
  mouthCv.fillScreen(C_BG);
  int cx = MOUTH_CW / 2 + (int)(lookX * 12);
  int cy = 20 + (int)bob;
  switch (mood) {
    case M_NEUTRAL:
      if (fingerOnFace && petProg < 0.2f) {
        mouthCv.fillCircle(cx, cy + 8, 9, C_INK);
        mouthCv.fillCircle(cx, cy + 8, 5, C_PINK);
      } else {
        drawCurve(mouthCv, cx, cy, 16 + (int)(8 * petProg), 7 + 8 * petProg, 3, C_INK);
      }
      break;
    case M_HAPPY: {
      float a = fabsf(sinf(now * 0.0085f));
      int H = 6 + (int)(30 * a);
      drawLaughMouth(cx, cy - 2 + (int)(2 * sinf(now * 0.017f)), 38 + (int)(4 * a), H);
      break;
    }
    case M_SAD: {
      float amp = (((now / 700) % 2) == 0) ? 2.4f : 1.0f;
      float q = sinf(now / 55.0f) * amp;
      drawCurve(mouthCv, cx, cy + 18, 18, -9 + q, 4, C_INK);
      break;
    }
    case M_ANGRY: {
      int sh = ((now / 60) % 2) ? 1 : -1;
      int mx = cx + sh;
      mouthCv.fillRoundRect(mx - 26, cy + 2, 52, 22, 6, C_INK);
      mouthCv.fillRect(mx - 23, cy + 5, 46, 16, C_WHITE);
      for (int i = -3; i <= 3; i++) mouthCv.drawFastVLine(mx + i * 7, cy + 5, 16, C_INK);
      mouthCv.drawFastHLine(mx - 23, cy + 12, 46, C_INK);
      mouthCv.drawFastHLine(mx - 23, cy + 13, 46, C_INK);
      break;
    }
    case M_CONFUSED: {
      int px = cx - 24, py = cy + 8;
      for (int x = -22; x <= 24; x += 2) {
        int y = cy + 8 + (int)(4 * sinf(x * 0.28f + now / 350.0f)) + x / 10;
        drawThickLine(mouthCv, px, py, cx + x, y, 3, C_INK);
        px = cx + x;
        py = y;
      }
      break;
    }
  }
}

void renderFace(uint32_t now) {
  Targ tg = moodTarget(mood);
  float tH = tg.happy + ((mood == M_NEUTRAL) ? petProg * 0.45f : 0.0f);
  const float k = 0.30f;
  lidTired += (tg.tired - lidTired) * k;
  lidAngry += (tg.angry - lidAngry) * k;
  lidHappy += (tH - lidHappy) * k;
  sclL += (tg.sL - sclL) * k;
  sclR += (tg.sR - sclR) * k;
  bLiftL += (tg.liftL - bLiftL) * k;
  bLiftR += (tg.liftR - bLiftR) * k;
  bTiltL += (tg.tiltL - bTiltL) * k;
  bTiltR += (tg.tiltR - bTiltR) * k;
  lookX += (lookTX - lookX) * 0.22f;
  lookY += (lookTY - lookY) * 0.22f;
  poke *= 0.80f;
  if (poke < 0.01f) poke = 0;
  angryEff = lidAngry * ((mood == M_ANGRY) ? 0.90f + 0.10f * sinf(now / 85.0f) : 1.0f);

  float bf = blinkFactor(now);
  float bob = sinf(now / 700.0f) * 2.0f;
  if (mood == M_HAPPY) bob = sinf(now * 0.017f) * 3.0f;
  int dxs = (int)(lookX * 20);
  if (mood == M_ANGRY) dxs += ((now / 55) % 2) ? 1 : -1;
  int cy = EYE_CY + (int)(lookY * 6 + bob);

  float sq = 1.0f - 0.22f * poke;
  float sw = 1.0f + 0.10f * poke;
  int wL = (int)(EYE_W0 * sclL * sw), hNL = (int)(EYE_H0 * sclL * sq);
  int wR = (int)(EYE_W0 * sclR * sw), hNR = (int)(EYE_H0 * sclR * sq);
  int hL = imax(4, (int)(hNL * bf));
  int hR = imax(4, (int)(hNR * bf));

  for (int b = 0; b < EYE_CH / EYE_BAND; b++) {
    eyesCv.oy = b * EYE_BAND;
    eyesCv.fillScreen(C_BG);
    drawEye(EYE_LCX + dxs, cy, wL, hL, hNL, true, bf, now);
    drawEye(EYE_RCX + dxs, cy, wR, hR, hNR, false, bf, now);
    drawExtras(now, cy, dxs, hNL);
    tft.drawRGBBitmap(EYE_X0, EYE_Y0 + eyesCv.oy, eyesCv.getBuffer(), EYE_CW, EYE_BAND);
  }
  for (int b = 0; b < MOUTH_CH / MOUTH_BAND; b++) {
    mouthCv.oy = b * MOUTH_BAND;
    drawMouth(now, bob);
    tft.drawRGBBitmap(MOUTH_X0, MOUTH_Y0 + mouthCv.oy, mouthCv.getBuffer(), MOUTH_CW, MOUTH_BAND);
  }
  updateDecor(now, false);
}

void openFace() {
  screen = SCR_FACE;
  tft.fillScreen(C_BG);
  uint32_t now = millis();
  lastTouchAt = now;
  nextBlink = now + 2500;
  nextLook = now + 1200;
  blinkStart = 0;
  fingerOnFace = false;
  rubFired = false;
  tapCount = 0;
  lastTapAt = 0;
  petProg = 0;
  poke = 1.0f;
  lookTX = lookTY = 0;
  mood = M_NEUTRAL;
  moodStart = now;
  moodEnd = 0;
  drawBlush();
  updateDecor(now, true);
}

void handleTap(uint32_t now) {
  if (now - lastTapAt > TAP_GAP) tapCount = 0;
  tapCount++;
  lastTapAt = now;
  if (tapCount >= 5)      setMood(M_SAD, 5500);
  else if (tapCount >= 3) setMood(M_ANGRY, 4200);
  else                    setMood(M_CONFUSED, 4200);
}

void loopFace(uint32_t now, const TouchEvt& t) {
  static uint32_t lastFrame = 0;

  if (t.pressed) {
    lastTouchAt = now;
    poke = 1.0f;
    fingerOnFace = true;
    rubFired = false;
  }
  if (t.down) {
    lastTouchAt = now;
    lookTX = fclamp((t.x - 160) / 160.0f, -1.0f, 1.0f);
    lookTY = fclamp((t.y - 120) / 120.0f, -1.0f, 1.0f);
    petProg = fclamp(t.strokes / 3.0f, 0.0f, 1.0f);
    if (t.strokes >= 3 && !rubFired) {
      rubFired = true;
      tapCount = 0;
      setMood(M_HAPPY, 3500);
    }
    if (rubFired && mood == M_HAPPY) moodEnd = now + 1800;
  }
  if (t.released) {
    fingerOnFace = false;
    petProg = 0;
    if (t.gesture == G_SWIPE_R) { openAlarm(); return; }
    if (t.gesture == G_SWIPE_L) { openKurs(); return; }
    if (t.gesture == G_TAP) handleTap(now);
  }

  if (moodEnd && now >= moodEnd) setMood(M_NEUTRAL, 0);

  if (!fingerOnFace) {
    if (mood == M_CONFUSED) {
      lookTX = ((((now - moodStart) / 650) % 2) == 0) ? -1.0f : 1.0f;
      lookTY = -0.2f;
    } else if (mood == M_SAD) {
      lookTX = 0; lookTY = 0.6f;
    } else if (mood == M_HAPPY) {
      lookTX = 0; lookTY = 0;
    } else if (mood == M_ANGRY) {
      lookTX = 0; lookTY = -0.1f;
    } else if (now > nextLook) {
      lookTX = random(-70, 71) / 100.0f;
      lookTY = random(-45, 46) / 100.0f;
      if (random(0, 100) < 30) { lookTX = 0; lookTY = 0; }
      nextLook = now + random(1200, 3500);
    }
  }

  if (mood == M_NEUTRAL && !fingerOnFace && now - lastTouchAt > FACE_TIMEOUT) {
    openClock();
    return;
  }

  if (now - lastFrame >= 40) {
    lastFrame = now;
    renderFace(now);
  }
}

const char* CUR[] = {"USD", "EUR", "SGD", "JPY", "MYR", "GBP", "AUD", "SAR"};
const int NCUR = 8;
double ratePerUSD[NCUR];
double rateIDR = 0;
bool haveRates = false;
uint32_t lastFetch = 0;

Btn bRefresh = {8, 202, 150, 34, "Refresh", C_BTN2};
Btn bKursBack = {162, 202, 150, 34, "Beranda", C_BTN};

String fmtRupiah(double v) {
  char buf[40];
  if (v >= 999.995) {
    long long n = llround(v);
    snprintf(buf, sizeof(buf), "%lld", n);
    String s = buf, out = "";
    int cnt = 0;
    for (int i = (int)s.length() - 1; i >= 0; i--) {
      out = String(s[i]) + out;
      if (++cnt % 3 == 0 && i > 0) out = "." + out;
    }
    return "Rp " + out;
  }
  snprintf(buf, sizeof(buf), "%.2f", v);
  String s = buf;
  s.replace('.', ',');
  return "Rp " + s;
}

void drawKursStatus(const char* msg) {
  tft.fillRect(0, 186, 320, 12, C_BG);
  drawCenter(msg, 160, 188, 1, C_GRAY);
}

void drawKursUpdated() {
  char b[40];
  uint32_t m = (millis() - lastFetch) / 60000UL;
  if (m == 0) snprintf(b, sizeof(b), "Diperbarui baru saja");
  else snprintf(b, sizeof(b), "Diperbarui %lu menit lalu", (unsigned long)m);
  drawKursStatus(b);
}

void drawKursRows() {
  tft.fillRect(0, 26, 320, 160, C_BG);
  for (int i = 0; i < NCUR; i++) {
    int y = 26 + i * 20;
    tft.setTextSize(2);
    tft.setTextColor(C_INK);
    tft.setCursor(12, y);
    tft.print(CUR[i]);
    String v = haveRates ? fmtRupiah(rateIDR / ratePerUSD[i]) : String("-");
    drawRight(v, 308, y, 2, C_INK);
    tft.drawFastHLine(8, y + 18, 304, C_EDGE);
  }
}

#if defined(ARDUINO_ARCH_ESP32)
static void netPowerSave(bool on) { if (NET_SAFE_MODE) setCpuFrequencyMhz(on ? 80 : 240); }
#else
static void netPowerSave(bool) {}
#endif

bool ensureWiFi() {
  if (WiFi.status() == WL_CONNECTED) return true;
  WiFi.mode(WIFI_STA);
  WiFi.setTxPower(WIFI_POWER_5dBm);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 12000) { delay(200); soundPump(millis()); }
  return WiFi.status() == WL_CONNECTED;
}

bool fetchRatesImpl() {
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setTimeout(8000);
  if (!http.begin(client, "https://open.er-api.com/v6/latest/USD")) return false;
  int code = http.GET();
  if (code != HTTP_CODE_OK) { http.end(); return false; }
  String payload = http.getString();
  http.end();

  JsonDocument filter;
  filter["result"] = true;
  filter["rates"]["IDR"] = true;
  for (int i = 0; i < NCUR; i++) filter["rates"][CUR[i]] = true;

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, payload, DeserializationOption::Filter(filter));
  if (err) return false;

  double idr = doc["rates"]["IDR"].as<double>();
  if (idr <= 0) return false;
  double tmp[NCUR];
  for (int i = 0; i < NCUR; i++) {
    tmp[i] = doc["rates"][CUR[i]].as<double>();
    if (tmp[i] <= 0) return false;
  }
  for (int i = 0; i < NCUR; i++) ratePerUSD[i] = tmp[i];
  rateIDR = idr;
  haveRates = true;
  lastFetch = millis();
  return true;
}

#if defined(ARDUINO_ARCH_ESP32)
static volatile bool fetchDone = false, fetchOk = false;
void fetchTask(void*) {
  fetchOk = fetchRatesImpl();
  fetchDone = true;
  vTaskDelete(NULL);
}
bool fetchRates() {
  fetchDone = false;
  fetchOk = false;
  if (xTaskCreate(fetchTask, "kurs", 20480, NULL, 1, NULL) != pdPASS) return false;
  uint32_t t0 = millis();
  while (!fetchDone && millis() - t0 < 25000) { delay(50); soundPump(millis()); }
  return fetchDone && fetchOk;
}
#else
bool fetchRates() { return fetchRatesImpl(); }
#endif

void kursRefresh() {
  drawKursStatus("Menyambung WiFi...");
  netPowerSave(true);
  if (!ensureWiFi()) {
    netPowerSave(false);
    drawKursStatus("Tidak ada WiFi. Cek nama dan sandi di kode.");
    return;
  }
  drawKursStatus("Mengambil data...");
  bool ok = fetchRates();
  netPowerSave(false);
  drawKursRows();
  if (ok) drawKursUpdated();
  else drawKursStatus("Gagal mengambil data, coba lagi");
}

void openKurs() {
  screen = SCR_KURS;
  tft.fillScreen(C_BG);
  drawCenter("Kurs ke Rupiah (1 satuan)", 160, 6, 1, C_GRAY);
  drawKursRows();
  drawBtn(bRefresh);
  drawBtn(bKursBack);
  if (!haveRates || millis() - lastFetch > 1800000UL) kursRefresh();
  else drawKursUpdated();
  lastTouchAt = millis();
}

void loopKurs(const TouchEvt& t) {
  if (t.gesture == G_SWIPE_R) { openFace(); return; }
  if (t.gesture != G_TAP) return;
  if (hit(bRefresh, t.sx, t.sy)) { sndPlay(SND_CLICK); kursRefresh(); lastTouchAt = millis(); }
  else if (hit(bKursBack, t.sx, t.sy)) { sndPlay(SND_CLICK); openFace(); }
}

void setup() {
  Serial.begin(115200);
  Serial.println("Robot Mochi v3 MENDATAR");

  tft.begin();
  tft.fillScreen(C_BG);
  drawCenter("MOCHI v3 MENDATAR", 160, 108, 2, C_INK);
  drawCenter("kalau tulisan ini tegak, rotasi berhasil", 160, 134, 1, C_GRAY);
#if defined(ARDUINO_ARCH_ESP32)
  {
    esp_reset_reason_t rr = esp_reset_reason();
    const char* why = "nyala biasa";
    switch (rr) {
      case ESP_RST_BROWNOUT: why = "LISTRIK DROP (brownout)"; break;
      case ESP_RST_PANIC:    why = "CRASH program (panic)"; break;
      case ESP_RST_INT_WDT:  why = "CRASH watchdog (int)"; break;
      case ESP_RST_TASK_WDT: why = "CRASH watchdog (task)"; break;
      case ESP_RST_WDT:      why = "CRASH watchdog"; break;
      case ESP_RST_SW:       why = "restart lewat kode"; break;
      case ESP_RST_POWERON:  why = "nyala biasa"; break;
      default:               why = "lainnya"; break;
    }
    char rb[64];
    snprintf(rb, sizeof(rb), "restart terakhir: %s", why);
    drawCenter(rb, 160, 160, 1, (rr == ESP_RST_POWERON) ? C_GRAY : C_BAD);
    snprintf(rb, sizeof(rb), "memori bebas %u, blok terbesar %u", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
    drawCenter(rb, 160, 176, 1, C_GRAY);
    Serial.println(rb);
    if (rr != ESP_RST_POWERON) delay(4000);
  }
#endif
  delay(1500);
  tft.fillScreen(C_BG);

  if (!eyesCv.getBuffer() || !mouthCv.getBuffer()) {
    drawCenter("Memori tidak cukup", 160, 100, 2, C_BAD);
    char hb[48];
    snprintf(hb, sizeof(hb), "bebas %u, blok terbesar %u", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
    drawCenter(hb, 160, 130, 1, C_GRAY);
    while (true) delay(1000);
  }

  alarmLoad();
  soundBegin();
  sndPlay(SND_BOOT);

  touchSPI.begin(TOUCH_CLK, TOUCH_DO, TOUCH_DIN, TOUCH_CS);
  ts.begin(touchSPI);
#if USE_HEAD_SENSOR
  pinMode(HEAD_PIN, INPUT_PULLDOWN);
#endif
  ts.setRotation(1);

  timeInit();
  if (wifiConfigured()) {
    drawCenter("Mochi menyala...", 160, 96, 2, C_INK);
    drawCenter("Sinkron jam lewat WiFi", 160, 126, 1, C_GRAY);
    netPowerSave(true);
    if (syncNtp()) {
      WiFi.disconnect(true);
      WiFi.mode(WIFI_OFF);
    }
    netPowerSave(false);
  }
  openClock();
  lastTouchAt = millis();
}

void loopClock(const TouchEvt& t) {
  if (t.down && t.strokes >= 3) {
    openFace();
    fingerOnFace = true;
    rubFired = true;
    tapCount = 0;
    petProg = 1.0f;
    setMood(M_HAPPY, 3500);
    return;
  }
  if (t.released) {
    if (t.gesture == G_SWIPE_R) { openAlarm(); return; }
    if (t.gesture == G_SWIPE_L) { openKurs(); return; }
    if (t.gesture == G_TAP && hit(bAlarmChip, t.sx, t.sy)) {
      alarmIgnoreRelease = false;
      sndPlay(SND_CLICK);
      openAlarm();
      return;
    }
  }
  updateClock(false);
}

void alarmSave() {
  Preferences pf;
  pf.begin("mochi", false);
  pf.putUChar("ah", aH);
  pf.putUChar("am", aM);
  pf.putUChar("aon", aOn ? 1 : 0);
  pf.end();
}

void alarmLoad() {
  Preferences pf;
  pf.begin("mochi", true);
  aH = pf.getUChar("ah", 6) % 24;
  aM = pf.getUChar("am", 0) % 60;
  aOn = pf.getUChar("aon", 0) != 0;
  pf.end();
}

const int HR_BX = 40, MN_BX = 168, BOX_Y = 38, BOX_W = 112, BOX_H = 70;
Btn bATest = {250, 120, 62, 32, "Tes", C_BTN2};
bool alarmDirty = false;

void drawAlarmDigits() {
  char h[4], m[4];
  snprintf(h, sizeof(h), "%02d", aH);
  snprintf(m, sizeof(m), "%02d", aM);
  tft.setTextSize(7);
  tft.setTextColor(aOn ? C_INK : C_GRAY, C_EDGE);
  tft.setCursor(54, 48);
  tft.print(h);
  tft.setCursor(180, 48);
  tft.print(m);
}

void drawAlarmStatus() {
  tft.fillRect(0, 120, 246, 32, C_BG);
  drawCenter(aOn ? "Alarm: AKTIF" : "Alarm: MATI", 124, 128, 2, aOn ? C_OK : C_GRAY);
}

void openAlarm() {
  screen = SCR_ALARM;
  tft.fillScreen(C_BG);
  drawCenter("Atur Alarm", 160, 8, 2, C_INK);
  tft.fillRoundRect(HR_BX, BOX_Y, BOX_W, BOX_H, 10, C_EDGE);
  tft.fillRoundRect(MN_BX, BOX_Y, BOX_W, BOX_H, 10, C_EDGE);
  tft.setTextSize(7);
  tft.setTextColor(C_BTN);
  tft.setCursor(138, 48);
  tft.print(":");
  drawCenter("JAM", HR_BX + BOX_W / 2, 112, 1, C_GRAY);
  drawCenter("MENIT", MN_BX + BOX_W / 2, 112, 1, C_GRAY);
  drawAlarmDigits();
  drawAlarmStatus();
  drawBtn(bATest);
  drawCenter("Geser ATAS = nyalakan", 160, 168, 2, C_INK);
  drawCenter("Geser KIRI = matikan", 160, 194, 2, C_INK);
  drawCenter("Ketuk angka untuk mengubah, tahan = cepat", 160, 224, 1, C_GRAY);
  alarmDirty = false;
  lastTouchAt = millis();
}

int alarmArea(int x, int y) {
  if (y < BOX_Y - 6 || y > BOX_Y + BOX_H + 12) return 0;
  if (x >= HR_BX && x < HR_BX + BOX_W) return 1;
  if (x >= MN_BX && x < MN_BX + BOX_W) return 2;
  return 0;
}

void alarmStep(int which) {
  if (which == 1) aH = (aH + 1) % 24;
  else aM = (aM + 1) % 60;
  lastFireKey = -1;
  snoozeAt = 0;
  alarmDirty = true;
  sndPlay(SND_CLICK);
  drawAlarmDigits();
  lastTouchAt = millis();
}

void alarmLeave(bool on) {
  aOn = on;
  lastFireKey = -1;
  snoozeAt = 0;
  alarmSave();
  alarmDirty = false;
  sndPlay(SND_CLICK);
  openClock();
}

void loopAlarm(const TouchEvt& t) {
  static int holdArea = 0;
  static uint32_t holdStart = 0, lastRep = 0;
  static bool holdFired = false;
  uint32_t now = millis();
  if (t.released && alarmIgnoreRelease) { alarmIgnoreRelease = false; return; }
  if (t.pressed) { holdArea = alarmArea(t.x, t.y); holdStart = now; lastRep = now; holdFired = false; }
  if (t.down && holdArea) {
    int mx = t.x - t.sx, my = t.y - t.sy;
    if (mx < 0) mx = -mx;
    if (my < 0) my = -my;
    if (mx < TAP_MAX_EXT && my < TAP_MAX_EXT && now - holdStart > 450 && now - lastRep >= 120) {
      lastRep = now;
      holdFired = true;
      alarmStep(holdArea);
    }
  }
  if (!t.released) return;
  bool fired = holdFired;
  holdFired = false;
  holdArea = 0;
  if (t.gesture == G_SWIPE_U) { alarmLeave(true); return; }
  if (t.gesture == G_SWIPE_L) { alarmLeave(false); return; }
  if (t.gesture == G_TAP && !fired) {
    int area = alarmArea(t.sx, t.sy);
    if (area) alarmStep(area);
    else if (hit(bATest, t.sx, t.sy)) sndPlay(SND_ALARM1);
  }
  if (alarmDirty) { alarmSave(); alarmDirty = false; }
}

void drawRing() {
  time_t tt = time(NULL);
  struct tm tm1;
  localtime_r(&tt, &tm1);
  char hm[8];
  snprintf(hm, sizeof(hm), "%02d:%02d", tm1.tm_hour, tm1.tm_min);
  tft.fillScreen(ringPhase ? C_PINK : C_BG);
  drawCenter("ALARM!", 160, 22, 5, ringPhase ? C_INK : C_BTN);
  drawCenter(hm, 160, 84, 6, C_INK);
  drawCenter("Sentuh layar = berhenti", 160, 156, 2, C_INK);
#if USE_HEAD_SENSOR
  drawCenter("Sentuh kepala = tunda 5 menit", 160, 188, 1, C_INK);
#endif
}

void fireAlarm(uint32_t now) {
  ringing = true;
  ringStart = now;
  ringFlashAt = now;
  ringPhase = 0;
  screen = SCR_RING;
  lastTouchAt = now;
  sndPlay(SND_ALARM);
  drawRing();
}

void alarmCheck(uint32_t now) {
  static uint32_t last = 0;
  if (now - last < 400) return;
  last = now;
  if (ringing) return;
  time_t tt = time(NULL);
  if (tt < 1700000000L) return;
  if (snoozeAt && tt >= snoozeAt) { snoozeAt = 0; fireAlarm(now); return; }
  if (!aOn) return;
  struct tm tm1;
  localtime_r(&tt, &tm1);
  int key = tm1.tm_yday * 1440 + tm1.tm_hour * 60 + tm1.tm_min;
  if (tm1.tm_hour == aH && tm1.tm_min == aM && key != lastFireKey) {
    lastFireKey = key;
    fireAlarm(now);
  }
}

void alarmDismiss() {
  ringing = false;
  sndStop();
  openFace();
  setMood(M_HAPPY, 2500);
}

void alarmSnooze() {
  ringing = false;
  sndStop();
  snoozeAt = time(NULL) + SNOOZE_SEC;
  tft.fillScreen(C_BG);
  drawCenter("Ditunda 5 menit", 160, 108, 2, C_INK);
  delay(1200);
  openClock();
}

void loopRing(uint32_t now, const TouchEvt& t) {
  if (now - ringStart > RING_MAX) {
    ringing = false;
    sndStop();
    openClock();
    return;
  }
  if (t.released) { alarmDismiss(); return; }
  if (now - ringFlashAt >= 500) {
    ringFlashAt = now;
    ringPhase ^= 1;
    drawRing();
  }
}

void pollHead(uint32_t now) {
  headPressed = headReleased = false;
#if USE_HEAD_SENSOR
  static bool raw = false;
  static uint32_t chg = 0;
  bool r = digitalRead(HEAD_PIN) == HIGH;
  if (r != raw) { raw = r; chg = now; }
  if (raw != headDown && now - chg >= 30) {
    headDown = raw;
    if (headDown) { headPressed = true; headSince = now; }
    else headReleased = true;
  }
#endif
}

void handleHead(uint32_t now) {
  if (ringing) {
    if (headPressed) alarmSnooze();
    return;
  }
  if (headPressed) {
    lastTouchAt = now;
    if (screen != SCR_FACE) openFace();
    tapCount = 0;
    rubFired = false;
    poke = 1.0f;
    setMood(M_HAPPY, 2500);
  }
  if (headDown && screen == SCR_FACE) {
    lastTouchAt = now;
    if (mood != M_HAPPY) setMood(M_HAPPY, 2500);
    moodEnd = now + 1800;
  }
  if (headReleased && screen == SCR_FACE && mood == M_HAPPY)
    moodEnd = now + ((now - headSince > 3000) ? 4500 : 1800);
}

void loop() {
  uint32_t now = millis();
  TouchEvt t = pollTouch(now);
  if (t.down) lastTouchAt = now;
  soundPump(now);
  pollHead(now);
  handleHead(now);
  alarmCheck(now);
  switch (screen) {
    case SCR_CLOCK: loopClock(t);      break;
    case SCR_FACE:  loopFace(now, t);  break;
    case SCR_KURS:  loopKurs(t);       break;
    case SCR_ALARM: loopAlarm(t);      break;
    case SCR_RING:  loopRing(now, t);  break;
  }
  now = millis();
  if ((screen == SCR_KURS || screen == SCR_ALARM) && now - lastTouchAt > SCREEN_TIMEOUT) openClock();
  delay(1);
}
