#include "sema.h"
#include "diagnostic.h"
#include "global.h"
#include <math.h>
#include <stdarg.h>
#include <string.h>

typedef struct module {
  name *name;
  hashmap_string *exported_symbol_table;
} module;

typedef enum { FORWARD_REF_POINTER, FORWARD_REF_PROCEDURE } forward_ref_kind;

typedef struct forward_ref {
  forward_ref_kind kind;
  uint8_t depth;
  union {
    struct {
      name *name;
      type *type;
    } pointer;
    symbol *procedure;
  };
  ast_node *node;
} forward_ref;

typedef struct forward_refs {
  forward_ref **data;
  size_t len;
  size_t cap;
} forward_refs;

typedef struct analyzer_ctx {
  // scope and modules
  scope *global_scope;
  scope *current_scope;
  module *current_module;
  hashmap_string *modules;
  hashmap_string *predefined_procedures;
  bool panic;
  // meta information used during analysis
  symbol *current_procedure;
  bool current_procedure_has_return;
  bool inside_loop;
  forward_refs pending_forward_refs;
} analyzer_ctx;

analyzer_ctx analyzer = {0};

void analyzer_diagnostic(diagnostic_kind kind, ast_node *node, const char *fmt,
                         ...) {
  if (!analyzer.panic) {
    char msg[512];
    // format message
    va_list args;
    va_start(args, fmt);
    vsnprintf(msg, sizeof(msg), fmt, args);
    va_end(args);

    add_diagnostic(msg, node->filename, node->line, node->column, kind,
                   DIAGNOSTIC_STAGE_ANALYZER);
    analyzer.panic = kind == DIAGNOSTIC_ERROR;
  }
}

// utility functions

scope *scope_init() {
  scope *scp = malloc(sizeof(scope));
  assert(scp != NULL);
  scp->parent = NULL;
  scp->depth = 0;
  scp->symbol_table = hashmap_string_init(NULL);
  return scp;
}

void scope_free(scope *scope, bool free_parent) {
  hashmap_string_free(scope->symbol_table, hashmap_value_free_none);
  if (free_parent && scope->parent) {
    scope_free(scope->parent, true);
  }
  free(scope);
}

void scope_push() {
  scope *scp = scope_init();
  scp->parent = analyzer.current_scope;
  if (scp->parent != NULL) {
    scp->depth = scp->parent->depth + 1;
  }
  analyzer.current_scope = scp;
}

void scope_pop() {
  if (analyzer.current_scope != NULL) {
    scope *scp = analyzer.current_scope;
    analyzer.current_scope = scp->parent;
    scope_free(scp, false);
  }
}

void add_module(name *name) {
  module *m = malloc(sizeof(module));
  assert(m != NULL);
  m->name = name;
  m->exported_symbol_table = hashmap_string_init(NULL);
  hashmap_string_insert(analyzer.modules, name, m);
  if (analyzer.current_module != NULL) {
    assert(hashmap_string_find(analyzer.modules,
                               analyzer.current_module->name) != NULL);
  }
  analyzer.current_module = m;
}

void module_free(void *value) {
  module *m = (module *)value;
  if (!m) {
    return;
  }
  hashmap_string_free(m->exported_symbol_table, hashmap_value_free_none);
  free(m);
  m = NULL;
}

void declare_basic_type(const char *str, type_kind kind) {
  symbol *sym = declare(name_table_find(str), SYMBOL_TYPE);
  sym->type = type_init(kind);
  sym->type->name = name_table_find(str);
}

void declare_boolean_constant(const char *str, bool value) {
  symbol *sym = declare(name_table_find(str), SYMBOL_CONSTANT);
  sym->type = type_init(TYPE_BOOLEAN);
  sym->type->name = name_table_find(str);
  sym->constant.kind = CONSTANT_BOOLEAN;
  sym->constant.value.boolean = value;
}

void declare_predefined_procedure(const char *str,
                                  type *(*check)(ast_node *node)) {
  symbol *sym = declare(name_table_find(str), SYMBOL_PROCEDURE);
  sym->procedure.assignable = false;
  sym->procedure.declared = true;
  sym->procedure.predefined = true;
  hashmap_string_insert(analyzer.predefined_procedures, str, check);
}

void analyzer_init() {
  assert(analyzer.global_scope == NULL && analyzer.current_scope == NULL);
  // modules
  analyzer.modules = hashmap_string_init(NULL);
  analyzer.current_module = NULL;
  // push global scope and add predefined indentifiers
  scope_push();
  analyzer.global_scope = analyzer.current_scope;
  // basic types
  declare_basic_type("BOOLEAN", TYPE_BOOLEAN);
  declare_basic_type("CHAR", TYPE_CHAR);
  declare_basic_type("SHORTINT", TYPE_SHORTINT);
  declare_basic_type("INTEGER", TYPE_INTEGER);
  declare_basic_type("LONGINT", TYPE_LONGINT);
  declare_basic_type("REAL", TYPE_REAL);
  declare_basic_type("LONGREAL", TYPE_LONGREAL);
  declare_basic_type("SET", TYPE_SET);
  // constants
  declare_boolean_constant("TRUE", true);
  declare_boolean_constant("FALSE", false);
  // procedures
  analyzer.predefined_procedures = hashmap_string_init(NULL);
  declare_predefined_procedure("COPY", check_copy);
  declare_predefined_procedure("HALT", check_halt);
  declare_predefined_procedure("NEW", check_new);
  // add precompiled modules
  // TODO: implement
  analyzer.current_procedure = NULL;
  analyzer.current_procedure_has_return = false;
  analyzer.inside_loop = false;
  analyzer.pending_forward_refs = (forward_refs){0};
  analyzer.panic = false;
}

void analyzer_free() {
  // scope and modules
  hashmap_string_free(analyzer.modules, module_free);
  analyzer.modules = NULL;
  hashmap_string_free(analyzer.predefined_procedures, hashmap_value_free_none);
  analyzer.predefined_procedures = NULL;
  analyzer.current_module = NULL;
  scope_free(analyzer.current_scope, true);
  analyzer.global_scope = NULL;
  analyzer.current_scope = NULL;
  analyzer.panic = false;
  // meta information used during analysis
  analyzer.current_procedure = NULL;
  analyzer.current_procedure_has_return = false;
  analyzer.inside_loop = false;
  for (size_t i = 0; i < analyzer.pending_forward_refs.len; i++) {
    free(analyzer.pending_forward_refs.data[i]);
  }
  if (analyzer.pending_forward_refs.data) {
    free(analyzer.pending_forward_refs.data);
  }
  analyzer.pending_forward_refs = (forward_refs){0};
}

type *get_basic_type(type_kind type) {
  symbol *sym = NULL;
  switch (type) {
  case TYPE_BOOLEAN:
    sym = lookup_global_scope(name_table_find("BOOLEAN"));
    break;
  case TYPE_CHAR:
    sym = lookup_global_scope(name_table_find("CHAR"));
    break;
  case TYPE_SHORTINT:
    sym = lookup_global_scope(name_table_find("SHORTINT"));
    break;
  case TYPE_INTEGER:
    sym = lookup_global_scope(name_table_find("INTEGER"));
    break;
  case TYPE_LONGINT:
    sym = lookup_global_scope(name_table_find("LONGINT"));
    break;
  case TYPE_REAL:
    sym = lookup_global_scope(name_table_find("REAL"));
    break;
  case TYPE_LONGREAL:
    sym = lookup_global_scope(name_table_find("LONGREAL"));
    break;
  case TYPE_SET:
    sym = lookup_global_scope(name_table_find("SET"));
    break;
  case TYPE_NIL:
  default:
    break;
  }
  assert(sym != NULL);
  return sym->type;
}

type *get_numeric_type(ast_node *node, bool force_real) {
  ast_node *lhs = node->binary.lhs;
  ast_node *rhs = node->binary.rhs;
  assert(lhs->sema.type != NULL);
  type_kind kind = lhs->sema.type->kind;
  if (rhs != NULL && rhs->sema.type != NULL) {
    kind = (type_kind)(fmax(kind, rhs->sema.type->kind));
  }
  if (force_real) {
    kind = (type_kind)(fmax(TYPE_REAL, kind));
  }
  return get_basic_type(kind);
}

symbol *lookup(name *ident) {
  scope *current_scope = analyzer.current_scope;
  symbol *sym = NULL;
  while (sym == NULL && current_scope != NULL && ident != NULL) {
    sym = (symbol *)hashmap_string_find(current_scope->symbol_table, ident);
    current_scope = current_scope->parent;
  }
  return sym;
}

symbol *lookup_current_scope(name *ident) {
  symbol *sym = NULL;
  if (analyzer.current_scope != NULL && ident != NULL) {
    sym = (symbol *)hashmap_string_find(analyzer.current_scope->symbol_table,
                                        ident);
  }
  return sym;
}

symbol *lookup_global_scope(name *ident) {
  symbol *sym = NULL;
  if (analyzer.global_scope != NULL && ident != NULL) {
    sym = (symbol *)hashmap_string_find(analyzer.global_scope->symbol_table,
                                        ident);
  }
  return sym;
}

