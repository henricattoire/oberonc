#include "parser.h"
#include "containers.h"
#include "diagnostic.h"
#include "lexer.h"
#include <assert.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

typedef struct parser_ctx {
  token current_token;
  bool panic;
  token_kind sync_set[8];
} parser_ctx;

parser_ctx parser = {0};

void parser_init() {
  parser.current_token = next_token();
  parser.panic = false;
  memset(parser.sync_set, TOKEN_UNKNOWN, sizeof(parser.sync_set));
}

bool parser_done() { return parser.current_token.kind == TOKEN_EOF; }

void parser_diagnostic(diagnostic_kind kind, const char *fmt, ...) {
  if (!parser.panic) {
    char msg[512];
    // format message
    va_list args;
    va_start(args, fmt);
    vsnprintf(msg, sizeof(msg), fmt, args);
    va_end(args);

    add_diagnostic(msg, get_current_filename(), get_current_line(),
                   get_current_column(), kind, DIAGNOSTIC_STAGE_PARSER);
    parser.panic = kind == DIAGNOSTIC_ERROR;
  }
}

void set_sync_set(int size, ...) {
  assert(parser.sync_set[0] == TOKEN_UNKNOWN);
  va_list args;
  va_start(args, size);
  for (int i = 0; i < fmin(size, 8); i++) {
    parser.sync_set[i] = (token_kind)va_arg(args, int);
  }
  va_end(args);
}

int sync_set_size() {
  int size = 0;
  for (int i = 0; i < 8; i++) {
    if (parser.sync_set[i] == TOKEN_UNKNOWN) {
      break;
    }
    size += 1;
  }
  return size;
}

void use_sync_set(token_kind *sync_set) {
  assert(parser.sync_set[0] != TOKEN_UNKNOWN);
  memcpy(sync_set, parser.sync_set, sync_set_size() * sizeof(token_kind));
  // reset parser sync set
  parser.sync_set[0] = TOKEN_UNKNOWN;
}

// token helper functions

token peek() { return parser.current_token; }

token advance() {
  token t = parser.current_token;
  parser.current_token = next_token();
  return t;
}

bool match(token_kind tk) {
  if (peek().kind == tk) {
    advance();
    return true;
  } else {
    return false;
  }
}

bool has_tk(token_kind *set, int size, token_kind tk) {
  for (int i = 0; i < size; i++) {
    if (tk == set[i]) {
      return true;
    }
  }
  return false;
}

void synchronize(token_kind *tokens, int size) {
  while (peek().kind != TOKEN_EOF && !has_tk(tokens, size, peek().kind)) {
    advance();
  }
  parser.panic = false;
}

token synthesize(token_kind tk) {
  token token = {0};
  token.kind = tk;
  // set default value if needed
  switch (tk) {
  case TOKEN_INTEGER:
    token.value.integer = 0;
    break;
  case TOKEN_REAL:
    token.value.real = 0;
    break;
  case TOKEN_CHARCONST:
    token.value.character = '\0';
    break;
  case TOKEN_STRING:
    token.value.string = "";
    break;
  case TOKEN_IDENT: {
    name *ident = malloc(sizeof(name));
    assert(ident != NULL);
    ident = "";
    token.value.name = ident;
    break;
  }
  default:
    break;
  }
  return token;
}

token expect(token_kind tk) {
  token token;
  if (peek().kind != tk) {
    parser_diagnostic(DIAGNOSTIC_ERROR, "expected %s but got %s",
                      token_kind_str(tk, true),
                      token_kind_str(peek().kind, true));
    token = synthesize(tk);
  } else {
    token = advance();
  }
  return token;
}

// parser utility functions

ast_node *ast_node_init(ast_node_kind kind) {
  ast_node *n = calloc(1, sizeof(ast_node));
  assert(n != NULL);
  n->kind = kind;
  // semantic info
  n->sema.symbol = NULL;
  n->sema.type = NULL;
  // file location
  n->filename = get_current_filename(); // TODO: duplicated in every node of a
                                        //       module
  n->line = get_current_line();
  n->column = get_current_column();
  return n;
}

void ast_nodes_free(ast_nodes nodes) {
  for (size_t i = 0; i < nodes.len; i++) {
    ast_node_free(nodes.data[i]);
  }
  if (nodes.data) {
    free(nodes.data);
  }
}

void ast_node_free(ast_node *node) {
  if (node == NULL) {
    return;
  }
  switch (node->kind) {
  case AST_NODE_MODULE:
    ast_nodes_free(node->module.imports);
    ast_nodes_free(node->module.declarations);
    ast_nodes_free(node->module.body);
    break;
  case AST_NODE_IMPORT:
    // N/A
    break;
  case AST_NODE_FORMAL_PARAMETER:
    if (node->formal_parameter.type_owner) {
      ast_node_free(node->formal_parameter.type);
    }
    break;
  case AST_NODE_FORMAL_PARAMETERS:
    ast_nodes_free(node->formal_parameters.parameters);
    ast_node_free(node->formal_parameters.return_type);
    break;
  case AST_NODE_DECLARATION:
    ast_node_free(node->declaration.identdef);
    switch (node->declaration.kind) {
    case AST_DECLARATION_CONST:
      ast_node_free(node->declaration.const_declaration);
      break;
    case AST_DECLARATION_TYPE:
      ast_node_free(node->declaration.type_declaration);
      break;
    case AST_DECLARATION_VAR:
      if (node->declaration.var_declaration.type_owner) {
        ast_node_free(node->declaration.var_declaration.type);
      }
      break;
    case AST_DECLARATION_PROCEDURE:
      ast_node_free(node->declaration.procedure_declaration.formal_parameters);
      ast_nodes_free(node->declaration.procedure_declaration.declarations);
      ast_nodes_free(node->declaration.procedure_declaration.body);
      break;
    case AST_DECLARATION_PROCEDURE_FORWARD:
      ast_node_free(node->declaration.procedure_forward_declaration);
      break;
    };
    break;
  case AST_NODE_FIELD:
    ast_node_free(node->field.identdef);
    if (node->field.type_owner) {
      ast_node_free(node->field.type);
    }
    break;
  case AST_NODE_TYPE:
    switch (node->type.kind) {
    case AST_TYPE_QUALIDENT:
      ast_node_free(node->type.qualident);
      break;
    case AST_TYPE_ARRAY:
      ast_nodes_free(node->type.array.sizes);
      ast_node_free(node->type.array.type);
      break;
    case AST_TYPE_RECORD:
      ast_node_free(node->type.record.base_type);
      ast_nodes_free(node->type.record.fields);
      break;
    case AST_TYPE_POINTER:
      ast_node_free(node->type.pointer);
      break;
    case AST_TYPE_PROCEDURE:
      ast_node_free(node->type.procedure);
      break;
    }
    break;
  case AST_NODE_ASSIGNMENT:
    ast_node_free(node->assignment.designator);
    ast_node_free(node->assignment.expression);
    break;
  case AST_NODE_DESIGNATOR:
    ast_nodes_free(node->designator.selectors);
    break;
  case AST_NODE_SELECTOR_FIELD:
    // N/A
    break;
  case AST_NODE_SELECTOR_INDEX:
    ast_nodes_free(node->selector_index.i);
    break;
  case AST_NODE_SELECTOR_APPLY:
    ast_nodes_free(node->selector_apply.args);
    break;
  case AST_NODE_SELECTOR_DEREF:
    // N/A
    break;
  case AST_NODE_QUALIDENT:
    // N/A
    break;
  case AST_NODE_IDENTDEF:
    // N/A
    break;
  case AST_NODE_UNARY:
  case AST_NODE_BINARY:
    ast_node_free(node->binary.lhs);
    ast_node_free(node->binary.rhs);
    break;
  case AST_NODE_LITERAL:
    if (node->literal.kind == AST_LITERAL_STRING) {
      free(node->literal.value.string);
    }
    break;
  case AST_NODE_SET:
    ast_nodes_free(node->set.elements);
    break;
  case AST_NODE_IF:
    ast_nodes_free(node->if_stmt.branches);
    break;
  case AST_NODE_IF_BRANCH:
    ast_node_free(node->if_branch.condition);
    ast_nodes_free(node->if_branch.body);
    break;
  case AST_NODE_CASE:
    ast_node_free(node->case_stmt.expr);
    ast_nodes_free(node->case_stmt.branches);
    break;
  case AST_NODE_CASE_BRANCH:
    ast_nodes_free(node->case_branch.labels);
    ast_nodes_free(node->case_branch.body);
    break;
  case AST_NODE_LOOP:
    ast_node_free(node->loop_stmt.condition);
    ast_nodes_free(node->loop_stmt.body);
    break;
  case AST_NODE_WITH:
    ast_node_free(node->with_stmt.variable);
    ast_node_free(node->with_stmt.type);
    ast_nodes_free(node->with_stmt.body);
    break;
  case AST_NODE_RETURN:
    ast_node_free(node->return_stmt.value);
    break;
  case AST_NODE_EXIT:
    // N/A
    break;
  }
  symbol_free(node->sema.symbol);
  type_free(node->sema.type);
  if (node->filename != NULL) {
    free(node->filename);
  }
  free(node);
}

