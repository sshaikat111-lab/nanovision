/*
  NANO ARCADE  -  Arduino Nano + 1.3" OLED (128x64)
  Menu + 5 games + live PC camera feed.
  Controlled from the PC with pc_controller.py (keyboard + webcam over USB).

  Wiring:  GND->GND   VCC->3V3   SDA->A2   SCL->A3
  Library: U8g2 (by olikraus)
*/

#include <U8g2lib.h>

// ================= SETTINGS =================
#define OLED_SH1106   1        // 1 = SH1106 (most 1.3" modules)   0 = SSD1306
#define USE_HW_I2C    0        // 0 = software I2C on A2(SDA)/A3(SCL) (your wiring)
                               // 1 = hardware I2C on A4(SDA)/A5(SCL) -> camera ~3x smoother
#define BAUD_RATE     250000UL // must match pc_controller.py
// ============================================

#if OLED_SH1106
  #if USE_HW_I2C
    U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);
  #else
    U8G2_SH1106_128X64_NONAME_F_SW_I2C u8g2(U8G2_R0, /*clock=*/ A3, /*data=*/ A2, U8X8_PIN_NONE);
  #endif
#else
  #if USE_HW_I2C
    U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);
  #else
    U8G2_SSD1306_128X64_NONAME_F_SW_I2C u8g2(U8G2_R0, /*clock=*/ A3, /*data=*/ A2, U8X8_PIN_NONE);
  #endif
#endif

// ---------------- screens ----------------
enum : uint8_t { S_MENU, S_SNAKE, S_PONG, S_BREAKOUT, S_FLAPPY, S_DINO, S_ANIM, S_CAMERA };
const uint8_t MENU_COUNT = 7;

uint8_t  screen = S_MENU;
uint8_t  sel = 0;
bool     menuDirty = true;

// ---------------- common game state ----------------
bool          over = false, overShown = false, won = false;
uint16_t      score = 0;
unsigned long overAt = 0, lastTick = 0, lastR = 0;

// ---------------- key queue (from PC) ----------------
char    kq[4];
uint8_t kh = 0, kt = 0;

void pushKey(char c) { uint8_t n = (kh + 1) & 3; if (n != kt) { kq[kh] = c; kh = n; } }
char takeKey() { if (kt == kh) return 0; char c = kq[kt]; kt = (kt + 1) & 3; return c; }

bool tick(uint16_t ms) {
  if (millis() - lastTick < ms) return false;
  lastTick = millis();
  return true;
}

void setOver(bool win) { over = true; won = win; overAt = millis(); }
bool canRestart() { return over && (millis() - overAt > 500); }

// draw a box that may hang off the left/top edge (U8g2 coords are unsigned)
void boxClip(int16_t x, int16_t y, int16_t w, int16_t h) {
  if (x < 0) { w += x; x = 0; }
  if (y < 0) { h += y; y = 0; }
  if (x + w > 128) w = 128 - x;
  if (y + h > 64)  h = 64 - y;
  if (w > 0 && h > 0) u8g2.drawBox(x, y, w, h);
}

void drawOver() {
  u8g2.setDrawColor(0); u8g2.drawBox(22, 14, 84, 36);
  u8g2.setDrawColor(1); u8g2.drawFrame(22, 14, 84, 36);
  u8g2.setCursor(won ? 40 : 37, 28);
  if (won) u8g2.print(F("YOU WIN!")); else u8g2.print(F("GAME OVER"));
  u8g2.setCursor(34, 42);
  u8g2.print(F("Score ")); u8g2.print(score);
}

// =====================================================
//  SNAKE
// =====================================================
union {
  struct { uint8_t x[48], y[48]; uint8_t len, dir, ndir, fx, fy; } sn;
  struct { int16_t py, ay, bx, by; int8_t vx, vy; uint8_t ps, as; } pg;
  struct { uint8_t br[4]; int16_t px, bx, by; int8_t vx, vy; } bo;
  struct { int16_t y; int8_t vy; int16_t px[2]; uint8_t gy[2]; bool passed[2]; } fl;
  struct { int8_t dy, dv; int16_t ox[2]; uint8_t oh[2], ow[2]; uint8_t anim, spd; } di;
  struct { int16_t bx, by; int8_t vx, vy; int8_t ex, ey, tx, ty; unsigned long nextLook; } an;
  struct { int8_t sx[16], sy[16]; uint8_t sz[16]; } st;
} g;