symbol *lookup_module_scope(name *prefix, name *ident) {
  symbol *sym = NULL;
  module *mod = NULL;
  if (prefix != NULL) {
    mod = (module *)hashmap_string_find(analyzer.modules, prefix);
  }
  if (mod != NULL && ident != NULL) {
    sym = (symbol *)hashmap_string_find(mod->exported_symbol_table, ident);
  }
  return sym;
}

symbol *lookup_qualident(ast_node *node) {
  symbol *sym = NULL;
  if (node->qualident.prefix == NULL) {
    sym = lookup(node->qualident.ident);
  } else {
    symbol *mod = lookup(node->qualident.prefix);
    if (mod != NULL && mod->kind == SYMBOL_MODULE) {
      sym = lookup_module_scope(mod->module.name, node->qualident.ident);
    }
  }
  return sym;
}

symbol *declare(name *ident, symbol_kind kind) {
  assert(ident != NULL && analyzer.current_scope != NULL);
  symbol *sym = symbol_init(ident, kind, NULL);
  hashmap_string_insert(analyzer.current_scope->symbol_table, sym->ident, sym);
  return sym;
}

void declare_parameters(ast_node *parameters, type *t) {
  for (size_t i = 0; i < parameters->formal_parameters.parameters.len; i++) {
    ast_node *parameter = parameters->formal_parameters.parameters.data[i];
    if (lookup_current_scope(parameter->formal_parameter.ident) != NULL) {
      analyzer_diagnostic(DIAGNOSTIC_ERROR, parameter,
                          "duplicate parameter '%s'",
                          parameter->formal_parameter.ident);
      continue;
    }
    symbol *param =
        declare(parameter->formal_parameter.ident, SYMBOL_PARAMETER);
    param->type = t->procedure.args.data[i];
    param->parameter.variable = parameter->formal_parameter.variable;
  }
}

void export_symbol(symbol *symbol) {
  assert(symbol != NULL && analyzer.current_module != NULL);
  hashmap_string_insert(analyzer.current_module->exported_symbol_table,
                        symbol->ident, symbol);
}

bool visit_module(ast_node *v, ast_nodes *original, ast_nodes *visiting,
                  ast_nodes *result) {
  // check for cycle
  if (da_index_of(visiting, v, da_pointer_eq) >= 0) {
    return false;
  }
  // mark module as visiting
  da_append(visiting, v);
  for (size_t i = 0; i < original->len; i++) {
    ast_node *m = original->data[i];
    // find out if m is imported by v
    bool imported = false;
    for (size_t j = 0; j < v->module.imports.len; j++) {
      if (m->module.ident == v->module.imports.data[j]->import.module) {
        imported = true;
        break;
      }
    }
    // skip if not imported (i.e. no edge)
    if (!imported) {
      continue;
    }
    // skip if already visited
    if (da_index_of(result, m, da_pointer_eq) >= 0) {
      continue;
    }
    if (!visit_module(m, original, visiting, result)) {
      return false;
    }
  }
  // mark module as visited
  int i = da_index_of(visiting, v, da_pointer_eq);
  visiting->data[i] = NULL;
  da_append(result, v);
  return true;
}

void sort_modules(ast_nodes *modules) {
  // topological ordering based on imports
  ast_nodes result = {0};
  ast_nodes visiting = {0};
  for (size_t i = 0; i < modules->len; i++) {
    ast_node *module = modules->data[i];
    // skip if already visited
    if (da_index_of(&result, module, da_pointer_eq) >= 0) {
      continue;
    }
    if (!visit_module(module, modules, &visiting, &result)) {
      analyzer_diagnostic(DIAGNOSTIC_ERROR, module,
                          "module '%s' has cyclic import",
                          module->module.ident);
      break;
    }
  }
  // order modules
  if (result.len == modules->len) {
    for (size_t i = 0; i < modules->len; i++) {
      modules->data[i] = result.data[i];
    }
  }
  if (result.data) {
    free(result.data);
  }
  if (visiting.data) {
    free(visiting.data);
  }
}

forward_ref *add_forward_ref(forward_ref_kind kind, ast_node *node) {
  assert(analyzer.current_scope != NULL);
  forward_ref *ref = (forward_ref *)malloc(sizeof(forward_ref));
  ref->kind = kind;
  ref->depth = analyzer.current_scope->depth;
  ref->node = node;
  da_append(&analyzer.pending_forward_refs, ref);
  return ref;
}

bool is_pointer_base_type(type *t) {
  return t != NULL && (t->kind == TYPE_RECORD || t->kind == TYPE_ARRAY);
}

void resolve_pending_forward_refs(bool only_pointers) {
  assert(analyzer.current_scope != NULL);
  forward_refs *refs = &analyzer.pending_forward_refs;
  size_t j = 0;
  for (size_t i = 0; i < refs->len; i++) {
    forward_ref *ref = refs->data[i];
    if (ref->depth != analyzer.current_scope->depth) {
      refs->data[j++] = ref;
      continue;
    }
    if (only_pointers && ref->kind != FORWARD_REF_POINTER) {
      refs->data[j++] = ref;
      continue;
    }
    symbol *sym = NULL;
    switch (ref->kind) {
    case FORWARD_REF_POINTER:
      sym = lookup_current_scope(ref->pointer.name);
      if (sym == NULL || sym->kind != SYMBOL_TYPE) {
        analyzer_diagnostic(
            DIAGNOSTIC_ERROR, ref->node,
            "pointer forward reference must be declared in same scope");
      } else {
        ref->pointer.type->pointer.type = sym->type;
        if (sym->type != NULL && !is_pointer_base_type(sym->type)) {
          analyzer_diagnostic(DIAGNOSTIC_ERROR, ref->node,
                              "pointer base type must be a record or array");
        }
      }
      break;
    case FORWARD_REF_PROCEDURE:
      sym = ref->procedure;
      if (!sym->procedure.declared) {
        analyzer_diagnostic(
            DIAGNOSTIC_ERROR, ref->node,
            "procedure forward reference must be declared in same scope");
      }
      break;
    }
    free(ref);
  }
  refs->len = j;
  analyzer.panic = false;
}

bool completes_forward_declaration_procedure(symbol *s, ast_node *n) {
  return s->kind == SYMBOL_PROCEDURE && !s->procedure.declared &&
         n->kind == AST_NODE_DECLARATION &&
         n->declaration.kind == AST_DECLARATION_PROCEDURE;
}

bool evaluate_literal(ast_node *node, constant *value) {
  switch (node->literal.kind) {
  case AST_LITERAL_INTEGER:
    value->kind = CONSTANT_INTEGER;
    value->value.integer = node->literal.value.integer;
    return true;
    break;
  case AST_LITERAL_REAL:
    value->kind = CONSTANT_REAL;
    value->value.real = node->literal.value.real;
    return true;
    break;
  case AST_LITERAL_CHAR:
    value->kind = CONSTANT_CHAR;
    value->value.character = node->literal.value.character;
    return true;
    break;
  case AST_LITERAL_STRING:
    value->kind = CONSTANT_STRING;
    // NOTE: pointer copy is enough as long as AST node stays alive
    value->value.string = node->literal.value.string;
    return true;
    break;
  case AST_LITERAL_NIL:
    // N/A
    return false;
    break;
  }
  return false;
}

int64_t to_int64(constant *c) {
  int64_t res = 0;
  switch (c->kind) {
  case CONSTANT_CHAR:
    res = (unsigned char)c->value.character;
    break;
  case CONSTANT_INTEGER:
    res = c->value.integer;
    break;
  default:
    assert(false);
    break;
  }
  return res;
}

double to_double(constant *c) {
  if (c->kind == CONSTANT_INTEGER) {
    return (double)c->value.integer;
  } else {
    return c->value.real;
  }
}

int compare_constants(constant *lhs, constant *rhs) {
  // NOTE: return value behaves similar to strcmp for numbers; set and boolean
  //       return value is 0 or 1 since it is exclusively used to test equality
  if (lhs->kind == CONSTANT_STRING) {
    return strcmp(lhs->value.string, rhs->value.string);
  } else if (lhs->kind == CONSTANT_SET) {
    return lhs->value.set != rhs->value.set;
  } else if (lhs->kind == CONSTANT_BOOLEAN) {
    return lhs->value.boolean != rhs->value.boolean;
  } else if (lhs->kind == CONSTANT_REAL || rhs->kind == CONSTANT_REAL) {
    double l = to_double(lhs), r = to_double(rhs);
    return (l > r) - (l < r);
  } else {
    int64_t l = to_int64(lhs), r = to_int64(rhs);
    return (l > r) - (l < r);
  }
}

bool is_set_element(constant *c) {
  return c->kind == CONSTANT_INTEGER && 0 <= c->value.integer &&
         c->value.integer < 64;
}

