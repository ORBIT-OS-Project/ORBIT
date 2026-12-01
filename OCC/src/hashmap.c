/*
 * Copyright (c) 2026, Rui Ueyama <rui314@gmail.com>
 * SPDX-License-Identifier: MIT
 */

#include "occ.h"

#define INIT_SIZE 16
#define HIGH_WATERMARK 70
#define LOW_WATERMARK 50
#define TOMBSTONE ((void *) -1)

static uint64_t _fnv_hash(char *s, int len)
{
    uint64_t hash = 0xcbf29ce484222325;
    for (int i = 0; i < len; i++) {
        hash *= 0x100000001b3;
        hash ^= (unsigned char) s[i];
    }
    return hash;
}

static void _rehash(hash_map_t *map)
{
    int nkeys = 0;
    for (int i = 0; i < map->capacity; i++)
        if (map->buckets[i].key && map->buckets[i].key != TOMBSTONE)
            nkeys++;

    int cap = map->capacity;
    while ((nkeys * 100) / cap >= LOW_WATERMARK)
        cap = cap * 2;
    assert(cap > 0);

    hash_map_t map2 = {};
    map2.buckets = calloc(cap, sizeof(hash_entry_t));
    map2.capacity = cap;

    for (int i = 0; i < map->capacity; i++) {
        hash_entry_t *ent = &map->buckets[i];
        if (ent->key && ent->key != TOMBSTONE)
            hashmap_put2(&map2, ent->key, ent->keylen, ent->val);
    }

    assert(map2.used == nkeys);
    *map = map2;
}

static bool _match(hash_entry_t *ent, char *key, int keylen)
{
    return ent->key && ent->key != TOMBSTONE && ent->keylen == keylen
           && memcmp(ent->key, key, keylen) == 0;
}

static hash_entry_t *_get_entry(hash_map_t *map, char *key, int keylen)
{
    if (!map->buckets)
        return NULL;

    uint64_t hash = _fnv_hash(key, keylen);

    for (int i = 0; i < map->capacity; i++) {
        hash_entry_t *ent = &map->buckets[(hash + i) % map->capacity];
        if (_match(ent, key, keylen))
            return ent;
        if (ent->key == NULL)
            return NULL;
    }
    UNREACHABLE();
}

static hash_entry_t *_get_or_insert_entry(hash_map_t *map, char *key, int keylen)
{
    if (!map->buckets) {
        map->buckets = calloc(INIT_SIZE, sizeof(hash_entry_t));
        map->capacity = INIT_SIZE;
    } else if ((map->used * 100) / map->capacity >= HIGH_WATERMARK) {
        _rehash(map);
    }

    uint64_t hash = _fnv_hash(key, keylen);

    for (int i = 0; i < map->capacity; i++) {
        hash_entry_t *ent = &map->buckets[(hash + i) % map->capacity];

        if (_match(ent, key, keylen))
            return ent;

        if (ent->key == TOMBSTONE) {
            ent->key = key;
            ent->keylen = keylen;
            return ent;
        }

        if (ent->key == NULL) {
            ent->key = key;
            ent->keylen = keylen;
            map->used++;
            return ent;
        }
    }
    UNREACHABLE();
}

void *hashmap_get(hash_map_t *map, char *key)
{
    return hashmap_get2(map, key, strlen(key));
}

void *hashmap_get2(hash_map_t *map, char *key, int keylen)
{
    hash_entry_t *ent = _get_entry(map, key, keylen);
    return ent ? ent->val : NULL;
}

void hashmap_put(hash_map_t *map, char *key, void *val)
{
    hashmap_put2(map, key, strlen(key), val);
}

void hashmap_put2(hash_map_t *map, char *key, int keylen, void *val)
{
    hash_entry_t *ent = _get_or_insert_entry(map, key, keylen);
    ent->val = val;
}

void hashmap_delete(hash_map_t *map, char *key)
{
    hashmap_delete2(map, key, strlen(key));
}

void hashmap_delete2(hash_map_t *map, char *key, int keylen)
{
    hash_entry_t *ent = _get_entry(map, key, keylen);
    if (ent)
        ent->key = TOMBSTONE;
}

void hashmap_test(void)
{
    hash_map_t *map = calloc(1, sizeof(hash_map_t));

    for (int i = 0; i < 5000; i++)
        hashmap_put(map, format("key %d", i), (void *) (size_t) i);
    for (int i = 1000; i < 2000; i++)
        hashmap_delete(map, format("key %d", i));
    for (int i = 1500; i < 1600; i++)
        hashmap_put(map, format("key %d", i), (void *) (size_t) i);
    for (int i = 6000; i < 7000; i++)
        hashmap_put(map, format("key %d", i), (void *) (size_t) i);

    for (int i = 0; i < 1000; i++)
        assert((size_t) hashmap_get(map, format("key %d", i)) == i);
    for (int i = 1000; i < 1500; i++)
        assert(hashmap_get(map, "no such key") == NULL);
    for (int i = 1500; i < 1600; i++)
        assert((size_t) hashmap_get(map, format("key %d", i)) == i);
    for (int i = 1600; i < 2000; i++)
        assert(hashmap_get(map, "no such key") == NULL);
    for (int i = 2000; i < 5000; i++)
        assert((size_t) hashmap_get(map, format("key %d", i)) == i);
    for (int i = 5000; i < 6000; i++)
        assert(hashmap_get(map, "no such key") == NULL);
    for (int i = 6000; i < 7000; i++)
        hashmap_put(map, format("key %d", i), (void *) (size_t) i);

    assert(hashmap_get(map, "no such key") == NULL);
}