void snakeFood() {
  bool ok;
  do {
    ok = true;
    g.sn.fx = random(32);
    g.sn.fy = random(14);
    for (uint8_t i = 0; i < g.sn.len; i++)
      if (g.sn.x[i] == g.sn.fx && g.sn.y[i] == g.sn.fy) ok = false;
  } while (!ok);
}

void snakeInit() {
  g.sn.len = 3; g.sn.dir = g.sn.ndir = 1;
  for (uint8_t i = 0; i < 3; i++) { g.sn.x[i] = 10 - i; g.sn.y[i] = 7; }
  snakeFood();
  score = 0; over = false; overShown = false;
}

void snakeKey(char k) {
  if (over) { if (k == 'O' && canRestart()) snakeInit(); return; }
  uint8_t d = (k == 'U') ? 0 : (k == 'R') ? 1 : (k == 'D') ? 2 : (k == 'L') ? 3 : 9;
  if (d == 9) return;
  if (((d + 2) & 3) != g.sn.dir) g.sn.ndir = d;
}

void snakeStep() {
  if (over) { if (!overShown) { drawOver(); u8g2.sendBuffer(); overShown = true; } return; }
  int ms = 140 - g.sn.len * 2; if (ms < 60) ms = 60;
  if (!tick(ms)) return;

  uint8_t d = g.sn.ndir; g.sn.dir = d;
  int8_t nx = g.sn.x[0] + (d == 1) - (d == 3);
  int8_t ny = g.sn.y[0] + (d == 2) - (d == 0);
  if (nx < 0) nx = 31; if (nx > 31) nx = 0;      // walls wrap around
  if (ny < 0) ny = 13; if (ny > 13) ny = 0;

  bool eat = (nx == g.sn.fx && ny == g.sn.fy);
  uint8_t chk = eat ? g.sn.len : g.sn.len - 1;
  for (uint8_t i = 0; i < chk; i++)
    if (g.sn.x[i] == nx && g.sn.y[i] == ny) { setOver(false); return; }

  if (eat && g.sn.len < 48) g.sn.len++;
  for (uint8_t i = g.sn.len - 1; i > 0; i--) { g.sn.x[i] = g.sn.x[i - 1]; g.sn.y[i] = g.sn.y[i - 1]; }
  g.sn.x[0] = nx; g.sn.y[0] = ny;
  if (eat) { score++; snakeFood(); }

  u8g2.clearBuffer();
  u8g2.setCursor(0, 7); u8g2.print(F("Score ")); u8g2.print(score);
  for (uint8_t i = 0; i < g.sn.len; i++) {
    if (i == 0) u8g2.drawBox(g.sn.x[i] * 4, 8 + g.sn.y[i] * 4, 4, 4);
    else        u8g2.drawBox(g.sn.x[i] * 4, 8 + g.sn.y[i] * 4, 3, 3);
  }
  u8g2.drawFrame(g.sn.fx * 4, 8 + g.sn.fy * 4, 4, 4);
  u8g2.sendBuffer();
}

// =====================================================
//  PONG  (you = left paddle, CPU = right)
// =====================================================
const int8_t PH = 14;

void pongServe(int8_t dir) {
  g.pg.bx = 62; g.pg.by = 34;
  g.pg.vx = 2 * dir;
  g.pg.vy = random(-2, 3); if (g.pg.vy == 0) g.pg.vy = 1;
}

void pongInit() {
  g.pg.py = g.pg.ay = 28; g.pg.ps = g.pg.as = 0;
  pongServe(1);
  score = 0; over = false; overShown = false;
}

void pongKey(char k) {
  if (over) { if (k == 'O' && canRestart()) pongInit(); return; }
  if (k == 'U') g.pg.py -= 6;
  if (k == 'D') g.pg.py += 6;
  if (g.pg.py < 10) g.pg.py = 10;
  if (g.pg.py > 63 - PH) g.pg.py = 63 - PH;
}