bool evaluate_oper(constant *lhs, ast_operator_kind oper, constant *rhs,
                   constant *result) {
  switch (oper) {
  case AST_OPERATOR_NEG:
    result->kind = CONSTANT_BOOLEAN;
    result->value.boolean = !lhs->value.boolean;
    return true;
  case AST_OPERATOR_OR:
    result->kind = CONSTANT_BOOLEAN;
    result->value.boolean = lhs->value.boolean || rhs->value.boolean;
    return true;
  case AST_OPERATOR_AND:
    result->kind = CONSTANT_BOOLEAN;
    result->value.boolean = lhs->value.boolean && rhs->value.boolean;
    return true;
    break;
  case AST_OPERATOR_MIN:
    if (rhs == NULL) {
      if (lhs->kind == CONSTANT_SET) {
        result->kind = CONSTANT_SET;
        result->value.set = ~lhs->value.set;
      } else if (lhs->kind == CONSTANT_INTEGER) {
        result->kind = CONSTANT_INTEGER;
        result->value.integer = -lhs->value.integer;
      } else if (lhs->kind == CONSTANT_REAL) {
        result->kind = CONSTANT_REAL;
        result->value.real = -lhs->value.real;
      }
    } else {
      if (lhs->kind == CONSTANT_SET) {
        result->kind = CONSTANT_SET;
        result->value.set = lhs->value.set & ~rhs->value.set;
      } else if (lhs->kind == CONSTANT_INTEGER &&
                 rhs->kind == CONSTANT_INTEGER) {
        result->kind = CONSTANT_INTEGER;
        // FIXME: integer overflow; also for +, *
        result->value.integer = lhs->value.integer - rhs->value.integer;
      } else if (lhs->kind == CONSTANT_REAL || rhs->kind == CONSTANT_REAL) {
        result->kind = CONSTANT_REAL;
        result->value.real = to_double(lhs) - to_double(rhs);
      }
    }
    return true;
    break;
  case AST_OPERATOR_PLUS:
    if (lhs->kind == CONSTANT_SET) {
      result->kind = CONSTANT_SET;
      result->value.set = lhs->value.set | rhs->value.set;
    } else if (lhs->kind == CONSTANT_INTEGER && rhs->kind == CONSTANT_INTEGER) {
      result->kind = CONSTANT_INTEGER;
      result->value.integer = lhs->value.integer + rhs->value.integer;
    } else if (lhs->kind == CONSTANT_REAL || rhs->kind == CONSTANT_REAL) {
      result->kind = CONSTANT_REAL;
      result->value.real = to_double(lhs) + to_double(rhs);
    }
    return true;
  case AST_OPERATOR_MUL:
    if (lhs->kind == CONSTANT_SET) {
      result->kind = CONSTANT_SET;
      result->value.set = lhs->value.set & rhs->value.set;
    } else if (lhs->kind == CONSTANT_INTEGER && rhs->kind == CONSTANT_INTEGER) {
      result->kind = CONSTANT_INTEGER;
      result->value.integer = lhs->value.integer * rhs->value.integer;
    } else if (lhs->kind == CONSTANT_REAL || rhs->kind == CONSTANT_REAL) {
      result->kind = CONSTANT_REAL;
      result->value.real = to_double(lhs) * to_double(rhs);
    }
    return true;
  case AST_OPERATOR_DIV:
    if (lhs->kind == CONSTANT_SET) {
      result->kind = CONSTANT_SET;
      result->value.set = lhs->value.set ^ rhs->value.set;
    } else {
      if (to_double(rhs) == 0.0) {
        return false;
      }
      result->kind = CONSTANT_REAL;
      result->value.real = to_double(lhs) / to_double(rhs);
    }
    return true;
    break;
  case AST_OPERATOR_INT_DIV:
    if (rhs->value.integer == 0) {
      return false;
    }
    result->kind = CONSTANT_INTEGER;
    result->value.integer = lhs->value.integer / rhs->value.integer;
    return true;
    break;
  case AST_OPERATOR_MOD:
    if (rhs->value.integer == 0) {
      return false;
    }
    result->kind = CONSTANT_INTEGER;
    result->value.integer = lhs->value.integer % rhs->value.integer;
    return true;
    break;
  case AST_OPERATOR_EQ:
    result->kind = CONSTANT_BOOLEAN;
    result->value.boolean = compare_constants(lhs, rhs) == 0;
    return true;
  case AST_OPERATOR_NEQ:
    result->kind = CONSTANT_BOOLEAN;
    result->value.boolean = compare_constants(lhs, rhs) != 0;
    return true;
  case AST_OPERATOR_LT:
    result->kind = CONSTANT_BOOLEAN;
    result->value.boolean = compare_constants(lhs, rhs) < 0;
    return true;
  case AST_OPERATOR_LE:
    result->kind = CONSTANT_BOOLEAN;
    result->value.boolean = compare_constants(lhs, rhs) <= 0;
    return true;
  case AST_OPERATOR_GT:
    result->kind = CONSTANT_BOOLEAN;
    result->value.boolean = compare_constants(lhs, rhs) > 0;
    return true;
  case AST_OPERATOR_GE:
    result->kind = CONSTANT_BOOLEAN;
    result->value.boolean = compare_constants(lhs, rhs) >= 0;
    return true;
  case AST_OPERATOR_IN:
    if (!is_set_element(lhs)) {
      return false;
    }
    result->kind = CONSTANT_BOOLEAN;
    result->value.boolean = (rhs->value.set >> lhs->value.integer) & 1;
    return true;
  case AST_OPERATOR_IS:
  case AST_OPERATOR_RANGE:
    // N/A
    break;
  default:
    break;
  }
  return false;
}

bool is_range(ast_node *node) {
  return node->kind == AST_NODE_BINARY &&
         node->binary.oper == AST_OPERATOR_RANGE;
}

bool evaluate_set(ast_node *node, constant *value) {
  uint64_t set = 0;
  for (size_t i = 0; i < node->set.elements.len; i++) {
    ast_node *element = node->set.elements.data[i];
    constant lo = {0}, hi = {0};
    if (is_range(element)) {
      if (!evaluate_constant(element->binary.lhs, &lo) ||
          !evaluate_constant(element->binary.rhs, &hi)) {
        return false;
      }
    } else {
      if (!evaluate_constant(element, &lo)) {
        return false;
      }
      hi = lo;
    }
    if (!is_set_element(&lo) || !is_set_element(&hi)) {
      return false;
    }
    for (int64_t j = lo.value.integer; j <= hi.value.integer; j++) {
      set |= (uint64_t)1 << j;
    }
  }
  value->kind = CONSTANT_SET;
  value->value.set = set;
  return true;
}

bool evaluate_constant(ast_node *expr, constant *value) {
  if (expr->sema.type == NULL) {
    return false;
  }
  switch (expr->kind) {
  case AST_NODE_LITERAL:
    return evaluate_literal(expr, value);
    break;
  case AST_NODE_DESIGNATOR: {
    symbol *sym = expr->sema.symbol;
    // TODO: allow MIN() and MAX() predefined procedures
    if (sym == NULL || sym->kind != SYMBOL_CONSTANT ||
        sym->constant.kind == CONSTANT_INVALID) {
      return false;
    }
    value->kind = sym->constant.kind;
    value->value = sym->constant.value;
    return true;
    break;
  }
  case AST_NODE_UNARY: {
    constant lhs = {0};
    return evaluate_constant(expr->binary.lhs, &lhs) &&
           evaluate_oper(&lhs, expr->binary.oper, NULL, value);
    break;
  }
  case AST_NODE_BINARY: {
    constant lhs = {0}, rhs = {0};
    return evaluate_constant(expr->binary.lhs, &lhs) &&
           evaluate_constant(expr->binary.rhs, &rhs) &&
           evaluate_oper(&lhs, expr->binary.oper, &rhs, value);
    break;
  }
  case AST_NODE_SET:
    return evaluate_set(expr, value);
    break;
  default:
    break;
  }
  return false;
}

bool evaluate_constant_expr(ast_node *expr, constant *value) {
  analyze_expr(expr);
  return evaluate_constant(expr, value);
}

bool record_type_has_field(type *t, name *ident) {
  for (size_t i = 0; i < t->record.fields.len; i++) {
    if (strcmp(t->record.fields.data[i]->ident, ident) == 0) {
      return true;
    }
  }
  return false;
}

