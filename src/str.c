#include "str.h"
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

char *str_buffer() {
  static char buffers[STR_BUFFERS][STR_BUFFER_SIZE];
  static size_t next = 0;
  char *buf = buffers[next];
  next = (next + 1) % STR_BUFFERS;
  buf[0] = '\0';
  return buf;
}

void str_append(char *buf, const char *fmt, ...) {
  size_t len = strlen(buf);
  va_list args;
  va_start(args, fmt);
  vsnprintf(buf + len, STR_BUFFER_SIZE - len, fmt, args);
  va_end(args);
}