void pongStep() {
  if (over) { if (!overShown) { drawOver(); u8g2.sendBuffer(); overShown = true; } return; }
  if (!tick(25)) return;

  g.pg.bx += g.pg.vx; g.pg.by += g.pg.vy;
  if (g.pg.by <= 10) { g.pg.by = 10; g.pg.vy = -g.pg.vy; }
  if (g.pg.by >= 60) { g.pg.by = 60; g.pg.vy = -g.pg.vy; }

  // player paddle (x 4..6)
  if (g.pg.vx < 0 && g.pg.bx <= 7 && g.pg.bx >= 2 && g.pg.by + 2 >= g.pg.py && g.pg.by <= g.pg.py + PH) {
    g.pg.vx = 2;
    g.pg.vy = (g.pg.by + 1 - (g.pg.py + PH / 2)) / 3;
    if (g.pg.vy > 3) g.pg.vy = 3; if (g.pg.vy < -3) g.pg.vy = -3;
    if (g.pg.vy == 0) g.pg.vy = (random(2) ? 1 : -1);
  }
  // CPU paddle (x 121..123)
  if (g.pg.vx > 0 && g.pg.bx + 3 >= 121 && g.pg.bx <= 124 && g.pg.by + 2 >= g.pg.ay && g.pg.by <= g.pg.ay + PH) {
    g.pg.vx = -2;
    g.pg.vy = (g.pg.by + 1 - (g.pg.ay + PH / 2)) / 3;
    if (g.pg.vy > 3) g.pg.vy = 3; if (g.pg.vy < -3) g.pg.vy = -3;
    if (g.pg.vy == 0) g.pg.vy = (random(2) ? 1 : -1);
  }
  // CPU movement (slow enough to beat)
  if (g.pg.vx > 0) {
    int16_t target = g.pg.by + 1 - PH / 2;
    if (g.pg.ay < target - 1) g.pg.ay++;
    else if (g.pg.ay > target + 1) g.pg.ay--;
    if (g.pg.ay < 10) g.pg.ay = 10;
    if (g.pg.ay > 63 - PH) g.pg.ay = 63 - PH;
  }
  // scoring
  if (g.pg.bx < 0)   { g.pg.as++; pongServe(1); }
  if (g.pg.bx > 127) { g.pg.ps++; pongServe(-1); }
  score = g.pg.ps;
  if (g.pg.ps >= 7) setOver(true);
  if (g.pg.as >= 7) setOver(false);

  u8g2.clearBuffer();
  u8g2.setCursor(44, 8); u8g2.print(g.pg.ps);
  u8g2.setCursor(78, 8); u8g2.print(g.pg.as);
  for (uint8_t y = 10; y < 64; y += 6) u8g2.drawVLine(64, y, 3);
  u8g2.drawBox(4, g.pg.py, 3, PH);
  u8g2.drawBox(121, g.pg.ay, 3, PH);
  boxClip(g.pg.bx, g.pg.by, 3, 3);
  u8g2.sendBuffer();
}

// =====================================================
//  BREAKOUT
// =====================================================
void breakoutInit() {
  for (uint8_t r = 0; r < 4; r++) g.bo.br[r] = 0xFF;
  g.bo.px = 54; g.bo.bx = 62; g.bo.by = 45;
  g.bo.vx = random(2) ? 1 : -1; g.bo.vy = -2;
  score = 0; over = false; overShown = false;
}

void breakoutKey(char k) {
  if (over) { if (k == 'O' && canRestart()) breakoutInit(); return; }
  if (k == 'L') g.bo.px -= 8;
  if (k == 'R') g.bo.px += 8;
  if (g.bo.px < 0) g.bo.px = 0;
  if (g.bo.px > 108) g.bo.px = 108;
}