char *operator_name(ast_operator_kind oper) {
  switch (oper) {
  case AST_OPERATOR_PLUS:
    return "+";
  case AST_OPERATOR_MIN:
    return "-";
  case AST_OPERATOR_OR:
    return "OR";
  case AST_OPERATOR_MUL:
    return "*";
  case AST_OPERATOR_DIV:
    return "/";
  case AST_OPERATOR_INT_DIV:
    return "DIV";
  case AST_OPERATOR_MOD:
    return "MOD";
  case AST_OPERATOR_AND:
    return "&";
  case AST_OPERATOR_EQ:
    return "=";
  case AST_OPERATOR_NEQ:
    return "#";
  case AST_OPERATOR_LT:
    return "<";
  case AST_OPERATOR_LE:
    return "<=";
  case AST_OPERATOR_GT:
    return ">";
  case AST_OPERATOR_GE:
    return ">=";
  case AST_OPERATOR_IN:
    return "IN";
  case AST_OPERATOR_IS:
    return "IS";
  case AST_OPERATOR_RANGE:
    return "..";
  default:
    return "";
  }
}

void print_indent(int indent) {
  for (int i = 0; i < indent; i++) {
    printf("  ");
  }
}

void print_sema(ast_node *node) {
  if (node == NULL) {
    return;
  }
  symbol *symbol = node->sema.symbol;
  type *type = node->sema.type;
  // NOTE: declarations only have a symbol, so use the type of the symbol
  if (type == NULL && symbol != NULL && node->kind == AST_NODE_DECLARATION) {
    type = symbol->type;
  }
  if (symbol != NULL) {
    printf(" <symbol: %s>", symbol_str(symbol));
  }
  if (type != NULL) {
    printf(" <type: %s>", type_str(type));
  }
}

void print_sexpr(const char *name, const char *value, ast_node *node,
                 int indent) {
  assert(name != NULL);
  print_indent(indent);
  printf("(%s", name);
  if (value != NULL) {
    printf(" %s", value);
  }
  // NOTE: analyzer information of node (if any) is printed next to name and
  //       value
  print_sema(node);
  printf(")\n");
}

void print_sexpr_open(const char *name, const char *value, ast_node *node,
                      int indent) {
  assert(name != NULL);
  print_indent(indent);
  printf("(%s", name);
  if (value != NULL) {
    printf(" %s", value);
  }
  print_sema(node);
  printf("\n");
}

void print_sexpr_close(int indent) {
  print_indent(indent);
  printf(")\n");
}

void print_sexpr_label(const char *label, int indent) {
  print_indent(indent);
  printf(":%s\n", label);
}

void print_ast_nodes(ast_nodes nodes, int indent) {
  if (nodes.len == 0) {
    print_indent(indent);
    printf("[]\n");
  } else {
    print_indent(indent);
    printf("[\n");
    for (size_t i = 0; i < nodes.len; i++) {
      print_ast_node(nodes.data[i], indent + 1);
    }
    print_indent(indent);
    printf("]\n");
  }
}

