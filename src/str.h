#ifndef STR_H
#define STR_H

// string utility functions

#define STR_BUFFERS 4
#define STR_BUFFER_SIZE 256

char *str_buffer();

void str_append(char *buf, const char *fmt, ...);

#endif // STR_H
