#define _GNU_SOURCE
#include "lexer.h"
#include "containers.h"
#include "diagnostic.h"
#include <assert.h>
#include <ctype.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#define BUFFER_PAIR_SIZE (2 * BUFFER_SIZE + 2)

typedef struct buffer_pair_t {
  char buffer[BUFFER_PAIR_SIZE];
  int dirty;
  char *forward;
  char *lexeme_begin;
  bool eof;
} buffer_pair_t;

buffer_pair_t bp = {0};

void load_buffer(int i) {
  int j = 0;
  if (i == 1) {
    j = BUFFER_SIZE + 1;
  }
  // dirty buffer was already read from file, see retract
  if (i != bp.dirty) {
    size_t n = fread(&bp.buffer[j], sizeof bp.buffer[0], BUFFER_SIZE, file.fp);
    bp.buffer[j + n] = SENTINAL;
  } else {
    bp.dirty = -1;
  }
  bp.forward = &bp.buffer[j];
}

int get_buffer_index(char *ptr) {
  int i = 0;
  if (ptr > &bp.buffer[BUFFER_SIZE]) {
    i = 1;
  }
  return i;
}

void init_buffer() {
  memset(bp.buffer, 0, sizeof(bp.buffer));
  bp.lexeme_begin = &bp.buffer[0];
  bp.dirty = -1;
  bp.eof = false;
  load_buffer(0);
}

void init_buffer_fn(const char *filename) {
  open_file_fn(filename);
  init_buffer();
}

void init_buffer_fp(FILE *fp) {
  open_file_fp(fp);
  init_buffer();
}

void skip_char() { next_char(); }

char next_char() {
  // always return SENTINAL if EOF already seen
  if (bp.eof) {
    return SENTINAL;
  }
  // fetch next char
  char c = *bp.forward;
  if (c == SENTINAL) {
    if (bp.forward == &bp.buffer[BUFFER_SIZE]) {
      load_buffer(1);
    } else if (bp.forward == &bp.buffer[BUFFER_PAIR_SIZE - 1]) {
      load_buffer(0);
    }
    c = *bp.forward;
  }
  bp.forward++;
  if (c == '\n') {
    file_location_add_line();
  } else {
    file_location_add_columns(1);
  }
  return c;
}

void retract(int n) {
  int i = get_buffer_index(bp.forward);
  // update forward ptr, skip sentinals
  for (int k = 0; k < n; k++) {
    if (bp.forward == &bp.buffer[0]) {
      bp.forward = &bp.buffer[BUFFER_PAIR_SIZE - 1];
    } else if (bp.forward == &bp.buffer[BUFFER_SIZE + 1]) {
      bp.forward = &bp.buffer[BUFFER_SIZE];
    }
    bp.forward--;
  }
  // mark old buffer as dirty if needed
  int j = get_buffer_index(bp.forward);
  if (i != j) {
    bp.dirty = i;
  }
  file_location_add_columns(-n);
}