void print_ast_node(ast_node *node, int indent) {
  if (node == NULL) {
    print_sexpr("Error", NULL, NULL, indent);
    return;
  }

  char buf[256];

  switch (node->kind) {
  case AST_NODE_MODULE:
    print_sexpr_open("Module", node->module.ident, node, indent);
    print_sexpr_label("imports", indent + 1);
    print_ast_nodes(node->module.imports, indent + 2);
    print_sexpr_label("declarations", indent + 1);
    print_ast_nodes(node->module.declarations, indent + 2);
    print_sexpr_label("body", indent + 1);
    print_ast_nodes(node->module.body, indent + 2);
    print_sexpr_close(indent);
    break;
  case AST_NODE_IMPORT:
    if (node->import.binding == NULL) {
      snprintf(buf, sizeof(buf), "%s", node->import.module);
    } else {
      snprintf(buf, sizeof(buf), "%s %s", node->import.module,
               node->import.binding);
    }
    print_sexpr("Import", buf, node, indent);
    break;
  case AST_NODE_FORMAL_PARAMETER:
    snprintf(buf, sizeof(buf), "FormalParameter%s",
             node->formal_parameter.variable ? "*" : "");
    print_sexpr_open(buf, node->formal_parameter.ident, node, indent);
    print_ast_node(node->formal_parameter.type, indent + 2);
    print_sexpr_close(indent);
    break;
  case AST_NODE_FORMAL_PARAMETERS:
    print_sexpr_open("FormalParameters", NULL, node, indent);
    print_sexpr_label("parameters", indent + 1);
    print_ast_nodes(node->formal_parameters.parameters, indent + 2);
    if (node->formal_parameters.return_type != NULL) {
      print_sexpr_label("return", indent + 1);
      print_ast_node(node->formal_parameters.return_type, indent + 2);
    }
    print_sexpr_close(indent);
    break;
  case AST_NODE_DECLARATION:
    switch (node->declaration.kind) {
    case AST_DECLARATION_CONST:
      print_sexpr_open("ConstDecl", NULL, node, indent);
      print_sexpr_label("identifier", indent + 1);
      print_ast_node(node->declaration.identdef, indent + 2);
      print_sexpr_label("expression", indent + 1);
      print_ast_node(node->declaration.const_declaration, indent + 2);
      print_sexpr_close(indent);
      break;
    case AST_DECLARATION_TYPE:
      print_sexpr_open("TypeDecl", NULL, node, indent);
      print_sexpr_label("identifier", indent + 1);
      print_ast_node(node->declaration.identdef, indent + 2);
      print_sexpr_label("type", indent + 1);
      print_ast_node(node->declaration.type_declaration, indent + 2);
      print_sexpr_close(indent);
      break;
    case AST_DECLARATION_VAR:
      print_sexpr_open("VarDecl", NULL, node, indent);
      print_sexpr_label("identifier", indent + 1);
      print_ast_node(node->declaration.identdef, indent + 2);
      print_sexpr_label("type", indent + 1);
      print_ast_node(node->declaration.var_declaration.type, indent + 2);
      print_sexpr_close(indent);
      break;
    case AST_DECLARATION_PROCEDURE:
      snprintf(buf, sizeof(buf), "ProcedureDecl%s",
               node->declaration.procedure_declaration.assignable ? "*" : "");
      print_sexpr_open(buf, NULL, node, indent);
      print_sexpr_label("identifier", indent + 1);
      print_ast_node(node->declaration.identdef, indent + 2);
      print_sexpr_label("parameters", indent + 1);
      print_ast_node(node->declaration.procedure_declaration.formal_parameters,
                     indent + 2);
      print_sexpr_label("declarations", indent + 1);
      print_ast_nodes(node->declaration.procedure_declaration.declarations,
                      indent + 2);
      print_sexpr_label("body", indent + 1);
      print_ast_nodes(node->declaration.procedure_declaration.body, indent + 2);
      print_sexpr_close(indent);
      break;
    case AST_DECLARATION_PROCEDURE_FORWARD:
      print_sexpr_open("ProcedureFwDecl", NULL, node, indent);
      print_sexpr_label("identifier", indent + 1);
      print_ast_node(node->declaration.identdef, indent + 2);
      print_sexpr_label("parameters", indent + 1);
      print_ast_node(node->declaration.procedure_forward_declaration,
                     indent + 2);
      print_sexpr_close(indent);
      break;
    };
    break;
  case AST_NODE_FIELD:
    print_sexpr_open("Field", NULL, node, indent);
    print_ast_node(node->field.identdef, indent + 1);
    print_ast_node(node->field.type, indent + 1);
    print_sexpr_close(indent);
    break;
  case AST_NODE_TYPE:
    switch (node->type.kind) {
    case AST_TYPE_QUALIDENT:
      print_sexpr_open("IdentType", NULL, node, indent);
      print_ast_node(node->type.qualident, indent + 1);
      print_sexpr_close(indent);
      break;
    case AST_TYPE_ARRAY:
      print_sexpr_open("ArrayType", NULL, node, indent);
      print_sexpr_label("sizes", indent + 1);
      // NOTE: if empty, formal array type
      print_ast_nodes(node->type.array.sizes, indent + 2);
      print_sexpr_label("of", indent + 1);
      print_ast_node(node->type.array.type, indent + 2);
      print_sexpr_close(indent);
      break;
    case AST_TYPE_RECORD:
      print_sexpr_open("RecordType", NULL, node, indent);
      if (node->type.record.base_type != NULL) {
        print_sexpr_label("base", indent + 1);
        print_ast_node(node->type.record.base_type, indent + 2);
      }
      print_sexpr_label("fields", indent + 1);
      print_ast_nodes(node->type.record.fields, indent + 2);
      print_sexpr_close(indent);
      break;
    case AST_TYPE_POINTER:
      print_sexpr_open("PointerType", NULL, node, indent);
      print_ast_node(node->type.pointer, indent + 1);
      print_sexpr_close(indent);
      break;
    case AST_TYPE_PROCEDURE:
      print_sexpr_open("ProcedureType", NULL, node, indent);
      print_ast_node(node->type.procedure, indent + 1);
      print_sexpr_close(indent);
      break;
    }
    break;
  case AST_NODE_ASSIGNMENT:
    print_sexpr_open("Assignment", NULL, node, indent);
    print_ast_node(node->assignment.designator, indent + 1);
    print_ast_node(node->assignment.expression, indent + 1);
    print_sexpr_close(indent);
    break;
  case AST_NODE_DESIGNATOR:
    print_sexpr_open("Designator", NULL, node, indent);
    print_sexpr_label("base", indent + 1);
    print_sexpr("Identifier", node->designator.base, NULL, indent + 2);
    print_sexpr_label("selectors", indent + 1);
    print_ast_nodes(node->designator.selectors, indent + 2);
    print_sexpr_close(indent);
    break;
  case AST_NODE_SELECTOR_FIELD:
    print_sexpr("Field", node->selector_field.ident, node, indent);
    break;
  case AST_NODE_SELECTOR_INDEX:
    print_sexpr_open("Index", NULL, node, indent);
    print_ast_nodes(node->selector_index.i, indent + 1);
    print_sexpr_close(indent);
    break;
  case AST_NODE_SELECTOR_APPLY:
    print_sexpr_open("Apply", NULL, node, indent);
    print_ast_nodes(node->selector_apply.args, indent + 1);
    print_sexpr_close(indent);
    break;
  case AST_NODE_SELECTOR_DEREF:
    print_sexpr("Deref", NULL, node, indent);
    break;
  case AST_NODE_QUALIDENT:
    if (node->qualident.prefix) {
      snprintf(buf, sizeof(buf), "%s.%s", node->qualident.prefix,
               node->qualident.ident);
      print_sexpr("Identifier", buf, node, indent);
    } else {
      print_sexpr("Identifier", node->qualident.ident, node, indent);
    }
    break;
  case AST_NODE_IDENTDEF:
    snprintf(buf, sizeof(buf), "Identifier%s",
             node->identdef.exported ? "*" : "");
    print_sexpr(buf, node->identdef.ident, node, indent);
    break;
  case AST_NODE_UNARY:
  case AST_NODE_BINARY:
    print_sexpr_open(operator_name(node->binary.oper), NULL, node, indent);
    print_ast_node(node->binary.lhs, indent + 1);
    if (node->binary.rhs != NULL) {
      print_ast_node(node->binary.rhs, indent + 1);
    }
    print_sexpr_close(indent);
    break;
  case AST_NODE_LITERAL:
    switch (node->literal.kind) {
    case AST_LITERAL_INTEGER:
      snprintf(buf, sizeof(buf), "%lu", node->literal.value.integer);
      break;
    case AST_LITERAL_REAL:
      snprintf(buf, sizeof(buf), "%g", node->literal.value.real);
      break;
    case AST_LITERAL_CHAR:
      snprintf(buf, sizeof(buf), "'%c'", node->literal.value.character);
      break;
    case AST_LITERAL_STRING:
      snprintf(buf, sizeof(buf), "\"%s\"", node->literal.value.string);
      break;
    case AST_LITERAL_NIL:
      snprintf(buf, sizeof(buf), "NIL");
      break;
    }
    print_sexpr("Literal", buf, node, indent);
    break;
  case AST_NODE_SET:
    print_sexpr_open("Set", NULL, node, indent);
    print_sexpr_label("elements", indent + 1);
    print_ast_nodes(node->set.elements, indent + 2);
    print_sexpr_close(indent);
    break;
  case AST_NODE_IF:
    print_sexpr_open("If", NULL, node, indent);
    print_ast_nodes(node->if_stmt.branches, indent + 1);
    print_sexpr_close(indent);
    break;
  case AST_NODE_IF_BRANCH:
    snprintf(buf, sizeof(buf), "%s",
             node->if_branch.condition == NULL ? "ElseBranch" : "IfBranch");
    print_sexpr_open(buf, NULL, node, indent);
    if (node->if_branch.condition != NULL) {
      print_sexpr_label("condition", indent + 1);
      print_ast_node(node->if_branch.condition, indent + 2);
    }
    print_sexpr_label("body", indent + 1);
    print_ast_nodes(node->if_branch.body, indent + 2);
    print_sexpr_close(indent);
    break;
  case AST_NODE_CASE:
    print_sexpr_open("Case", NULL, node, indent);
    print_sexpr_label("expression", indent + 1);
    print_ast_node(node->case_stmt.expr, indent + 2);
    print_sexpr_label("cases", indent + 1);
    print_ast_nodes(node->case_stmt.branches, indent + 2);
    print_sexpr_close(indent);
    break;
  case AST_NODE_CASE_BRANCH:
    print_sexpr_open("CaseBranch", NULL, node, indent);
    print_sexpr_label("labels", indent + 1);
    print_ast_nodes(node->case_branch.labels, indent + 2);
    print_sexpr_label("body", indent + 1);
    print_ast_nodes(node->case_branch.body, indent + 2);
    print_sexpr_close(indent);
    break;
  case AST_NODE_LOOP:
    print_sexpr_open(node->loop_stmt.repeat ? "Repeat" : "Loop", NULL, node,
                     indent);
    if (node->loop_stmt.condition != NULL) {
      print_sexpr_label("condition", indent + 1);
      print_ast_node(node->loop_stmt.condition, indent + 2);
    }
    print_sexpr_label("body", indent + 1);
    print_ast_nodes(node->loop_stmt.body, indent + 2);
    print_sexpr_close(indent);
    break;
  case AST_NODE_WITH:
    print_sexpr_open("With", NULL, node, indent);
    print_sexpr_label("variable", indent + 1);
    print_ast_node(node->with_stmt.variable, indent + 2);
    print_sexpr_label("type", indent + 1);
    print_ast_node(node->with_stmt.type, indent + 2);
    print_sexpr_label("body", indent + 1);
    print_ast_nodes(node->with_stmt.body, indent + 2);
    print_sexpr_close(indent);
    break;
  case AST_NODE_EXIT:
    print_sexpr("Exit", NULL, node, indent);
    break;
  case AST_NODE_RETURN:
    print_sexpr_open("Return", NULL, node, indent);
    print_ast_node(node->return_stmt.value, indent + 1);
    print_sexpr_close(indent);
    break;
  }
}