type *get_type(ast_node *node, bool forward_ref_allowed) {
  type *result = NULL;
  if (node == NULL) { // record without base type
    return result;
  }
  switch (node->type.kind) {
  case AST_TYPE_QUALIDENT: {
    symbol *sym = lookup_qualident(node->type.qualident);
    if (sym == NULL && !forward_ref_allowed) {
      analyzer_diagnostic(DIAGNOSTIC_ERROR, node, "unknown type");
      return NULL;
    }
    if (sym != NULL && sym->kind != SYMBOL_TYPE) {
      analyzer_diagnostic(DIAGNOSTIC_ERROR, node, "expected a type");
      return NULL;
    }
    if (sym != NULL && sym->type == NULL && !forward_ref_allowed) {
      analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                          "invalid or recursive type '%s'", sym->ident);
      return NULL;
    }
    if (sym != NULL) {
      result = sym->type;
    }
    break;
  }
  case AST_TYPE_ARRAY: {
    type *element = get_type(node->type.array.type, false);
    // invalid element type
    if (element == NULL) {
      return NULL;
    }
    // open array
    if (node->type.array.sizes.len == 0) {
      result = type_init(TYPE_ARRAY);
      result->array.size = -1;
      result->array.type = element;
      break;
    }
    // NOTE: loop from innermost to outermost array
    size_t i = node->type.array.sizes.len - 1;
    while (true) {
      ast_node *expr = node->type.array.sizes.data[i];
      constant c = {0};
      if (!evaluate_constant_expr(expr, &c) || c.kind != CONSTANT_INTEGER ||
          c.value.integer <= 0) {
        analyzer_diagnostic(DIAGNOSTIC_ERROR, expr,
                            "array size must be a constant positive integer");
        return NULL;
      }
      result = type_init(TYPE_ARRAY);
      result->array.size = c.value.integer;
      result->array.type = element;
      result->width = result->array.size * element->width;
      result->align = element->align;
      element = result;
      if (i == 0) {
        break;
      }
      i--;
    }
    break;
  }
  case AST_TYPE_RECORD: {
    result = type_init(TYPE_RECORD);
    result->record.declaring_module = analyzer.current_module->name;
    result->record.base = get_type(node->type.record.base_type, false);
    if (node->type.record.base_type != NULL && result->record.base == NULL) {
      return NULL;
    }
    if (result->record.base != NULL &&
        result->record.base->kind != TYPE_RECORD) {
      analyzer_diagnostic(DIAGNOSTIC_ERROR, node->type.record.base_type,
                          "record base type must be a record");
      return NULL;
    }
    // NOTE: fields of the base type come first, including its padding
    if (result->record.base != NULL) {
      result->width = result->record.base->width;
      result->align = result->record.base->align;
    } else {
      result->width = 0;
      result->align = 1;
    }
    result->record.fields = (fields){0};
    for (size_t i = 0; i < node->type.record.fields.len; i++) {
      ast_node *field = node->type.record.fields.data[i];
      ast_node *ident = field->field.identdef;
      type *field_type = get_type(field->field.type, false);
      if (field_type == NULL) {
        return NULL;
      }
      name *field_name = ident->identdef.ident;
      // NOTE: a field may shadow a field of the base type
      if (record_type_has_field(result, field_name)) {
        analyzer_diagnostic(DIAGNOSTIC_ERROR, ident, "duplicate field '%s'",
                            field_name);
        return NULL;
      }
      record_type_add_field(result, field_name, field_type,
                            !ident->identdef.exported);
    }
    result->width = align_up(result->width, result->align);
    break;
  }
  case AST_TYPE_POINTER: {
    result = type_init(TYPE_POINTER);
    result->pointer.type = get_type(node->type.pointer, true);
    if (result->pointer.type == NULL) {
      ast_node *target = node->type.pointer;
      if (target->type.kind != AST_TYPE_QUALIDENT ||
          target->type.qualident->qualident.prefix != NULL) {
        analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                            "pointer forward reference must be an identifier "
                            "declared in the same scope");
        return NULL;
      }
      forward_ref *ref = add_forward_ref(FORWARD_REF_POINTER, node);
      ref->pointer.type = result;
      ref->pointer.name = node->type.pointer->type.qualident->qualident.ident;
    } else if (!is_pointer_base_type(result->pointer.type)) {
      analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                          "pointer base type must be a record or array");
      return NULL;
    }
    break;
  }
  case AST_TYPE_PROCEDURE: {
    result = type_init(TYPE_PROCEDURE);
    result->procedure.args = (types){0};
    result->procedure.is_variable = (bools){0};
    ast_nodes *parameters = &node->type.procedure->formal_parameters.parameters;
    for (size_t i = 0; i < parameters->len; i++) {
      ast_node *parameter = parameters->data[i];
      da_append(&result->procedure.args,
                get_type(parameter->formal_parameter.type, false));
      da_append(&result->procedure.is_variable,
                parameter->formal_parameter.variable);
    }
    ast_node *return_type = node->type.procedure->formal_parameters.return_type;
    result->procedure.return_type = return_type != NULL
                                        ? get_type(return_type, false)
                                        : type_init(TYPE_VOID);
    break;
  }
  default:
    break;
  }
  return result;
}

name *maybe_get_field(ast_nodes selectors, size_t i) {
  if (i >= selectors.len) {
    return NULL;
  }
  ast_node *node = selectors.data[i];
  if (node->kind != AST_NODE_SELECTOR_FIELD) {
    return NULL;
  }
  return node->selector_field.ident;
}

type *maybe_deref(type *type) {
  if (type->kind == TYPE_POINTER) {
    return type->pointer.type;
  } else {
    return type;
  }
}

bool verify_symbol(ast_node *node, symbol_kind kind) {
  return node->sema.symbol != NULL && node->sema.symbol->kind == kind;
}

bool verify_type(ast_node *node, type_kind min, type_kind max) {
  return node->sema.type != NULL && min <= node->sema.type->kind &&
         node->sema.type->kind <= max;
}

bool verify_operands_type_nullable(ast_node *node, type_kind kind) {
  assert(kind == TYPE_POINTER || kind == TYPE_PROCEDURE);
  ast_node *lhs = node->binary.lhs;
  ast_node *rhs = node->binary.rhs;
  if (!verify_type(lhs, kind, kind) && !verify_type(lhs, TYPE_NIL, TYPE_NIL)) {
    return false;
  }
  if (!verify_type(rhs, kind, kind) && !verify_type(rhs, TYPE_NIL, TYPE_NIL)) {
    return false;
  }
  return true;
}

bool verify_operands_type(ast_node *node, type_kind min, type_kind max,
                          bool allow_unary) {
  ast_node *lhs = node->binary.lhs;
  ast_node *rhs = node->binary.rhs;
  if (!verify_type(lhs, min, max)) {
    return false;
  }
  if (rhs == NULL) {
    return allow_unary;
  }
  if (!verify_type(rhs, min, max)) {
    return false;
  }
  return true;
}

bool verify_operands_array_type(ast_node *node, type_kind kind) {
  ast_node *lhs = node->binary.lhs;
  ast_node *rhs = node->binary.rhs;
  if (!verify_type(lhs, TYPE_ARRAY, TYPE_ARRAY) &&
      !verify_type(lhs, TYPE_STRING, TYPE_STRING)) {
    return false;
  }
  if (!verify_type(rhs, TYPE_ARRAY, TYPE_ARRAY) &&
      !verify_type(rhs, TYPE_STRING, TYPE_STRING)) {
    return false;
  }
  return lhs->sema.type->array.type->kind == kind &&
         rhs->sema.type->array.type->kind == kind;
}

bool is_dynamic_type(ast_node *v) {
  if (v->sema.type == NULL) {
    return false;
  }
  switch (v->sema.type->kind) {
  case TYPE_POINTER:
    // v is a pointer
    return true;
    break;
  case TYPE_RECORD:
    // v is a variable parameter of record type
    return verify_symbol(v, SYMBOL_PARAMETER) &&
           v->sema.symbol->parameter.variable;
    break;
  default:
    break;
  }
  return false;
}

bool is_open_array(type *t) {
  return t != NULL && t->kind == TYPE_ARRAY && t->array.size == -1;
}

bool is_equal_parameter_type(type *a, type *b) {
  // NOTE: open arrays of equal type are considered equal when comparing
  //       procedures
  if (is_open_array(a) && is_open_array(b)) {
    return is_equal_parameter_type(a->array.type, b->array.type);
  }
  return is_equal_type(a, b);
}

bool is_equal_type(type *a, type *b) {
  if (a == NULL || b == NULL) {
    return false;
  }
  if (a == b) {
    return true;
  }
  if (a->kind != b->kind) {
    return false;
  }
  switch (a->kind) {
  case TYPE_ARRAY:
    return a->array.size != -1 && a->array.size == b->array.size &&
           is_equal_type(a->array.type, b->array.type);
    break;
  case TYPE_RECORD:
    return false;
    break;
  case TYPE_POINTER:
    return is_equal_type(a->pointer.type, b->pointer.type);
    break;
  case TYPE_PROCEDURE:
    if (a->procedure.args.len != b->procedure.args.len) {
      return false;
    }
    assert(a->procedure.args.len == a->procedure.is_variable.len);
    assert(b->procedure.args.len == b->procedure.is_variable.len);
    for (size_t i = 0; i < a->procedure.args.len; i++) {
      if (!is_equal_parameter_type(a->procedure.args.data[i],
                                   b->procedure.args.data[i])) {
        return false;
      }
      if (a->procedure.is_variable.data[i] !=
          b->procedure.is_variable.data[i]) {
        return false;
      }
    }
    return is_equal_type(a->procedure.return_type, b->procedure.return_type);
    break;
  default:
    break;
  }
  return true;
}

