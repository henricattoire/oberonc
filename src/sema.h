#ifndef SEMA_H
#define SEMA_H

#include "containers.h"
#include "global.h"
#include "parser.h"
#include <stdint.h>

typedef struct scope {
  struct scope *parent;
  uint8_t depth;
  hashmap_string *symbol_table;
} scope;

void scope_push();
void scope_pop();

void add_module(name *name);

symbol *lookup(name *ident);
symbol *lookup_current_scope(name *ident);
symbol *lookup_global_scope(name *ident);
symbol *lookup_module_scope(name *prefix, name *ident);
symbol *declare(name *ident, symbol_kind kind);

type *check_copy(ast_node *node);
type *check_halt(ast_node *node);
type *check_new(ast_node *node);

bool evaluate_constant(ast_node *expr, constant *value);

void export_symbol(symbol *symbol);

void analyzer_init();
void analyzer_free();

void sort_modules(ast_nodes *modules);

bool is_equal_type(type *a, type *b);

// semantic analyzer functions

void analyze_modules(ast_nodes *modules);

void analyze_module(ast_node *module);
void analyze_import(ast_node *node);
void analyze_declaration(ast_node *node);
void analyze_stmt(ast_node *stmt);
void analyze_expr(ast_node *expr);
void analyze_designator(ast_node *node);

#endif // SEMA_H
