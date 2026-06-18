#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <math.h>
#include "extapp_api.h"
#include "parser.h"

// Plot2D - curve di livello di f(x,y) per Upsilon (N0110)
//
// Comandi (vista):
//   frecce = pan, + / - = zoom
//   EXE    = scrivi/modifica la funzione
//   OK     = mostra/nascondi heatmap
//   Back/Home = esci
//
// Editor funzione:
//   tasti sin/cos/tan/ln/log/sqrt/x^y/x^2/pi/x = inseriscono il token
//   alpha + lettere per y e nomi (es. abs)
//   canc = cancella, EXE/OK = conferma, Back = annulla

#define W LCD_WIDTH    // 320
#define H LCD_HEIGHT   // 240
#define STEP 2         // lato blocco heatmap in pixel
#define CS 4           // lato cella griglia isolinee in pixel
#define NX (W/CS + 1)  // punti griglia in orizzontale (81)
#define NLEV 20        // numero di curve di livello

static char formula[96] = "sin(x)*cos(y)";
static int  root = -1;
static bool show_heatmap = true;
// range fisso per i livelli delle isolinee: calcolato una volta per formula,
// non viene aggiornato col pan così le curve restano stabili.
// Sentinel = 1e30 > -1e30 → trigger ricalcolo al prossimo render.
static float g_fmin = 1e30f, g_fmax = -1e30f;