ast_node *make_binary(ast_node *left, ast_operator_kind oper, ast_node *right) {
  ast_node *n = ast_node_init(AST_NODE_BINARY);
  n->binary.lhs = left;
  n->binary.oper = oper;
  n->binary.rhs = right;
  return n;
}

ast_node *make_unary(ast_operator_kind oper, ast_node *left) {
  ast_node *n = ast_node_init(AST_NODE_BINARY);
  n->binary.lhs = left;
  n->binary.oper = oper;
  n->binary.rhs = NULL;
  return n;
}

ast_node *make_literal(token token) {
  ast_node *node = ast_node_init(AST_NODE_LITERAL);
  switch (token.kind) {
  case TOKEN_INTEGER:
    node->literal.kind = AST_LITERAL_INTEGER;
    node->literal.value.integer = token.value.integer;
    break;
  case TOKEN_REAL:
    node->literal.kind = AST_LITERAL_REAL;
    node->literal.value.real = token.value.real;
    break;
  case TOKEN_CHARCONST:
    node->literal.kind = AST_LITERAL_CHAR;
    node->literal.value.character = token.value.character;
    break;
  case TOKEN_STRING:
    node->literal.kind = AST_LITERAL_STRING;
    node->literal.value.string = token.value.string;
    break;
  case TOKEN_NIL:
    node->literal.kind = AST_LITERAL_NIL;
    break;
  default:
    parser_diagnostic(DIAGNOSTIC_ERROR, "token is no literal");
    ast_node_free(node);
    node = NULL;
    break;
  }
  return node;
}

bool match_operator(ast_operator_kind oper_kind) {
  switch (oper_kind) {
  case AST_OPERATOR_PLUS:
    return match(TOKEN_PLUS);
  case AST_OPERATOR_MIN:
    return match(TOKEN_MIN);
  case AST_OPERATOR_OR:
    return match(TOKEN_OR);
  case AST_OPERATOR_MUL:
    return match(TOKEN_STAR);
  case AST_OPERATOR_DIV:
    return match(TOKEN_SLASH);
  case AST_OPERATOR_INT_DIV:
    return match(TOKEN_DIV);
  case AST_OPERATOR_MOD:
    return match(TOKEN_MOD);
  case AST_OPERATOR_AND:
    return match(TOKEN_AMPERSAND);
  case AST_OPERATOR_EQ:
    return match(TOKEN_EQ);
  case AST_OPERATOR_NEQ:
    return match(TOKEN_HASHTAG);
  case AST_OPERATOR_LT:
    return match(TOKEN_LT);
  case AST_OPERATOR_LE:
    return match(TOKEN_LE);
  case AST_OPERATOR_GT:
    return match(TOKEN_GT);
  case AST_OPERATOR_GE:
    return match(TOKEN_GE);
  case AST_OPERATOR_IN:
    return match(TOKEN_IN);
  case AST_OPERATOR_IS:
    return match(TOKEN_IS);
  case AST_OPERATOR_RANGE:
    return match(TOKEN_DOTDOT);
  default:
    return false;
  }
}

ast_operator_kind get_operator(int size, ...) {
  ast_operator_kind res = AST_OPERATOR_NONE;
  va_list args;
  va_start(args, size);
  for (int i = 0; i < size; i++) {
    ast_operator_kind oper_kind = (ast_operator_kind)va_arg(args, int);
    if (match_operator(oper_kind)) {
      res = oper_kind;
      break;
    }
  }
  va_end(args);
  return res;
}

void parse_sequence(ast_nodes *nodes, ast_node *(*parse_node)(),
                    token_kind separator, bool first) {
  // set sync set
  int s = sync_set_size() + 1;
  token_kind sync_set[s];
  if (s > 1) {
    use_sync_set(sync_set);
  }
  sync_set[s - 1] = separator;
  // node { separator node }
  if (first) {
    da_append(nodes, parse_node());

    if (parser.panic && s > 1) { // only sync if caller set sync set
      synchronize(sync_set, s);
    }
  }
  while (match(separator)) {
    da_append(nodes, parse_node());

    if (parser.panic && s > 1) {
      synchronize(sync_set, s);
    }
  }
}

ast_node *wrap_formal_parameters() {
  // NOTE: wrap in type node so analyzer can use it more easily
  ast_node *type = ast_node_init(AST_NODE_TYPE);
  type->type.kind = AST_TYPE_PROCEDURE;
  type->type.procedure = parse_formal_parameters();
  return type;
}

