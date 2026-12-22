#ifndef PARSER_H
#define PARSER_H

#include "global.h"
#include <stdbool.h>
#include <stdint.h>

typedef enum {
  AST_NODE_MODULE,
  AST_NODE_IMPORT,
  AST_NODE_FORMAL_PARAMETER,
  AST_NODE_FORMAL_PARAMETERS,
  AST_NODE_DECLARATION,
  AST_NODE_FIELD,
  AST_NODE_TYPE,
  AST_NODE_ASSIGNMENT,
  AST_NODE_DESIGNATOR,
  AST_NODE_SELECTOR_FIELD,
  AST_NODE_SELECTOR_INDEX,
  AST_NODE_SELECTOR_APPLY,
  AST_NODE_SELECTOR_DEREF,
  AST_NODE_QUALIDENT,
  AST_NODE_IDENTDEF,
  AST_NODE_UNARY,
  AST_NODE_BINARY,
  AST_NODE_LITERAL,
  AST_NODE_SET,
  AST_NODE_IF,
  AST_NODE_IF_BRANCH,
  AST_NODE_CASE,
  AST_NODE_CASE_BRANCH,
  AST_NODE_LOOP,
  AST_NODE_WITH,
  AST_NODE_RETURN,
  AST_NODE_EXIT
} ast_node_kind;

typedef enum {
  AST_DECLARATION_CONST,
  AST_DECLARATION_TYPE,
  AST_DECLARATION_VAR,
  AST_DECLARATION_PROCEDURE,
  AST_DECLARATION_PROCEDURE_FORWARD
} ast_declaration_kind;

typedef enum {
  AST_TYPE_QUALIDENT,
  AST_TYPE_ARRAY,
  AST_TYPE_RECORD,
  AST_TYPE_POINTER,
  AST_TYPE_PROCEDURE
} ast_type_kind;

typedef enum {
  AST_LITERAL_INTEGER,
  AST_LITERAL_REAL,
  AST_LITERAL_CHAR,
  AST_LITERAL_STRING,
  AST_LITERAL_NIL
} ast_literal_kind;

typedef enum {
  AST_OPERATOR_NONE,
  AST_OPERATOR_NEG,
  AST_OPERATOR_PLUS,
  AST_OPERATOR_MIN,
  AST_OPERATOR_OR,
  AST_OPERATOR_MUL,
  AST_OPERATOR_DIV,
  AST_OPERATOR_INT_DIV,
  AST_OPERATOR_MOD,
  AST_OPERATOR_AND,
  AST_OPERATOR_EQ,
  AST_OPERATOR_NEQ,
  AST_OPERATOR_LT,
  AST_OPERATOR_LE,
  AST_OPERATOR_GT,
  AST_OPERATOR_GE,
  AST_OPERATOR_IN,
  AST_OPERATOR_IS,
  AST_OPERATOR_RANGE
} ast_operator_kind;

typedef struct ast_nodes {
  struct ast_node **data;
  size_t len;
  size_t cap;
} ast_nodes;

void ast_nodes_free(ast_nodes nodes);

typedef struct ast_node {
  ast_node_kind kind;

  union {
    struct {
      name *ident;
      ast_nodes imports;
      ast_nodes declarations;
      ast_nodes body;
    } module;
    struct {
      name *module;
      name *binding; // NULL for no binding
    } import;
    struct {
      name *ident;
      struct ast_node *type;
      bool type_owner;
      bool variable; // FALSE for value
    } formal_parameter;
    struct {
      ast_nodes parameters;
      struct ast_node *return_type; // NULL for void
    } formal_parameters;
    struct {
      struct ast_node *identdef;
      struct ast_node *type;
      bool type_owner;
    } field;
    struct {
      ast_declaration_kind kind;
      struct ast_node *identdef;
      union {
        struct ast_node *const_declaration;
        struct ast_node *type_declaration;
        struct {
          struct ast_node *type;
          bool type_owner;
        } var_declaration;
        struct {
          bool assignable;
          struct ast_node *formal_parameters;
          ast_nodes declarations;
          ast_nodes body;
        } procedure_declaration;
        struct ast_node *procedure_forward_declaration;
      };
    } declaration;
    struct {
      ast_type_kind kind;
      union {
        struct ast_node *qualident;
        struct {
          ast_nodes sizes;
          struct ast_node *type;
        } array;
        struct {
          struct ast_node *base_type; // NULL for no base type
          ast_nodes fields;
        } record;
        struct ast_node *pointer;
        struct ast_node *procedure;
      };
    } type;
    struct {
      struct ast_node *designator;
      struct ast_node *expression;
    } assignment;
    struct {
      name *base;
      ast_nodes selectors;
    } designator;
    struct {
      name *ident;
    } selector_field;
    struct {
      ast_nodes i;
    } selector_index;
    struct {
      ast_nodes args;
    } selector_apply;
    struct {
      name *prefix;
      name *ident;
    } qualident;
    struct {
      name *ident;
      bool exported;
    } identdef;
    struct {
      ast_operator_kind oper;
      struct ast_node *lhs;
      struct ast_node *rhs; // NULL for unary operators
    } binary;
    struct {
      ast_literal_kind kind;
      union {
        uint64_t integer;
        double real;
        char character;
        char *string;
      } value;
    } literal;
    struct {
      ast_nodes elements;
    } set;
    struct {
      struct ast_node *condition; // NULL for else branch
      ast_nodes body;
    } if_branch;
    struct {
      ast_nodes branches;
    } if_stmt;
    struct {
      ast_nodes labels; // default branch has no labels
      ast_nodes body;
    } case_branch;
    struct {
      struct ast_node *expr;
      ast_nodes branches;
    } case_stmt;
    struct {
      struct ast_node *condition; // NULL for loop statement
      bool repeat;
      ast_nodes body;
    } loop_stmt;
    struct {
      struct ast_node *variable;
      struct ast_node *type;
      ast_nodes body;
    } with_stmt;
    struct {
      struct ast_node *value; // NULL for no return value
    } return_stmt;
  };
  // semantic info
  struct {
    symbol *symbol;
    type *type;
  } sema;
  // file location
  char *filename;
  int line;
  int column;
} ast_node;

void parser_init();
bool parser_done();

ast_node *ast_node_init(ast_node_kind kind);
void ast_node_free(ast_node *node);

// LL(1) parser functions

ast_nodes parse_files(strings *filenames);

// module is the entry point for a file
ast_node *parse_module();

ast_nodes parse_import_list();
ast_nodes parse_declaration_sequence();
ast_nodes parse_stmt_sequence();
ast_node *parse_formal_parameters();
ast_node *parse_type();
ast_node *parse_stmt();
ast_node *parse_if_stmt();
ast_node *parse_case_stmt();
ast_node *parse_while_stmt();
ast_node *parse_repeat_stmt();
ast_node *parse_loop_stmt();
ast_node *parse_with_stmt();
ast_node *parse_exit();
ast_node *parse_return_stmt();
ast_node *parse_assignment_or_procedure_call();
ast_node *parse_designator();
ast_node *parse_qualident();
ast_node *parse_expr();

void print_ast_node(ast_node *node, int indent); // ident = 0 for top level

#endif // PARSER_H
