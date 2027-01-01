#define _GNU_SOURCE
#include "containers.h"
#include "diagnostic.h"
#include "global.h"
#include "lexer.h"
#include "parser.h"
#include "sema.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

int tests_run;

// https://jera.com/techinfo/jtns/jtn002

#define mu_check(call)                                                         \
  do {                                                                         \
    char *err = (call);                                                        \
    if (err)                                                                   \
      return err;                                                              \
  } while (0)

// https://stackoverflow.com/questions/2670816/how-can-i-use-the-compile-time-constant-line-in-a-string/2671100
#define STRINGIZE_(x) #x
#define STRINGIZE(x) STRINGIZE_(x)

#define mu_assert(test)                                                        \
  do {                                                                         \
    if (!(test))                                                               \
      return #test " failed at line " STRINGIZE(__LINE__);                     \
  } while (0)

#define mu_run_test(test)                                                      \
  do {                                                                         \
    char *message = test();                                                    \
    tests_run++;                                                               \
    if (message) {                                                             \
      printf("FAIL %s\n", #test);                                              \
      return message;                                                          \
    } else {                                                                   \
      printf("PASS %s\n", #test);                                              \
    }                                                                          \
  } while (0)

static char *test_dynamic_arrays() {
  numbers a = {0};
  da_append(&a, 1);
  da_append(&a, 3);
  da_append(&a, 4);
  mu_assert(a.len == 3);
  mu_assert(da_index_of(&a, 5, da_number_eq) == -1);
  mu_assert(da_index_of(&a, 3, da_number_eq) == 1);
  mu_assert(da_index_of(&a, 4, da_number_eq) == 2);
  mu_assert(da_pop(&a) == 4);
  mu_assert(a.len == 2);
  mu_assert(da_index_of(&a, 4, da_number_eq) == -1);
  strings b = {0};
  da_append(&b, "Hello");
  da_append(&b, "world");
  da_append(&b, "!");
  mu_assert(b.len == 3);
  mu_assert(da_index_of(&b, "Hello", da_string_eq) == 0);
  mu_assert(da_index_of(&b, "hello", da_string_eq) == -1);
  free(a.data);
  free(b.data);
  return 0;
}

unsigned long hashmap_string_1_hash(const char *_) { return 1; }

static char *test_hashmap_string() {
  hashmap_string *hs = hashmap_string_init(NULL);
  mu_assert(hashmap_string_find(hs, "a") == NULL);
  mu_assert(hashmap_string_insert(hs, "a", "1") == 1);
  mu_assert(hashmap_string_insert(hs, "a", "2") == 0);
  hashmap_string_insert(hs, "b", "2");
  mu_assert(strcmp((char *)hashmap_string_find(hs, "a"), "1") == 0);
  mu_assert(strcmp((char *)hashmap_string_find(hs, "b"), "2") == 0);
  hashmap_string_delete(hs, "a");
  hashmap_string_delete(hs, "b");
  mu_assert(hashmap_string_find(hs, "a") == NULL);
  mu_assert(hashmap_string_find(hs, "b") == NULL);
  // collisions
  hs->hashf = hashmap_string_1_hash;
  hashmap_string_insert(hs, "a", "1");
  hashmap_string_insert(hs, "b", "2");
  hashmap_string_insert(hs, "c", "3");
  mu_assert(strcmp((char *)hashmap_string_find(hs, "a"), "1") == 0);
  mu_assert(strcmp((char *)hashmap_string_find(hs, "b"), "2") == 0);
  mu_assert(strcmp((char *)hashmap_string_find(hs, "c"), "3") == 0);
  hashmap_string_delete(hs, "b");
  mu_assert(strcmp((char *)hashmap_string_find(hs, "a"), "1") == 0);
  mu_assert(hashmap_string_find(hs, "b") == NULL);
  mu_assert(strcmp((char *)hashmap_string_find(hs, "c"), "3") == 0);
  hashmap_string_delete(hs, "a");
  mu_assert(hashmap_string_find(hs, "a") == NULL);
  mu_assert(hashmap_string_find(hs, "b") == NULL);
  mu_assert(strcmp((char *)hashmap_string_find(hs, "c"), "3") == 0);
  hashmap_string_delete(hs, "c");
  mu_assert(hashmap_string_find(hs, "a") == NULL);
  mu_assert(hashmap_string_find(hs, "b") == NULL);
  mu_assert(hashmap_string_find(hs, "c") == NULL);
  hashmap_string_free(hs, hashmap_value_free_none);
  return 0;
}

static char *containers_testsuite() {
  printf("SUITE containers\n");
  mu_run_test(test_dynamic_arrays);
  mu_run_test(test_hashmap_string);
  return 0;
}

static char *test_buffer_pair() {
  char data[4 * BUFFER_SIZE + 1];
  memset(data, 'a', 4 * BUFFER_SIZE);
  data[4 * BUFFER_SIZE] = '\0';
  // get data as file pointer
  FILE *fp = fmemopen((void *)data, strlen(data), "r");
  mu_assert(fp != NULL);
  // read file using buffer pair
  int i = 0;
  char c;
  init_buffer_fp(fp);
  while ((c = next_char())) {
    mu_assert(c == 'a');
    i++;
  }
  mu_assert(i == (4 * BUFFER_SIZE));
  // TODO: also close file if test fails
  close_file();
  return 0;
}

typedef struct tokens {
  token *data;
  size_t len;
  size_t cap;
} tokens;

static char *test_lexer(char *source_code, tokens expected_tokens) {
  lexer_init();
  // get source code as file pointer
  FILE *fp = fmemopen((void *)source_code, strlen(source_code), "r");
  mu_assert(fp != NULL);
  // initialize lexer and state
  init_buffer_fp(fp);
  token next;
  size_t i = 0;
  // fetch tokens
  clear_diagnostics();
  while ((next = next_token()).kind != TOKEN_EOF) {
    token expected = expected_tokens.data[i];
    mu_assert(expected.kind == next.kind);
    switch (expected.kind) {
    case TOKEN_INTEGER:
      mu_assert(expected.value.integer == next.value.integer);
      break;
    case TOKEN_REAL:
      mu_assert(expected.value.real == next.value.real);
      break;
    case TOKEN_CHARCONST:
      mu_assert(expected.value.character == next.value.character);
      break;
    case TOKEN_STRING:
      mu_assert(strcmp(expected.value.string, next.value.string) == 0);
      // free string of next token if not empty
      if (strcmp(next.value.string, "") != 0) {
        free(next.value.string);
      }
      break;
    case TOKEN_IDENT:
      mu_assert(strcmp(expected.value.name, next.value.name) == 0);
      // free symbol made using make_ident_token()
      free(expected.value.name);
      break;
    default:
      break;
    }
    i++;
  }
  mu_assert(get_diagnostics().len == 0);
  mu_assert(expected_tokens.len == i);
  close_file();
  // clean up array of expected tokens
  free(expected_tokens.data);
  lexer_free();
  return 0;
}

token make_token(token_kind type) {
  token t;
  t.kind = type;
  return t;
}

token make_integer_token(int i) {
  token t;
  t.kind = TOKEN_INTEGER;
  t.value.integer = i;
  return t;
}

token make_real_token(double r) {
  token t;
  t.kind = TOKEN_REAL;
  t.value.real = r;
  return t;
}

token make_charconst_token(char c) {
  token t;
  t.kind = TOKEN_CHARCONST;
  t.value.character = c;
  return t;
}

token make_string_token(char *s) {
  token t;
  t.kind = TOKEN_STRING;
  t.value.string = s;
  return t;
}

token make_ident_token(char *lexeme) {
  token t;
  t.kind = TOKEN_IDENT;
  name *ident = strdup(lexeme);
  t.value.name = ident;
  return t;
}

static char *test_lexer_expression() {
  char *source_code = "5 + 0FFFH - 2.13 * (1.5E-10 / 1.D10)";
  tokens expected_tokens = {0};
  da_append(&expected_tokens, make_integer_token(5));
  da_append(&expected_tokens, make_token(TOKEN_PLUS));
  da_append(&expected_tokens, make_integer_token(4095));
  da_append(&expected_tokens, make_token(TOKEN_MIN));
  da_append(&expected_tokens, make_real_token(2.13));
  da_append(&expected_tokens, make_token(TOKEN_STAR));
  da_append(&expected_tokens, make_token(TOKEN_LPAREN));
  da_append(&expected_tokens, make_real_token(0.00000000015));
  da_append(&expected_tokens, make_token(TOKEN_SLASH));
  da_append(&expected_tokens, make_real_token(10000000000));
  da_append(&expected_tokens, make_token(TOKEN_RPAREN));
  return test_lexer(source_code, expected_tokens);
}

static char *test_lexer_variable() {
  char *source_code = "age : ARRAY 2 OF INTEGER; age := {1, 2};";
  tokens expected_tokens = {0};
  da_append(&expected_tokens, make_ident_token("age"));
  da_append(&expected_tokens, make_token(TOKEN_COLON));
  da_append(&expected_tokens, make_token(TOKEN_ARRAY));
  da_append(&expected_tokens, make_integer_token(2));
  da_append(&expected_tokens, make_token(TOKEN_OF));
  da_append(&expected_tokens, make_ident_token("INTEGER"));
  da_append(&expected_tokens, make_token(TOKEN_SEMICOLON));
  da_append(&expected_tokens, make_ident_token("age"));
  da_append(&expected_tokens, make_token(TOKEN_COLONEQ));
  da_append(&expected_tokens, make_token(TOKEN_LBRACE));
  da_append(&expected_tokens, make_integer_token(1));
  da_append(&expected_tokens, make_token(TOKEN_COMMA));
  da_append(&expected_tokens, make_integer_token(2));
  da_append(&expected_tokens, make_token(TOKEN_RBRACE));
  da_append(&expected_tokens, make_token(TOKEN_SEMICOLON));
  return test_lexer(source_code, expected_tokens);
}

static char *test_lexer_ignore() {
  char *source_code = "x\t\n(* this is a comment *)\ny";
  tokens expected_tokens = {0};
  da_append(&expected_tokens, make_ident_token("x"));
  da_append(&expected_tokens, make_ident_token("y"));
  return test_lexer(source_code, expected_tokens);
}

static char *test_lexer_string() {
  char *source_code = "\"c\" \"\" 23X \"Hello!\"";
  tokens expected_tokens = {0};
  da_append(&expected_tokens, make_charconst_token('c'));
  da_append(&expected_tokens, make_string_token(""));
  da_append(&expected_tokens, make_charconst_token('#'));
  da_append(&expected_tokens, make_string_token("Hello!"));
  return test_lexer(source_code, expected_tokens);
}

static char *lexer_testsuite() {
  printf("SUITE lexer\n");
  mu_run_test(test_buffer_pair);
  mu_run_test(test_lexer_expression);
  mu_run_test(test_lexer_variable);
  mu_run_test(test_lexer_ignore);
  mu_run_test(test_lexer_string);
  return 0;
}

static char *test_parse_node_start(char *source_code, bool filename,
                                   ast_node *(*parser)(void), ast_node **root) {
  // get source code as file pointer
  FILE *fp = NULL;
  if (filename) {
    fp = fopen(source_code, "r");
  } else {
    fp = fmemopen((void *)source_code, strlen(source_code), "r");
  }
  mu_assert(fp != NULL);
  // initialize lexer and state
  init_buffer_fp(fp);
  // parse node
  clear_diagnostics();
  lexer_init();
  parser_init();
  *root = parser();
  lexer_free();
  print_diagnostics();
  mu_assert(get_diagnostics().len == 0);
  mu_assert(parser_done());
  // destroy file
  close_file();
  return 0;
}

void test_parse_node_end(ast_node *root) {
  ast_node_free(root);
  clear_diagnostics();
  root = NULL;
}

static char *test_parse_nodes_start(char *source_code,
                                    ast_nodes (*parser)(void),
                                    ast_nodes *root) {
  // get source code as file pointer
  FILE *fp = fmemopen((void *)source_code, strlen(source_code), "r");
  mu_assert(fp != NULL);
  // initialize lexer and state
  init_buffer_fp(fp);
  // parse node
  clear_diagnostics();
  lexer_init();
  parser_init();
  *root = parser();
  lexer_free();
  mu_assert(get_diagnostics().len == 0);
  mu_assert(parser_done());
  // destroy file
  close_file();
  return 0;
}

void test_parse_nodes_end(ast_nodes *root) {
  ast_nodes_free(*root);
  clear_diagnostics();
  root->len = 0;
  root->cap = 0;
}

static char *assert_node_binary_integer(ast_node *node, uint left,
                                        ast_operator_kind oper, uint right) {
  mu_assert(node->kind == AST_NODE_BINARY);
  mu_assert(node->binary.lhs->kind == AST_NODE_LITERAL);
  mu_assert(node->binary.lhs->literal.kind == AST_LITERAL_INTEGER);
  mu_assert(node->binary.lhs->literal.value.integer == left);
  mu_assert(node->binary.oper == oper);
  mu_assert(node->binary.rhs->kind == AST_NODE_LITERAL);
  mu_assert(node->binary.rhs->literal.kind == AST_LITERAL_INTEGER);
  mu_assert(node->binary.rhs->literal.value.integer == right);
  return 0;
}

static char *test_parser_expressions() {
  ast_node *node = NULL;
  mu_check(test_parse_node_start("5 + 3", false, parse_expr, &node));
  mu_assert(node != NULL);
  mu_check(assert_node_binary_integer(node, 5, AST_OPERATOR_PLUS, 3));
  test_parse_node_end(node);
  return 0;
}

static char *assert_node_qualident(ast_node *node, const char *prefix,
                                   const char *name) {
  mu_assert(node->kind == AST_NODE_QUALIDENT);
  mu_assert(strcmp(node->qualident.ident, name) == 0);
  if (prefix == NULL) {
    mu_assert(node->qualident.prefix == NULL);
  } else {
    mu_assert(strcmp(node->qualident.prefix, prefix) == 0);
  }
  return 0;
}

static char *test_parser_qualident() {
  ast_node *node = NULL;
  mu_check(test_parse_node_start("x.y", false, parse_qualident, &node));
  mu_assert(node != NULL);
  mu_check(assert_node_qualident(node, "x", "y"));
  test_parse_node_end(node);
  mu_check(test_parse_node_start("x", false, parse_qualident, &node));
  mu_assert(node != NULL);
  mu_check(assert_node_qualident(node, NULL, "x"));
  test_parse_node_end(node);
  return 0;
}

static char *assert_node_designator_base(ast_node *node, const char *name) {
  mu_assert(node->kind == AST_NODE_DESIGNATOR);
  mu_assert(strcmp(node->designator.base, name) == 0);
  return 0;
}

static char *assert_node_designator_selector_field(ast_node *node,
                                                   const char *name) {
  mu_assert(node->kind == AST_NODE_SELECTOR_FIELD);
  mu_assert(strcmp(node->selector_field.ident, name) == 0);
  return 0;
}

static char *assert_node_designator_selector_index(ast_node *node, uint len) {
  mu_assert(node->kind == AST_NODE_SELECTOR_INDEX);
  mu_assert(node->selector_index.i.len == len);
  return 0;
}

static char *assert_node_designator_selector_deref(ast_node *node) {
  mu_assert(node->kind == AST_NODE_SELECTOR_DEREF);
  return 0;
}

static char *assert_node_designator_selector_apply(ast_node *node, uint len) {
  mu_assert(node->kind == AST_NODE_SELECTOR_APPLY);
  mu_assert(node->selector_apply.args.len == len);
  return 0;
}

static char *test_parser_designator() {
  ast_node *node = NULL;
  mu_check(
      test_parse_node_start("x^.z[i](y, 1)", false, parse_designator, &node));
  mu_assert(node != NULL);
  mu_check(assert_node_designator_base(node, "x"));
  mu_assert(node->designator.selectors.len == 4);
  mu_check(assert_node_designator_selector_deref(
      node->designator.selectors.data[0]));
  mu_check(assert_node_designator_selector_field(
      node->designator.selectors.data[1], "z"));
  mu_check(assert_node_designator_selector_index(
      node->designator.selectors.data[2], 1));
  mu_check(assert_node_designator_selector_apply(
      node->designator.selectors.data[3], 2));
  test_parse_node_end(node);
  return 0;
}

static char *assert_node_assignment(ast_node *node) {
  mu_assert(node->kind == AST_NODE_ASSIGNMENT);
  mu_assert(node->assignment.designator != NULL);
  mu_assert(node->assignment.expression != NULL);
  return 0;
}

static char *test_parser_assignment_or_procedure_call() {
  ast_node *node = NULL;
  mu_check(test_parse_node_start("x := 3", false,
                                 parse_assignment_or_procedure_call, &node));
  mu_assert(node != NULL);
  mu_check(assert_node_assignment(node));
  test_parse_node_end(node);
  // NOTE: procedure call is a designator
  return 0;
}

static char *assert_node_return(ast_node *node) {
  mu_assert(node->kind == AST_NODE_RETURN);
  mu_assert(node->return_stmt.value != NULL);
  return 0;
}

static char *test_parser_return_stmt() {
  ast_node *node = NULL;
  mu_check(test_parse_node_start("RETURN x", false, parse_return_stmt, &node));
  mu_assert(node != NULL);
  mu_check(assert_node_return(node));
  test_parse_node_end(node);
  return 0;
}

static char *assert_node_exit(ast_node *node) {
  mu_assert(node->kind == AST_NODE_EXIT);
  return 0;
}

static char *test_parser_exit() {
  ast_node *node = NULL;
  mu_check(test_parse_node_start("EXIT", false, parse_exit, &node));
  mu_assert(node != NULL);
  mu_check(assert_node_exit(node));
  test_parse_node_end(node);
  return 0;
}

static char *assert_node_with(ast_node *node, const char *variable,
                              const char *type, uint stmts) {
  mu_assert(node->kind == AST_NODE_WITH);
  mu_check(assert_node_qualident(node->with_stmt.variable, NULL, variable));
  mu_check(assert_node_qualident(node->with_stmt.type, NULL, type));
  mu_assert(node->with_stmt.body.len == stmts);
  return 0;
}

static char *test_parser_with_stmt() {
  ast_node *node = NULL;
  mu_check(test_parse_node_start(
      "WITH t: CenterNode DO name := t.name; L := t.subnode END", false,
      parse_with_stmt, &node));
  mu_assert(node != NULL);
  mu_check(assert_node_with(node, "t", "CenterNode", 2));
  test_parse_node_end(node);
  return 0;
}

static char *assert_node_loop(ast_node *node, bool condition, bool repeat,
                              uint stmts) {
  mu_assert(node->kind == AST_NODE_LOOP);
  mu_assert(node->loop_stmt.body.len == stmts);
  mu_assert(node->loop_stmt.repeat == repeat);
  if (condition) {
    mu_assert(node->loop_stmt.condition != NULL);
  } else {
    mu_assert(node->loop_stmt.condition == NULL);
  }
  return 0;
}

static char *test_parser_loop_stmt() {
  ast_node *node = NULL;
  mu_check(test_parse_node_start("LOOP print(\"Yes\") END ", false,
                                 parse_loop_stmt, &node));
  mu_assert(node != NULL);
  mu_check(assert_node_loop(node, false, false, 1));
  test_parse_node_end(node);
  return 0;
}

static char *test_parser_repeat_stmt() {
  ast_node *node = NULL;
  mu_check(test_parse_node_start("REPEAT x := x + 1 UNTIL x > 100", false,
                                 parse_repeat_stmt, &node));
  mu_assert(node != NULL);
  mu_check(assert_node_loop(node, true, true, 1));
  test_parse_node_end(node);
  return 0;
}

static char *test_parser_while_stmt() {
  ast_node *node = NULL;
  mu_check(test_parse_node_start("WHILE x > 100 DO x := x - 1 END", false,
                                 parse_while_stmt, &node));
  mu_assert(node != NULL);
  mu_check(assert_node_loop(node, true, false, 1));
  test_parse_node_end(node);
  return 0;
}

static char *assert_node_case(ast_node *node, uint branches) {
  mu_assert(node->kind == AST_NODE_CASE);
  mu_assert(node->case_stmt.expr != NULL);
  mu_assert(node->case_stmt.branches.len == branches);
  return 0;
}

static char *test_parser_case_stmt() {
  ast_node *node = NULL;
  mu_check(test_parse_node_start(
      "CASE ch OF \"A\"..\"Z\": ReadIdentifier | \"0\"..\"9\": ReadNumber | "
      "22X: ReadString ELSE SpecialCharacter END",
      false, parse_case_stmt, &node));
  mu_assert(node != NULL);
  mu_check(assert_node_case(node, 4));
  test_parse_node_end(node);
  return 0;
}

static char *assert_node_if(ast_node *node, uint branches) {
  mu_assert(node->kind == AST_NODE_IF);
  mu_assert(node->if_stmt.branches.len == branches);
  return 0;
}

static char *test_parser_if_stmt() {
  ast_node *node = NULL;
  mu_check(test_parse_node_start(
      "IF (ch >= \"A\") & (ch <= \"Z\") THEN ReadIdentifier ELSIF (ch >= "
      "\"0\") & (ch <= \"9\") THEN ReadNumber ELSIF ch = 22X THEN ReadString "
      "END",
      false, parse_if_stmt, &node));
  mu_assert(node != NULL);
  mu_check(assert_node_if(node, 3));
  test_parse_node_end(node);
  return 0;
}

static char *test_parser_stmt() {
  // N/A
  return 0;
}

static char *assert_node_type_qualident(ast_node *node, const char *name) {
  mu_assert(node->kind == AST_NODE_TYPE);
  mu_assert(node->type.kind == AST_TYPE_QUALIDENT);
  mu_assert(node->type.qualident->kind == AST_NODE_QUALIDENT);
  mu_assert(strcmp(node->type.qualident->qualident.ident, name) == 0);
  return 0;
}

static char *test_parser_type_qualident() {
  ast_node *node = NULL;
  mu_check(test_parse_node_start("Tree", false, parse_type, &node));
  mu_assert(node != NULL);
  mu_check(assert_node_type_qualident(node, "Tree"));
  test_parse_node_end(node);
  return 0;
}

static char *assert_node_type_array(ast_node *node, uint dimensions) {
  mu_assert(node->kind == AST_NODE_TYPE);
  mu_assert(node->type.kind == AST_TYPE_ARRAY);
  mu_assert(node->type.array.sizes.len == dimensions);
  mu_assert(node->type.array.type != NULL);
  mu_assert(node->type.array.type->kind == AST_NODE_TYPE);
  return 0;
}

static char *test_parser_type_array() {
  ast_node *node = NULL;
  mu_check(
      test_parse_node_start("ARRAY 2, 3 OF Tree", false, parse_type, &node));
  mu_assert(node != NULL);
  mu_check(assert_node_type_array(node, 2));
  test_parse_node_end(node);
  return 0;
}

static char *assert_node_type_record(ast_node *node, uint fields,
                                     bool base_type) {
  mu_assert(node->kind == AST_NODE_TYPE);
  mu_assert(node->type.kind == AST_TYPE_RECORD);
  mu_assert(node->type.record.fields.len == fields);
  if (base_type) {
    mu_assert(node->type.record.base_type != NULL);
  } else {
    mu_assert(node->type.record.base_type == NULL);
  }
  return 0;
}

static char *test_parser_type_record() {
  ast_node *node = NULL;
  mu_check(test_parse_node_start(
      "RECORD (Node) name: ARRAY 32 OF CHAR; left, right: Tree END", false,
      parse_type, &node));
  mu_assert(node != NULL);
  mu_check(assert_node_type_record(node, 3, true));
  test_parse_node_end(node);
  return 0;
}

static char *assert_node_type_pointer(ast_node *node, const char *name) {
  mu_assert(node->kind == AST_NODE_TYPE);
  mu_assert(node->type.kind == AST_TYPE_POINTER);
  mu_assert(node->type.pointer != NULL);
  mu_check(assert_node_type_qualident(node->type.pointer, name));
  return 0;
}

static char *test_parser_type_pointer() {
  ast_node *node = NULL;
  mu_check(test_parse_node_start("POINTER TO Node", false, parse_type, &node));
  mu_assert(node != NULL);
  mu_check(assert_node_type_pointer(node, "Node"));
  test_parse_node_end(node);
  return 0;
}

static char *assert_node_type_formal_parameter(ast_node *node, const char *name,
                                               const char *type, bool var) {
  mu_assert(node->kind == AST_NODE_FORMAL_PARAMETER);
  mu_assert(strcmp(node->formal_parameter.ident, name) == 0);
  mu_check(assert_node_type_qualident(node->formal_parameter.type, type));
  mu_assert(node->formal_parameter.variable == var);
  return 0;
}

static char *assert_node_type_procedure(ast_node *node, uint args,
                                        const char *return_type) {
  mu_assert(node->kind == AST_NODE_TYPE);
  mu_assert(node->type.kind == AST_TYPE_PROCEDURE);
  mu_assert(node->type.procedure->formal_parameters.parameters.len == args);
  if (return_type != NULL) {
    mu_check(assert_node_type_qualident(
        node->type.procedure->formal_parameters.return_type, return_type));
  } else {
    mu_assert(node->type.procedure->formal_parameters.return_type == NULL);
  }
  return 0;
}

static char *test_parser_type_procedure() {
  ast_node *node = NULL;
  mu_check(test_parse_node_start("PROCEDURE (x: INTEGER): INTEGER", false,
                                 parse_type, &node));
  mu_assert(node != NULL);
  mu_check(assert_node_type_procedure(node, 1, "INTEGER"));
  mu_check(assert_node_type_formal_parameter(
      node->type.procedure->formal_parameters.parameters.data[0], "x",
      "INTEGER", false));
  test_parse_node_end(node);
  return 0;
}

static char *assert_node_formal_parameters(ast_node *node, uint args,
                                           const char *return_type) {
  mu_assert(node->kind == AST_NODE_FORMAL_PARAMETERS);
  mu_assert(node->formal_parameters.parameters.len == args);
  if (return_type != NULL) {
    mu_check(assert_node_type_qualident(node->formal_parameters.return_type,
                                        return_type));
  } else {
    mu_assert(node->formal_parameters.return_type == NULL);
  }
  return 0;
}

static char *test_parser_formal_parameters() {
  ast_node *node = NULL;
  mu_check(test_parse_node_start("(x, y: INTEGER; VAR z: Node): INTEGER", false,
                                 parse_formal_parameters, &node));
  mu_assert(node != NULL);
  mu_check(assert_node_formal_parameters(node, 3, "INTEGER"));
  mu_check(assert_node_type_formal_parameter(
      node->formal_parameters.parameters.data[0], "x", "INTEGER", false));
  mu_check(assert_node_type_formal_parameter(
      node->formal_parameters.parameters.data[1], "y", "INTEGER", false));
  mu_check(assert_node_type_formal_parameter(
      node->formal_parameters.parameters.data[2], "z", "Node", true));
  test_parse_node_end(node);
  return 0;
}

static char *test_parser_stmt_sequence() {
  // N/A
  return 0;
}

static char *assert_nodes_declarations(ast_nodes *declarations,
                                       uint expected[5]) {
  uint got[5] = {0};
  for (size_t i = 0; i < declarations->len; i++) {
    mu_assert(declarations->data[i]->kind == AST_NODE_DECLARATION);
    switch (declarations->data[i]->declaration.kind) {
    case AST_DECLARATION_CONST:
      got[0] += 1;
      break;
    case AST_DECLARATION_TYPE:
      got[1] += 1;
      break;
    case AST_DECLARATION_VAR:
      got[2] += 1;
      break;
    case AST_DECLARATION_PROCEDURE:
      got[3] += 1;
      break;
    case AST_DECLARATION_PROCEDURE_FORWARD:
      got[4] += 1;
      break;
    }
  }
  for (size_t i = 0; i < 5; i++) {
    mu_assert(expected[i] == got[i]);
  }
  return 0;
}

static char *test_parser_declaration_sequence() {
  ast_nodes nodes = {0};
  mu_check(
      test_parse_nodes_start("CONST N = 32; TYPE X = INTEGER; Y = LONGREAL;"
                             "VAR A, B: INTEGER; PROCEDURE^ F();",
                             parse_declaration_sequence, &nodes));
  uint expected[5] = {1, 2, 2, 0, 1};
  mu_check(assert_nodes_declarations(&nodes, expected));
  test_parse_nodes_end(&nodes);
  return 0;
}

static char *assert_node_import(ast_node *node, const char *module,
                                const char *binding) {
  mu_assert(node->kind == AST_NODE_IMPORT);
  mu_assert(strcmp(node->import.module, module) == 0);
  if (binding == NULL) {
    mu_assert(node->import.binding == NULL);
  } else {
    mu_assert(strcmp(node->import.binding, binding) == 0);
  }
  return 0;
}

static char *test_parser_import_list() {
  ast_nodes nodes = {0};
  mu_check(test_parse_nodes_start("X, Z := Y;", parse_import_list, &nodes));
  mu_assert(nodes.len == 2);
  mu_check(assert_node_import(nodes.data[0], "X", NULL));
  mu_check(assert_node_import(nodes.data[1], "Y", "Z"));
  test_parse_nodes_end(&nodes);
  return 0;
}

static char *assert_node_module(ast_node *node, const char *name, uint imports,
                                uint declarations, uint stmts) {
  mu_assert(node->kind == AST_NODE_MODULE);
  mu_assert(strcmp(node->module.ident, name) == 0);
  mu_assert(node->module.imports.len == imports);
  mu_assert(node->module.declarations.len == declarations);
  mu_assert(node->module.body.len == stmts);
  return 0;
}

static char *test_parser_module() {
  ast_node *node = NULL;
  mu_check(test_parse_node_start("./examples/test/Figures.Mod", true,
                                 parse_module, &node));
  mu_assert(node != NULL);
  mu_check(assert_node_module(node, "Figures", 0, 18, 2));
  test_parse_node_end(node);
  mu_check(test_parse_node_start("./examples/test/Rectangles.Mod", true,
                                 parse_module, &node));
  mu_assert(node != NULL);
  mu_check(assert_node_module(node, "Rectangles", 1, 17, 3));
  test_parse_node_end(node);
  return 0;
}

static char *parser_testsuite() {
  printf("SUITE parser\n");
  mu_run_test(test_parser_expressions);
  mu_run_test(test_parser_qualident);
  mu_run_test(test_parser_designator);
  mu_run_test(test_parser_assignment_or_procedure_call);
  mu_run_test(test_parser_return_stmt);
  mu_run_test(test_parser_exit);
  mu_run_test(test_parser_with_stmt);
  mu_run_test(test_parser_loop_stmt);
  mu_run_test(test_parser_repeat_stmt);
  mu_run_test(test_parser_while_stmt);
  mu_run_test(test_parser_case_stmt);
  mu_run_test(test_parser_if_stmt);
  mu_run_test(test_parser_stmt);
  mu_run_test(test_parser_type_qualident);
  mu_run_test(test_parser_type_array);
  mu_run_test(test_parser_type_record);
  mu_run_test(test_parser_type_pointer);
  mu_run_test(test_parser_type_procedure);
  mu_run_test(test_parser_formal_parameters);
  mu_run_test(test_parser_stmt_sequence);
  mu_run_test(test_parser_declaration_sequence);
  mu_run_test(test_parser_import_list);
  mu_run_test(test_parser_module);
  return 0;
}

void test_analyzer_start(const char *module) {
  analyzer_init();
  if (module != NULL) {
    add_module(name_table_insert(module));
    scope_push();
  }
}

void test_analyzer_node_end(ast_node *root) {
  analyzer_free();
  ast_node_free(root);
  clear_diagnostics();
  root = NULL;
}

void test_analyzer_nodes_end(ast_nodes *root) {
  analyzer_free();
  ast_nodes_free(*root);
  clear_diagnostics();
  root->len = 0;
  root->cap = 0;
}

static char *test_analyzer_assert_type(type *t, type_kind expected) {
  mu_assert(t != NULL && t->kind == expected);
  return 0;
}

static char *test_analyzer_assert_pointer(type *t, type_kind to) {
  mu_check(test_analyzer_assert_type(t, TYPE_POINTER));
  mu_assert(t->pointer.type != NULL && t->pointer.type->kind == to);
  return 0;
}

static char *test_analyzer_assert_array(type *t, type_kind of, int size) {
  mu_check(test_analyzer_assert_type(t, TYPE_ARRAY));
  mu_assert(t->array.type != NULL && t->array.type->kind == of);
  mu_assert(t->array.size == size);
  return 0;
}

static char *test_analyzer_assert_record(type *t, size_t n, char *fields[],
                                         type *base) {
  mu_check(test_analyzer_assert_type(t, TYPE_RECORD));
  mu_assert(t->record.fields.len == n);
  for (size_t i = 0; i < n; i++) {
    mu_assert(strcmp(t->record.fields.data[i]->ident, fields[i]) == 0);
    mu_assert(t->record.fields.data[i]->type != NULL);
  }
  mu_assert(t->record.base == base);
  return 0;
}

static char *test_analyzer_assert_procedure(type *t, size_t n, type *args[],
                                            bool variable[],
                                            type *return_type) {
  mu_check(test_analyzer_assert_type(t, TYPE_PROCEDURE));
  mu_assert(t->procedure.args.len == n);
  mu_assert(t->procedure.is_variable.len == n);
  for (size_t i = 0; i < n; i++) {
    mu_assert(t->procedure.args.data[i] == args[i]);
    mu_assert(t->procedure.is_variable.data[i] == variable[i]);
  }
  mu_assert(t->procedure.return_type == return_type);
  return 0;
}

static char *test_analyzer_analyze_expr(char *source_code, ast_node **node,
                                        size_t expected_diagnostics) {
  if (*node != NULL) {
    ast_node_free(*node);
    *node = NULL;
  }
  mu_check(test_parse_node_start(source_code, false, parse_expr, node));
  analyze_expr(*node);
  mu_assert(get_diagnostics().len == expected_diagnostics);
  clear_diagnostics();
  return 0;
}

static char *test_analyzer_analyze_stmt(char *source_code, ast_node **node,
                                        size_t expected_diagnostics) {
  if (*node != NULL) {
    ast_node_free(*node);
    *node = NULL;
  }
  mu_check(test_parse_node_start(source_code, false, parse_stmt, node));
  analyze_stmt(*node);
  mu_assert(get_diagnostics().len == expected_diagnostics);
  clear_diagnostics();
  return 0;
}

static char *test_analyzer_analyze_decl(char *source_code, ast_nodes *nodes,
                                        size_t expected_diagnostics) {
  for (size_t i = 0; i < nodes->len; i++) {
    ast_node_free(nodes->data[i]);
  }
  if (nodes->data) {
    free(nodes->data);
  }
  nodes->data = NULL;
  nodes->len = 0;
  nodes->cap = 0;
  mu_check(
      test_parse_nodes_start(source_code, parse_declaration_sequence, nodes));
  for (size_t i = 0; i < nodes->len; i++) {
    analyze_declaration(nodes->data[i]);
  }
  mu_assert(get_diagnostics().len == expected_diagnostics);
  clear_diagnostics();
  return 0;
}

static char *test_analyzer_analyze_module(char *filename, ast_node **node) {
  mu_check(test_parse_node_start(filename, true, parse_module, node));
  analyze_module(*node);
  mu_assert(get_diagnostics().len == 0);
  clear_diagnostics();
  return 0;
}

static char *test_analyzer_analyze_modules(size_t n, char **filenames,
                                           ast_nodes *nodes) {
  for (size_t i = 0; i < n; i++) {
    mu_check(test_parse_node_start(filenames[i], true, parse_module,
                                   &nodes->data[i]));
  }
  analyze_modules(nodes);
  print_diagnostics();
  mu_assert(get_diagnostics().len == 0);
  clear_diagnostics();
  return 0;
}

type *test_analyzer_create_pointer_type(type *t) {
  type *res = type_init(TYPE_POINTER);
  res->pointer.type = t;
  return res;
}

type *test_analyzer_create_array_type(type *t, int size) {
  type *res = type_init(TYPE_ARRAY);
  res->array.type = t;
  res->array.size = size;
  return res;
}

type *test_analyzer_create_record_type(size_t n, char *fieldnames[],
                                       type *types[], bool exported[],
                                       type *base) {
  type *res = type_init(TYPE_RECORD);
  res->record.declaring_module = name_table_find("Expression");
  for (size_t i = 0; i < n; i++) {
    record_type_add_field(res, fieldnames[i], types[i], !exported[i]);
  }
  res->record.base = base;
  return res;
}

type *test_analyzer_create_procedure_type(size_t n, type *args[],
                                          bool is_variable[],
                                          type *return_type) {
  type *res = type_init(TYPE_PROCEDURE);
  res->procedure.args = (types){0};
  res->procedure.is_variable = (bools){0};
  for (size_t i = 0; i < n; i++) {
    da_append(&res->procedure.args, args[i]);
    da_append(&res->procedure.is_variable, is_variable[i]);
  }
  res->procedure.return_type = return_type;
  return res;
}

void test_analyzer_declare_variable(char *name, type *type) {
  symbol *sym = declare(name, SYMBOL_VARIABLE);
  sym->type = type;
}

void test_analyzer_declare_type(char *name, type *type) {
  symbol *sym = declare(name, SYMBOL_TYPE);
  sym->type = type;
}

ast_nodes ast_synthesize_imports(size_t count, ...) {
  ast_nodes imports = {0};
  va_list args;
  va_start(args, count);
  for (size_t i = 0; i < count; i++) {
    ast_node *import = ast_node_init(AST_NODE_IMPORT);
    const char *mod = va_arg(args, char *);
    const char *bin = va_arg(args, char *);
    import->import.module = name_table_insert(mod);
    if (bin != NULL) {
      import->import.binding = name_table_insert(bin);
    } else {
      import->import.binding = NULL;
    }
    da_append(&imports, import);
  }
  return imports;
}

ast_node *ast_synthesize_module(const char *name, ast_nodes imports) {
  ast_node *module = ast_node_init(AST_NODE_MODULE);
  module->module.ident = name_table_insert(name);
  module->module.imports = imports;
  module->module.declarations = (ast_nodes){0};
  module->module.body = (ast_nodes){0};
  return module;
}

#define B(...)                                                                 \
  (bool[]) { __VA_ARGS__ }
#define C(...)                                                                 \
  (char *[]) { __VA_ARGS__ }
#define T(...)                                                                 \
  (type *[]) { __VA_ARGS__ }

static char *test_analyze_expr() {
  // start test and create test variables, types
  ast_node *node = NULL;
  test_analyzer_start("Expression");
  type *integer = lookup_global_scope("INTEGER")->type;
  type *boolean = lookup_global_scope("BOOLEAN")->type;
  type *character = lookup_global_scope("CHAR")->type;
  type *ra =
      test_analyzer_create_record_type(1, C("x"), T(integer), B(true), NULL);
  type *rb =
      test_analyzer_create_record_type(1, C("y"), T(integer), B(true), ra);
  type *pra = test_analyzer_create_pointer_type(ra);
  type *arr = test_analyzer_create_array_type(pra, 10);
  type *proc =
      test_analyzer_create_procedure_type(1, T(integer), B(true), character);
  test_analyzer_declare_variable("a", pra);
  test_analyzer_declare_variable("b", arr);
  test_analyzer_declare_variable("c", ra);
  test_analyzer_declare_variable("d", proc);
  test_analyzer_declare_variable("e", boolean);
  test_analyzer_declare_variable("f", integer);
  test_analyzer_declare_variable("g", pra);
  test_analyzer_declare_type("h", rb);
  // literal
  mu_check(test_analyzer_analyze_expr("1", &node, 0));
  mu_assert(node->sema.symbol == NULL && node->sema.type != NULL &&
            node->sema.type->kind == TYPE_INTEGER);
  mu_check(test_analyzer_analyze_expr("0.5", &node, 0));
  mu_assert(node->sema.symbol == NULL && node->sema.type != NULL &&
            node->sema.type->kind == TYPE_REAL);
  mu_check(test_analyzer_analyze_expr("\"A\"", &node, 0));
  mu_assert(node->sema.symbol == NULL && node->sema.type != NULL &&
            node->sema.type->kind == TYPE_CHAR);
  mu_check(test_analyzer_analyze_expr("\"Hello, world!\"", &node, 0));
  mu_assert(node->sema.symbol == NULL && node->sema.type != NULL &&
            node->sema.type->kind == TYPE_STRING);
  // designator
  mu_check(test_analyzer_analyze_expr("a", &node, 0));
  mu_assert(node->sema.symbol != NULL);
  mu_assert(node->sema.symbol->type == node->sema.type);
  mu_check(test_analyzer_assert_pointer(node->sema.type, TYPE_RECORD));
  mu_check(test_analyzer_analyze_expr("a^", &node, 0));
  mu_assert(node->sema.symbol != NULL);
  mu_assert(node->sema.symbol->type != node->sema.type);
  mu_check(test_analyzer_assert_pointer(node->sema.symbol->type, TYPE_RECORD));
  mu_check(test_analyzer_assert_type(node->sema.type, TYPE_RECORD));
  mu_check(test_analyzer_analyze_expr("b[3]", &node, 0));
  mu_assert(node->sema.symbol != NULL);
  mu_assert(node->sema.symbol->type != node->sema.type);
  mu_check(
      test_analyzer_assert_array(node->sema.symbol->type, TYPE_POINTER, 10));
  mu_check(test_analyzer_assert_type(node->sema.type, TYPE_POINTER));
  mu_check(test_analyzer_analyze_expr("b[3]^", &node, 0));
  mu_assert(node->sema.symbol != NULL);
  mu_assert(node->sema.symbol->type != node->sema.type);
  mu_check(
      test_analyzer_assert_array(node->sema.symbol->type, TYPE_POINTER, 10));
  mu_check(test_analyzer_assert_type(node->sema.type, TYPE_RECORD));
  mu_check(test_analyzer_analyze_expr("c.x", &node, 0));
  mu_assert(node->sema.symbol != NULL);
  mu_assert(node->sema.symbol->type != node->sema.type);
  mu_check(
      test_analyzer_assert_record(node->sema.symbol->type, 1, C("x"), NULL));
  mu_check(test_analyzer_analyze_expr("d(f)", &node, 0));
  mu_assert(node->sema.symbol != NULL);
  mu_check(test_analyzer_assert_procedure(node->sema.symbol->type, 1,
                                          T(integer), B(true), character));
  mu_assert(node->sema.symbol->type != node->sema.type);
  mu_check(test_analyzer_assert_type(node->sema.type, TYPE_CHAR));
  mu_check(test_analyzer_analyze_expr("a[2]", &node, 1));
  mu_check(test_analyzer_analyze_expr("b^", &node, 1));
  mu_check(test_analyzer_analyze_expr("c()", &node, 1));
  mu_check(test_analyzer_analyze_expr("d(3)", &node, 1));
  mu_check(test_analyzer_analyze_expr("d(x)", &node, 2));
  // operations
  mu_check(test_analyzer_analyze_expr("e & e", &node, 0));
  mu_assert(node->sema.symbol == NULL);
  mu_check(test_analyzer_assert_type(node->sema.type, TYPE_BOOLEAN));
  mu_check(test_analyzer_analyze_expr("~ e", &node, 0));
  mu_assert(node->sema.symbol == NULL);
  mu_check(test_analyzer_assert_type(node->sema.type, TYPE_BOOLEAN));
  mu_check(test_analyzer_analyze_expr("-5", &node, 0));
  mu_assert(node->sema.symbol == NULL);
  mu_check(test_analyzer_assert_type(node->sema.type, TYPE_INTEGER));
  mu_check(test_analyzer_analyze_expr("1 + f", &node, 0));
  mu_assert(node->sema.symbol == NULL);
  mu_check(test_analyzer_assert_type(node->sema.type, TYPE_INTEGER));
  mu_check(test_analyzer_analyze_expr("1 / f", &node, 0));
  mu_assert(node->sema.symbol == NULL);
  mu_check(test_analyzer_assert_type(node->sema.type, TYPE_REAL));
  mu_check(test_analyzer_analyze_expr("{2} / {3}", &node, 0));
  mu_assert(node->sema.symbol == NULL);
  mu_check(test_analyzer_assert_type(node->sema.type, TYPE_SET));
  mu_check(test_analyzer_analyze_expr("2 DIV 3", &node, 0));
  mu_assert(node->sema.symbol == NULL);
  mu_check(test_analyzer_assert_type(node->sema.type, TYPE_INTEGER));
  mu_check(test_analyzer_analyze_expr("\"a\" # \"b\"", &node, 0));
  mu_assert(node->sema.symbol == NULL);
  mu_check(test_analyzer_assert_type(node->sema.type, TYPE_BOOLEAN));
  mu_check(test_analyzer_analyze_expr("\"a\" < \"b\"", &node, 0));
  mu_assert(node->sema.symbol == NULL);
  mu_check(test_analyzer_assert_type(node->sema.type, TYPE_BOOLEAN));
  mu_check(test_analyzer_analyze_expr("3 IN {3}", &node, 0));
  mu_assert(node->sema.symbol == NULL);
  mu_check(test_analyzer_assert_type(node->sema.type, TYPE_BOOLEAN));
  mu_check(test_analyzer_analyze_expr("g IS h", &node, 0));
  mu_assert(node->sema.symbol == NULL);
  mu_check(test_analyzer_assert_type(node->sema.type, TYPE_BOOLEAN));
  mu_check(test_analyzer_analyze_expr("e & a", &node, 1));
  mu_check(test_analyzer_analyze_expr("e + 3", &node, 1));
  mu_check(test_analyzer_analyze_expr("{3} * 3", &node, 1));
  mu_check(test_analyzer_analyze_expr("2 MOD 3.0", &node, 1));
  mu_check(test_analyzer_analyze_expr("3.0 IN {3}", &node, 1));
  // set
  mu_check(test_analyzer_analyze_expr("{1, 2, 3}", &node, 0));
  mu_assert(node->sema.symbol == NULL);
  mu_check(test_analyzer_assert_type(node->sema.type, TYPE_SET));
  mu_check(test_analyzer_analyze_expr("{1..10}", &node, 0));
  mu_assert(node->sema.symbol == NULL);
  mu_check(test_analyzer_assert_type(node->sema.type, TYPE_SET));
  mu_check(test_analyzer_analyze_expr("{a, 2, 3}", &node, 1));
  mu_check(test_analyzer_analyze_expr("{\"a\"..\"h\"}", &node, 1));
  // end test
  test_analyzer_node_end(node);
  return 0;
}

static char *test_analyze_stmt() {
  // start test and create test variables, types
  ast_node *node = NULL;
  test_analyzer_start("Statement");
  type *integer = lookup_global_scope("INTEGER")->type;
  type *boolean = lookup_global_scope("BOOLEAN")->type;
  type *ai = test_analyzer_create_array_type(integer, 3);
  type *pai = test_analyzer_create_pointer_type(ai);
  type *arr = test_analyzer_create_array_type(pai, 10);
  type *ra =
      test_analyzer_create_record_type(1, C("x"), T(integer), B(true), NULL);
  type *rb =
      test_analyzer_create_record_type(1, C("y"), T(integer), B(true), ra);
  type *pra = test_analyzer_create_pointer_type(ra);
  type *prb = test_analyzer_create_pointer_type(rb);
  type *proc = test_analyzer_create_procedure_type(1, T(integer), B(true),
                                                   type_init(TYPE_VOID));
  test_analyzer_declare_variable("a", pai);
  test_analyzer_declare_variable("b", arr);
  test_analyzer_declare_variable("c", ra);
  test_analyzer_declare_variable("d", proc);
  test_analyzer_declare_variable("e", boolean);
  test_analyzer_declare_variable("f", integer);
  test_analyzer_declare_variable("g", pra);
  test_analyzer_declare_type("h", prb);
  test_analyzer_declare_variable("i", prb);
  // assignment
  mu_check(test_analyzer_analyze_stmt("f := 3", &node, 0));
  mu_check(test_analyzer_analyze_stmt("e := TRUE = TRUE", &node, 0));
  mu_check(test_analyzer_analyze_stmt("d := d", &node, 0));
  mu_check(test_analyzer_analyze_stmt("g := i", &node, 0));
  mu_check(test_analyzer_analyze_stmt("b := c", &node, 1));
  mu_check(test_analyzer_analyze_stmt("f := INTEGER", &node, 1));
  // procedure call
  mu_check(test_analyzer_analyze_stmt("d(f)", &node, 0));
  mu_check(test_analyzer_analyze_stmt("d(\"x\")", &node, 1));
  mu_check(test_analyzer_analyze_stmt("d(3)", &node, 1));
  mu_check(test_analyzer_analyze_stmt("d", &node, 1));
  mu_check(test_analyzer_analyze_stmt("d(f)(3)", &node, 1));
  mu_check(test_analyzer_analyze_stmt("d(f).x", &node, 2));
  mu_check(test_analyzer_analyze_stmt("f := d(f)", &node, 1));
  mu_check(test_analyzer_analyze_stmt("g := d(f)", &node, 1));
  mu_check(test_analyzer_analyze_stmt("e", &node, 1));
  // if
  mu_check(test_analyzer_analyze_stmt("IF f = 2 THEN f := 1 END", &node, 0));
  mu_check(test_analyzer_analyze_stmt("IF f = 2 THEN f := 1 ELSE f := 2 END",
                                      &node, 0));
  mu_check(test_analyzer_analyze_stmt("IF f THEN f := 1 END", &node, 1));
  // case
  mu_check(test_analyzer_analyze_stmt("CASE f OF 1: f := 2 | 2, 3: f := 1 END",
                                      &node, 0));
  mu_check(test_analyzer_analyze_stmt("CASE f OF 1..5: f := 6 ELSE f := 1 END",
                                      &node, 0));
  mu_check(test_analyzer_analyze_stmt("CASE e OF 1: f := 1 END", &node, 1));
  mu_check(test_analyzer_analyze_stmt("CASE f OF f: f := 1 END", &node, 1));
  mu_check(test_analyzer_analyze_stmt("CASE f OF 1..3: f := 1 | 2: f := 2 END",
                                      &node, 1));
  // loop
  mu_check(test_analyzer_analyze_stmt("LOOP f := f + 1 END", &node, 0));
  mu_check(
      test_analyzer_analyze_stmt("WHILE f < 10 DO f := f + 1 END", &node, 0));
  mu_check(
      test_analyzer_analyze_stmt("REPEAT f := f + 1 UNTIL f = 10", &node, 0));
  mu_check(test_analyzer_analyze_stmt("WHILE f DO f := f + 1 END", &node, 1));
  // with
  mu_check(test_analyzer_analyze_stmt("WITH g : h DO g.y := 1 END", &node, 0));
  mu_check(test_analyzer_analyze_stmt("WITH g : f DO f := 1 END", &node, 1));
  mu_check(test_analyzer_analyze_stmt("WITH f : h DO f := 1 END", &node, 1));
  mu_check(test_analyzer_analyze_stmt("WITH a : h DO f := 1 END", &node, 1));
  // exit
  mu_check(test_analyzer_analyze_stmt("LOOP EXIT END", &node, 0));
  mu_check(
      test_analyzer_analyze_stmt("LOOP IF f = 2 THEN EXIT END END", &node, 0));
  mu_check(test_analyzer_analyze_stmt("EXIT", &node, 1));
  mu_check(test_analyzer_analyze_stmt("WHILE f < 10 DO EXIT END", &node, 1));
  // return
  // N/A
  // end test
  test_analyzer_node_end(node);
  return 0;
}

static char *test_analyze_predefined_procedures() {
  // start test and create test variables, types
  ast_node *node = NULL;
  test_analyzer_start("Predefined");
  type *integer = lookup_global_scope("INTEGER")->type;
  type *character = lookup_global_scope("CHAR")->type;
  type *str = test_analyzer_create_array_type(character, 5);
  test_analyzer_declare_variable("a", integer);
  test_analyzer_declare_variable("b", str);
  test_analyzer_declare_variable("c", test_analyzer_create_pointer_type(str));
  // COPY
  mu_check(test_analyzer_analyze_stmt("COPY(\"text\", b)", &node, 0));
  mu_check(test_analyzer_analyze_stmt("COPY(b, \"text\")", &node, 1));
  mu_check(test_analyzer_analyze_stmt("COPY(b)", &node, 1));
  // HALT
  mu_check(test_analyzer_analyze_stmt("HALT(2 * 3)", &node, 0));
  mu_check(test_analyzer_analyze_stmt("HALT(a)", &node, 1));
  mu_check(test_analyzer_analyze_stmt("HALT(1, 2)", &node, 1));
  // NEW
  mu_check(test_analyzer_analyze_stmt("NEW(c)", &node, 0));
  mu_check(test_analyzer_analyze_stmt("NEW(a)", &node, 1));
  mu_check(test_analyzer_analyze_stmt("NEW(c, c)", &node, 1));
  // end test
  test_analyzer_node_end(node);
  return 0;
}

static char *test_analyze_declaration() {
  ast_nodes nodes = {0};
  symbol *sym = NULL;
  test_analyzer_start("Declaration");
  // const
  mu_check(test_analyzer_analyze_decl("CONST a = 2; b* = a * 3;", &nodes, 0));
  sym = lookup_current_scope("b");
  mu_assert(sym != NULL && sym->kind == SYMBOL_CONSTANT);
  mu_assert(sym->constant.kind == CONSTANT_INTEGER);
  mu_assert(sym->constant.value.integer == 6);
  mu_assert(lookup_module_scope("Declaration", "a") == NULL);
  mu_assert(lookup_module_scope("Declaration", "b") == sym);
  mu_check(test_analyzer_analyze_decl("CONST c = 1 DIV 0;", &nodes, 1));
  mu_check(test_analyzer_analyze_decl("CONST a = 3;", &nodes, 1));
  // type
  mu_check(test_analyzer_analyze_decl(
      "TYPE d = ARRAY a OF CHAR; e = RECORD x: d END;"
      "f = RECORD (e) y: INTEGER END;",
      &nodes, 0));
  sym = lookup_current_scope("d");
  mu_assert(sym != NULL && sym->kind == SYMBOL_TYPE);
  mu_check(test_analyzer_assert_array(sym->type, TYPE_CHAR, 2));
  mu_check(test_analyzer_assert_record(lookup_current_scope("f")->type, 1,
                                       C("y"),
                                       lookup_current_scope("e")->type));
  mu_check(test_analyzer_analyze_decl("TYPE g = a;", &nodes, 1));
  mu_check(test_analyzer_analyze_decl("TYPE h = ARRAY 0 OF CHAR;", &nodes, 1));
  mu_check(
      test_analyzer_analyze_decl("TYPE pi = POINTER TO INTEGER;", &nodes, 1));
  // type (record)
  mu_check(test_analyzer_analyze_decl("TYPE dd = RECORD (e) x: CHAR END;",
                                      &nodes, 0));
  mu_check(test_analyzer_analyze_decl(
      "TYPE da = RECORD x: INTEGER; x: CHAR END;", &nodes, 1));
  sym = lookup_current_scope("da");
  mu_assert(sym != NULL && sym->type == NULL);
  mu_check(test_analyzer_analyze_decl("TYPE db = RECORD x, x: INTEGER END;",
                                      &nodes, 1));
  mu_check(test_analyzer_analyze_decl("TYPE dc = RECORD (INTEGER) x: CHAR END;",
                                      &nodes, 1));
  // type (recursive through forward pointer, resolved by procedure)
  mu_check(test_analyzer_analyze_decl(
      "TYPE q = POINTER TO r; r = RECORD next: q END;"
      "PROCEDURE s(x: q): q; BEGIN RETURN x.next.next END s;",
      &nodes, 0));
  type *q = lookup_current_scope("q")->type;
  type *r = lookup_current_scope("r")->type;
  mu_assert(q->pointer.type == r);
  mu_check(test_analyzer_assert_record(r, 1, C("next"), NULL));
  mu_assert(r->record.fields.data[0]->type == q);
  mu_assert(r->record.fields.data[0]->private);
  mu_check(test_analyzer_analyze_decl(
      "TYPE rb = RECORD next: POINTER TO rb END;", &nodes, 0));
  mu_check(
      test_analyzer_analyze_decl("TYPE ra = RECORD x: ra END;", &nodes, 1));
  // var
  mu_check(test_analyzer_analyze_decl("VAR i, j: f;", &nodes, 0));
  sym = lookup_current_scope("j");
  mu_assert(sym != NULL && sym->kind == SYMBOL_VARIABLE);
  mu_assert(sym->type == lookup_current_scope("f")->type);
  mu_check(test_analyzer_analyze_decl("VAR k: unknown;", &nodes, 1));
  // procedure and forward procedure
  mu_check(test_analyzer_analyze_decl(
      "PROCEDURE^ l(x: INTEGER): INTEGER;"
      "PROCEDURE m(): INTEGER; BEGIN RETURN l(1) END m;"
      "PROCEDURE l(x: INTEGER): INTEGER; VAR y: INTEGER;"
      "BEGIN y := x; RETURN y END l;",
      &nodes, 0));
  sym = lookup_current_scope("l");
  mu_assert(sym != NULL && sym->kind == SYMBOL_PROCEDURE);
  mu_assert(sym->procedure.declared);
  mu_assert(lookup("x") == NULL && lookup("y") == NULL);
  mu_check(
      test_analyzer_analyze_decl("PROCEDURE n(): CHAR; END n;", &nodes, 1));
  mu_check(test_analyzer_analyze_decl("PROCEDURE o(); BEGIN RETURN 1 END o;",
                                      &nodes, 1));
  mu_check(test_analyzer_analyze_decl(
      "PROCEDURE^ p(); PROCEDURE p(x: CHAR); END p;", &nodes, 1));
  // procedure hides predefined procedure
  mu_check(test_analyzer_analyze_decl("PROCEDURE NEW(x: INTEGER); END NEW;"
                                      "PROCEDURE ab(); BEGIN NEW(1) END ab;",
                                      &nodes, 0));
  // unresolved pointer
  mu_check(test_analyzer_analyze_decl(
      "VAR ah: POINTER TO unknown;"
      "PROCEDURE ai(); BEGIN ah.x := 1; ah[0] := 1 END ai;",
      &nodes, 3));
  // end test
  test_analyzer_nodes_end(&nodes);
  return 0;
}

static char *test_analyze_import() {
  test_analyzer_start("Import");
  ast_nodes imports =
      ast_synthesize_imports(2, "System", NULL, "Math", "Magic");
  symbol *sym = NULL;
  mu_assert(imports.len == 2);
  analyze_import(imports.data[0]);
  analyze_import(imports.data[1]);
  mu_assert(get_diagnostics().len == 0);
  sym = lookup_current_scope(name_table_find("System"));
  mu_assert(sym != NULL);
  mu_assert(sym->kind == SYMBOL_MODULE);
  mu_assert(sym->module.name == name_table_find("System"));
  sym = lookup_current_scope(name_table_find("Magic"));
  mu_assert(sym != NULL);
  mu_assert(lookup_current_scope(name_table_find("Math")) == NULL);
  mu_assert(sym->kind == SYMBOL_MODULE);
  mu_assert(sym->module.name == name_table_find("Math"));
  analyze_import(imports.data[1]);
  mu_assert(get_diagnostics().len == 1);
  test_analyzer_nodes_end(&imports);
  return 0;
}

static char *test_analyzer_sort_modules() {
  test_analyzer_start(NULL);
  ast_nodes modules = {0};
  ast_node *a =
      ast_synthesize_module("A", ast_synthesize_imports(1, "B", NULL));
  da_append(&modules, a);
  ast_node *b =
      ast_synthesize_module("B", ast_synthesize_imports(1, "C", NULL));
  da_append(&modules, b);
  mu_assert(modules.len == 2);
  mu_assert(modules.data[0] == a);
  mu_assert(modules.data[1] == b);
  sort_modules(&modules);
  mu_assert(get_diagnostics().len == 0);
  mu_assert(modules.len == 2);
  mu_assert(modules.data[0] == b);
  mu_assert(modules.data[1] == a);
  ast_node *c =
      ast_synthesize_module("C", ast_synthesize_imports(1, "D", NULL));
  da_append(&modules, c);
  mu_assert(modules.len == 3);
  mu_assert(modules.data[0] == b);
  mu_assert(modules.data[1] == a);
  mu_assert(modules.data[2] == c);
  sort_modules(&modules);
  mu_assert(get_diagnostics().len == 0);
  mu_assert(modules.len == 3);
  mu_assert(modules.data[0] == c);
  mu_assert(modules.data[1] == b);
  mu_assert(modules.data[2] == a);
  ast_node *d =
      ast_synthesize_module("D", ast_synthesize_imports(1, "B", NULL));
  da_append(&modules, d);
  mu_assert(modules.len == 4);
  mu_assert(modules.data[0] == c);
  mu_assert(modules.data[1] == b);
  mu_assert(modules.data[2] == a);
  mu_assert(modules.data[3] == d);
  sort_modules(&modules);
  mu_assert(get_diagnostics().len == 1); // cycle
  test_analyzer_nodes_end(&modules);
  return 0;
}

static char *test_analyze_module() {
  ast_node *node = NULL;
  test_analyzer_start(NULL);
  mu_check(test_analyzer_analyze_module("./examples/test/Figures.Mod", &node));
  test_analyzer_node_end(node);
  return 0;
}

static char *test_analyze_modules() {
  ast_nodes nodes = {0};
  da_append(&nodes, NULL);
  da_append(&nodes, NULL);
  // NOTE: importing module goes first, so modules are forced to be sorted
  char *modules[] = {"./examples/test/Rectangles.Mod",
                     "./examples/test/Figures.Mod"};
  mu_check(test_analyzer_analyze_modules(2, modules, &nodes));
  ast_nodes_free(nodes);
  return 0;
}

static char *sema_testsuite() {
  printf("SUITE semantic analyzer\n");
  mu_run_test(test_analyze_expr);
  mu_run_test(test_analyze_stmt);
  mu_run_test(test_analyze_predefined_procedures);
  mu_run_test(test_analyze_declaration);
  mu_run_test(test_analyze_import);
  mu_run_test(test_analyzer_sort_modules);
  mu_run_test(test_analyze_module);
  mu_run_test(test_analyze_modules);
  return 0;
}

char *test_codegen_assert_layout(char *name, int64_t width, int64_t align) {
  symbol *sym = lookup(name);
  mu_assert(sym != NULL && sym->type != NULL);
  mu_assert(sym->type->width == width);
  mu_assert(sym->type->align == align);
  return 0;
}

char *test_codegen_assert_offsets(char *name, size_t n, int64_t offsets[]) {
  type *t = lookup(name)->type;
  mu_check(test_analyzer_assert_type(t, TYPE_RECORD));
  mu_assert(t->record.fields.len == n);
  for (size_t i = 0; i < n; i++) {
    mu_assert(t->record.fields.data[i]->offset == offsets[i]);
  }
  return 0;
}

static char *test_codegen_basic_layout() {
  ast_nodes nodes = {0};
  test_analyzer_start("Layout");
  mu_check(test_codegen_assert_layout("BOOLEAN", 1, 1));
  mu_check(test_codegen_assert_layout("CHAR", 1, 1));
  mu_check(test_codegen_assert_layout("SHORTINT", 1, 1));
  mu_check(test_codegen_assert_layout("INTEGER", 4, 4));
  mu_check(test_codegen_assert_layout("LONGINT", 8, 8));
  mu_check(test_codegen_assert_layout("REAL", 4, 4));
  mu_check(test_codegen_assert_layout("LONGREAL", 8, 8));
  mu_check(test_codegen_assert_layout("SET", 8, 8));
  mu_check(test_analyzer_analyze_decl(
      "TYPE a = POINTER TO b; b = RECORD x: CHAR END;"
      "c = PROCEDURE (x: CHAR): CHAR;",
      &nodes, 0));
  mu_check(test_codegen_assert_layout("a", 8, 8));
  mu_check(test_codegen_assert_layout("c", 8, 8));
  test_analyzer_nodes_end(&nodes);
  return 0;
}

static char *test_codegen_array_layout() {
  ast_nodes nodes = {0};
  test_analyzer_start("Layout");
  mu_check(test_analyzer_analyze_decl(
      "TYPE a = ARRAY 10 OF CHAR; b = ARRAY 2, 3 OF INTEGER;"
      "c = ARRAY 4 OF b; d = RECORD x: LONGINT; y: CHAR END;"
      "e = ARRAY 3 OF d;",
      &nodes, 0));
  mu_check(test_codegen_assert_layout("a", 10, 1));
  mu_check(test_codegen_assert_layout("b", 24, 4));
  type *inner = lookup("b")->type->array.type;
  mu_assert(inner->width == 12 && inner->align == 4);
  mu_check(test_codegen_assert_layout("c", 96, 4));
  mu_check(test_codegen_assert_layout("e", 48, 8));
  // open array has no static width
  mu_check(test_analyzer_analyze_decl(
      "PROCEDURE p(x: ARRAY OF ARRAY OF CHAR); END p;", &nodes, 0));
  type *open = lookup("p")->type->procedure.args.data[0];
  mu_assert(open->width == 0 && open->align == 0);
  test_analyzer_nodes_end(&nodes);
  return 0;
}

static char *test_codegen_record_layout() {
  ast_nodes nodes = {0};
  test_analyzer_start("Layout");
  mu_check(test_analyzer_analyze_decl(
      "TYPE a = RECORD x: CHAR; y: INTEGER; z: CHAR END;"
      "b = RECORD (a) x: CHAR; y: LONGINT END;"
      "c = RECORD x: CHAR; y: a END;"
      "d = RECORD x: CHAR; y: ARRAY 3 OF INTEGER; z: CHAR END;",
      &nodes, 0));
  mu_check(test_codegen_assert_layout("a", 12, 4));
  mu_check(test_codegen_assert_offsets("a", 3, (int64_t[]){0, 4, 8}));
  mu_check(test_codegen_assert_layout("b", 24, 8));
  mu_check(test_codegen_assert_offsets("b", 2, (int64_t[]){12, 16}));
  mu_check(test_codegen_assert_layout("c", 16, 4));
  mu_check(test_codegen_assert_offsets("c", 2, (int64_t[]){0, 4}));
  mu_check(test_codegen_assert_layout("d", 20, 4));
  mu_check(test_codegen_assert_offsets("d", 3, (int64_t[]){0, 4, 16}));
  test_analyzer_nodes_end(&nodes);
  return 0;
}

static char *codegen_testsuite() {
  printf("SUITE code generation\n");
  mu_run_test(test_codegen_basic_layout);
  mu_run_test(test_codegen_array_layout);
  mu_run_test(test_codegen_record_layout);
  return 0;
}

static char *(*test_suites[])() = {containers_testsuite, lexer_testsuite,
                                   parser_testsuite, sema_testsuite,
                                   codegen_testsuite};
static int test_suites_count = sizeof(test_suites) / sizeof(test_suites[0]);

int main() {
  name_table_init();
  int i = 0;
  while (i < test_suites_count) {
    char *result = test_suites[i]();
    if (result != 0) {
      printf(" %s\n", result);
      break;
    }
    i++;
  }
  global_arena_free();
  if (i == test_suites_count) {
    printf("ALL TESTS PASSED\n");
  }
  printf("Tests run: %d\n", tests_run);

  return i < test_suites_count;
}
