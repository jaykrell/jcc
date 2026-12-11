/*
 * A hash table.
 *
 * Array of buckets, prime count.
 * Collisions are doubly linked list (jlist_t).
 * Full hash code is remembered for quick comparison.
 */
#include "jhash.h"
#include "jbase.h"
#include "jcount.h"
#include "jerr.h"
#include "jlist.h"
#include "jmem.h"
#include <stddef.h>
#include <stdlib.h> /* TODO replace */

#if _MSC_VER
#pragma warning(disable : 4100) /* unused parameter */
#endif

#define JHASH_PRIMES                                                           \
  JHASH_PRIME(53)                                                              \
  JHASH_PRIME(163)                                                             \
  JHASH_PRIME(491)                                                             \
  JHASH_PRIME(1481)                                                            \
  JHASH_PRIME(4447)                                                            \
  JHASH_PRIME(13367)                                                           \
  JHASH_PRIME(40111)                                                           \
  JHASH_PRIME(120349)                                                          \
  JHASH_PRIME(361069)

static size_t jhash_primes[] = {
#define JHASH_PRIME(x) x,
    JHASH_PRIMES
#undef JHASH_PRIME
};

/* Mod is expensive. Mod by a constant is not. */
/*static*/
uint64_t jhash_mod(uint64_t a, uint64_t b) {
  switch (b) {
#define JHASH_PRIME(x)                                                         \
  case x:                                                                      \
    return a % x;
    JHASH_PRIMES
#undef JHASH_PRIME
  default:
    return a % b;
  }
}

typedef struct jhash_data_t
/* Hash table is an array of "buckets" where each "bucket" contains
* elements with the same hash code (or rather, the same hash code mod
* bucket count). The elements are placed on a doubly linked list.
* A sorted growable array would also be reasonable, with the
* usual array vs. list tradeoffs.
*/
{
  jlist_t list; /* list of jhash_data_t for hash collision */
  jhashcode_t hashcode;
  size_t size;
} jhash_data_t;

int jhash_new(jhash_init_t *init, jhash_t **hash)
/* Initialize a new empty hash with user provided type information. */
{
  *hash = (jhash_t *)calloc(1, sizeof(jhash_t));
  if (!*hash)
    return jerr_out_of_memory;
  (*hash)->init = *init;
  return 0;
}

/* Delete a hashtable partially, having reused the data pairs
during rehash. That is delete the toplevel buckets.
*/
void jhash_delete_shallow(jhash_t *hash) {
  /* TODO data pairs moved to new table in rehash */
}

/* Delete an entire hashtable. */
void jhash_delete(jhash_t *hash) { /* TODO */ }

int jhash_lookup(jhash_t *hash, jhash_lookup_t *lookup)
/* Lookup data in a hashtable. */
{
  jhash_init_t *const init = &hash->init;
  jlist_t *bucket = {0};
  jlist_t *element = {0};
  jhash_data_t *data = {0};

  /* Call user hash function. */
  jhashcode_t const hashcode = init->hash(init->context, lookup->data);

  /* Remember hashcode for possible later add/remove/replace. */
  lookup->hashcode = hashcode;

  /* Does the hash yet have any buckets? */
  if (hash->bucket_count) {
    /* The hash has buckets. Get the one for this hash code. */
    bucket = &hash->buckets[hashcode % hash->bucket_count];

    /* Get first element from bucket, if any. */
    element = bucket->flink;

    /* Store hashcode again. Why? */
    lookup->hashcode = hashcode;

    /* Loop over bucket elements doing a full hashcode and user-compare. */
    while (element && element != bucket) {
      data = JBASE(jhash_data_t, list, element);
      if (hashcode == data->hashcode &&
          0 == init->compare(init->context, data + 1, lookup->data)) {
        /* There is an exact match, return it. */
        lookup->data = (1 + data);
        lookup->element = element;
        lookup->size = data->size;
        return 0;
      }
      /* Exact match failed. Move to next element in bucket. */
      element = element->flink;
    }
  }
  /* No exact match was found. */
  return jerr_not_found;
}

static size_t jhash_decide_bucket_count(size_t element_count)
/* Based on an element count, heuristically chose a bucket count.
* More buckets cost more memory, and reduce the chance of hash (or bucket index)
* collision. Fewer collisions reduce the length and occurence of linked
* list traversal for full equality checks.
*
* Prime numbers provide better usually distribution (fewer collisions) due to math,
* depending on hash function and data, and powers of two also provide efficiencies.
* You cannot have it all. Hash tables are fraught with heuristics and usually
* perform very well, but provide few guarantees (worst case is linear searches).
*/
{
  size_t i;
  for (i = 0; i < JCOUNT(jhash_primes); ++i) {
    if (element_count < jhash_primes[i])
      return jhash_primes[i];
  }
  return jhash_primes[JCOUNT(jhash_primes) - 1];
}

static int jhash_new_buckets(jhash_t *hash, size_t bucket_count)
/* Allocate bucket array if there is not one yet. */
{
  jlist_t *buckets = 0;
  if (hash->buckets)
    return 0;
  buckets = (jlist_t *)calloc(bucket_count, sizeof(jlist_t));
  if (!buckets)
    return jerr_out_of_memory;
  hash->buckets = buckets;
  hash->bucket_count = bucket_count;
  return 0;
}