const char *token_kind_str(token_kind token_kind, bool human_readable) {
  switch (token_kind) {
  case TOKEN_UNKNOWN:
    return "UNKNOWN";
    break;
  case TOKEN_IDENT:
    return human_readable ? "identifier" : "IDENT";
    break;
  case TOKEN_INTEGER:
    return human_readable ? "integer" : "INTEGER";
    break;
  case TOKEN_REAL:
    return human_readable ? "real number" : "REAL";
    break;
  case TOKEN_STRING:
    return human_readable ? "string" : "STRING";
    break;
  case TOKEN_CHARCONST:
    return human_readable ? "constant character" : "CHARCONST";
    break;
  case TOKEN_EOF:
    return human_readable ? "end of file" : "EOF";
    break;
  case TOKEN_PLUS:
    return human_readable ? "+" : "PLUS";
    break;
  case TOKEN_MIN:
    return human_readable ? "-" : "MIN";
    break;
  case TOKEN_STAR:
    return human_readable ? "*" : "STAR";
    break;
  case TOKEN_SLASH:
    return human_readable ? "/" : "SLASH";
    break;
  case TOKEN_TILDE:
    return human_readable ? "~" : "TILDE";
    break;
  case TOKEN_AMPERSAND:
    return human_readable ? "&" : "AMPERSAND";
    break;
  case TOKEN_COMMA:
    return human_readable ? "," : "COMMA";
    break;
  case TOKEN_SEMICOLON:
    return human_readable ? ";" : "SEMICOLON";
    break;
  case TOKEN_CARET:
    return human_readable ? "^" : "CARET";
    break;
  case TOKEN_EQ:
    return human_readable ? "=" : "EQ";
    break;
  case TOKEN_HASHTAG:
    return human_readable ? "#" : "EQ";
    break;
  case TOKEN_PIPE:
    return human_readable ? "|" : "PIPE";
    break;
  case TOKEN_LT:
    return human_readable ? "<" : "LT";
    break;
  case TOKEN_LE:
    return human_readable ? "<=" : "LTE";
    break;
  case TOKEN_GT:
    return human_readable ? ">" : "GT";
    break;
  case TOKEN_GE:
    return human_readable ? ">=" : "GTE";
    break;
  case TOKEN_COLON:
    return human_readable ? ":" : "COLON";
    break;
  case TOKEN_COLONEQ:
    return human_readable ? ":=" : "COLONEQ";
    break;
  case TOKEN_DOTDOT:
    return human_readable ? ".." : "DOTDOT";
    break;
  case TOKEN_DOT:
    return human_readable ? "." : "DOT";
    break;
  case TOKEN_LPAREN:
    return human_readable ? "(" : "LPAREN";
    break;
  case TOKEN_RPAREN:
    return human_readable ? ")" : "RPAREN";
    break;
  case TOKEN_LBRACE:
    return human_readable ? "{" : "LBRACE";
    break;
  case TOKEN_RBRACE:
    return human_readable ? "}" : "RBRACE";
    break;
  case TOKEN_LBRACKET:
    return human_readable ? "[" : "LBRACKET";
    break;
  case TOKEN_RBRACKET:
    return human_readable ? "]" : "RBRACKET";
    break;
  case TOKEN_ARRAY:
    return "ARRAY";
    break;
  case TOKEN_BEGIN:
    return "BEGIN";
    break;
  case TOKEN_CASE:
    return "CASE";
    break;
  case TOKEN_CONST:
    return "CONST";
    break;
  case TOKEN_DIV:
    return "DIV";
    break;
  case TOKEN_DO:
    return "DO";
    break;
  case TOKEN_ELSE:
    return "ELSE";
    break;
  case TOKEN_ELSIF:
    return "ELSIF";
    break;
  case TOKEN_END:
    return "END";
    break;
  case TOKEN_EXIT:
    return "EXIT";
    break;
  case TOKEN_IF:
    return "IF";
    break;
  case TOKEN_IMPORT:
    return "IMPORT";
    break;
  case TOKEN_IN:
    return "IN";
    break;
  case TOKEN_IS:
    return "IS";
    break;
  case TOKEN_LOOP:
    return "LOOP";
    break;
  case TOKEN_MOD:
    return "MOD";
    break;
  case TOKEN_MODULE:
    return "MODULE";
    break;
  case TOKEN_NIL:
    return "NIL";
    break;
  case TOKEN_OF:
    return "OF";
    break;
  case TOKEN_OR:
    return "OR";
    break;
  case TOKEN_POINTER:
    return "POINTER";
    break;
  case TOKEN_PROCEDURE:
    return "PROCEDURE";
    break;
  case TOKEN_RECORD:
    return "RECORD";
    break;
  case TOKEN_REPEAT:
    return "REPEAT";
    break;
  case TOKEN_RETURN:
    return "RETURN";
    break;
  case TOKEN_THEN:
    return "THEN";
    break;
  case TOKEN_TO:
    return "TO";
    break;
  case TOKEN_TYPE:
    return "TYPE";
    break;
  case TOKEN_UNTIL:
    return "UNTIL";
    break;
  case TOKEN_VAR:
    return "VAR";
    break;
  case TOKEN_WHILE:
    return "WHILE";
    break;
  case TOKEN_WITH:
    return "WITH";
    break;
  }
  return ""; // -Wreturn-type
}

