#define _GNU_SOURCE
#include "global.h"
#include "containers.h"
#include "str.h"
#include <stdlib.h>
#include <string.h>

// files

file_t file = {0};

void open_file_fn(const char *filename) {
  if (file.fp) {
    close_file();
  }
  file.fp = fopen(filename, "r");
  file.filename = strdup(filename);
  da_append(&file.location, 1);
}

void open_file_fp(FILE *fp) {
  if (file.fp) {
    close_file();
  }
  file.fp = fp;
  file.filename = NULL;
  da_append(&file.location, 1);
}

void close_file() {
  if (file.fp) {
    fclose(file.fp);
    file.fp = NULL;
  }
  if (file.filename) {
    free(file.filename);
    file.filename = NULL;
  }
  if (file.location.len > 0) {
    free(file.location.data);
    file.location.data = NULL;
    file.location.len = 0;
    file.location.cap = 0;
  }
}

void file_location_add_columns(int n) {
  if (file.location.len == 0) {
    return;
  }
  if (n >= 0) {
    file.location.data[file.location.len - 1] += n;
  } else {
    n = abs(n);
    int m = file.location.len - 1;
    while (file.location.data[m] <= n && 0 < m) {
      n -= file.location.data[m];
      m -= 1;
    }
    assert(n < file.location.data[m]);
    file.location.data[m] -= n;
    file.location.len = m + 1;
  }
}

void file_location_add_line() { da_append(&file.location, 1); }

char *get_current_filename() {
  if (file.filename == NULL) {
    return NULL;
  } else {
    return strdup(file.filename);
  }
}

int get_current_line() { return file.location.len; }

int get_current_column() {
  if (file.location.len > 0) {
    return file.location.data[file.location.len - 1];
  } else {
    return 0;
  }
}

// names

hashmap_string *name_table = NULL;

void name_table_init() {
  if (name_table != NULL) {
    name_table_free();
  }
  name_table = hashmap_string_init(NULL);
  // reserved keywords
  name_table_insert("ARRAY");
  name_table_insert("BEGIN");
  name_table_insert("CASE");
  name_table_insert("CONST");
  name_table_insert("DIV");
  name_table_insert("DO");
  name_table_insert("ELSE");
  name_table_insert("ELSIF");
  name_table_insert("END");
  name_table_insert("EXIT");
  name_table_insert("IF");
  name_table_insert("IMPORT");
  name_table_insert("IN");
  name_table_insert("IS");
  name_table_insert("LOOP");
  name_table_insert("MOD");
  name_table_insert("MODULE");
  name_table_insert("NIL");
  name_table_insert("OF");
  name_table_insert("OR");
  name_table_insert("POINTER");
  name_table_insert("PROCEDURE");
  name_table_insert("RECORD");
  name_table_insert("REPEAT");
  name_table_insert("RETURN");
  name_table_insert("THEN");
  name_table_insert("TO");
  name_table_insert("TYPE");
  name_table_insert("UNTIL");
  name_table_insert("VAR");
  name_table_insert("WHILE");
  name_table_insert("WITH");
  // predefined identifiers
  name_table_insert("ABS");
  name_table_insert("LEN");
  name_table_insert("ASH");
  name_table_insert("LONG");
  name_table_insert("BOOLEAN");
  name_table_insert("LONGINT");
  name_table_insert("CAP");
  name_table_insert("LONGREAL");
  name_table_insert("CHAR");
  name_table_insert("MAX");
  name_table_insert("CHR");
  name_table_insert("MIN");
  name_table_insert("COPY");
  name_table_insert("NEW");
  name_table_insert("DEC");
  name_table_insert("ODD");
  name_table_insert("ENTIER");
  name_table_insert("ORD");
  name_table_insert("EXCL");
  name_table_insert("REAL");
  name_table_insert("FALSE");
  name_table_insert("SET");
  name_table_insert("HALT");
  name_table_insert("SHORT");
  name_table_insert("INC");
  name_table_insert("SHORTINT");
  name_table_insert("INCL");
  name_table_insert("SIZE");
  name_table_insert("INTEGER");
  name_table_insert("TRUE");
}

void name_table_free() {
  hashmap_string_free(name_table, hashmap_value_free_free);
  name_table = NULL;
}

name *name_table_insert(const char *lexeme) {
  name *s = name_table_find(lexeme);
  if (s == NULL) {
    s = strdup(lexeme);
    hashmap_string_insert(name_table, lexeme, s);
  }
  return s;
}

name *name_table_find(const char *lexeme) {
  return (name *)hashmap_string_find(name_table, lexeme);
}

// types

type *type_init(type_kind kind) {
  type *t = malloc(sizeof(type));
  assert(t != NULL);
  t->kind = kind;
  t->name = NULL;
  t->refcount = 1;
  return t;
}

type *type_use(type *type) {
  if (type != NULL) {
    type->refcount += 1;
  }
  return type;
}

void record_field_free(void *value) {
  type *t = (type *)value;
  if (!t) {
    return;
  }
  type_free(t);
}

