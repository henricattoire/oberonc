#ifndef LEXER_H
#define LEXER_H

#include "global.h"
#include <stdint.h>
#include <stdio.h>

#define BUFFER_SIZE 512
#define SENTINAL '\0'

void init_buffer_fn(const char *filename);
void init_buffer_fp(FILE *fp);

char next_char();

typedef enum {
  TOKEN_UNKNOWN,
  TOKEN_IDENT,
  TOKEN_INTEGER,
  TOKEN_REAL,
  TOKEN_STRING,
  TOKEN_CHARCONST,
  TOKEN_EOF,
  // operators and delimeters
  TOKEN_PLUS,
  TOKEN_MIN,
  TOKEN_STAR,
  TOKEN_SLASH,
  TOKEN_TILDE,
  TOKEN_AMPERSAND,
  TOKEN_COMMA,
  TOKEN_SEMICOLON,
  TOKEN_CARET,
  TOKEN_EQ,
  TOKEN_HASHTAG,
  TOKEN_PIPE,
  TOKEN_LT,
  TOKEN_LE,
  TOKEN_GT,
  TOKEN_GE,
  TOKEN_COLON,
  TOKEN_COLONEQ,
  TOKEN_DOTDOT,
  TOKEN_DOT,
  TOKEN_LPAREN,
  TOKEN_RPAREN,
  TOKEN_LBRACE,
  TOKEN_RBRACE,
  TOKEN_LBRACKET,
  TOKEN_RBRACKET,
  // keywords
  TOKEN_ARRAY,
  TOKEN_BEGIN,
  TOKEN_CASE,
  TOKEN_CONST,
  TOKEN_DIV,
  TOKEN_DO,
  TOKEN_ELSE,
  TOKEN_ELSIF,
  TOKEN_END,
  TOKEN_EXIT,
  TOKEN_IF,
  TOKEN_IMPORT,
  TOKEN_IN,
  TOKEN_IS,
  TOKEN_LOOP,
  TOKEN_MOD,
  TOKEN_MODULE,
  TOKEN_NIL,
  TOKEN_OF,
  TOKEN_OR,
  TOKEN_POINTER,
  TOKEN_PROCEDURE,
  TOKEN_RECORD,
  TOKEN_REPEAT,
  TOKEN_RETURN,
  TOKEN_THEN,
  TOKEN_TO,
  TOKEN_TYPE,
  TOKEN_UNTIL,
  TOKEN_VAR,
  TOKEN_WHILE,
  TOKEN_WITH,
} token_kind;

const char *token_kind_str(token_kind token_kind, bool human_readable);

void lexer_init();
void lexer_free();

typedef struct token {
  token_kind kind;
  union {
    uint64_t integer;
    double real;
    char character;
    char *string;
    name *name;
  } value;
} token;

void print_token(token token);

token next_token();

#endif // LEXER_H