void print_token(token token) {
  printf("%s", token_kind_str(token.kind, false));
  switch (token.kind) {
  case TOKEN_INTEGER:
    printf("(%lu)", token.value.integer);
    break;
  case TOKEN_REAL:
    printf("(%f)", token.value.real);
    break;
  case TOKEN_CHARCONST:
    printf("('%c')", token.value.character);
    break;
  case TOKEN_STRING:
    printf("(\"%s\")", token.value.string);
    break;
  case TOKEN_IDENT:
    printf("(%s)", token.value.name);
    break;
  default:
    break;
  }
  printf("\n");
}

char *get_lexeme() {
  char *lexeme = NULL;
  if (bp.lexeme_begin < bp.forward) {
    int n = (int)(bp.forward - bp.lexeme_begin);
    lexeme = (char *)malloc((n + 1) * sizeof(char));
    assert(lexeme != NULL);
    // copy characters starting at lexeme begin, skip sentinal if lexeme spans
    // both buffers, and null terminate
    int j = 0;
    for (int i = 0; i < n; i++) {
      if (bp.lexeme_begin[i] != SENTINAL) {
        lexeme[j++] = bp.lexeme_begin[i];
      }
    }
    lexeme[j] = '\0';
  } else if (bp.lexeme_begin > bp.forward) {
    // wrap around first buffer of buffer pair
    int a = (int)(bp.forward - &bp.buffer[0]);
    int b = (int)(&bp.buffer[BUFFER_PAIR_SIZE - 1] - bp.lexeme_begin);
    int n = a + b;
    lexeme = (char *)malloc((n + 1) * sizeof(char));
    assert(lexeme != NULL);
    // copy b characters starting at lexeme begin
    memcpy(&lexeme[0], bp.lexeme_begin, b * sizeof(char));
    // copy a characters starting at buffer begin and null terminate
    memcpy(&lexeme[b], &bp.buffer[0], a * sizeof(char));
    lexeme[n] = '\0';
  }
  bp.lexeme_begin = bp.forward; // for safety
  return lexeme;
}

uint64_t get_integer(int base) {
  uint64_t res;
  char *lexeme = get_lexeme();
  res = (uint64_t)strtoull(lexeme, NULL, base);
  free(lexeme);
  return res;
}

double get_real() {
  double res;
  char *lexeme = get_lexeme();
  // strtod only recognizes E as scale factor
  int len = strlen(lexeme);
  for (int i = 0; i < len; i++) {
    if (lexeme[i] == 'D') {
      lexeme[i] = 'E';
      break;
    }
  }
  res = strtod(lexeme, NULL);
  free(lexeme);
  return res;
}

typedef struct lexer_ctx {
  bool panic;
  hashmap_string *keyword_table;
} lexer_ctx;

lexer_ctx lexer = {0};

typedef struct keyword {
  name *name;
  token_kind kind;
} keyword;

keyword *keyword_table_find(const char *lexeme) {
  return (keyword *)hashmap_string_find(lexer.keyword_table, lexeme);
}

void keyword_table_insert(const char *str, token_kind kind) {
  keyword *k = malloc(sizeof(keyword));
  assert(k != NULL);
  k->name = name_table_find(str);
  assert(k->name != NULL);
  k->kind = kind;
  assert(hashmap_string_insert(lexer.keyword_table, k->name, k) == 1);
}