bool is_extension_of(type *t, type *t0) {
  if (t == NULL || t0 == NULL) {
    return false;
  }
  t = maybe_deref(t);
  if (t == NULL || t->kind != TYPE_RECORD) {
    return false;
  }
  t0 = maybe_deref(t0);
  if (t0 == NULL || t0->kind != TYPE_RECORD) {
    return false;
  }
  type *current_type = t;
  while (current_type) {
    assert(current_type->kind == TYPE_RECORD);
    if (current_type == t0) {
      return true;
    }
    current_type = current_type->record.base;
  }
  return false;
}

bool is_assignment_compatible(type *dst, type *src) {
  if (dst == NULL || src == NULL) {
    return false;
  }
  if (dst == src) {
    return true;
  }
  if (TYPE_SHORTINT <= dst->kind && dst->kind <= TYPE_LONGREAL &&
      TYPE_SHORTINT <= src->kind && src->kind <= TYPE_LONGREAL) {
    return src->kind <= dst->kind;
  }
  if (dst->kind == TYPE_RECORD && src->kind == TYPE_RECORD) {
    return is_extension_of(src, dst);
  }
  if (dst->kind == TYPE_POINTER && src->kind == TYPE_POINTER &&
      is_extension_of(src, dst)) {
    return true;
  }
  if (src->kind == TYPE_NIL &&
      (dst->kind == TYPE_POINTER || dst->kind == TYPE_PROCEDURE)) {
    return true;
  }
  if (src->kind == TYPE_STRING && dst->kind == TYPE_ARRAY &&
      dst->array.type->kind == TYPE_CHAR && src->array.size < dst->array.size) {
    return true;
  }
  return is_equal_type(dst, src);
}

bool is_variable_designator(ast_node *node) {
  if (node->kind != AST_NODE_DESIGNATOR ||
      (!verify_symbol(node, SYMBOL_VARIABLE) &&
       !verify_symbol(node, SYMBOL_PARAMETER))) {
    return false;
  }
  ast_nodes selectors = node->designator.selectors;
  if (selectors.len == 0) {
    return true;
  }
  ast_node *final = selectors.data[selectors.len - 1];
  if (final->kind != AST_NODE_SELECTOR_APPLY) {
    return true;
  }
  // NOTE: a type guard v(T) is still a variable, the result
  //       of a procedure call is not
  return final->selector_apply.args.len == 1 &&
         verify_symbol(final->selector_apply.args.data[0], SYMBOL_TYPE);
}

bool is_value(ast_node *node) {
  if (verify_symbol(node, SYMBOL_TYPE)) {
    return false;
  }
  // NOTE: equal types mean that the procedure itself is used, not its result
  if (verify_symbol(node, SYMBOL_PROCEDURE) &&
      node->sema.type == node->sema.symbol->type) {
    return node->sema.symbol->procedure.assignable;
  }
  return true;
}

bool is_parameter_compatible(type *formal, ast_node *expr, bool var) {
  type *actual = expr->sema.type;
  if (var && !is_variable_designator(expr)) {
    return false;
  }
  if (formal == NULL || actual == NULL) {
    return false;
  }
  if (formal == actual) {
    return true;
  }
  if (is_open_array(formal)) {
    // NOTE: string is an array of CHAR but can't be passed by reference
    return (actual->kind == TYPE_ARRAY ||
            (actual->kind == TYPE_STRING && !var)) &&
           is_equal_type(formal->array.type, actual->array.type);
  }
  if (var) {
    if (formal->kind == TYPE_RECORD && actual->kind == TYPE_RECORD &&
        is_extension_of(actual, formal)) {
      return true;
    }
    return is_equal_type(formal, actual);
  } else {
    return is_assignment_compatible(formal, actual);
  }
}

bool is_constant_of_type(constant *c, type *t) {
  bool res = false;
  switch (c->kind) {
  case CONSTANT_CHAR:
    res = t->kind == TYPE_CHAR;
    break;
  case CONSTANT_INTEGER:
    res = TYPE_SHORTINT <= t->kind && t->kind <= TYPE_LONGINT;
    break;
  default:
    break;
  }
  return res;
}

type *follow_selector_apply(ast_node *node, type *current_type, bool is_var) {
  if (current_type->kind == TYPE_RECORD || current_type->kind == TYPE_POINTER) {
    // v(T)
    if (node->selector_apply.args.len != 1) {
      analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                          "v(T) requires exactly one argument");
      return NULL;
    }
    ast_node *t = node->selector_apply.args.data[0];
    analyze_expr(t);
    if (!verify_symbol(t, SYMBOL_TYPE)) {
      analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                          "v(T) requires T to be a type");
      return NULL;
    }
    // (2) v is a variable parameter of record type or v is a pointer
    if (current_type->kind == TYPE_RECORD && !is_var) {
      analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                          "v(T) requires v to be a variable parameter of "
                          "record type or a pointer");
      return NULL;
    }
    // (1) T is an extension of the declared type T0 of v
    if (!is_extension_of(t->sema.symbol->type, current_type)) {
      analyzer_diagnostic(
          DIAGNOSTIC_ERROR, node,
          "v(T) requires T to be an extension of the declared type T0 of v");
      return NULL;
    }
    return t->sema.type;
  } else if (current_type->kind == TYPE_PROCEDURE) {
    // F(E1, E2, ..., En)
    if (current_type->procedure.args.len != node->selector_apply.args.len) {
      analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                          "procedure call got %zu arguments, expected %zu",
                          node->selector_apply.args.len,
                          current_type->procedure.args.len);
      return NULL;
    }
    assert(current_type->procedure.args.len ==
           current_type->procedure.is_variable.len);
    for (size_t i = 0; i < current_type->procedure.args.len; i++) {
      ast_node *expr = node->selector_apply.args.data[i];
      analyze_expr(expr);
      if (!is_value(expr)) {
        analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                            "%s cannot be used as a value",
                            symbol_str(expr->sema.symbol));
        return NULL;
      }
      if (!is_parameter_compatible(
              current_type->procedure.args.data[i], expr,
              current_type->procedure.is_variable.data[i])) {
        analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                            "argument %zu got type %s, expected type %s", i,
                            type_str(expr->sema.type),
                            type_str(current_type->procedure.args.data[i]));
        return NULL;
      }
    }
    return current_type->procedure.return_type;
  } else {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                        "() requires a record or a procedure type");
    return NULL;
  }
}

bool is_character_array(type *t) {
  return t != NULL && t->kind == TYPE_ARRAY && t->array.type != NULL &&
         t->array.type->kind == TYPE_CHAR;
}

bool check_args(ast_node *node, size_t expected) {
  ast_nodes args = node->selector_apply.args;
  if (args.len != expected) {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                        "procedure call got %zu arguments, expected %zu",
                        args.len, expected);
    return false;
  }
  for (size_t i = 0; i < args.len; i++) {
    analyze_expr(args.data[i]);
  }
  return true;
}

type *check_copy(ast_node *node) {
  // COPY(x, v)
  if (!check_args(node, 2)) {
    return NULL;
  }
  ast_node *x = node->selector_apply.args.data[0];
  ast_node *v = node->selector_apply.args.data[1];
  if (!is_value(x) || (!is_character_array(x->sema.type) &&
                       !verify_type(x, TYPE_STRING, TYPE_STRING))) {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                        "COPY(x, v) requires x to be a character array or "
                        "string");
    return NULL;
  }
  if (!is_variable_designator(v) || !is_character_array(v->sema.type)) {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                        "COPY(x, v) requires v to be a variable of character "
                        "array type");
    return NULL;
  }
  return type_init(TYPE_VOID);
}

type *check_halt(ast_node *node) {
  // HALT(x)
  if (!check_args(node, 1)) {
    return NULL;
  }
  constant x = {0};
  if (!evaluate_constant(node->selector_apply.args.data[0], &x) ||
      x.kind != CONSTANT_INTEGER) {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                        "HALT(x) requires x to be an integer constant");
    return NULL;
  }
  return type_init(TYPE_VOID);
}

type *check_new(ast_node *node) {
  // NEW(v)
  if (!check_args(node, 1)) {
    return NULL;
  }
  ast_node *v = node->selector_apply.args.data[0];
  if (!is_variable_designator(v) ||
      !verify_type(v, TYPE_POINTER, TYPE_POINTER)) {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                        "NEW(v) requires v to be a variable of pointer type");
    return NULL;
  }
  return type_init(TYPE_VOID);
}

type *follow_selector_apply_predefined(ast_node *node, symbol *sym) {
  if (node->kind != AST_NODE_SELECTOR_APPLY) {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                        "predefined procedure '%s' can only be called",
                        sym->ident);
    return NULL;
  }
  type *(*check)(ast_node *node) =
      hashmap_string_find(analyzer.predefined_procedures, sym->ident);
  assert(check != NULL);
  return check(node);
}

