#ifndef CONTAINERS_H
#define CONTAINERS_H

#include <assert.h>
#include <stdbool.h>
#include <stdlib.h>

// dynamic array

typedef struct numbers {
  int *data;
  size_t len;
  size_t cap;
} numbers;

typedef struct strings {
  char **data;
  size_t len;
  size_t cap;
} strings;

typedef struct bools {
  bool *data;
  size_t len;
  size_t cap;
} bools;

#define da_append(xs, x)                                                       \
  do {                                                                         \
    if ((xs)->len >= (xs)->cap) {                                              \
      if ((xs)->cap == 0) {                                                    \
        (xs)->cap = 256;                                                       \
      } else {                                                                 \
        (xs)->cap *= 2;                                                        \
      }                                                                        \
      (xs)->data = realloc((xs)->data, (xs)->cap * sizeof(*(xs)->data));       \
      assert((xs)->data);                                                      \
    }                                                                          \
    (xs)->data[(xs)->len++] = (x);                                             \
  } while (0)

#define da_pop(xs) ((xs)->len > 0 ? (xs)->data[--(xs)->len] : 0)

#define da_index_of(xs, x, eq)                                                 \
  ({                                                                           \
    int _idx = -1;                                                             \
    for (size_t _i = 0; _i < (xs)->len; ++_i) {                                \
      if (eq((xs)->data[_i], (x))) {                                           \
        _idx = (int)_i;                                                        \
        break;                                                                 \
      }                                                                        \
    }                                                                          \
    _idx;                                                                      \
  })

int da_number_eq(int a, int b);
int da_string_eq(char *a, char *b);
int da_pointer_eq(void *a, void *b);

// string hashmap

#define HASHMAP_SIZE 128

typedef struct hashmap_string_node {
  struct hashmap_string_node *next;
  char *key;
  void *value;
} hashmap_string_node;

typedef struct hashmap_string {
  hashmap_string_node *buckets[HASHMAP_SIZE];
  unsigned long (*hashf)(const char *);
} hashmap_string;

hashmap_string *hashmap_string_init(unsigned long (*hashf)(const char *));
void hashmap_string_free(hashmap_string *map, void (*value_free)(void *));
void hashmap_value_free_free(void *value);
void hashmap_value_free_none(void *value);
int hashmap_string_insert(hashmap_string *map, const char *key, void *value);
void *hashmap_string_find(hashmap_string *map, const char *key);
void *hashmap_string_delete(hashmap_string *map, const char *key);
unsigned long hashmap_string_rolling_hash(const char *s);

#endif // CONTAINERS_H