void lexer_init() {
  if (lexer.keyword_table != NULL) {
    lexer_free();
  }
  lexer.keyword_table = hashmap_string_init(NULL);
  // reserved keywords
  keyword_table_insert("ARRAY", TOKEN_ARRAY);
  keyword_table_insert("BEGIN", TOKEN_BEGIN);
  keyword_table_insert("CASE", TOKEN_CASE);
  keyword_table_insert("CONST", TOKEN_CONST);
  keyword_table_insert("DIV", TOKEN_DIV);
  keyword_table_insert("DO", TOKEN_DO);
  keyword_table_insert("ELSE", TOKEN_ELSE);
  keyword_table_insert("ELSIF", TOKEN_ELSIF);
  keyword_table_insert("END", TOKEN_END);
  keyword_table_insert("EXIT", TOKEN_EXIT);
  keyword_table_insert("IF", TOKEN_IF);
  keyword_table_insert("IMPORT", TOKEN_IMPORT);
  keyword_table_insert("IN", TOKEN_IN);
  keyword_table_insert("IS", TOKEN_IS);
  keyword_table_insert("LOOP", TOKEN_LOOP);
  keyword_table_insert("MOD", TOKEN_MOD);
  keyword_table_insert("MODULE", TOKEN_MODULE);
  keyword_table_insert("NIL", TOKEN_NIL);
  keyword_table_insert("OF", TOKEN_OF);
  keyword_table_insert("OR", TOKEN_OR);
  keyword_table_insert("POINTER", TOKEN_POINTER);
  keyword_table_insert("PROCEDURE", TOKEN_PROCEDURE);
  keyword_table_insert("RECORD", TOKEN_RECORD);
  keyword_table_insert("REPEAT", TOKEN_REPEAT);
  keyword_table_insert("RETURN", TOKEN_RETURN);
  keyword_table_insert("THEN", TOKEN_THEN);
  keyword_table_insert("TO", TOKEN_TO);
  keyword_table_insert("TYPE", TOKEN_TYPE);
  keyword_table_insert("UNTIL", TOKEN_UNTIL);
  keyword_table_insert("VAR", TOKEN_VAR);
  keyword_table_insert("WHILE", TOKEN_WHILE);
  keyword_table_insert("WITH", TOKEN_WITH);
  // predefined identifiers
  keyword_table_insert("ABS", TOKEN_IDENT);
  keyword_table_insert("LEN", TOKEN_IDENT);
  keyword_table_insert("ASH", TOKEN_IDENT);
  keyword_table_insert("LONG", TOKEN_IDENT);
  keyword_table_insert("BOOLEAN", TOKEN_IDENT);
  keyword_table_insert("LONGINT", TOKEN_IDENT);
  keyword_table_insert("CAP", TOKEN_IDENT);
  keyword_table_insert("LONGREAL", TOKEN_IDENT);
  keyword_table_insert("CHAR", TOKEN_IDENT);
  keyword_table_insert("MAX", TOKEN_IDENT);
  keyword_table_insert("CHR", TOKEN_IDENT);
  keyword_table_insert("MIN", TOKEN_IDENT);
  keyword_table_insert("COPY", TOKEN_IDENT);
  keyword_table_insert("NEW", TOKEN_IDENT);
  keyword_table_insert("DEC", TOKEN_IDENT);
  keyword_table_insert("ODD", TOKEN_IDENT);
  keyword_table_insert("ENTIER", TOKEN_IDENT);
  keyword_table_insert("ORD", TOKEN_IDENT);
  keyword_table_insert("EXCL", TOKEN_IDENT);
  keyword_table_insert("REAL", TOKEN_IDENT);
  keyword_table_insert("FALSE", TOKEN_IDENT);
  keyword_table_insert("SET", TOKEN_IDENT);
  keyword_table_insert("HALT", TOKEN_IDENT);
  keyword_table_insert("SHORT", TOKEN_IDENT);
  keyword_table_insert("INC", TOKEN_IDENT);
  keyword_table_insert("SHORTINT", TOKEN_IDENT);
  keyword_table_insert("INCL", TOKEN_IDENT);
  keyword_table_insert("SIZE", TOKEN_IDENT);
  keyword_table_insert("INTEGER", TOKEN_IDENT);
  keyword_table_insert("TRUE", TOKEN_IDENT);
}