void type_free(type *type) {
  if (type == NULL) {
    return;
  }
  assert(type->refcount > 0);
  if (--type->refcount == 0) {
    switch (type->kind) {
    case TYPE_ARRAY:
    case TYPE_STRING:
      type_free(type->array.type);
      break;
    case TYPE_RECORD:
      hashmap_string_free(type->record.public_fields, record_field_free);
      hashmap_string_free(type->record.private_fields, record_field_free);
      type_free(type->record.base);
      break;
    case TYPE_POINTER:
      type_free(type->pointer.type);
      break;
    case TYPE_PROCEDURE:
      for (size_t i = 0; i < type->procedure.args.len; i++) {
        type_free(type->procedure.args.data[i]);
      }
      if (type->procedure.args.len > 0) {
        free(type->procedure.args.data);
      }
      if (type->procedure.is_variable.len > 0) {
        free(type->procedure.is_variable.data);
      }
      type_free(type->procedure.return_type);
      break;
    default:
      break;
    }
    free(type);
  }
}

static void type_append(char *buf, type *type) {
  if (type == NULL) {
    str_append(buf, "UNKNOWN");
    return;
  }
  // NOTE: if type has a name, print that; recursive types always have a name,
  //       so this also prevents recursion
  if (type->name != NULL) {
    str_append(buf, "%s", type->name);
    return;
  }
  switch (type->kind) {
  case TYPE_BOOLEAN:
    str_append(buf, "BOOLEAN");
    break;
  case TYPE_STRING:
    str_append(buf, "STRING");
    break;
  case TYPE_CHAR:
    str_append(buf, "CHAR");
    break;
  case TYPE_SHORTINT:
    str_append(buf, "SHORTINT");
    break;
  case TYPE_INTEGER:
    str_append(buf, "INTEGER");
    break;
  case TYPE_LONGINT:
    str_append(buf, "LONGINT");
    break;
  case TYPE_REAL:
    str_append(buf, "REAL");
    break;
  case TYPE_LONGREAL:
    str_append(buf, "LONGREAL");
    break;
  case TYPE_SET:
    str_append(buf, "SET");
    break;
  case TYPE_ARRAY:
    if (type->array.size == -1) {
      str_append(buf, "ARRAY OF ");
    } else {
      str_append(buf, "ARRAY %d OF ", type->array.size);
    }
    type_append(buf, type->array.type);
    break;
  case TYPE_RECORD:
    str_append(buf, "RECORD");
    break;
  case TYPE_POINTER:
    str_append(buf, "POINTER TO ");
    type_append(buf, type->pointer.type);
    break;
  case TYPE_PROCEDURE:
    str_append(buf, "PROCEDURE (");
    for (size_t i = 0; i < type->procedure.args.len; i++) {
      if (i > 0) {
        str_append(buf, "; ");
      }
      if (type->procedure.is_variable.data[i]) {
        str_append(buf, "VAR ");
      }
      type_append(buf, type->procedure.args.data[i]);
    }
    str_append(buf, ")");
    if (type->procedure.return_type != NULL) {
      str_append(buf, ": ");
      type_append(buf, type->procedure.return_type);
    }
    break;
  case TYPE_NIL:
    str_append(buf, "NIL");
    break;
  }
}

const char *type_str(type *type) {
  // NOTE: string buffer is needed since this function can be called N times in
  //       diagnostic and if this would be a static buffer, the last result
  //       would be printed N times
  char *buf = str_buffer();
  type_append(buf, type);
  return buf;
}

// symbols

symbol *symbol_init(name *ident, symbol_kind kind, type *type) {
  symbol *s = malloc(sizeof(symbol));
  assert(s != NULL);
  s->ident = ident;
  s->kind = kind;
  s->type = type;
  s->refcount = 1;
  return s;
}

symbol *symbol_use(symbol *symbol) {
  if (symbol != NULL) {
    symbol->refcount += 1;
  }
  return symbol;
}

void symbol_free(symbol *symbol) {
  if (symbol == NULL) {
    return;
  }
  assert(symbol->refcount > 0);
  if (--symbol->refcount == 0) {
    type_free(symbol->type);
    free(symbol);
  }
}

static const char *symbol_kind_str(symbol *symbol) {
  switch (symbol->kind) {
  case SYMBOL_MODULE:
    return "MODULE";
  case SYMBOL_CONSTANT:
    return "CONSTANT";
  case SYMBOL_TYPE:
    return "TYPE";
  case SYMBOL_VARIABLE:
    return "VARIABLE";
  case SYMBOL_PARAMETER:
    return symbol->parameter.variable ? "VAR PARAMETER" : "PARAMETER";
  case SYMBOL_PROCEDURE:
    return "PROCEDURE";
  }
  return "UNKNOWN";
}

const char *symbol_str(symbol *symbol) {
  if (symbol == NULL) {
    return "UNKNOWN";
  }
  char *buf = str_buffer();
  str_append(buf, "%s %s", symbol_kind_str(symbol), symbol->ident);
  return buf;
}
