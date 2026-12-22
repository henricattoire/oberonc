#ifndef DIAGNOSTIC_H
#define DIAGNOSTIC_H

#include <stdbool.h>
#include <stddef.h>

typedef enum {
  DIAGNOSTIC_STAGE_LEXER,
  DIAGNOSTIC_STAGE_PARSER,
  DIAGNOSTIC_STAGE_ANALYZER,
} diagnostic_stage;

typedef enum {
  DIAGNOSTIC_ERROR,
  DIAGNOSTIC_WARNING,
  DIAGNOSTIC_NOTE,
} diagnostic_kind;

typedef struct diagnostic {
  char *msg;
  diagnostic_kind kind;
  diagnostic_stage stage;
  char *filename;
  int line;
  int column;
} diagnostic;

typedef struct diagnostics {
  diagnostic **data;
  size_t len;
  size_t cap;
} diagnostics;

void add_diagnostic(const char *msg, char *filename, int line, int column,
                    diagnostic_kind kind, diagnostic_stage stage);

diagnostics get_diagnostics();
void clear_diagnostics();
void print_diagnostics();

#endif // DIAGNOSTIC_H