// parser functions

ast_nodes parse_files(strings *filenames) {
  ast_nodes mods = {0};
  lexer_init();
  for (size_t i = 0; i < filenames->len; i++) {
    init_buffer_fn(filenames->data[i]);
    parser_init();
    da_append(&mods, parse_module());
    close_file();
  }
  lexer_free();
  return mods;
}

ast_node *parse_module() {
  ast_node *node = ast_node_init(AST_NODE_MODULE);
  // MODULE x;
  expect(TOKEN_MODULE);
  node->module.ident = expect(TOKEN_IDENT).value.name;
  expect(TOKEN_SEMICOLON);
  // [ImportList] DeclarationSequence
  if (match(TOKEN_IMPORT)) {
    node->module.imports = parse_import_list();
  } else {
    node->module.imports = (ast_nodes){0};
  }
  node->module.declarations = parse_declaration_sequence();
  // [BEGIN StatementSequence]
  if (match(TOKEN_BEGIN)) {
    set_sync_set(1, TOKEN_END);
    node->module.body = parse_stmt_sequence();
  } else {
    node->module.body = (ast_nodes){0};
  }
  // END x.
  expect(TOKEN_END);
  name *ident = expect(TOKEN_IDENT).value.name;
  if (strcmp(node->module.ident, ident) != 0) {
    parser_diagnostic(DIAGNOSTIC_ERROR, "module name does not match");
  }
  expect(TOKEN_DOT);
  expect(TOKEN_EOF);
  return node;
}

ast_node *parse_import() {
  ast_node *node = ast_node_init(AST_NODE_IMPORT);
  name *ident = expect(TOKEN_IDENT).value.name;
  if (match(TOKEN_COLONEQ)) {
    node->import.binding = ident;
    node->import.module = expect(TOKEN_IDENT).value.name;
  } else {
    node->import.module = ident;
    node->import.binding = NULL;
  }
  return node;
}

ast_nodes parse_import_list() {
  ast_nodes imports = {0};
  // import {',' import}
  set_sync_set(1, TOKEN_SEMICOLON);
  parse_sequence(&imports, parse_import, TOKEN_COMMA, true);
  // ';'
  expect(TOKEN_SEMICOLON);
  return imports;
}

ast_node *parse_identdef() {
  ast_node *node = ast_node_init(AST_NODE_IDENTDEF);
  node->identdef.ident = expect(TOKEN_IDENT).value.name;
  node->identdef.exported = match(TOKEN_STAR);
  return node;
}

void parse_const_declaration(ast_nodes *nodes) {
  ast_node *node = ast_node_init(AST_NODE_DECLARATION);
  node->declaration.kind = AST_DECLARATION_CONST;
  // identdef '=' expression
  node->declaration.identdef = parse_identdef();
  expect(TOKEN_EQ);
  node->declaration.const_declaration = parse_expr();
  da_append(nodes, node);
}

void parse_type_declaration(ast_nodes *nodes) {
  ast_node *node = ast_node_init(AST_NODE_DECLARATION);
  node->declaration.kind = AST_DECLARATION_TYPE;
  // identdef '=' type
  node->declaration.identdef = parse_identdef();
  expect(TOKEN_EQ);
  node->declaration.type_declaration = parse_type();
  da_append(nodes, node);
}

void parse_var_declaration(ast_nodes *nodes) {
  ast_nodes identifiers = (ast_nodes){0};
  // identdef {',' identdef}
  set_sync_set(1, TOKEN_COLON);
  parse_sequence(&identifiers, parse_identdef, TOKEN_COMMA, true);
  // ':' type
  expect(TOKEN_COLON);
  ast_node *type = parse_type();
  for (size_t i = 0; i < identifiers.len; i++) {
    ast_node *node = ast_node_init(AST_NODE_DECLARATION);
    node->declaration.kind = AST_DECLARATION_VAR;
    node->declaration.identdef = identifiers.data[i];
    node->declaration.var_declaration.type = type;
    node->declaration.var_declaration.type_owner = i == 0;
    da_append(nodes, node);
  }
  if (identifiers.data) {
    free(identifiers.data);
  }
}

ast_node *parse_formal_type(bool accept_procedure) {
  ast_node *node = ast_node_init(AST_NODE_TYPE);
  switch (peek().kind) {
  case TOKEN_IDENT:
    node->type.kind = AST_TYPE_QUALIDENT;
    node->type.qualident = parse_qualident();
    break;
  case TOKEN_ARRAY:
    expect(TOKEN_ARRAY);
    expect(TOKEN_OF);
    node->type.kind = AST_TYPE_ARRAY;
    node->type.array.sizes = (ast_nodes){0};
    node->type.array.type = parse_formal_type(false);
    break;
  case TOKEN_PROCEDURE:
    if (!accept_procedure) {
      parser_diagnostic(DIAGNOSTIC_ERROR, "procedure type not allowed here");
    }
    expect(TOKEN_PROCEDURE);
    node->type.kind = AST_TYPE_PROCEDURE;
    node->type.procedure = parse_formal_parameters();
    break;
  default:
    parser_diagnostic(DIAGNOSTIC_ERROR, "expected formal type");
    ast_node_free(node);
    node = NULL;
    break;
  }
  return node;
}

typedef struct identifiers {
  name **data;
  size_t len;
  size_t cap;
} identifiers;

void parse_fp_section(ast_nodes *formal_parameters) {
  // [VAR]
  bool var = match(TOKEN_VAR);
  // ident {',' ident}
  identifiers args = {0};
  da_append(&args, expect(TOKEN_IDENT).value.name);
  while (match(TOKEN_COMMA)) {
    da_append(&args, expect(TOKEN_IDENT).value.name);
  }
  // ':'
  expect(TOKEN_COLON);
  // type
  ast_node *type = parse_formal_type(true);
  for (size_t i = 0; i < args.len; i++) {
    ast_node *node = ast_node_init(AST_NODE_FORMAL_PARAMETER);
    node->formal_parameter.ident = args.data[i];
    node->formal_parameter.type = type;
    node->formal_parameter.type_owner = i == 0;
    node->formal_parameter.variable = var;
    da_append(formal_parameters, node);
  }
  if (args.data) {
    free(args.data); // free list, not items
  }
}

ast_node *parse_formal_parameters() {
  // NOTE: formal parameters aren't optional as in language spec
  ast_node *node = ast_node_init(AST_NODE_FORMAL_PARAMETERS);
  node->formal_parameters.parameters = (ast_nodes){0};
  // '('
  expect(TOKEN_LPAREN);
  if (peek().kind != TOKEN_RPAREN) {
    // FPSection
    parse_fp_section(&node->formal_parameters.parameters);
    // {';' FPSection}
    while (match(TOKEN_SEMICOLON)) {
      parse_fp_section(&node->formal_parameters.parameters);
    }
  }
  // ')'
  expect(TOKEN_RPAREN);
  // [ ':' qualident]
  node->formal_parameters.return_type = NULL;
  if (match(TOKEN_COLON)) {
    // NOTE: wrap in type node so analyzer can use it more easily
    ast_node *type = ast_node_init(AST_NODE_TYPE);
    type->type.kind = AST_TYPE_QUALIDENT;
    type->type.qualident = parse_qualident();
    node->formal_parameters.return_type = type;
  }
  return node;
}