void breakoutStep() {
  if (over) { if (!overShown) { drawOver(); u8g2.sendBuffer(); overShown = true; } return; }
  if (!tick(25)) return;

  g.bo.bx += g.bo.vx; g.bo.by += g.bo.vy;
  if (g.bo.bx <= 0)   { g.bo.bx = 0;   g.bo.vx = -g.bo.vx; }
  if (g.bo.bx >= 125) { g.bo.bx = 125; g.bo.vx = -g.bo.vx; }
  if (g.bo.by <= 10)  { g.bo.by = 10;  g.bo.vy = -g.bo.vy; }

  // paddle (y 61)
  if (g.bo.vy > 0 && g.bo.by + 3 >= 61 && g.bo.by + 3 <= 64 &&
      g.bo.bx + 3 >= g.bo.px && g.bo.bx <= g.bo.px + 20) {
    g.bo.vy = -2;
    g.bo.vx = (g.bo.bx + 1 - (g.bo.px + 10)) / 4;
    if (g.bo.vx > 2) g.bo.vx = 2; if (g.bo.vx < -2) g.bo.vx = -2;
    if (g.bo.vx == 0) g.bo.vx = random(2) ? 1 : -1;
  }
  if (g.bo.by > 63) { setOver(false); }

  // bricks: 8 cols x 4 rows, each 16x6, starting at y=12
  int16_t cx = g.bo.bx + 1, cy = g.bo.by + 1;
  if (cy >= 12 && cy < 36) {
    uint8_t r = (cy - 12) / 6, c = cx / 16;
    if (r < 4 && c < 8 && (g.bo.br[r] & (1 << c))) {
      g.bo.br[r] &= ~(1 << c);
      g.bo.vy = -g.bo.vy;
      score++;
      if (!(g.bo.br[0] | g.bo.br[1] | g.bo.br[2] | g.bo.br[3])) setOver(true);
    }
  }

  u8g2.clearBuffer();
  u8g2.setCursor(0, 8); u8g2.print(F("Score ")); u8g2.print(score);
  for (uint8_t r = 0; r < 4; r++)
    for (uint8_t c = 0; c < 8; c++)
      if (g.bo.br[r] & (1 << c)) u8g2.drawBox(c * 16, 12 + r * 6, 15, 5);
  u8g2.drawBox(g.bo.px, 61, 20, 2);
  u8g2.drawBox(g.bo.bx, g.bo.by, 3, 3);
  u8g2.sendBuffer();
}

// =====================================================
//  FLAPPY
// =====================================================
void flappyPipe(uint8_t i) { g.fl.gy[i] = random(12, 36); g.fl.passed[i] = false; }

void flappyInit() {
  g.fl.y = 28 * 8; g.fl.vy = 0;
  g.fl.px[0] = 128; g.fl.px[1] = 198;
  flappyPipe(0); flappyPipe(1);
  score = 0; over = false; overShown = false;
}

void flappyKey(char k) {
  if (over) { if (k == 'O' && canRestart()) flappyInit(); return; }
  if (k == 'U' || k == 'O') g.fl.vy = -22;
}

void flappyStep() {
  if (over) { if (!overShown) { drawOver(); u8g2.sendBuffer(); overShown = true; } return; }
  if (!tick(30)) return;

  g.fl.vy += 3; if (g.fl.vy > 28) g.fl.vy = 28;
  g.fl.y += g.fl.vy;
  int16_t by = g.fl.y >> 3;
  if (by < 0 || by > 57) { setOver(false); return; }

  for (uint8_t i = 0; i < 2; i++) {
    g.fl.px[i] -= 2;
    if (g.fl.px[i] < -12) { g.fl.px[i] = g.fl.px[1 - i] + 70; flappyPipe(i); }
    if (29 >= g.fl.px[i] && 24 <= g.fl.px[i] + 11) {
      if (by < g.fl.gy[i] || by + 5 > g.fl.gy[i] + 26) { setOver(false); return; }
    }
    if (!g.fl.passed[i] && g.fl.px[i] + 11 < 24) { g.fl.passed[i] = true; score++; }
  }

  u8g2.clearBuffer();
  for (uint8_t i = 0; i < 2; i++) {
    boxClip(g.fl.px[i], 0, 12, g.fl.gy[i]);
    boxClip(g.fl.px[i], g.fl.gy[i] + 26, 12, 64 - (g.fl.gy[i] + 26));
  }
  u8g2.drawBox(24, by, 6, 5);
  u8g2.setDrawColor(0); u8g2.drawPixel(28, by + 1); u8g2.setDrawColor(1);
  u8g2.setCursor(0, 8); u8g2.print(score);
  u8g2.sendBuffer();
}

// =====================================================
//  DINO RUNNER
// =====================================================
void dinoObstacle(uint8_t i) {
  int16_t base = g.di.ox[1 - i]; if (base < 128) base = 128;
  g.di.ox[i] = base + random(40 + g.di.spd * 8, 90 + g.di.spd * 8);
  g.di.ow[i] = random(4, 8);
  g.di.oh[i] = random(8, 15);
}

