#ifndef PLOT2D_PARSER_H
#define PLOT2D_PARSER_H

// Parser di espressioni matematiche in x,y per Plot2D.
// Grammatica: + - * / ^ , parentesi, meno unario,
// funzioni: sin cos tan exp ln log sqrt abs,
// costanti: pi, e ; variabili: x, y.
//
// expr_parse(s) compila la stringa in un AST interno (pool statico) e
// ritorna l'indice della radice (>=0) oppure -1 in caso di errore.
// expr_eval(root, x, y) valuta l'AST.

int expr_parse(const char *s);
float expr_eval(int root, float x, float y);
const char *expr_error(void);   // messaggio d'errore (valido se expr_parse ha ritornato -1)

#endif
