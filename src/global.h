#ifndef GLOBAL_H
#define GLOBAL_H

#include "containers.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

// current file information

typedef struct file_t {
  FILE *fp;
  char *filename;
  numbers location;
} file_t;

extern file_t file;

void open_file_fn(const char *filename);
void open_file_fp(FILE *fp);
void close_file();

void file_location_add_columns(int n);
void file_location_add_line();

char *get_current_filename();
int get_current_line();
int get_current_column();

// names

typedef char name;

void name_table_init();
void name_table_free();
name *name_table_insert(const char *lexeme);
name *name_table_find(const char *lexeme);

// types and symbols

typedef enum {
  TYPE_BOOLEAN,
  TYPE_STRING,
  TYPE_CHAR,
  TYPE_SHORTINT,
  TYPE_INTEGER,
  TYPE_LONGINT,
  TYPE_REAL,
  TYPE_LONGREAL,
  TYPE_SET,
  TYPE_ARRAY,
  TYPE_RECORD,
  TYPE_POINTER,
  TYPE_PROCEDURE,
  TYPE_NIL,
  TYPE_VOID // NOTE: return type of proper procedures
} type_kind;

typedef struct types {
  struct type **data;
  size_t len;
  size_t cap;
} types;

typedef struct fields {
  struct field **data;
  size_t len;
  size_t cap;
} fields;

typedef struct field {
  name *ident;
  struct type *type;
  bool private;
  int64_t offset;
} field;

typedef struct type {
  type_kind kind;
  // NOTE: used for type 2 str conversion; NULL for basic and anonymous types
  name *name;

  union {
    struct {
      int size;
      struct type *type;
    } array;
    struct {
      fields fields;
      struct type *base;
      name *declaring_module;
    } record;
    struct {
      struct type *type;
    } pointer;
    struct {
      types args;
      bools is_variable;
      struct type *return_type; // NULL if invalid, TYPE_VOID if none
    } procedure;
  };

  int64_t width;
  int64_t align; // 0 if not computed yet
} type;

const char *type_str(type *type);

type *type_init(type_kind kind);

int64_t align_up(int64_t n, int64_t align);

void record_type_add_field(type *record, name *ident, type *type, bool private);

typedef enum {
  CONSTANT_INVALID,
  CONSTANT_BOOLEAN,
  CONSTANT_INTEGER,
  CONSTANT_REAL,
  CONSTANT_CHAR,
  CONSTANT_STRING,
  CONSTANT_SET
} constant_kind;

typedef struct constant {
  constant_kind kind;
  union {
    int64_t integer;
    double real;
    bool boolean;
    char character;
    char *string;
    uint64_t set;
  } value;
} constant;

typedef enum {
  SYMBOL_MODULE,
  SYMBOL_CONSTANT,
  SYMBOL_TYPE,
  SYMBOL_VARIABLE,
  SYMBOL_PARAMETER,
  SYMBOL_PROCEDURE
} symbol_kind;

typedef struct symbols {
  struct symbol **data;
  size_t len;
  size_t cap;
} symbols;

typedef struct symbol {
  name *ident;
  type *type;
  symbol_kind kind;

  union {
    struct {
      name *name;
    } module;
    constant constant;
    struct {
      bool variable;
    } parameter;
    struct {
      bool assignable;
      bool declared;
      bool predefined;
    } procedure;
  };
} symbol;

const char *symbol_str(symbol *symbol);

symbol *symbol_init(name *ident, symbol_kind kind, type *type);

// global

void global_arena_free();

#endif // GLOBAL_H
