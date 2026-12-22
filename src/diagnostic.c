#define _GNU_SOURCE
#include "diagnostic.h"
#include "containers.h"
#include <regex.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

diagnostics diags = {0};

void add_diagnostic(const char *msg, char *filename, int line, int column,
                    diagnostic_kind kind, diagnostic_stage stage) {
  diagnostic *diag = malloc(sizeof(diagnostic));
  assert(diag != NULL);
  // message
  diag->msg = strdup(msg);
  diag->kind = kind;
  diag->stage = stage;
  // file ctx
  diag->filename = filename;
  diag->line = line;
  diag->column = column;

  da_append(&diags, diag);
}

diagnostics get_diagnostics() { return diags; }

void free_diagnostic(diagnostic *diag) {
  if (diag->msg != NULL) {
    free(diag->msg);
  }
  if (diag->filename != NULL) {
    free(diag->filename);
  }
  free(diag);
  diag = NULL;
}

void clear_diagnostics() {
  for (size_t i = 0; i < diags.len; i++) {
    free_diagnostic(diags.data[i]);
  }
  if (diags.data) {
    free(diags.data);
  }
  diags = (diagnostics){0};
}

char *get_context(diagnostic *diag) {
  // find out file size
  FILE *f = fopen(diag->filename, "r");
  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  rewind(f);
  // store file in buffer
  char *buffer = malloc(size + 1);
  assert(buffer != NULL);
  fread(buffer, 1, size, f);
  fclose(f);
  buffer[size] = '\0';
  // find offset in bytes
  int line = 1, column = 1;
  long offset = -1;
  for (long i = 0; i <= size; i++) {
    if (line == diag->line && column == diag->column) {
      offset = i;
      break;
    }
    if (buffer[i] == '\n') {
      line++;
      column = 1;
    } else {
      column++;
    }
  }
  if (offset < 0) {
    return NULL;
  }
  // get context and highlight byte at line, column
  long start = 0, end = size;
  int ctx = 50 / 2;
  if (offset - ctx > 0) {
    start = offset - ctx;
  }
  if (offset + ctx < size) {
    end = offset + ctx;
  }
  const char *color = "\x1b[7m"; // reverse video
  const char *white = "\x1b[0m";
  char *res = malloc((end - start) + strlen(color) + strlen(white) + 2);
  assert(res != NULL);
  char *p = res;
  // text before the byte
  memcpy(p, buffer + start, offset - start);
  p += offset - start;
  // start highlight
  memcpy(p, color, strlen(color));
  p += strlen(color);
  // byte at line, column
  long rest = offset;
  if (offset < size && buffer[offset] != '\n') {
    *p++ = buffer[offset];
    rest = offset + 1;
  } else {
    *p++ = ' '; // EOF or newline: show a visible cell
  }
  // stop highlight
  memcpy(p, white, strlen(white));
  p += strlen(white);
  // text after the byte
  memcpy(p, buffer + rest, end - rest);
  p += end - rest;
  *p = '\0';

  free(buffer);
  return res;
}

void print_diagnostic(diagnostic *diag) {
  char *stage = "";
  switch (diag->stage) {
  case DIAGNOSTIC_STAGE_LEXER:
    stage = "lexer";
    break;
  case DIAGNOSTIC_STAGE_PARSER:
    stage = "parser";
    break;
  case DIAGNOSTIC_STAGE_ANALYZER:
    stage = "sema";
    break;
  }
  char *kind = "";
  switch (diag->kind) {
  case DIAGNOSTIC_ERROR:
    kind = "\033[31merror\033[0m";
    break;
  case DIAGNOSTIC_WARNING:
    kind = "\033[33mwarning\033[0m";
    break;
  case DIAGNOSTIC_NOTE:
    kind = "\033[36mnote\033[0m";
    break;
  }
  if (diag->filename == NULL) {
    fprintf(stderr, "%s %s: %s: %s:%d:%d\n", stage, kind, diag->msg,
            "<unknown>", diag->line, diag->column);
  } else {
    char *ctx = get_context(diag);
    fprintf(stderr, "%s %s: %s: %s:%d:%d: %s\n", stage, kind, diag->msg,
            diag->filename, diag->line, diag->column, ctx);
    free(ctx);
  }
}

void print_diagnostics() {
  int errors = 0;
  for (size_t i = 0; i < diags.len; i++) {
    diagnostic *diag = diags.data[i];
    print_diagnostic(diag);
    if (diag->kind == DIAGNOSTIC_ERROR) {
      errors += 1;
    }
  }
  if (errors > 0) {
    exit(1);
  }
}