void lexer_free() {
  hashmap_string_free(lexer.keyword_table, hashmap_value_free_free);
  lexer.keyword_table = NULL;
}

void lexer_diagnostic(diagnostic_kind kind, const char *fmt, ...) {
  if (!lexer.panic) {
    char msg[512];
    // format message
    va_list args;
    va_start(args, fmt);
    vsnprintf(msg, sizeof(msg), fmt, args);
    va_end(args);

    add_diagnostic(msg, get_current_filename(), get_current_line(),
                   get_current_column(), kind, DIAGNOSTIC_STAGE_LEXER);
    lexer.panic = kind == DIAGNOSTIC_ERROR;
  }
}

int fail(int state) {
  if (bp.lexeme_begin < bp.forward) {
    int n = (int)(bp.forward - bp.lexeme_begin);
    // don't count sentinal if lexeme spans both buffers
    if (bp.lexeme_begin <= &bp.buffer[BUFFER_SIZE] &&
        &bp.buffer[BUFFER_SIZE] < bp.forward) {
      n -= 1;
    }
    retract(n);
  } else if (bp.lexeme_begin > bp.forward) {
    // wrap around first buffer of buffer pair
    int a = (int)(bp.forward - &bp.buffer[0]);
    int b = (int)(&bp.buffer[BUFFER_PAIR_SIZE - 1] - bp.lexeme_begin);
    retract(a + b);
  }
  int start = 0;
  switch (state) {
  case 0:
    start = 1;
    break;
  case 1:
    start = 3;
    break;
  case 3:
  case 5:
  case 7:
  case 8:
    start = 10;
    break;
  case 10:
    start = 12;
    break;
  case 12:
    start = 14;
    break;
  case 14:
    start = 16;
    break;
  case 16:
    start = 18;
    break;
  case 18:
    start = 22;
    break;
  default:
    lexer_diagnostic(DIAGNOSTIC_ERROR, "unknown token");
    break;
  }
  return start;
}