type *find_field(type *t, name *name) {
  assert(t->kind == TYPE_RECORD);
  // NOTE: private fields are only visible in the declaring module
  bool in_declaring_module =
      strcmp(analyzer.current_module->name, t->record.declaring_module) == 0;
  for (size_t i = 0; i < t->record.fields.len; i++) {
    field *f = t->record.fields.data[i];
    if ((!f->private || in_declaring_module) && strcmp(f->ident, name) == 0) {
      return f->type;
    }
  }
  return NULL;
}

type *follow_selector_field(ast_node *node, type *current_type) {
  // verify that current type is record
  type *record_type = maybe_deref(current_type);
  if (record_type == NULL) {
    return NULL;
  }
  if (record_type->kind != TYPE_RECORD) {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node, "r.f requires a record type");
    return NULL;
  }
  // find field in record or the records it extends
  name *ident = node->selector_field.ident;
  type *field_type = find_field(record_type, ident);
  type *base_type = record_type->record.base;
  while (field_type == NULL && base_type != NULL) {
    assert(base_type->kind == TYPE_RECORD);
    field_type = find_field(base_type, ident);
    base_type = base_type->record.base;
  }
  if (field_type == NULL) {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                        "field '%s' not found in record", ident);
    return NULL;
  }
  return field_type;
}

type *follow_selector_index(ast_node *node, type *current_type) {
  // A[E1, E2, .., En] stands for A[E1][E2]...[En]
  type *next_type = maybe_deref(current_type);
  for (size_t i = 0; i < node->selector_index.i.len; i++) {
    if (next_type == NULL) {
      return NULL;
    }
    if (next_type->kind != TYPE_ARRAY) {
      analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                          "A[E] requires an array type");
      return NULL;
    }
    ast_node *expr = node->selector_index.i.data[i];
    analyze_expr(expr);
    if (!verify_type(expr, TYPE_SHORTINT, TYPE_LONGINT)) {
      analyzer_diagnostic(DIAGNOSTIC_ERROR, node, "A[E], E must be an integer");
      return NULL;
    }
    if (i < node->selector_index.i.len - 1) {
      next_type = maybe_deref(next_type->array.type);
    } else {
      next_type = next_type->array.type;
    }
  }
  return next_type;
}

type *follow_selector_deref(ast_node *node, type *current_type) {
  if (current_type->kind != TYPE_POINTER) {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node, "^ requires a pointer type");
    return NULL;
  } else {
    return current_type->pointer.type;
  }
}

// analyzer functions

void analyze_modules(ast_nodes *modules) {
  if (modules == NULL) {
    return;
  }
  analyzer_init();
  sort_modules(modules);
  for (size_t i = 0; i < modules->len; i++) {
    analyze_module(modules->data[i]);
  }
  analyzer_free();
}

void analyze_module(ast_node *module) {
  if (hashmap_string_find(analyzer.modules, module->module.ident) != NULL) {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, module, "duplicate module '%s'",
                        module->module.ident);
    analyzer.panic = false;
    return;
  }
  // create module ctx
  add_module(module->module.ident);
  // analyze module
  scope_push();
  for (size_t i = 0; i < module->module.imports.len; i++) {
    analyze_import(module->module.imports.data[i]);
  }
  for (size_t i = 0; i < module->module.declarations.len; i++) {
    analyze_declaration(module->module.declarations.data[i]);
  }
  resolve_pending_forward_refs(false);
  for (size_t i = 0; i < module->module.body.len; i++) {
    analyze_stmt(module->module.body.data[i]);
  }
  scope_pop();
}

void analyze_import(ast_node *node) {
  assert(analyzer.current_module != NULL);
  // get symbol name
  name *name = node->import.binding;
  if (name == NULL) {
    name = node->import.module;
  }
  // declare symbol
  if (lookup_current_scope(name) == NULL) {
    symbol *sym = declare(name, SYMBOL_MODULE);
    sym->module.name = node->import.module;
  } else {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                        "'%s' cannot be imported twice in module '%s'", name,
                        analyzer.current_module->name);
  }
  analyzer.panic = false;
}

void analyze_declaration(ast_node *node) {
  assert(analyzer.current_module != NULL && analyzer.current_scope != NULL);
  // get symbol name
  name *name = node->declaration.identdef->identdef.ident;
  symbol *sym = lookup_current_scope(name);
  if (sym != NULL && !completes_forward_declaration_procedure(sym, node)) {
    analyzer_diagnostic(
        DIAGNOSTIC_ERROR, node,
        "identifier '%s' cannot be declared twice in same scope", name);
    analyzer.panic = false;
    return;
  }
  // declare, export and use symbol
  switch (node->declaration.kind) {
  case AST_DECLARATION_CONST: {
    sym = declare(name, SYMBOL_CONSTANT);
    sym->constant = (constant){0};
    ast_node *expr = node->declaration.const_declaration;
    if (!evaluate_constant_expr(expr, &sym->constant)) {
      analyzer_diagnostic(DIAGNOSTIC_ERROR, expr,
                          "constant expression expected");
    }
    sym->type = expr->sema.type;
    break;
  }
  case AST_DECLARATION_TYPE: {
    sym = declare(name, SYMBOL_TYPE);
    sym->type = get_type(node->declaration.type_declaration, false);
    // NOTE: an alias (e.g., T = INTEGER) shares its type, so it keeps its name
    if (sym->type != NULL &&
        node->declaration.type_declaration->type.kind != AST_TYPE_QUALIDENT) {
      sym->type->name = name;
    }
    break;
  }
  case AST_DECLARATION_VAR: {
    sym = declare(name, SYMBOL_VARIABLE);
    sym->type = get_type(node->declaration.var_declaration.type, false);
    break;
  }
  case AST_DECLARATION_PROCEDURE: {
    ast_node *signature =
        node->declaration.procedure_declaration.formal_parameters;
    type *t = get_type(signature, false);
    if (sym == NULL) {
      sym = declare(name, SYMBOL_PROCEDURE);
      sym->type = t;
    } else if (!is_equal_type(t, sym->type)) {
      analyzer_diagnostic(
          DIAGNOSTIC_ERROR, node,
          "procedure forward declaration must have the same type");
    }
    sym->procedure.declared = true;
    sym->procedure.assignable = analyzer.current_scope->depth == 1;
    // NOTE: procedure might use pointer types of enclosing scope
    resolve_pending_forward_refs(true);
    scope_push();
    declare_parameters(signature->type.procedure, t);
    ast_nodes declarations =
        node->declaration.procedure_declaration.declarations;
    for (size_t i = 0; i < declarations.len; i++) {
      analyze_declaration(declarations.data[i]);
    }
    resolve_pending_forward_refs(false);
    symbol *enclosing = analyzer.current_procedure;
    bool enclosing_has_return = analyzer.current_procedure_has_return;
    analyzer.current_procedure = sym;
    analyzer.current_procedure_has_return = false;
    ast_nodes body = node->declaration.procedure_declaration.body;
    for (size_t i = 0; i < body.len; i++) {
      analyze_stmt(body.data[i]);
    }
    if (!analyzer.current_procedure_has_return &&
        t->procedure.return_type != NULL &&
        t->procedure.return_type->kind != TYPE_VOID) {
      analyzer_diagnostic(DIAGNOSTIC_WARNING, node,
                          "function procedure has no return statements");
    }
    analyzer.current_procedure = enclosing;
    analyzer.current_procedure_has_return = enclosing_has_return;
    scope_pop();
    break;
  }
  case AST_DECLARATION_PROCEDURE_FORWARD:
    sym = declare(name, SYMBOL_PROCEDURE);
    sym->procedure.declared = false;
    sym->procedure.assignable = analyzer.current_scope->depth == 1;
    sym->type = get_type(node->declaration.procedure_forward_declaration, true);
    forward_ref *ref = add_forward_ref(FORWARD_REF_PROCEDURE, node);
    ref->procedure = sym;
    break;
  }
  if (node->declaration.identdef->identdef.exported) {
    if (analyzer.current_scope->depth != 1) {
      analyzer_diagnostic(DIAGNOSTIC_WARNING, node,
                          "declarations can only be exported at module scope");
    } else {
      export_symbol(sym);
    }
  }
  node->sema.symbol = sym;
  node->sema.type = sym->type;
  analyzer.panic = false;
}

void analyze_assignment(ast_node *node) {
  ast_node *v = node->assignment.designator;
  ast_node *e = node->assignment.expression;
  analyze_expr(v);
  analyze_expr(e);
  if (!verify_symbol(v, SYMBOL_VARIABLE) &&
      !verify_symbol(v, SYMBOL_PARAMETER)) {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                        "left side of assignment must be a variable");
    return;
  }
  if (!is_value(e)) {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node, "%s cannot be used as a value",
                        symbol_str(e->sema.symbol));
    return;
  }
  if (!is_assignment_compatible(v->sema.type, e->sema.type)) {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node, "cannot assign %s to %s",
                        type_str(e->sema.type), type_str(v->sema.type));
    return;
  }
}

