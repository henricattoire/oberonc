#include "containers.h"
#include "diagnostic.h"
#include "global.h"
#include "lexer.h"
#include "parser.h"
#include "sema.h"
#include <string.h>

int main(int argc, char *argv[]) {
  if (argc < 2) {
    fprintf(stderr, "Usage: %s [--lexer|--parser|--analyzer] file [file ...]\n",
            argv[0]);
    return 1;
  }
  strings filenames = {0};
  int stage = 0;
  for (int i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--lexer") == 0) {
      stage = 1;
    } else if (strcmp(argv[i], "--parser") == 0) {
      stage = 2;
    } else if (strcmp(argv[i], "--analyzer") == 0) {
      stage = 3;
    } else {
      da_append(&filenames, argv[i]);
    }
  }
  name_table_init();

  switch (stage) {
  case 1: // LEXER
  {
    lexer_init();
    for (size_t i = 0; i < filenames.len; i++) {
      init_buffer_fn(filenames.data[i]);
      token t;
      while ((t = next_token()).kind != TOKEN_EOF) {
        print_token(t);
      }
      close_file();
    }
    lexer_free();
    print_diagnostics();
    break;
  }
  case 2: // PARSER
  {
    ast_nodes mods = parse_files(&filenames);
    for (size_t i = 0; i < mods.len; i++) {
      print_ast_node(mods.data[i], 0);
    }
    print_diagnostics();
    ast_nodes_free(mods);
    break;
  }
  case 3: // SEMANTIC ANALZYER
  {
    ast_nodes mods = parse_files(&filenames);
    print_diagnostics();
    analyze_modules(&mods);
    for (size_t i = 0; i < mods.len; i++) {
      print_ast_node(mods.data[i], 0);
    }
    print_diagnostics();
    ast_nodes_free(mods);
    break;
  }
  }

  // cleanup
  if (filenames.data) {
    free(filenames.data);
  }
  type_list_free();
  name_table_free();
  return 0;
}
