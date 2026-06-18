#include "parser.h"
#include <math.h>

// ---- AST in pool statico ----
enum {
  OP_NUM, OP_X, OP_Y,
  OP_ADD, OP_SUB, OP_MUL, OP_DIV, OP_POW, OP_NEG,
  OP_SIN, OP_COS, OP_TAN, OP_EXP, OP_LN, OP_LOG, OP_SQRT, OP_ABS
};

typedef struct {
  unsigned char op;
  float val;   // per OP_NUM
  int a, b;    // figli (indice nel pool); -1 se assenti
} Node;

#define MAXNODES 256
static Node pool[MAXNODES];
static int npool;

static const char *cur;     // posizione di parsing
static int parse_ok;
static const char *errmsg;

static int newnode(unsigned char op, float val, int a, int b) {
  if (npool >= MAXNODES) { parse_ok = 0; errmsg = "Espressione troppo lunga"; return -1; }
  int i = npool++;
  pool[i].op = op; pool[i].val = val; pool[i].a = a; pool[i].b = b;
  return i;
}

static void skipspaces(void) {
  while (*cur == ' ' || *cur == '\t') cur++;
}

static int parse_expr(void);

static int is_alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
static int is_digit(char c) { return c >= '0' && c <= '9'; }

// numero: [0-9]* ('.' [0-9]*)? , almeno una cifra in totale
static int parse_number(void) {
  float v = 0.0f;
  int digits = 0;
  while (is_digit(*cur)) { v = v * 10.0f + (*cur - '0'); cur++; digits++; }
  if (*cur == '.') {
    cur++;
    float scale = 0.1f;
    while (is_digit(*cur)) { v += (*cur - '0') * scale; scale *= 0.1f; cur++; digits++; }
  }
  if (digits == 0) { parse_ok = 0; errmsg = "Numero non valido"; return -1; }
  return newnode(OP_NUM, v, -1, -1);
}

// identificatore: funzione, costante o variabile
static int parse_ident(void) {
  char name[8];
  int n = 0;
  while (is_alpha(*cur) && n < 7) { name[n++] = (*cur >= 'A' && *cur <= 'Z') ? (*cur + 32) : *cur; cur++; }
  name[n] = 0;

  // funzione: nome seguito da '('
  skipspaces();
  if (*cur == '(') {
    unsigned char op;
    if      (n == 3 && name[0]=='s'&&name[1]=='i'&&name[2]=='n') op = OP_SIN;
    else if (n == 3 && name[0]=='c'&&name[1]=='o'&&name[2]=='s') op = OP_COS;
    else if (n == 3 && name[0]=='t'&&name[1]=='a'&&name[2]=='n') op = OP_TAN;
    else if (n == 3 && name[0]=='e'&&name[1]=='x'&&name[2]=='p') op = OP_EXP;
    else if (n == 2 && name[0]=='l'&&name[1]=='n')               op = OP_LN;
    else if (n == 3 && name[0]=='l'&&name[1]=='o'&&name[2]=='g') op = OP_LOG;
    else if (n == 4 && name[0]=='s'&&name[1]=='q'&&name[2]=='r'&&name[3]=='t') op = OP_SQRT;
    else if (n == 3 && name[0]=='a'&&name[1]=='b'&&name[2]=='s') op = OP_ABS;
    else { parse_ok = 0; errmsg = "Funzione sconosciuta"; return -1; }
    cur++; // '('
    int arg = parse_expr();
    if (!parse_ok) return -1;
    skipspaces();
    if (*cur != ')') { parse_ok = 0; errmsg = "Manca ')'"; return -1; }
    cur++;
    return newnode(op, 0, arg, -1);
  }

  // costante o variabile
  if (n == 2 && name[0]=='p' && name[1]=='i') return newnode(OP_NUM, (float)M_PI, -1, -1);
  if (n == 1 && name[0]=='e') return newnode(OP_NUM, (float)M_E, -1, -1);
  if (n == 1 && name[0]=='x') return newnode(OP_X, 0, -1, -1);
  if (n == 1 && name[0]=='y') return newnode(OP_Y, 0, -1, -1);
  parse_ok = 0; errmsg = "Nome sconosciuto";
  return -1;
}

