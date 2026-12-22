#define _GNU_SOURCE
#include "containers.h"
#include <string.h>

// dynamic array

int da_number_eq(int a, int b) { return a == b; }

int da_string_eq(char *a, char *b) { return strcmp(a, b) == 0; }

int da_pointer_eq(void *a, void *b) { return a == b; }

// string hashmap

hashmap_string *hashmap_string_init(unsigned long (*hashf)(const char *)) {
  hashmap_string *map = malloc(sizeof(hashmap_string));
  assert(map != NULL);
  for (size_t i = 0; i < HASHMAP_SIZE; i++) {
    map->buckets[i] = NULL;
  }
  if (hashf == NULL) {
    map->hashf = hashmap_string_rolling_hash;
  } else {
    map->hashf = hashf;
  }
  return map;
}

void hashmap_string_free(hashmap_string *map, void (*value_free)(void *)) {
  if (map == NULL) {
    return;
  }
  for (size_t i = 0; i < HASHMAP_SIZE; i++) {
    hashmap_string_node *current = map->buckets[i];
    while (current != NULL) {
      hashmap_string_node *next = current->next;
      free(current->key);
      if (current->value) {
        value_free(current->value);
      }
      free(current);
      current = next;
    }
  }
  free(map);
}

void hashmap_value_free_free(void *value) { free(value); }
void hashmap_value_free_none(void *_) {}

int hashmap_string_insert(hashmap_string *map, const char *key, void *value) {
  int idx = map->hashf(key) % HASHMAP_SIZE;
  hashmap_string_node *new_node = malloc(sizeof(hashmap_string_node));
  assert(new_node != NULL);
  new_node->next = NULL;
  new_node->key = strdup(key);
  new_node->value = value;
  hashmap_string_node *node = map->buckets[idx];
  if (node == NULL) {
    map->buckets[idx] = new_node;
  } else {
    while (node->next != NULL) {
      // if already present in map, don't do anything
      if (strcmp(node->key, key) == 0) {
        free(new_node->key);
        free(new_node);
        return 0;
      }
      node = node->next;
    }
    node->next = new_node;
  }
  return 1;
}

void *hashmap_string_find(hashmap_string *map, const char *key) {
  int idx = map->hashf(key) % HASHMAP_SIZE;
  hashmap_string_node *node = map->buckets[idx];
  while (node != NULL) {
    if (strcmp(node->key, key) == 0) {
      break;
    }
    node = node->next;
  }
  if (node != NULL) {
    return node->value;
  } else {
    return NULL;
  }
}

void *hashmap_string_delete(hashmap_string *map, const char *key) {
  int idx = map->hashf(key) % HASHMAP_SIZE;
  hashmap_string_node *prev = NULL;
  hashmap_string_node *node = map->buckets[idx];
  while (node != NULL) {
    if (strcmp(node->key, key) == 0) {
      break;
    }
    prev = node;
    node = node->next;
  }
  if (prev == NULL) {
    map->buckets[idx] = node->next;
  } else {
    prev->next = node->next;
  }
  void *value = node->value;
  free(node->key);
  free(node);
  return value;
}

unsigned long hashmap_string_rolling_hash(const char *s) {
  // polynomial rolling hash function
  int n = strlen(s);
  // p is a prime number
  // m is a large prime number
  const int p = 31;
  const int m = 1e9 + 7;
  unsigned long res = 0;
  unsigned long p_pow = 1;
  for (int i = 0; i < n; ++i) {
    res = (res + (s[i] - 'a' + 1) * p_pow) % m;
    p_pow = (p_pow * p) % m;
  }
  return res;
}