token next_token() {
  token token = {0};
  bp.lexeme_begin = bp.forward;
  int lexeme_size = 0;
  int state = 0;
  char c;
  while (1) {
    switch (state) {
    case 0:
      c = next_char();
      if (isspace(c)) {
        state = 0;
        bp.lexeme_begin = bp.forward;
      } else if (c == SENTINAL) {
        bp.eof = true;
        token.kind = TOKEN_EOF;
      } else if (c == '+') {
        token.kind = TOKEN_PLUS;
      } else if (c == '-') {
        token.kind = TOKEN_MIN;
      } else if (c == '*') {
        token.kind = TOKEN_STAR;
      } else if (c == '/') {
        token.kind = TOKEN_SLASH;
      } else if (c == '~') {
        token.kind = TOKEN_TILDE;
      } else if (c == '&') {
        token.kind = TOKEN_AMPERSAND;
      } else if (c == ',') {
        token.kind = TOKEN_COMMA;
      } else if (c == ';') {
        token.kind = TOKEN_SEMICOLON;
      } else if (c == '|') {
        token.kind = TOKEN_PIPE;
      } else if (c == '[') {
        token.kind = TOKEN_LBRACKET;
      } else if (c == ']') {
        token.kind = TOKEN_RBRACKET;
      } else if (c == '{') {
        token.kind = TOKEN_LBRACE;
      } else if (c == '}') {
        token.kind = TOKEN_RBRACE;
      } else if (c == ')') {
        token.kind = TOKEN_RPAREN;
      } else if (c == '^') {
        token.kind = TOKEN_CARET;
      } else if (c == '=') {
        token.kind = TOKEN_EQ;
      } else if (c == '#') {
        token.kind = TOKEN_HASHTAG;
        return token;
      } else {
        state = fail(state);
      }
      break;
    case 1:
      c = next_char();
      if (isalpha(c)) {
        lexeme_size = 1;
        state = 2;
      } else {
        state = fail(state);
      }
      break;
    case 2:
      c = next_char();
      if (isalnum(c)) {
        state = 2;
        lexeme_size += 1;
      } else {
        retract(1);
        char *lexeme = get_lexeme();
        keyword *kw = keyword_table_find(lexeme);
        if (kw != NULL) {
          token.kind = kw->kind;
          token.value.name = kw->name;
        } else {
          token.kind = TOKEN_IDENT;
          token.value.name = name_table_insert(lexeme);
        }
        free(lexeme);
      }
      if (lexeme_size >= BUFFER_SIZE) {
        lexer_diagnostic(DIAGNOSTIC_ERROR, "identifier too long");
      }
      break;
    case 3:
      c = next_char();
      if (isdigit(c)) {
        lexeme_size = 1;
        state = 4;
      } else {
        state = fail(state);
      }
      break;
    case 4:
      c = next_char();
      if (isdigit(c)) {
        state = 4;
        lexeme_size += 1;
      } else if (c >= 'A' && c <= 'F') {
        state = 5;
        lexeme_size += 1;
      } else if (c == 'H') {
        token.kind = TOKEN_INTEGER;
        token.value.integer = get_integer(16);
      } else if (c == 'X') {
        token.kind = TOKEN_CHARCONST;
        token.value.character = (char)get_integer(16);
      } else if (c == '.') {
        if (next_char() == '.') {
          retract(2);
          token.kind = TOKEN_INTEGER;
          token.value.integer = get_integer(10);
        } else {
          retract(1);
          state = 6;
          lexeme_size += 1;
        }
      } else {
        retract(1);
        token.kind = TOKEN_INTEGER;
        token.value.integer = get_integer(10);
      }
      if (lexeme_size >= BUFFER_SIZE) {
        lexer_diagnostic(DIAGNOSTIC_ERROR, "number too long");
      }
      break;
    case 5:
      c = next_char();
      if (isdigit(c) || (c >= 'A' && c <= 'F')) {
        state = 5;
        lexeme_size += 1;
      } else if (c == 'H') {
        token.kind = TOKEN_INTEGER;
        token.value.integer = get_integer(16);
      } else if (c == 'X') {
        token.kind = TOKEN_CHARCONST;
        token.value.character = (char)get_integer(16);
      } else {
        state = fail(state);
      }
      if (lexeme_size >= BUFFER_SIZE) {
        lexer_diagnostic(DIAGNOSTIC_ERROR, "hex number too long");
      }
      break;
    case 6:
      c = next_char();
      if (isdigit(c)) {
        state = 6;
        lexeme_size += 1;
      } else if (c == 'E' || c == 'D') {
        state = 7;
        lexeme_size += 1;
      } else {
        retract(1);
        token.kind = TOKEN_REAL;
        token.value.real = get_real();
      }
      if (lexeme_size >= BUFFER_SIZE) {
        lexer_diagnostic(DIAGNOSTIC_ERROR, "real number too long");
      }
      break;
    case 7:
      c = next_char();
      if (c == '+' || c == '-') {
        state = 8;
        lexeme_size += 1;
      } else if (isdigit(c)) {
        state = 9;
        lexeme_size += 1;
      } else {
        state = fail(state);
      }
      if (lexeme_size >= BUFFER_SIZE) {
        lexer_diagnostic(DIAGNOSTIC_ERROR, "real number too long");
      }
      break;
    case 8:
      c = next_char();
      if (isdigit(c)) {
        state = 9;
        lexeme_size += 1;
      } else {
        state = fail(state);
      }
      if (lexeme_size >= BUFFER_SIZE) {
        lexer_diagnostic(DIAGNOSTIC_ERROR, "real number too long");
      }
      break;
    case 9:
      c = next_char();
      if (isdigit(c)) {
        state = 9;
        lexeme_size += 1;
      } else {
        retract(1);
        token.kind = TOKEN_REAL;
        token.value.real = get_real();
      }
      if (lexeme_size >= BUFFER_SIZE) {
        lexer_diagnostic(DIAGNOSTIC_ERROR, "real number too long");
      }
      break;
    case 10:
      c = next_char();
      if (c == '<') {
        state = 11;
      } else {
        state = fail(state);
      }
      break;
    case 11:
      c = next_char();
      if (c == '=') {
        token.kind = TOKEN_LE;
      } else {
        retract(1);
        token.kind = TOKEN_LT;
      }
      break;
    case 12:
      c = next_char();
      if (c == '>') {
        state = 13;
      } else {
        state = fail(state);
      }
      break;
    case 13:
      c = next_char();
      if (c == '=') {
        token.kind = TOKEN_GE;
        return token;
      } else {
        retract(1);
        token.kind = TOKEN_GT;
        return token;
      }
      break;
    case 14:
      c = next_char();
      if (c == ':') {
        state = 15;
      } else {
        state = fail(state);
      }
      break;
    case 15:
      c = next_char();
      if (c == '=') {
        token.kind = TOKEN_COLONEQ;
      } else {
        retract(1);
        token.kind = TOKEN_COLON;
      }
      break;
    case 16:
      c = next_char();
      if (c == '.') {
        state = 17;
      } else {
        state = fail(state);
      }
      break;
    case 17:
      c = next_char();
      if (c == '.') {
        token.kind = TOKEN_DOTDOT;
      } else {
        retract(1);
        token.kind = TOKEN_DOT;
      }
      break;
    case 18:
      c = next_char();
      if (c == '(') {
        state = 19;
      } else {
        state = fail(state);
      }
      break;
    case 19:
      c = next_char();
      if (c == '*') {
        state = 20;
      } else {
        retract(1);
        token.kind = TOKEN_LPAREN;
      }
      break;
    case 20:
      c = next_char();
      if (c == SENTINAL) {
        bp.eof = true;
        lexer_diagnostic(DIAGNOSTIC_ERROR, "unclosed comment");
      } else if (c == '*') {
        state = 21;
      } else {
        state = 20;
      }
      break;
    case 21:
      c = next_char();
      if (c == ')') {
        state = 0; // end of comment, reset
        bp.lexeme_begin = bp.forward;
      } else {
        state = 20;
      }
      break;
    case 22:
      c = next_char();
      if (c == '"') {
        state = 23;
        lexeme_size = 1;
      } else {
        state = fail(state);
      }
      break;
    case 23:
      c = next_char();
      if (c == '"') { // empty string
        token.kind = TOKEN_STRING;
        token.value.string = "";
      } else {
        state = 24;
        lexeme_size += 1; // 2
      }
      break;
    case 24:
      c = next_char();
      if (c == '"') { // char constant
        token.kind = TOKEN_CHARCONST;
        char *lexeme = get_lexeme();
        // index 1 since lexeme includes quote marks
        token.value.character = lexeme[1];
        free(lexeme);
      } else {
        state = 25;
        lexeme_size += 1; // 3
      }
      break;
    case 25:
      c = next_char();
      if (c == SENTINAL) {
        bp.eof = true;
        lexer_diagnostic(DIAGNOSTIC_ERROR, "unclosed string");
      } else if (c == '"') {
        token.kind = TOKEN_STRING;
        char *lexeme = get_lexeme();
        // remove quote marks
        size_t len = strlen(lexeme) - 2;
        memmove(lexeme, lexeme + 1, len);
        lexeme[len] = '\0';
        // assign actual string
        token.value.string = lexeme;
      } else {
        state = 25;
        lexeme_size += 1;
      }
      if (lexeme_size >= BUFFER_SIZE) {
        lexer_diagnostic(DIAGNOSTIC_ERROR, "string too long");
      }
      break;
    }
    if (lexer.panic) {
      skip_char();
      bp.lexeme_begin = bp.forward;
      lexeme_size = 0;
      lexer.panic = false;
    }
    if (token.kind != TOKEN_UNKNOWN) {
      return token;
    }
  }
}
