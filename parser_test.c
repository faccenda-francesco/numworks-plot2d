// Test host del parser: gcc parser.c parser_test.c -lm -o test && ./test
#include "parser.h"
#include <stdio.h>
#include <math.h>

static int fails = 0;

static void check(const char *expr, float x, float y, float expected) {
  int r = expr_parse(expr);
  if (r < 0) { printf("FAIL parse '%s': %s\n", expr, expr_error()); fails++; return; }
  float got = expr_eval(r, x, y);
  float tol = 1e-4f * (1.0f + fabsf(expected));
  if (fabsf(got - expected) > tol) {
    printf("FAIL '%s' @(%.3f,%.3f): got %.6f expected %.6f\n", expr, x, y, got, expected);
    fails++;
  } else {
    printf("ok   '%s' = %.6f\n", expr, got);
  }
}

static void check_err(const char *expr) {
  int r = expr_parse(expr);
  if (r >= 0) { printf("FAIL: '%s' doveva dare errore\n", expr); fails++; }
  else printf("ok   errore atteso '%s': %s\n", expr, expr_error());
}

int main(void) {
  check("sin(x)*cos(y)", 0.5f, 0.7f, sinf(0.5f)*cosf(0.7f));
  check("x^2+y^2", 3, 4, 25);
  check("-x", 2, 0, -2);
  check("2*(x+1)", 3, 0, 8);
  check("pi", 0, 0, (float)M_PI);
  check("e", 0, 0, (float)M_E);
  check("2^3^2", 0, 0, 512);          // associativita' a destra
  check("-2^2", 0, 0, -4);            // ^ lega piu' del meno unario
  check("sqrt(x^2+y^2)", 3, 4, 5);
  check("exp(0)+ln(e)", 0, 0, 2);
  check("abs(-x)", 5, 0, 5);
  check("x*y - x/y", 6, 2, 6*2 - 6.0f/2);
  check("3+4*2", 0, 0, 11);
  check("(3+4)*2", 0, 0, 14);
  check("sin(x+y)", 0.3f, 0.4f, sinf(0.7f));
  check("log(1000)", 0, 0, 3);
  check_err("x +");
  check_err("sin()");
  check_err("(x+1");
  check_err("foo(x)");
  check_err("2 3");
  check_err("");
  printf("\n%s (%d fallimenti)\n", fails ? "FALLITO" : "TUTTO OK", fails);
  return fails ? 1 : 0;
}