// ---------- colori ----------
static uint16_t rgb(int r, int g, int b) {
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
static uint16_t colormap(float t) {
  if (t < 0.0f) t = 0.0f;
  if (t > 1.0f) t = 1.0f;
  if (t < 0.25f) { float u = t / 0.25f;           return rgb(0, (int)(255*u), 255); }
  if (t < 0.5f)  { float u = (t - 0.25f) / 0.25f; return rgb(0, 255, (int)(255*(1-u))); }
  if (t < 0.75f) { float u = (t - 0.5f) / 0.25f;  return rgb((int)(255*u), 255, 0); }
  { float u = (t - 0.75f) / 0.25f;                return rgb(255, (int)(255*(1-u)), 0); }
}

// ---------- formattazione numeri (no stdio) ----------
static char *putf(char *b, float v) {
  if (isnan(v)) { *b++='n'; *b++='a'; *b++='n'; *b=0; return b; }
  if (v < 0) { *b++ = '-'; v = -v; }
  if (v > 1e6f) v = 1e6f;
  long s = (long)(v * 100.0f + 0.5f);
  long ip = s / 100, fp = s % 100;
  char tmp[12]; int t = 0;
  if (ip == 0) tmp[t++] = '0';
  while (ip > 0) { tmp[t++] = (char)('0' + ip % 10); ip /= 10; }
  while (t > 0) *b++ = tmp[--t];
  *b++ = '.';
  *b++ = (char)('0' + fp / 10);
  *b++ = (char)('0' + fp % 10);
  *b = 0;
  return b;
}
static char *puts_(char *b, const char *s) { while (*s) *b++ = *s++; *b = 0; return b; }

// ---------- linea (Bresenham) ----------
static void drawLine(int x0, int y0, int x1, int y1, uint16_t col) {
  int dx = x1 - x0, dy = y1 - y0;
  int sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1;
  dx = dx < 0 ? -dx : dx;
  dy = dy < 0 ? -dy : dy;
  int err = (dx > dy ? dx : -dy) / 2, e2;
  for (;;) {
    if (x0 >= 0 && x0 < W && y0 >= 0 && y0 < H)
      extapp_pushRectUniform((int16_t)x0, (int16_t)y0, 1, 1, col);
    if (x0 == x1 && y0 == y1) break;
    e2 = err;
    if (e2 > -dx) { err -= dy; x0 += sx; }
    if (e2 <  dy) { err += dx; y0 += sy; }
  }
}

// ---------- marching squares su una cella ----------
// edges: 0=Top 1=Right 2=Bottom 3=Left ; corners a=TL b=TR c=BR d=BL
static const signed char seg[16][5] = {
  {-1,-1,-1,-1,-1},      // 0
  { 3, 2,-1,-1,-1},      // 1
  { 2, 1,-1,-1,-1},      // 2
  { 3, 1,-1,-1,-1},      // 3
  { 0, 1,-1,-1,-1},      // 4
  { 0, 3, 2, 1,-1},      // 5 (saddle)
  { 0, 2,-1,-1,-1},      // 6
  { 0, 3,-1,-1,-1},      // 7
  { 0, 3,-1,-1,-1},      // 8
  { 0, 2,-1,-1,-1},      // 9
  { 0, 1, 3, 2,-1},      // 10 (saddle)
  { 0, 1,-1,-1,-1},      // 11
  { 3, 1,-1,-1,-1},      // 12
  { 2, 1,-1,-1,-1},      // 13
  { 3, 2,-1,-1,-1},      // 14
  {-1,-1,-1,-1,-1},      // 15
};

static float clampt(float num, float den) {
  if (den > -1e-12f && den < 1e-12f) return 0.5f;
  float t = num / den;
  if (t < 0) t = 0; if (t > 1) t = 1;
  return t;
}

static void edgePoint(int e, float a, float b, float c, float d, float L,
                      int x0, int y0, int x1, int y1, int *px, int *py) {
  switch (e) {
    case 0: *px = x0 + (int)((x1-x0)*clampt(L-a, b-a)); *py = y0; break;       // Top a-b
    case 1: *px = x1; *py = y0 + (int)((y1-y0)*clampt(L-b, c-b)); break;       // Right b-c
    case 2: *px = x0 + (int)((x1-x0)*clampt(L-d, c-d)); *py = y1; break;       // Bottom d-c
    case 3: *px = x0; *py = y0 + (int)((y1-y0)*clampt(L-a, d-a)); break;       // Left a-d
  }
}

static void msCell(float a, float b, float c, float d,
                   int x0, int y0, int x1, int y1, float L, uint16_t col) {
  if (!(isfinite(a) && isfinite(b) && isfinite(c) && isfinite(d))) return;
  int idx = 0;
  if (a >= L) idx |= 8;
  if (b >= L) idx |= 4;
  if (c >= L) idx |= 2;
  if (d >= L) idx |= 1;
  const signed char *s = seg[idx];
  for (int k = 0; s[k] >= 0; k += 2) {
    int xa, ya, xb, yb;
    edgePoint(s[k],   a, b, c, d, L, x0, y0, x1, y1, &xa, &ya);
    edgePoint(s[k+1], a, b, c, d, L, x0, y0, x1, y1, &xb, &yb);
    drawLine(xa, ya, xb, yb, col);
  }
}

// ---------- gradiente numerico per punti stazionari ----------
static float g_h_x, g_h_y;   // step = mezza cella, aggiornato in render()

static float eval_gx(float x, float y) {
  return expr_eval(root, x + g_h_x, y) - expr_eval(root, x - g_h_x, y);
}
static float eval_gy(float x, float y) {
  return expr_eval(root, x, y + g_h_y) - expr_eval(root, x, y - g_h_y);
}

// buffer statici condivisi da tutte le passate MS (run sequenziali)
static float ms_row0[NX], ms_row1[NX];

// marching squares single-level (L=0) su funzione arbitraria
static void msCurve(float xmin, float ymax, float dxg, float dyg,
                    float (*fn)(float, float), uint16_t col) {
  float *prev = ms_row0, *cur = ms_row1;
  for (int i = 0; i < NX; i++) prev[i] = fn(xmin + i * dxg, ymax);
  for (int j = 1; j <= H/CS; j++) {
    float wy = ymax - j * dyg;
    for (int i = 0; i < NX; i++) cur[i] = fn(xmin + i * dxg, wy);
    int y0 = (j-1)*CS, y1 = j*CS;
    for (int i = 0; i < W/CS; i++)
      msCell(prev[i], prev[i+1], cur[i+1], cur[i], i*CS, y0, (i+1)*CS, y1, 0.0f, col);
    float *tmp = prev; prev = cur; cur = tmp;
  }
}

// ---------- render ----------
static void render(float xmin, float xmax, float ymin, float ymax) {
  float dxg = (xmax - xmin) / (W / CS);
  float dyg = (ymax - ymin) / (H / CS);

  // 1) calibrazione range: solo alla prima render dopo cambio formula (g_fmin > g_fmax = sentinel)
  if (g_fmin > g_fmax) {
    g_fmin = 1e30f; g_fmax = -1e30f;
    for (int j = 0; j <= H/CS; j++) {
      float wy = ymax - j * dyg;
      for (int i = 0; i < NX; i++) {
        float v = expr_eval(root, xmin + i * dxg, wy);
        if (isfinite(v)) { if (v < g_fmin) g_fmin = v; if (v > g_fmax) g_fmax = v; }
      }
    }
    if (g_fmin > g_fmax) { g_fmin = 0.0f; g_fmax = 1.0f; }
  }
  float span = g_fmax - g_fmin; if (span < 1e-12f) span = 1.0f;

  // 2) sfondo: heatmap con range fisso (stabile durante pan) oppure bianco
  if (show_heatmap) {
    int cols = W / STEP, rows = H / STEP;
    float dx = (xmax - xmin) / cols, dy = (ymax - ymin) / rows;
    for (int j = 0; j < rows; j++) {
      float wy = ymax - (j + 0.5f) * dy;
      for (int i = 0; i < cols; i++) {
        float v = expr_eval(root, xmin + (i + 0.5f) * dx, wy);
        uint16_t col = isfinite(v) ? colormap((v - g_fmin) / span) : 0x0000;
        extapp_pushRectUniform((int16_t)(i*STEP), (int16_t)(j*STEP), STEP, STEP, col);
      }
    }
  } else {
    extapp_pushRectUniform(0, 0, W, H, 0xFFFF);
  }

  // 3) isolinee con range fisso
  float *prev = ms_row0, *cur = ms_row1;
  for (int i = 0; i < NX; i++) prev[i] = expr_eval(root, xmin + i * dxg, ymax);
  for (int j = 1; j <= H/CS; j++) {
    float wy = ymax - j * dyg;
    for (int i = 0; i < NX; i++) cur[i] = expr_eval(root, xmin + i * dxg, wy);
    int y0 = (j-1)*CS, y1 = j*CS;
    for (int i = 0; i < W/CS; i++) {
      float a = prev[i], b = prev[i+1], c = cur[i+1], d = cur[i];
      for (int l = 0; l < NLEV; l++) {
        float t = (l + 0.5f) / NLEV;
        uint16_t col = show_heatmap ? 0x0000 : colormap(t);
        msCell(a, b, c, d, i*CS, y0, (i+1)*CS, y1, g_fmin + t * span, col);
      }
    }
    float *tmp = prev; prev = cur; cur = tmp;
  }

  // 4) curve dei punti stazionari: ∂f/∂x=0 (magenta) ∩ ∂f/∂y=0 (arancio)
  g_h_x = (xmax - xmin) * (0.5f / (W/CS));
  g_h_y = (ymax - ymin) * (0.5f / (H/CS));
  msCurve(xmin, ymax, dxg, dyg, eval_gx, rgb(220, 0, 220));
  msCurve(xmin, ymax, dxg, dyg, eval_gy, rgb(220, 160, 0));

  // 5) assi
  uint16_t axiscol = show_heatmap ? 0xFFFF : 0x0000;
  if (xmin < 0 && xmax > 0) {
    int sx = (int)((0 - xmin) / (xmax - xmin) * W);
    drawLine(sx, 0, sx, H-1, axiscol);
  }
  if (ymin < 0 && ymax > 0) {
    int sy = (int)((ymax - 0) / (ymax - ymin) * H);
    drawLine(0, sy, W-1, sy, axiscol);
  }

  // 6) etichette
  char buf[96], *p;
  extapp_drawTextSmall(formula, 2, 2, 0xFFFF, 0x0000, false);
  p = buf; p = puts_(p, "f:["); p = putf(p, g_fmin); p = puts_(p, ","); p = putf(p, g_fmax); p = puts_(p, "]");
  extapp_drawTextSmall(buf, 2, 16, 0xFFFF, 0x0000, false);
  p = buf; p = puts_(p, "x["); p = putf(p, xmin); p = puts_(p, ","); p = putf(p, xmax);
  p = puts_(p, "] y["); p = putf(p, ymin); p = puts_(p, ","); p = putf(p, ymax); p = puts_(p, "]");
  extapp_drawTextSmall(buf, 2, H-26, 0xFFFF, 0x0000, false);
  extapp_drawTextSmall("EXE=f OK=col +/-=zoom Toolbox=recal", 2, H-13, 0xFFFF, 0x0000, false);
}

// ---------- editor della funzione ----------
static const char *keyToStr(int k) {
  static char one[2];
  if ((k >= '0' && k <= '9') || k=='.' || k=='+' || k=='-' || k=='*' || k=='/' || k=='(' || k==')') {
    one[0] = (char)k; one[1] = 0; return one;
  }
  if (k >= 'a' && k <= 'z') { one[0] = (char)k; one[1] = 0; return one; }
  if (k >= 'A' && k <= 'Z') { one[0] = (char)(k + 32); one[1] = 0; return one; } // -> minuscolo
  switch (k) {
    case KEY_CHAR_SIN:    return "sin(";
    case KEY_CHAR_COS:    return "cos(";
    case KEY_CHAR_TAN:    return "tan(";
    case KEY_CHAR_LN:     return "ln(";
    case KEY_CHAR_LOG:    return "log(";
    case KEY_CHAR_ROOT:   return "sqrt(";
    case KEY_CHAR_EXPN:   return "exp(";
    case KEY_CHAR_SQUARE: return "^2";
    case KEY_CHAR_POW:    return "^";
    case KEY_CHAR_PI:     return "pi";
    case KEY_CTRL_XTT:    return "x";
  }
  return 0;
}

// ritorna true se la formula e' stata confermata e compilata con successo
static bool editFormula(void) {
  char buf[96];
  strcpy(buf, formula);
  int len = (int)strlen(buf);
  const char *err = 0;
  int lastk = 0; bool lastalpha = false;

  for (;;) {
    extapp_pushRectUniform(0, 0, W, H, 0xFFFF);
    extapp_drawTextLarge("f(x,y) =", 2, 10, 0x0000, 0xFFFF, false);
    extapp_drawTextLarge(buf, 2, 40, 0x0000, 0xFFFF, false);
    if (err) extapp_drawTextSmall(err, 2, 80, rgb(200,0,0), 0xFFFF, false);
    { char dbg[32], *q = dbg; q = puts_(q, "key=");
      // intero decimale
      int v = lastk; if (v < 0) { *q++='-'; v=-v; } char tt[12]; int n=0;
      if (v==0) tt[n++]='0'; while (v>0){ tt[n++]=(char)('0'+v%10); v/=10; } while(n>0)*q++=tt[--n];
      q = puts_(q, lastalpha ? " alpha" : ""); *q=0;
      extapp_drawTextSmall(dbg, 2, 100, rgb(0,0,200), 0xFFFF, false); }
    extapp_drawTextSmall("Tasti sin cos tan ln sqrt x^y pi x", 2, H-50, rgb(128,128,128), 0xFFFF, false);
    extapp_drawTextSmall("alpha+lettere per y, abs...", 2, H-37, rgb(128,128,128), 0xFFFF, false);
    extapp_drawTextSmall("canc=cancella  EXE=ok  Back=annulla", 2, H-24, rgb(128,128,128), 0xFFFF, false);

    bool alpha = false;
    int k = extapp_getKey(1, &alpha);
    if (k == KEY_PRGM_NONE) { extapp_msleep(10); continue; }
    lastk = k; lastalpha = alpha;

    if (k == KEY_CTRL_EXE || k == KEY_CTRL_OK) {
      buf[len] = 0;
      int r = expr_parse(buf);
      if (r < 0) { err = expr_error(); continue; }
      strcpy(formula, buf);
      root = r;
      // riconverte (il pool e' condiviso): ricompila per sicurezza
      root = expr_parse(formula);
      return true;
    }
    if (k == KEY_CTRL_EXIT) return false;          // Back: annulla
    if (k == KEY_CTRL_DEL) { if (len > 0) buf[--len] = 0; err = 0; continue; }

    const char *ins = keyToStr(k);
    if (ins) {
      int il = (int)strlen(ins);
      if (len + il < (int)sizeof(buf) - 1) {
        memcpy(buf + len, ins, il);
        len += il; buf[len] = 0;
      }
      err = 0;
    }
  }
}

void extapp_main(void) {
  float xmin = -4.0f, xmax = 4.0f;
  float ymin = -3.0f, ymax = 3.0f;

  while (extapp_scanKeyboard()) extapp_msleep(10);
  root = expr_parse(formula);
  g_fmin = 1e30f; g_fmax = -1e30f;  // forza calibrazione al primo render
  render(xmin, xmax, ymin, ymax);

  for (;;) {
    uint64_t k = extapp_scanKeyboard();
    if ((k & SCANCODE_Back) || (k & SCANCODE_Home)) return;

    float wx = xmax - xmin, wy = ymax - ymin;
    bool changed = false;

    if (k & SCANCODE_Left)  { xmin -= 0.1f*wx; xmax -= 0.1f*wx; changed = true; }
    if (k & SCANCODE_Right) { xmin += 0.1f*wx; xmax += 0.1f*wx; changed = true; }
    if (k & SCANCODE_Up)    { ymin += 0.1f*wy; ymax += 0.1f*wy; changed = true; }
    if (k & SCANCODE_Down)  { ymin -= 0.1f*wy; ymax -= 0.1f*wy; changed = true; }
    if (k & SCANCODE_Plus)  { float cx=(xmin+xmax)/2,cy=(ymin+ymax)/2; xmin=cx-0.4f*wx;  xmax=cx+0.4f*wx;  ymin=cy-0.4f*wy;  ymax=cy+0.4f*wy;  changed=true; }
    if (k & SCANCODE_Minus) { float cx=(xmin+xmax)/2,cy=(ymin+ymax)/2; xmin=cx-0.625f*wx;xmax=cx+0.625f*wx;ymin=cy-0.625f*wy;ymax=cy+0.625f*wy;changed=true; }

    if (k & SCANCODE_EXE) {
      if (editFormula()) { g_fmin = 1e30f; g_fmax = -1e30f; }
      while (extapp_scanKeyboard()) extapp_msleep(10);
      render(xmin, xmax, ymin, ymax);
      continue;
    }
    if (k & SCANCODE_OK) {
      show_heatmap = !show_heatmap;
      render(xmin, xmax, ymin, ymax);
      while (extapp_scanKeyboard()) extapp_msleep(10);
      continue;
    }
    if (k & SCANCODE_Toolbox) {             // ricalibrare range sul visibile
      g_fmin = 1e30f; g_fmax = -1e30f;
      render(xmin, xmax, ymin, ymax);
      while (extapp_scanKeyboard()) extapp_msleep(10);
      continue;
    }

    if (changed) {
      render(xmin, xmax, ymin, ymax);
      while (extapp_scanKeyboard()) extapp_msleep(10);
    } else {
      extapp_msleep(20);
    }
  }
}
