/* test_hash.c */

#if _MSC_VER
#pragma warning(disable : 4100) /* unused parameter */
#endif
#include "jhash.h"
#include "jerr.h"
#include <assert.h>
#include <stdio.h>

/*************************************************************************************************/

typedef struct int_int {
  int key, value;
} int_int;

static jhashcode_t hash(void *context, void *data) {
  return ((int_int *)data)->key;
}

static int compare(void *context, void *data1, void *data2) {
  int a = ((int_int *)data1)->key;
  int b = ((int_int *)data2)->key;
  if (a < b)
    return -1;
  if (a > b)
    return 1;
  return 0;
}

static int copy(void *context, void *data1, void *data2) {
  *(int_int *)data1 = *(int_int *)data2;
  return 0;
}

jhash_init_t init1 = {0, hash, compare, copy, copy};

/*************************************************************************************************/

int test_hash(void) {
  jhash_t *hash1 = {0};
  int_int data = {1, 3};

  jhash_new(&init1, &hash1);

  {
    jhash_enum_t e = {0};
    jhash_lookup_t lookup = {0};
    e.hash = hash1;
    lookup.data = &data;
    lookup.size = sizeof(data);
    printf("enumerate empty hash\n");
    for (; jhash_enum(&e);)
      printf("%d = %d\n", ((int_int *)e.data)->key, ((int_int *)e.data)->value);

    /* add one element to hashtable */
    jhash_lookup(hash1, &lookup);
    assert(hash1->element_count == 0);
    jhash_insert_new_after_lookup(hash1, &lookup);
    assert(hash1->element_count == 1);
    lookup.data = &data;
    jhash_lookup(hash1, &lookup);
  }

  printf("enumerate one element hash\n");
  {
    jhash_enum_t e = {0};
    e.hash = hash1;
    for (; jhash_enum(&e);)
      printf("%d => %d\n", ((int_int *)e.data)->key, ((int_int *)e.data)->value);
  }

  printf("lookup one present element\n");
  {
    jhash_lookup_t lookup = {0};
    lookup.data = &data;
    assert(0 == jhash_lookup(hash1, &lookup));
    assert(3 == ((int_int *)lookup.data)->value);
    printf("%d => %d\n", ((int_int *)lookup.data)->key, ((int_int *)lookup.data)->value);
  }

  printf("lookup element not present\n");
  {
    jhash_lookup_t lookup = {0};
    lookup.data = &data;
    data.key = 2;
    assert(jerr_not_found == jhash_lookup(hash1, &lookup));
  }

  /* remove one element */

  {
    jhash_lookup_t lookup = {0};
    lookup.data = &data;
    data.key = 1;
    jhash_lookup_and_remove(hash1, &lookup);
    assert(hash1->element_count == 0);
  }

  printf("enumerate few element hash\n");

  {
    jhash_enum_t e = {0};
    jhash_lookup_t lookup = {0};
    lookup.data = &data;
    lookup.size = sizeof(data);
    data.key = 10;
    data.value = 100;
    jhash_lookup_and_insert_new(hash1, &lookup);
    data.key = 20;
    data.value = 200;
    jhash_lookup_and_insert_new(hash1, &lookup);
    data.key = 30;
    data.value = 300;
    jhash_lookup_and_insert_new(hash1, &lookup);
    data.key = 40;
    data.value = 400;
    jhash_lookup_and_insert_new(hash1, &lookup);

    e.hash = hash1;
    for (; jhash_enum(&e);)
      printf("%d => %d\n", ((int_int *)e.data)->key, ((int_int *)e.data)->value);
  }

  printf("replace element (10=>100 becomes 10=>11)\n");

  {
    jhash_enum_t e = {0};
    jhash_lookup_t lookup = {0};
    lookup.data = &data;
    lookup.size = sizeof(data);
    data.key = 10;
    data.value = 11;
    jhash_lookup_and_insert_replace(hash1, &lookup);
    e.hash = hash1;
    for (; jhash_enum(&e);)
      printf("%d => %d\n", ((int_int *)e.data)->key, ((int_int *)e.data)->value);
  }

  return 0;
}