void analyze_procedure_call(ast_node *node) {
  analyze_expr(node);
  ast_nodes selectors = node->designator.selectors;
  bool applied = selectors.len > 0 && selectors.data[selectors.len - 1]->kind ==
                                          AST_NODE_SELECTOR_APPLY;
  if (verify_symbol(node, SYMBOL_TYPE)) { // e.g. type guard
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node, "expected a procedure call");
    return;
  }
  if (!applied && !verify_type(node, TYPE_PROCEDURE, TYPE_PROCEDURE)) {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node, "expected a procedure call");
    return;
  }
  type *result = node->sema.type;
  if (!applied) { // P stands for P()
    if (result->procedure.args.len != 0) {
      analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                          "procedure call got 0 arguments, expected %zu",
                          result->procedure.args.len);
      return;
    }
    result = result->procedure.return_type;
  }
  if (result != NULL && result->kind != TYPE_VOID) {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                        "expected a call to a proper procedure");
  }
}

void analyze_if_branch(ast_node *node) {
  ast_node *c = node->if_branch.condition;
  analyze_expr(c);
  if (c != NULL && !verify_type(c, TYPE_BOOLEAN, TYPE_BOOLEAN)) {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, c,
                        "condition must be BOOLEAN, found %s",
                        type_str(c->sema.type));
    return;
  }
  for (size_t i = 0; i < node->if_branch.body.len; i++) {
    analyze_stmt(node->if_branch.body.data[i]);
  }
}

void analyze_if_stmt(ast_node *node) {
  for (size_t i = 0; i < node->if_stmt.branches.len; i++) {
    analyze_if_branch(node->if_stmt.branches.data[i]);
  }
}

typedef struct case_range {
  int64_t lo, hi;
} case_range;

typedef struct case_ranges {
  case_range *data;
  size_t len, cap;
} case_ranges;

bool crange_overlaps(case_range a, case_range b) {
  return a.lo <= b.hi && b.lo <= a.hi;
}

void analyze_case_branch(ast_node *node, type *expected_type,
                         case_ranges *seen) {
  for (size_t i = 0; i < node->case_branch.labels.len; i++) {
    ast_node *label = node->case_branch.labels.data[i];
    constant lo = {0}, hi = {0};
    if (is_range(label)) {
      if (!evaluate_constant_expr(label->binary.lhs, &lo)) {
        analyzer_diagnostic(DIAGNOSTIC_ERROR, label,
                            "constant expression expected");
        return;
      }
      if (!evaluate_constant_expr(label->binary.rhs, &hi)) {
        analyzer_diagnostic(DIAGNOSTIC_ERROR, label,
                            "constant expression expected");
        return;
      }
    } else {
      if (!evaluate_constant_expr(label, &lo)) {
        analyzer_diagnostic(DIAGNOSTIC_ERROR, label,
                            "constant expression expected");
        return;
      }
      hi = lo;
    }
    if (!is_constant_of_type(&lo, expected_type) ||
        !is_constant_of_type(&hi, expected_type)) {
      analyzer_diagnostic(DIAGNOSTIC_ERROR, label, "case label must be %s",
                          type_str(expected_type));
      return;
    }
    assert((lo.kind == CONSTANT_CHAR || lo.kind == CONSTANT_INTEGER) &&
           lo.kind == hi.kind);
    case_range r = {to_int64(&lo), to_int64(&hi)};
    if (r.hi < r.lo) {
      analyzer_diagnostic(DIAGNOSTIC_WARNING, label,
                          "case label range is empty");
    }
    if (da_index_of(seen, r, crange_overlaps) != -1) {
      analyzer_diagnostic(DIAGNOSTIC_ERROR, label,
                          "case label value occurs more than once");
      return;
    }
    da_append(seen, r);
  }
  for (size_t i = 0; i < node->case_branch.body.len; i++) {
    analyze_stmt(node->case_branch.body.data[i]);
  }
}

void analyze_case_stmt(ast_node *node) {
  ast_node *c = node->case_stmt.expr;
  analyze_expr(c);
  if (!verify_type(c, TYPE_CHAR, TYPE_LONGINT)) {
    analyzer_diagnostic(
        DIAGNOSTIC_ERROR, c,
        "case expression must be an integer type or CHAR, found %s",
        type_str(c->sema.type));
    return;
  }
  case_ranges seen = {0};
  for (size_t i = 0; i < node->case_stmt.branches.len; i++) {
    analyze_case_branch(node->case_stmt.branches.data[i], c->sema.type, &seen);
  }
  if (seen.data) {
    free(seen.data);
  }
}

void analyze_loop_stmt(ast_node *node) {
  ast_node *c = node->loop_stmt.condition;
  analyze_expr(c);
  if (c != NULL && !verify_type(c, TYPE_BOOLEAN, TYPE_BOOLEAN)) {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, c,
                        "condition must be BOOLEAN, found %s",
                        type_str(c->sema.type));
    return;
  }
  bool was_inside_loop = analyzer.inside_loop;
  analyzer.inside_loop = was_inside_loop || c == NULL;
  for (size_t i = 0; i < node->loop_stmt.body.len; i++) {
    analyze_stmt(node->loop_stmt.body.data[i]);
  }
  analyzer.inside_loop = was_inside_loop;
}

void analyze_qualident(ast_node *node) {
  symbol *sym = lookup_qualident(node);
  if (sym == NULL) {
    char *prefix = "";
    char *dot = "";
    if (node->qualident.prefix != NULL) {
      prefix = node->qualident.prefix;
      dot = ".";
    }
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node, "undeclared symbol '%s%s%s'",
                        prefix, dot, node->qualident.ident);
    return;
  }
  node->sema.symbol = sym;
  node->sema.type = sym->type;
}

void analyze_with_stmt(ast_node *node) {
  ast_node *v = node->with_stmt.variable;
  ast_node *t = node->with_stmt.type;
  analyze_qualident(v);
  analyze_qualident(t);
  if (!verify_symbol(t, SYMBOL_TYPE)) {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                        "WITH v : T requires T to be a type");
    return;
  }
  if (!is_dynamic_type(v)) {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                        "WITH v : T requires v to be a variable parameter of "
                        "record type or a pointer");
    return;
  }
  if (!is_extension_of(t->sema.symbol->type, v->sema.type)) {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                        "WITH v : T requires T to be an extension of the "
                        "declared type T0 of v");
    return;
  }
  // v has type T inside the body
  type *declared_type = v->sema.symbol->type;
  v->sema.symbol->type = t->sema.type;
  for (size_t i = 0; i < node->with_stmt.body.len; i++) {
    analyze_stmt(node->with_stmt.body.data[i]);
  }
  v->sema.symbol->type = declared_type;
}

void analyze_exit_stmt(ast_node *node) {
  if (!analyzer.inside_loop) {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                        "EXIT statement outside of LOOP");
    return;
  }
}

void analyze_return_stmt(ast_node *node) {
  if (analyzer.current_procedure == NULL) {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                        "RETURN statement outside of procedure");
    return;
  } else {
    assert(analyzer.current_procedure->kind == SYMBOL_PROCEDURE);
    assert(analyzer.current_procedure->type->kind == TYPE_PROCEDURE);
  }
  analyzer.current_procedure_has_return = true;
  analyze_expr(node->return_stmt.value);
  type *expected = analyzer.current_procedure->type->procedure.return_type;
  if (expected == NULL) {
    return;
  }
  if (expected->kind == TYPE_VOID && node->return_stmt.value != NULL) {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                        "proper procedure requires void return statements");
    return;
  }
  if (node->return_stmt.value != NULL && !is_value(node->return_stmt.value)) {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node, "%s cannot be used as a value",
                        symbol_str(node->return_stmt.value->sema.symbol));
    return;
  }
  type *actual = NULL;
  if (node->return_stmt.value && node->return_stmt.value->sema.type) {
    actual = node->return_stmt.value->sema.type;
  }
  if (expected->kind != TYPE_VOID && !is_equal_type(expected, actual)) {
    analyzer_diagnostic(
        DIAGNOSTIC_ERROR, node,
        "function procedure requires return statements of type %s",
        type_str(expected));
    return;
  }
}

void analyze_stmt(ast_node *stmt) {
  switch (stmt->kind) {
  case AST_NODE_ASSIGNMENT:
    analyze_assignment(stmt);
    break;
  case AST_NODE_DESIGNATOR: // procedure call
    analyze_procedure_call(stmt);
    break;
  case AST_NODE_IF:
    analyze_if_stmt(stmt);
    break;
  case AST_NODE_CASE:
    analyze_case_stmt(stmt);
    break;
  case AST_NODE_LOOP:
    analyze_loop_stmt(stmt);
    break;
  case AST_NODE_WITH:
    analyze_with_stmt(stmt);
    break;
  case AST_NODE_EXIT:
    analyze_exit_stmt(stmt);
    break;
  case AST_NODE_RETURN:
    analyze_return_stmt(stmt);
    break;
  default:
    break;
  }
  analyzer.panic = false;
}