void dinoInit() {
  g.di.dy = 0; g.di.dv = 0; g.di.anim = 0; g.di.spd = 3;
  g.di.ox[0] = 128; g.di.ox[1] = 128;
  g.di.ow[0] = 6; g.di.oh[0] = 10;
  dinoObstacle(1);
  score = 0; over = false; overShown = false;
}

void dinoKey(char k) {
  if (over) { if (k == 'O' && canRestart()) dinoInit(); return; }
  if ((k == 'U' || k == 'O') && g.di.dy == 0) g.di.dv = 7;
}

void dinoStep() {
  if (over) { if (!overShown) { drawOver(); u8g2.sendBuffer(); overShown = true; } return; }
  if (!tick(30)) return;

  // jump physics
  if (g.di.dv != 0 || g.di.dy > 0) {
    g.di.dy += g.di.dv; g.di.dv -= 1;
    if (g.di.dy <= 0) { g.di.dy = 0; g.di.dv = 0; }
  }
  g.di.anim++;
  if ((g.di.anim & 3) == 0) score++;
  g.di.spd = 3 + score / 50; if (g.di.spd > 6) g.di.spd = 6;

  for (uint8_t i = 0; i < 2; i++) {
    g.di.ox[i] -= g.di.spd;
    if (g.di.ox[i] < -8) dinoObstacle(i);
    // hit test: dino x 13..18, bottom at 57-dy ; cactus top at 58-oh
    if (18 >= g.di.ox[i] && 13 <= g.di.ox[i] + g.di.ow[i] - 1 && (57 - g.di.dy) >= (58 - g.di.oh[i])) {
      setOver(false); return;
    }
  }

  u8g2.clearBuffer();
  u8g2.setCursor(0, 8); u8g2.print(score);
  u8g2.drawHLine(0, 58, 128);
  int16_t top = 48 - g.di.dy;
  u8g2.drawBox(12, top, 8, 7);
  u8g2.setDrawColor(0); u8g2.drawPixel(17, top + 1); u8g2.setDrawColor(1);
  bool l = (g.di.dy == 0) && ((g.di.anim >> 2) & 1);
  u8g2.drawBox(12, top + 7, 2, l ? 2 : 3);
  u8g2.drawBox(17, top + 7, 2, (g.di.dy == 0 && !l) ? 2 : 3);
  for (uint8_t i = 0; i < 2; i++)
    boxClip(g.di.ox[i], 58 - g.di.oh[i], g.di.ow[i], g.di.oh[i]);
  u8g2.sendBuffer();
}

// =====================================================
//  ANIMATIONS  (L / R = change scene, changes by itself every 8 s)
// =====================================================
const uint8_t ANIM_COUNT = 5;
uint8_t animScene = 0;
unsigned long sceneAt = 0;

void starSpawn(uint8_t i, bool anyDepth) {
  g.st.sx[i] = random(-64, 64);
  g.st.sy[i] = random(-32, 32);
  g.st.sz[i] = anyDepth ? random(3, 33) : 32;
}

void animEnter() {
  if (animScene == 0) { g.an.bx = 20; g.an.by = 20; g.an.vx = 3; g.an.vy = 2; }
  if (animScene == 3) { g.an.ex = g.an.ey = g.an.tx = g.an.ty = 0; g.an.nextLook = 0; }
  if (animScene == 4) { for (uint8_t i = 0; i < 16; i++) starSpawn(i, true); }
}

void animNext(int8_t d) {
  animScene = (animScene + ANIM_COUNT + d) % ANIM_COUNT;
  sceneAt = millis();
  animEnter();
}

void animBounce() {
  g.an.bx += g.an.vx; g.an.by += g.an.vy;
  if (g.an.bx < 6 || g.an.bx > 121) g.an.vx = -g.an.vx;
  if (g.an.by < 6 || g.an.by > 57)  g.an.vy = -g.an.vy;
  u8g2.drawFrame(0, 0, 128, 64);
  u8g2.drawDisc(g.an.bx, g.an.by, 5);
  for (uint8_t i = 1; i <= 2; i++) {
    int16_t tx = g.an.bx - g.an.vx * 3 * i, ty = g.an.by - g.an.vy * 3 * i;
    if (tx > 3 && tx < 124 && ty > 3 && ty < 60) u8g2.drawCircle(tx, ty, 3 - i);
  }
}