void parse_procedure_declaration(ast_nodes *nodes) {
  // PROCEDURE
  if (!match(TOKEN_PROCEDURE)) {
    parser_diagnostic(DIAGNOSTIC_ERROR, "expected PROCEDURE but got %s",
                      token_kind_str(peek().kind, true));
    return; // NOTE: consume nothing, otherwise recursing would never end
  }
  ast_node *node = ast_node_init(AST_NODE_DECLARATION);
  if (match(TOKEN_CARET)) {
    node->declaration.kind = AST_DECLARATION_PROCEDURE_FORWARD;
    // ident
    node->declaration.identdef = parse_identdef();
    // FormalParameters
    node->declaration.procedure_forward_declaration = wrap_formal_parameters();
  } else {
    node->declaration.kind = AST_DECLARATION_PROCEDURE;
    // ['*']
    node->declaration.procedure_declaration.assignable = match(TOKEN_STAR);
    // ident
    node->declaration.identdef = parse_identdef();
    // FormalParameters
    node->declaration.procedure_declaration.formal_parameters =
        wrap_formal_parameters();
    // ';'
    expect(TOKEN_SEMICOLON);
    // DeclarationSequence
    node->declaration.procedure_declaration.declarations =
        parse_declaration_sequence();
    node->declaration.procedure_declaration.body = (ast_nodes){0};
    // [BEGIN StatementSequence]
    if (match(TOKEN_BEGIN)) {
      set_sync_set(1, TOKEN_END);
      node->declaration.procedure_declaration.body = parse_stmt_sequence();
    }
    // END ident
    expect(TOKEN_END);
    name *ident = expect(TOKEN_IDENT).value.name;
    if (strcmp(node->declaration.identdef->identdef.ident, ident) != 0) {
      parser_diagnostic(DIAGNOSTIC_ERROR, "procedure name does not match");
    }
  }
  da_append(nodes, node);
}

void parse_declaration_list(ast_nodes *nodes, void (*parse_node)(ast_nodes *),
                            token_kind separator, token_kind *follow_set,
                            int size) {
  // set sync set
  token_kind sync_set[size + 1];
  memcpy(sync_set, follow_set, size * sizeof(token_kind));
  sync_set[size] = separator;
  // {node separator} terminal
  while (peek().kind != TOKEN_EOF && !has_tk(follow_set, size, peek().kind)) {
    parse_node(nodes);

    if (parser.panic) {
      synchronize(sync_set, size + 1);
      // decide what to do based on sync end
      if (peek().kind == separator) {
        advance();
        continue;
      } else {
        break;
      }
    }

    expect(separator);
  }
}

ast_nodes parse_declaration_sequence() {
  ast_nodes declarations = {0};
  bool done;
  token_kind follow_set[] = {TOKEN_BEGIN, TOKEN_END,  TOKEN_PROCEDURE,
                             TOKEN_CONST, TOKEN_TYPE, TOKEN_VAR};
  // {
  //    CONST {ConstantDeclaration ';'} |
  //    TYPE {TypeDeclaration ';'}      |
  //    VAR {VariableDeclaration ';'}
  // }
  done = false;
  while (!done) {
    if (match(TOKEN_CONST)) {
      parse_declaration_list(&declarations, parse_const_declaration,
                             TOKEN_SEMICOLON, follow_set, 6);
    } else if (match(TOKEN_TYPE)) {
      parse_declaration_list(&declarations, parse_type_declaration,
                             TOKEN_SEMICOLON, follow_set, 6);
    } else if (match(TOKEN_VAR)) {
      parse_declaration_list(&declarations, parse_var_declaration,
                             TOKEN_SEMICOLON, follow_set, 6);
    } else {
      done = true;
    }
  }
  // {ProcedureDeclaration ';' | ForwardDeclaration ';'}
  parse_declaration_list(&declarations, parse_procedure_declaration,
                         TOKEN_SEMICOLON, follow_set, 2);
  return declarations;
}

ast_nodes parse_stmt_sequence() {
  ast_nodes stmts = {0};
  // statement {';' statement}
  parse_sequence(&stmts, parse_stmt, TOKEN_SEMICOLON, true);
  return stmts;
}

void parse_field_list(ast_nodes *fields) {
  // NOTE: field list aren't optional as in language spec
  size_t start_idx = fields->len;
  // identdef {',' identdef}
  set_sync_set(1, TOKEN_COLON);
  parse_sequence(fields, parse_identdef, TOKEN_COMMA, true);
  // ':'
  expect(TOKEN_COLON);
  // type
  ast_node *type = parse_type();
  for (size_t i = start_idx; i < fields->len; i++) {
    ast_node *node = ast_node_init(AST_NODE_FIELD);
    node->field.identdef = fields->data[i];
    node->field.type = type;
    node->field.type_owner = i == start_idx;
    fields->data[i] = node;
  }
}

ast_node *parse_type() {
  ast_node *node = ast_node_init(AST_NODE_TYPE);
  switch (peek().kind) {
  case TOKEN_IDENT:
    node->type.kind = AST_TYPE_QUALIDENT;
    node->type.qualident = parse_qualident();
    break;
  case TOKEN_ARRAY:
    node->type.kind = AST_TYPE_ARRAY;
    node->type.array.sizes = (ast_nodes){0};
    // ARRAY
    expect(TOKEN_ARRAY);
    // length {',' length}
    set_sync_set(1, TOKEN_OF);
    parse_sequence(&node->type.array.sizes, parse_expr, TOKEN_COMMA, true);
    // OF type
    expect(TOKEN_OF);
    node->type.array.type = parse_type();
    break;
  case TOKEN_RECORD:
    node->type.kind = AST_TYPE_RECORD;
    node->type.record.base_type = NULL;
    node->type.record.fields = (ast_nodes){0};
    // RECORD
    expect(TOKEN_RECORD);
    // ['(' qualident ')']
    if (match(TOKEN_LPAREN)) {
      node->type.record.base_type = parse_type();
      expect(TOKEN_RPAREN);
    }
    // FieldList
    parse_field_list(&node->type.record.fields);
    // {';' FieldList}
    while (match(TOKEN_SEMICOLON)) {
      parse_field_list(&node->type.record.fields);
    }
    // END
    expect(TOKEN_END);
    break;
  case TOKEN_POINTER:
    node->type.kind = AST_TYPE_POINTER;
    // POINTER TO type
    expect(TOKEN_POINTER);
    expect(TOKEN_TO);
    node->type.pointer = parse_type();
    break;
  case TOKEN_PROCEDURE:
    expect(TOKEN_PROCEDURE);
    node->type.kind = AST_TYPE_PROCEDURE;
    node->type.procedure = parse_formal_parameters();
    break;
  default:
    parser_diagnostic(DIAGNOSTIC_ERROR, "type expected");
    ast_node_free(node);
    node = NULL;
    break;
  }
  return node;
}