int jhash_enum(jhash_enum_t *e)
/* The structure here is confusing but correct and deliberate.
* The usage pattern is:
*   jhash_enum_t e = {0};
*   e.hash = hash1;
*   for (; jhash_enum(&e);) { use e.data }
*/
{
  jhash_data_t *data=0;

  /* Is this the first or a later call? */
  if (e->element) {
    /* It is a later call. Is there a next element in the current bucket (collisions)? */
    if ((e->element = e->element->flink) != e->list) {
      /* Yes, there is next element in the current bucket, return it. */
    ret:
      data = JBASE(jhash_data_t, list, e->element);
      e->data = (data + 1);
      return 1;
    } else {
      /* No, there is no next element in the current bucket, move to next bucket. */
      ++(e->bucket_index);
    }
  }
  /* First call, or first call having advanced to next bucket.
  * Did we reach last bucket? */
  for (; e->bucket_index < e->hash->bucket_count; ++(e->bucket_index)) {
    /* We are not yet at the last bucket. Does this bucket have a list of elements? */
    if (!jlist_is_empty(e->list = &e->hash->buckets[e->bucket_index])) {
      /* This bucket has elements. Return the first one. */
      e->element = e->list->flink;
      goto ret;
    }
  }
  return 0;
}

int jhash_rehash(jhash_t *hash, size_t new_element_count)
/* When element count grows too much relative to bucket count, rehash.
 * This is to reduce linear search for hash collisions.
 *
 * WARNING: This is new untested code.
 *
 */
{
    int err = 0;
    size_t i=0;
    jlist_t *new_buckets = 0;
    jlist_t *old_buckets = hash->buckets;
    size_t old_bucket_count = hash->bucket_count;
    size_t new_bucket_count = jhash_decide_bucket_count(new_element_count * 2);
    if (old_bucket_count == new_bucket_count)
        return 0;

    new_buckets = (jlist_t *)calloc(new_bucket_count, sizeof(jlist_t));
    if (!new_buckets)
      return jerr_out_of_memory;

    /* Move elements from old buckets and lists to new buckets and lists.
    * This reuses the existing elements. User data is not copied.
    */
    for (i = 0; i < old_bucket_count; ++i) {
      while (!jlist_is_empty(&old_buckets[i])) {
        jlist_t* element = jlist_remove_first (&old_buckets[i]);
        jhash_data_t* data = JBASE(jhash_data_t, list, element);
        jlist_append(&new_buckets[data->hashcode % new_bucket_count], &data->list);
      }
    }

    /* Free old and replace old buckets. */
    free (old_buckets);
    hash->buckets = new_buckets;
    hash->bucket_count = new_bucket_count;
    return 0;
}

/* TODO: useful for reuse during rehash */
static int jhash_insert_data(jhash_t *hash, jhash_lookup_t *lookup,
                             jhash_data_t *data)
/* Internal common code for inserting new data.
 */
{
  /* Append data to bucket linked list and increase overall hashtable element count. */
  jlist_append(&hash->buckets[lookup->hashcode % hash->bucket_count],
               &data->list);
  ++(hash->element_count);
  return 0;
}

int jhash_insert_new_after_lookup(jhash_t *hash, jhash_lookup_t *lookup)
/* Having already looked up an element and presumably it was not found,
   insert new. This reduces excess calls to hash in common patterns.
*/
{
  int err = {0};
  jhash_init_t *const init = &hash->init;
  jhash_data_t *data =
      (jhash_data_t *)calloc(1, sizeof(jhash_data_t) + lookup->size);
  if (!data)
    return jerr_out_of_memory;
  data->hashcode = lookup->hashcode;
  init->copy_uninit(init->context, (data + 1), lookup->data);
  data->size = lookup->size;

  if ((err = jhash_new_buckets(
           hash, jhash_decide_bucket_count(2 * (hash->element_count + 1))))) {
    free(data);
    return err;
  }

  return jhash_insert_data(hash, lookup, data);
}

int jhash_lookup_and_insert_new(jhash_t *hash, jhash_lookup_t *lookup)
/* Lookup an element and if it is there, return jerr_found.
   It not found, insert it, and return jerr_not_found.
   Wierd to always error?
*/
{
  int err = 0;
  jhash_lookup_t existing = *lookup;
  if (!jhash_lookup(hash, &existing))
    return jerr_found;
  lookup->hashcode = existing.hashcode;
  err = jhash_insert_new_after_lookup(hash, lookup);
  return err ? err : jerr_not_found;
}

int jhash_lookup_and_insert_replace(jhash_t *hash, jhash_lookup_t *lookup)
/* Lookup an element and if it is there, replace it, if not add new.
   Return value jerr_found if it was found and replaced.
   Return value jerr_not_found if not found and new added.
   Wierd to always error?
*/
{
  int err = 0;
  jhash_lookup_t existing = *lookup;
  jhash_init_t *const init = &hash->init;
  /* Is it there and is data same size? i.e. can the storage be reused?
  */
  if (!jhash_lookup(hash, &existing) && existing.data && existing.size == lookup->size) {
    init->copy_over(init->context, existing.data, lookup->data);
    return jerr_found;
  }
  /* If not there or different size, remove and add. */
  /* Remove does nothing, efficiently, if not present. */
  jhash_remove_after_lookup(hash, &existing);
  lookup->hashcode = existing.hashcode;
  err = jhash_insert_new_after_lookup(hash, lookup);
  return err ? err : jerr_not_found;
}

int jhash_remove_after_lookup(jhash_t *hash, jhash_lookup_t *lookup)
/* Remove data from a hashtable, having already looked it up. */
{
  jlist_t *element = lookup->element;
  if (element) {
    jlist_remove_element(element);
    free(element);
    --(hash->element_count);
  }
  return 0;
}

int jhash_lookup_and_remove(jhash_t *hash, jhash_lookup_t *lookup)
/* Lookup and remove data from a hashtable. */
{
  int err = jhash_lookup(hash, lookup);
  return (err ? err : jhash_remove_after_lookup(hash, lookup));
}