void animWave() {
  float t = millis() / 120.0f;
  float amp = 18.0f * sin(t * 0.3f + 1.0f);
  int16_t prev = 32;
  for (uint8_t x = 0; x < 128; x++) {
    int16_t y = 34 + (int16_t)(amp * sin((x + t * 6.0f) * 0.07f));
    if (x > 0) u8g2.drawLine(x - 1, prev, x, y);
    prev = y;
  }
  u8g2.setCursor(22, 9); u8g2.print(F("Hello, Shaikot!"));
}

void animOrbit() {
  float t = millis() / 400.0f;
  u8g2.drawDisc(64, 32, 4);
  for (uint8_t i = 0; i < 3; i++) {
    uint8_t r = 14 + i * 7;
    float a = t * (1.0f - i * 0.25f) + i * 2.094f;
    u8g2.drawCircle(64, 32, r);
    u8g2.drawDisc(64 + (int16_t)(cos(a) * r), 32 + (int16_t)(sin(a) * r), 3);
  }
}

void animEyes() {
  unsigned long t = millis();
  if (t > g.an.nextLook) {
    g.an.tx = random(-8, 9); g.an.ty = random(-5, 6);
    g.an.nextLook = t + random(800, 2200);
  }
  if (g.an.ex < g.an.tx) g.an.ex++; else if (g.an.ex > g.an.tx) g.an.ex--;
  if (g.an.ey < g.an.ty) g.an.ey++; else if (g.an.ey > g.an.ty) g.an.ey--;
  unsigned long ph = t % 3400;
  uint8_t h = 36;
  if (ph < 100) h = 4; else if (ph < 170) h = 18;
  for (uint8_t e = 0; e < 2; e++) {
    int16_t cx = e ? 92 : 36, cy = 30;
    u8g2.drawRBox(cx - 17, cy - h / 2, 34, h, 8);
    if (h >= 18) {
      u8g2.setDrawColor(0);
      u8g2.drawRBox(cx - 6 + g.an.ex, cy - 7 + g.an.ey, 12, 14, 4);
      u8g2.setDrawColor(1);
    }
  }
}

void animStars() {
  for (uint8_t i = 0; i < 16; i++) {
    int16_t px = 64 + (g.st.sx[i] * 16) / g.st.sz[i];
    int16_t py = 32 + (g.st.sy[i] * 16) / g.st.sz[i];
    if (g.st.sz[i] < 3 || px < 0 || px > 126 || py < 0 || py > 62) { starSpawn(i, false); continue; }
    if (g.st.sz[i] < 10) u8g2.drawBox(px, py, 2, 2); else u8g2.drawPixel(px, py);
    g.st.sz[i]--;
  }
}

void animKey(char k) {
  if (k == 'L') animNext(-1);
  if (k == 'R') animNext(1);
}

void animStep() {
  if (!tick(30)) return;
  if (millis() - sceneAt > 8000) animNext(1);
  u8g2.clearBuffer();
  switch (animScene) {
    case 0: animBounce(); break;
    case 1: animWave();   break;
    case 2: animOrbit();  break;
    case 3: animEyes();   break;
    case 4: animStars();  break;
  }
  for (uint8_t i = 0; i < ANIM_COUNT; i++) {
    if (i == animScene) u8g2.drawBox(49 + i * 6, 61, 3, 3);
    else                u8g2.drawPixel(50 + i * 6, 62);
  }
  u8g2.sendBuffer();
}

// =====================================================
//  CAMERA  (frames come from the PC)
// =====================================================
void cameraEnter() {
  u8g2.clearBuffer();
  u8g2.setCursor(28, 14); u8g2.print(F("CAMERA MODE"));
  u8g2.setCursor(6, 32);  u8g2.print(F("Run on your PC:"));
  u8g2.setCursor(6, 46);  u8g2.print(F("pc_controller.py"));
  u8g2.setCursor(6, 60);  u8g2.print(F("B = back to menu"));
  u8g2.sendBuffer();
  Serial.write('R');
  lastR = millis();
}

void cameraStep() {
  if (millis() - lastR > 1000) { Serial.write('R'); lastR = millis(); }  // "I'm ready"
}