void analyze_literal(ast_node *node) {
  switch (node->literal.kind) {
  case AST_LITERAL_INTEGER:
    node->sema.type = get_basic_type(TYPE_INTEGER);
    break;
  case AST_LITERAL_REAL:
    node->sema.type = get_basic_type(TYPE_REAL);
    break;
  case AST_LITERAL_CHAR:
    node->sema.type = get_basic_type(TYPE_CHAR);
    break;
  case AST_LITERAL_STRING:
    node->sema.type = type_init(TYPE_STRING);
    node->sema.type->array.type = get_basic_type(TYPE_CHAR);
    node->sema.type->array.size = strlen(node->literal.value.string);
    break;
  case AST_LITERAL_NIL:
    node->sema.type = type_init(TYPE_NIL);
    break;
  }
}

void analyze_designator(ast_node *node) {
  // set (module) symbol
  size_t idx = 0;
  symbol *sym = lookup(node->designator.base);
  if (sym == NULL) {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node, "undeclared symbol '%s'",
                        node->designator.base);
    return;
  }
  if (sym->kind == SYMBOL_MODULE) {
    name *ident = maybe_get_field(node->designator.selectors, idx);
    if (ident == NULL) {
      analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                          "missing identifier in module '%s' designator",
                          sym->module.name);
      return;
    }
    symbol *module_sym = lookup_module_scope(sym->module.name, ident);
    if (module_sym == NULL) {
      analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                          "unknown symbol '%s' in module '%s'", ident,
                          sym->module.name);
      return;
    }
    sym = module_sym;
    idx += 1;
  }
  node->sema.symbol = sym;
  // follow selectors and set type
  if (sym->kind <= SYMBOL_TYPE && node->designator.selectors.len > idx) {
    analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                        "CONST, TYPE or MODULE symbols cannot have selectors");
    return;
  }
  type *type = sym->type;
  bool is_var = sym->kind == SYMBOL_PARAMETER && sym->parameter.variable;
  // NOTE: predefined procedures have no type, follow before loop
  if (sym->kind == SYMBOL_PROCEDURE && sym->procedure.predefined &&
      idx < node->designator.selectors.len) {
    type = follow_selector_apply_predefined(
        node->designator.selectors.data[idx], sym);
    idx += 1;
  }
  while (idx < node->designator.selectors.len && type != NULL) {
    ast_node *selector = node->designator.selectors.data[idx];
    switch (selector->kind) {
    case AST_NODE_SELECTOR_APPLY:
      type = follow_selector_apply(selector, type, idx == 0 && is_var);
      break;
    case AST_NODE_SELECTOR_FIELD:
      type = follow_selector_field(selector, type);
      break;
    case AST_NODE_SELECTOR_INDEX:
      type = follow_selector_index(selector, type);
      break;
    case AST_NODE_SELECTOR_DEREF:
      type = follow_selector_deref(selector, type);
      break;
    default:
      break;
    }
    idx += 1;
  }
  node->sema.type = type;
}

void analyze_oper(ast_node *node) {
  switch (node->binary.oper) {
  case AST_OPERATOR_NEG:
  case AST_OPERATOR_OR:
  case AST_OPERATOR_AND:
    if (verify_operands_type(node, TYPE_BOOLEAN, TYPE_BOOLEAN,
                             node->binary.oper == AST_OPERATOR_NEG)) {
      node->sema.type = get_basic_type(TYPE_BOOLEAN);
    } else {
      analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                          "~, OR and & must have BOOLEAN operands",
                          node->designator.base);
    }
    break;
  case AST_OPERATOR_MIN:
  case AST_OPERATOR_PLUS:
  case AST_OPERATOR_MUL:
  case AST_OPERATOR_DIV:
    if (verify_operands_type(node, TYPE_SHORTINT, TYPE_LONGREAL,
                             node->binary.oper == AST_OPERATOR_MIN)) {
      node->sema.type =
          get_numeric_type(node, node->binary.oper == AST_OPERATOR_DIV);
    } else if (verify_operands_type(node, TYPE_SET, TYPE_SET,
                                    node->binary.oper == AST_OPERATOR_MIN)) {
      node->sema.type = get_basic_type(TYPE_SET);
    } else {
      analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                          "+, -, * and / must have NUMERIC or SET operands",
                          node->designator.base);
    }
    break;
  case AST_OPERATOR_INT_DIV:
  case AST_OPERATOR_MOD:
    if (verify_operands_type(node, TYPE_SHORTINT, TYPE_LONGINT, false)) {
      node->sema.type = get_numeric_type(node, false);
    } else {
      analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                          "DIV and MOD must have INTEGER operands",
                          node->designator.base);
    }
    break;
  case AST_OPERATOR_EQ:
  case AST_OPERATOR_NEQ:
    if (verify_operands_type(node, TYPE_SHORTINT, TYPE_LONGREAL, false) ||
        verify_operands_type(node, TYPE_CHAR, TYPE_CHAR, false) ||
        verify_operands_array_type(node, TYPE_CHAR) ||
        verify_operands_type(node, TYPE_BOOLEAN, TYPE_BOOLEAN, false) ||
        verify_operands_type_nullable(node, TYPE_POINTER) ||
        verify_operands_type(node, TYPE_SET, TYPE_SET, false) ||
        verify_operands_type_nullable(node, TYPE_PROCEDURE)) {
      node->sema.type = get_basic_type(TYPE_BOOLEAN);
    } else {
      analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                          "= and # must have NUMERIC, CHAR, STRINGS, BOOLEAN, "
                          "POINTER, SET or PROCEDURE operands",
                          node->designator.base);
    }
    break;
  case AST_OPERATOR_LT:
  case AST_OPERATOR_LE:
  case AST_OPERATOR_GT:
  case AST_OPERATOR_GE:
    if (verify_operands_type(node, TYPE_SHORTINT, TYPE_LONGREAL, false) ||
        verify_operands_type(node, TYPE_CHAR, TYPE_CHAR, false) ||
        verify_operands_array_type(node, TYPE_CHAR)) {
      node->sema.type = get_basic_type(TYPE_BOOLEAN);
    } else {
      analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                          "<, <=, > and >= must have NUMERIC, CHAR or STRINGS "
                          "operands",
                          node->designator.base);
    }
    break;
  case AST_OPERATOR_IN:
    if (verify_type(node->binary.lhs, TYPE_SHORTINT, TYPE_LONGINT) &&
        verify_type(node->binary.rhs, TYPE_SET, TYPE_SET)) {
      node->sema.type = get_basic_type(TYPE_BOOLEAN);
    } else {
      analyzer_diagnostic(
          DIAGNOSTIC_ERROR, node,
          "x IN s requires x to be an INTEGER and s to be a SET",
          node->designator.base);
    }
    break;
  case AST_OPERATOR_IS: {
    ast_node *v = node->binary.lhs;
    ast_node *t = node->binary.rhs;
    if (!verify_symbol(t, SYMBOL_TYPE)) {
      analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                          "v IS T requires T to be a type");
    } else if (!is_dynamic_type(v)) {
      analyzer_diagnostic(DIAGNOSTIC_ERROR, node,
                          "v IS T requires v to be a variable parameter of "
                          "record type or a pointer");
    } else if (!is_extension_of(t->sema.symbol->type, v->sema.type)) {
      analyzer_diagnostic(
          DIAGNOSTIC_ERROR, node,
          "v IS T requires T to be an extension of the declared type T0 of v");
    } else {
      node->sema.type = get_basic_type(TYPE_BOOLEAN);
    }
    break;
  }
  case AST_OPERATOR_RANGE:
    // N/A
    break;
  default:
    break;
  }
}

void analyze_set(ast_node *node) {
  for (size_t i = 0; i < node->set.elements.len; i++) {
    ast_node *element = node->set.elements.data[i];
    analyze_expr(element);
    if (is_range(element) &&
        verify_operands_type(element, TYPE_SHORTINT, TYPE_LONGINT, false)) {
      continue;
    }
    if (verify_type(element, TYPE_SHORTINT, TYPE_LONGINT)) {
      continue;
    }
    analyzer_diagnostic(DIAGNOSTIC_ERROR, element,
                        "SET element must be an INTEGER");
    break;
  }
  if (!analyzer.panic) {
    node->sema.type = get_basic_type(TYPE_SET);
  }
}

void analyze_expr(ast_node *expr) {
  if (expr == NULL) { // optional: unary rhs, ELSE, LOOP, RETURN
    return;
  }
  switch (expr->kind) {
  case AST_NODE_LITERAL:
    analyze_literal(expr);
    break;
  case AST_NODE_DESIGNATOR:
    analyze_designator(expr);
    break;
  case AST_NODE_UNARY:
  case AST_NODE_BINARY:
    analyze_expr(expr->binary.lhs);
    analyze_expr(expr->binary.rhs);
    analyze_oper(expr);
    break;
  case AST_NODE_SET:
    analyze_set(expr);
    break;
  default:
    break;
  }
  analyzer.panic = false;
}