static int parse_primary(void) {
  skipspaces();
  if (*cur == '(') {
    cur++;
    int e = parse_expr();
    if (!parse_ok) return -1;
    skipspaces();
    if (*cur != ')') { parse_ok = 0; errmsg = "Manca ')'"; return -1; }
    cur++;
    return e;
  }
  if (is_digit(*cur) || *cur == '.') return parse_number();
  if (is_alpha(*cur)) return parse_ident();
  parse_ok = 0; errmsg = "Atteso un valore";
  return -1;
}

static int parse_power(void);

// meno/piu' unario: lega MENO della potenza, cosi' -2^2 = -(2^2)
static int parse_unary(void) {
  skipspaces();
  if (*cur == '-') { cur++; int e = parse_unary(); if (!parse_ok) return -1; return newnode(OP_NEG, 0, e, -1); }
  if (*cur == '+') { cur++; return parse_unary(); }
  return parse_power();
}

// potenza (associativa a destra); l'esponente puo' essere unario (es. 2^-3)
static int parse_power(void) {
  int base = parse_primary();
  if (!parse_ok) return -1;
  skipspaces();
  if (*cur == '^') {
    cur++;
    int e = parse_unary();
    if (!parse_ok) return -1;
    return newnode(OP_POW, 0, base, e);
  }
  return base;
}

static int parse_term(void) {
  int left = parse_unary();
  if (!parse_ok) return -1;
  for (;;) {
    skipspaces();
    char c = *cur;
    if (c == '*' || c == '/') {
      cur++;
      int right = parse_power();
      if (!parse_ok) return -1;
      left = newnode(c == '*' ? OP_MUL : OP_DIV, 0, left, right);
    } else break;
  }
  return left;
}

static int parse_expr(void) {
  int left = parse_term();
  if (!parse_ok) return -1;
  for (;;) {
    skipspaces();
    char c = *cur;
    if (c == '+' || c == '-') {
      cur++;
      int right = parse_term();
      if (!parse_ok) return -1;
      left = newnode(c == '+' ? OP_ADD : OP_SUB, 0, left, right);
    } else break;
  }
  return left;
}

int expr_parse(const char *s) {
  npool = 0;
  cur = s;
  parse_ok = 1;
  errmsg = "";
  int root = parse_expr();
  if (!parse_ok) return -1;
  skipspaces();
  if (*cur != 0) { errmsg = "Caratteri in eccesso"; return -1; }
  return root;
}

const char *expr_error(void) { return errmsg; }

float expr_eval(int root, float x, float y) {
  if (root < 0) return 0.0f;
  Node *n = &pool[root];
  switch (n->op) {
    case OP_NUM: return n->val;
    case OP_X:   return x;
    case OP_Y:   return y;
    case OP_ADD: return expr_eval(n->a, x, y) + expr_eval(n->b, x, y);
    case OP_SUB: return expr_eval(n->a, x, y) - expr_eval(n->b, x, y);
    case OP_MUL: return expr_eval(n->a, x, y) * expr_eval(n->b, x, y);
    case OP_DIV: return expr_eval(n->a, x, y) / expr_eval(n->b, x, y);
    case OP_POW: return powf(expr_eval(n->a, x, y), expr_eval(n->b, x, y));
    case OP_NEG: return -expr_eval(n->a, x, y);
    case OP_SIN: return sinf(expr_eval(n->a, x, y));
    case OP_COS: return cosf(expr_eval(n->a, x, y));
    case OP_TAN: return tanf(expr_eval(n->a, x, y));
    case OP_EXP: return expf(expr_eval(n->a, x, y));
    case OP_LN:  return logf(expr_eval(n->a, x, y));
    case OP_LOG: return log10f(expr_eval(n->a, x, y));
    case OP_SQRT:return sqrtf(expr_eval(n->a, x, y));
    case OP_ABS: return fabsf(expr_eval(n->a, x, y));
  }
  return 0.0f;
}