void receiveFrame() {
  uint8_t *buf = u8g2.getBufferPtr();
  uint16_t n = 0;
  unsigned long t = millis();
  while (n < 1024) {
    if (Serial.available()) { buf[n++] = Serial.read(); t = millis(); }
    else if (millis() - t > 200) break;            // give up on a broken frame
  }
  if (n == 1024) u8g2.sendBuffer();
  Serial.write('R');
  lastR = millis();
}

// =====================================================
//  MENU
// =====================================================
void printItem(uint8_t i) {
  switch (i) {
    case 0: u8g2.print(F("Snake"));        break;
    case 1: u8g2.print(F("Pong vs CPU"));  break;
    case 2: u8g2.print(F("Breakout"));     break;
    case 3: u8g2.print(F("Flappy Bird"));  break;
    case 4: u8g2.print(F("Dino Runner"));  break;
    case 5: u8g2.print(F("Animations"));   break;
    case 6: u8g2.print(F("Live Camera"));  break;
  }
}

void drawMenu() {
  u8g2.clearBuffer();
  u8g2.setDrawColor(1); u8g2.drawBox(0, 0, 128, 11);
  u8g2.setDrawColor(0); u8g2.setCursor(26, 9); u8g2.print(F("NANO ARCADE"));
  u8g2.setDrawColor(1);
  uint8_t top = (sel > 4) ? sel - 4 : 0;
  for (uint8_t i = 0; i < 5; i++) {
    uint8_t item = top + i;
    uint8_t y = 22 + i * 10;
    if (item == sel) { u8g2.drawBox(0, y - 8, 128, 11); u8g2.setDrawColor(0); }
    u8g2.setCursor(8, y); printItem(item);
    u8g2.setDrawColor(1);
  }
  u8g2.sendBuffer();
}

void startScreen(uint8_t s) {
  screen = s;
  switch (s) {
    case S_SNAKE:    snakeInit();    break;
    case S_PONG:     pongInit();     break;
    case S_BREAKOUT: breakoutInit(); break;
    case S_FLAPPY:   flappyInit();   break;
    case S_DINO:     dinoInit();     break;
    case S_ANIM:     animScene = 0; sceneAt = millis(); animEnter(); break;
    case S_CAMERA:   cameraEnter();  break;
  }
  if (s != S_CAMERA) { u8g2.clearBuffer(); u8g2.sendBuffer(); }
  lastTick = 0;
}

void goMenu() { screen = S_MENU; menuDirty = true; }

void menuKey(char k) {
  if (k == 'U') { sel = (sel + MENU_COUNT - 1) % MENU_COUNT; menuDirty = true; }
  if (k == 'D') { sel = (sel + 1) % MENU_COUNT;              menuDirty = true; }
  if (k == 'O') startScreen(sel + 1);
}

// =====================================================
//  MAIN
// =====================================================
void pollSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == 'F' && screen == S_CAMERA) receiveFrame();
    else if (c == 'U' || c == 'D' || c == 'L' || c == 'R' || c == 'O' || c == 'B') pushKey(c);
  }
}

void dispatchKey(char k) {
  if (screen == S_MENU) { menuKey(k); return; }
  if (k == 'B') { goMenu(); return; }
  switch (screen) {
    case S_SNAKE:    snakeKey(k);    break;
    case S_PONG:     pongKey(k);     break;
    case S_BREAKOUT: breakoutKey(k); break;
    case S_FLAPPY:   flappyKey(k);   break;
    case S_DINO:     dinoKey(k);     break;
    case S_ANIM:     animKey(k);     break;
  }
}

void setup() {
  Serial.begin(BAUD_RATE);
#if USE_HW_I2C
  u8g2.setBusClock(400000);
#endif
  u8g2.begin();
  u8g2.setFont(u8g2_font_6x10_tr);
  randomSeed(analogRead(A0));
}

void loop() {
  pollSerial();
  char k;
  while ((k = takeKey())) dispatchKey(k);

  switch (screen) {
    case S_MENU:     if (menuDirty) { drawMenu(); menuDirty = false; } break;
    case S_SNAKE:    snakeStep();    break;
    case S_PONG:     pongStep();     break;
    case S_BREAKOUT: breakoutStep(); break;
    case S_FLAPPY:   flappyStep();   break;
    case S_DINO:     dinoStep();     break;
    case S_ANIM:     animStep();     break;
    case S_CAMERA:   cameraStep();   break;
  }
}