ast_node *parse_stmt() {
  // [
  //    assignment      |
  //    ProcedureCall   |
  //    IfStatement     |
  //    CaseStatement   |
  //    WhileStatement  |
  //    RepeatStatement |
  //    LoopStatement   |
  //    WithStatement   |
  //    EXIT            |
  //    RETURN [expression]
  // ]
  switch (peek().kind) {
  case TOKEN_IDENT:
    return parse_assignment_or_procedure_call();
  case TOKEN_IF:
    return parse_if_stmt();
  case TOKEN_CASE:
    return parse_case_stmt();
  case TOKEN_WHILE:
    return parse_while_stmt();
  case TOKEN_REPEAT:
    return parse_repeat_stmt();
  case TOKEN_LOOP:
    return parse_loop_stmt();
  case TOKEN_WITH:
    return parse_with_stmt();
  case TOKEN_EXIT:
    return parse_exit();
  case TOKEN_RETURN:
    return parse_return_stmt();
  default:
    parser_diagnostic(DIAGNOSTIC_ERROR, "statement expected");
  }
  return NULL;
}

ast_node *parse_if_branch() {
  ast_node *node = ast_node_init(AST_NODE_IF_BRANCH);
  node->if_branch.condition = parse_expr();
  expect(TOKEN_THEN);
  node->if_branch.body = parse_stmt_sequence();
  return node;
}

ast_node *parse_if_stmt() {
  ast_node *node = ast_node_init(AST_NODE_IF);
  node->if_stmt.branches = (ast_nodes){0};
  // IF expression THEN StatementSequence
  expect(TOKEN_IF);
  da_append(&node->if_stmt.branches, parse_if_branch());
  // {ELSIF expression THEN StatementSequence}
  set_sync_set(2, TOKEN_ELSE, TOKEN_END);
  parse_sequence(&node->if_stmt.branches, parse_if_branch, TOKEN_ELSIF, false);
  // [ELSE StatementSequence]
  if (match(TOKEN_ELSE)) {
    ast_node *else_branch = ast_node_init(AST_NODE_IF_BRANCH);
    else_branch->if_branch.condition = NULL;
    else_branch->if_branch.body = parse_stmt_sequence();
    da_append(&node->if_stmt.branches, else_branch);
  }
  // END
  expect(TOKEN_END);
  return node;
}

ast_node *parse_range() {
  // expression
  ast_node *lhs = parse_expr();
  // [".." expression]
  ast_operator_kind oper = AST_OPERATOR_NONE;
  if ((oper = get_operator(1, AST_OPERATOR_RANGE)) != AST_OPERATOR_NONE) {
    lhs = make_binary(lhs, oper, parse_expr());
  }
  return lhs;
}

ast_node *parse_case_branch() {
  ast_node *node = ast_node_init(AST_NODE_CASE_BRANCH);
  node->case_branch.labels = (ast_nodes){0};
  // CaseLabels {',' CaseLabels}
  set_sync_set(1, TOKEN_COLON);
  parse_sequence(&node->case_branch.labels, parse_range, TOKEN_COMMA, true);
  // ':' StatementSequence
  expect(TOKEN_COLON);
  node->case_branch.body = parse_stmt_sequence();
  return node;
}

ast_node *parse_case_stmt() {
  ast_node *node = ast_node_init(AST_NODE_CASE);
  node->case_stmt.branches = (ast_nodes){0};
  // CASE expression OF
  expect(TOKEN_CASE);
  node->case_stmt.expr = parse_expr();
  expect(TOKEN_OF);
  // case {'|' case}
  set_sync_set(2, TOKEN_ELSE, TOKEN_END);
  // NOTE: case branches aren't optional as in language spec
  parse_sequence(&node->case_stmt.branches, parse_case_branch, TOKEN_PIPE,
                 true);
  // [ELSE StatementSequence]
  if (match(TOKEN_ELSE)) {
    ast_node *else_branch = ast_node_init(AST_NODE_CASE_BRANCH);
    else_branch->case_branch.labels = (ast_nodes){0};
    else_branch->case_branch.body = parse_stmt_sequence();
    da_append(&node->case_stmt.branches, else_branch);
  }
  // END
  expect(TOKEN_END);
  return node;
}

ast_node *parse_while_stmt() {
  ast_node *node = ast_node_init(AST_NODE_LOOP);
  // WHILE expression
  node->loop_stmt.repeat = false;
  expect(TOKEN_WHILE);
  node->loop_stmt.condition = parse_expr();
  // DO
  expect(TOKEN_DO);
  // StatementSequence
  set_sync_set(1, TOKEN_END);
  node->loop_stmt.body = parse_stmt_sequence();
  // END
  expect(TOKEN_END);
  return node;
}

ast_node *parse_repeat_stmt() {
  ast_node *node = ast_node_init(AST_NODE_LOOP);
  node->loop_stmt.repeat = true;
  // REPEAT
  expect(TOKEN_REPEAT);
  // StatementSequence
  set_sync_set(1, TOKEN_UNTIL);
  node->loop_stmt.body = parse_stmt_sequence();
  // UNTIL expression
  expect(TOKEN_UNTIL);
  node->loop_stmt.condition = parse_expr();
  return node;
}

ast_node *parse_loop_stmt() {
  ast_node *node = ast_node_init(AST_NODE_LOOP);
  node->loop_stmt.condition = NULL;
  node->loop_stmt.repeat = false;
  // LOOP
  expect(TOKEN_LOOP);
  // StatementSequence
  set_sync_set(1, TOKEN_END);
  node->loop_stmt.body = parse_stmt_sequence();
  // END
  expect(TOKEN_END);
  return node;
}

ast_node *parse_with_stmt() {
  ast_node *node = ast_node_init(AST_NODE_WITH);
  // WITH qualident
  expect(TOKEN_WITH);
  node->with_stmt.variable = parse_qualident();
  // ':' qualident
  expect(TOKEN_COLON);
  node->with_stmt.type = parse_qualident();
  // DO
  expect(TOKEN_DO);
  // StatementSequence
  set_sync_set(1, TOKEN_END);
  node->with_stmt.body = parse_stmt_sequence();
  // END
  expect(TOKEN_END);
  return node;
}

ast_node *parse_exit() {
  ast_node *node = ast_node_init(AST_NODE_EXIT);
  expect(TOKEN_EXIT);
  return node;
}

ast_node *parse_return_stmt() {
  // RETURN
  ast_node *node = ast_node_init(AST_NODE_RETURN);
  expect(TOKEN_RETURN);
  // [expression]
  switch (peek().kind) {
  case TOKEN_MIN:
  case TOKEN_PLUS:
  case TOKEN_INTEGER:
  case TOKEN_REAL:
  case TOKEN_CHARCONST:
  case TOKEN_STRING:
  case TOKEN_NIL:
  case TOKEN_LBRACE:
  case TOKEN_IDENT:
  case TOKEN_LPAREN:
  case TOKEN_TILDE:
    node->return_stmt.value = parse_expr();
    break;
  default:
    node->return_stmt.value = NULL;
    break;
  }
  return node;
}

ast_nodes parse_expr_list() {
  // FIXME: avoid infinite recursion (through designator)
  ast_nodes expressions = {0};
  // expression {',' expression}
  parse_sequence(&expressions, parse_expr, TOKEN_COMMA, true);
  return expressions;
}

ast_nodes parse_actual_parameters() {
  ast_nodes parameters = (ast_nodes){0};
  // '('
  expect(TOKEN_LPAREN);
  // [ExpList]
  if (peek().kind != TOKEN_RPAREN) {
    set_sync_set(1, TOKEN_RPAREN);
    parameters = parse_expr_list();
  };
  // ')'
  expect(TOKEN_RPAREN);
  return parameters;
}

ast_node *parse_assignment_or_procedure_call() {
  ast_node *node = NULL;
  ast_node *designator = parse_designator();
  if (match(TOKEN_COLONEQ)) {
    // designator ":=" expression
    node = ast_node_init(AST_NODE_ASSIGNMENT);
    node->assignment.designator = designator;
    node->assignment.expression = parse_expr();
  } else {
    // designator [ActualParameters]
    node = designator;
  }
  return node;
}

ast_node *parse_selector_field() {
  ast_node *node = ast_node_init(AST_NODE_SELECTOR_FIELD);
  expect(TOKEN_DOT);
  node->selector_field.ident = expect(TOKEN_IDENT).value.name;
  return node;
}

ast_node *parse_selector_index() {
  ast_node *node = ast_node_init(AST_NODE_SELECTOR_INDEX);
  // '['
  expect(TOKEN_LBRACKET);
  // ExpList
  set_sync_set(1, TOKEN_RBRACKET);
  node->selector_index.i = parse_expr_list();
  // ']'
  expect(TOKEN_RBRACKET);
  return node;
}

ast_node *parse_selector_apply() {
  ast_node *node = ast_node_init(AST_NODE_SELECTOR_APPLY);
  // '('
  expect(TOKEN_LPAREN);
  // [ExpList]
  node->selector_apply.args = (ast_nodes){0};
  if (peek().kind != TOKEN_RPAREN) {
    set_sync_set(1, TOKEN_RPAREN);
    node->selector_apply.args = parse_expr_list();
  };
  // ')'
  expect(TOKEN_RPAREN);
  return node;
}

ast_node *parse_selector_deref() {
  ast_node *node = ast_node_init(AST_NODE_SELECTOR_DEREF);
  expect(TOKEN_CARET);
  return node;
}

ast_node *parse_designator() {
  ast_node *node = ast_node_init(AST_NODE_DESIGNATOR);
  // ident
  node->designator.base = expect(TOKEN_IDENT).value.name;
  // NOTE: in language spec base is qualident, here the prefix is the base and
  //       the ident is captured through a selector (if present)

  // {'.' ident | '[' ExpList ']' | '(' [ExpList] ')' | '^' }
  node->designator.selectors = (ast_nodes){0};
  bool done = false;
  while (!done) {
    switch (peek().kind) {
    case TOKEN_DOT:
      da_append(&node->designator.selectors, parse_selector_field());
      break;
    case TOKEN_LBRACKET:
      da_append(&node->designator.selectors, parse_selector_index());
      break;
    case TOKEN_LPAREN:
      // NOTE: apply selector includes procedure calls and type guards
      da_append(&node->designator.selectors, parse_selector_apply());
      break;
    case TOKEN_CARET:
      da_append(&node->designator.selectors, parse_selector_deref());
      break;
    default:
      done = true;
      break;
    }
  }
  return node;
}

ast_node *parse_qualident() {
  ast_node *node = ast_node_init(AST_NODE_QUALIDENT);
  token ident = expect(TOKEN_IDENT);
  if (match(TOKEN_DOT)) {
    node->qualident.prefix = ident.value.name;
    node->qualident.ident = expect(TOKEN_IDENT).value.name;
  } else {
    node->qualident.prefix = NULL;
    node->qualident.ident = ident.value.name;
  }
  return node;
}

ast_node *parse_factor() {
  ast_node *node = NULL;
  if (peek().kind == TOKEN_INTEGER) {
    node = make_literal(expect(TOKEN_INTEGER));
  } else if (peek().kind == TOKEN_REAL) {
    node = make_literal(expect(TOKEN_REAL));
  } else if (peek().kind == TOKEN_CHARCONST) {
    node = make_literal(expect(TOKEN_CHARCONST));
  } else if (peek().kind == TOKEN_STRING) {
    node = make_literal(expect(TOKEN_STRING));
  } else if (peek().kind == TOKEN_NIL) {
    node = make_literal(expect(TOKEN_NIL));
  } else if (match(TOKEN_LBRACE)) {
    // '{'
    node = ast_node_init(AST_NODE_SET);
    node->set.elements = (ast_nodes){0};
    if (peek().kind != TOKEN_RBRACE) {
      // element {',' element}
      set_sync_set(1, TOKEN_RBRACE);
      parse_sequence(&node->set.elements, parse_range, TOKEN_COMMA, true);
    }
    // '}'
    expect(TOKEN_RBRACE);
  } else if (peek().kind == TOKEN_IDENT) {
    // designator [ActualParameters]
    node = parse_designator();
  } else if (match(TOKEN_LPAREN)) {
    // '(' expression ')'
    node = parse_expr();
    expect(TOKEN_RPAREN);
  } else if (match(TOKEN_TILDE)) {
    node = make_unary(AST_OPERATOR_NEG, parse_factor());
  } else {
    parser_diagnostic(DIAGNOSTIC_ERROR, "factor expected");
  }
  return node;
}

ast_node *parse_term() {
  // factor
  ast_node *lhs = parse_factor();
  // {MulOperator factor}
  ast_operator_kind oper;
  // MulOperator = '*' | '/' | DIV | MOD | '&'
  while ((oper = get_operator(5, AST_OPERATOR_MUL, AST_OPERATOR_DIV,
                              AST_OPERATOR_INT_DIV, AST_OPERATOR_MOD,
                              AST_OPERATOR_AND)) != AST_OPERATOR_NONE) {
    lhs = make_binary(lhs, oper, parse_factor());
  }
  return lhs;
}

ast_node *parse_simple_expr() {
  ast_node *lhs = NULL;
  // ['+' | '-'] term
  if (match(TOKEN_MIN)) {
    lhs = make_unary(AST_OPERATOR_MIN, parse_term());
  } else {
    match(TOKEN_PLUS);
    lhs = parse_term();
  }
  // {AddOperator term}
  ast_operator_kind oper = AST_OPERATOR_NONE;
  // AddOperator = '+' | '-' | OR
  while ((oper = get_operator(3, AST_OPERATOR_PLUS, AST_OPERATOR_MIN,
                              AST_OPERATOR_OR)) != AST_OPERATOR_NONE) {
    lhs = make_binary(lhs, oper, parse_term());
  }
  return lhs;
}

ast_node *parse_expr() {
  // SimpleExpression
  ast_node *lhs = parse_simple_expr();
  // [relation SimpleExpression]
  ast_operator_kind oper = AST_OPERATOR_NONE;
  if ((oper = get_operator(8, AST_OPERATOR_EQ, AST_OPERATOR_NEQ,
                           AST_OPERATOR_LT, AST_OPERATOR_LE, AST_OPERATOR_GT,
                           AST_OPERATOR_GE, AST_OPERATOR_IN,
                           AST_OPERATOR_IS)) != AST_OPERATOR_NONE) {
    lhs = make_binary(lhs, oper, parse_simple_expr());
  }
  return lhs;
}
