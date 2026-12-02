#ifndef OCC_OBJECT_H
#define OCC_OBJECT_H

#include "occ.h"

typedef struct _object object_t;
typedef struct _function function_t;

typedef struct
{
    char *name;
    uint32_t args;
    uint32_t returns;
    bool is_local;
    function_t *target;
} call_ref_t;

struct _function
{
    function_t *next;
    function_t *link_next;
    object_t *object;
    char *name;
    uint32_t args;
    uint32_t regs;
    uint32_t returns;
    bool is_local;

    uint32_t *code;
    uint32_t code_count;
    size_t code_capacity;
    call_ref_t *calls;
    uint32_t call_count;
    size_t call_capacity;

    bool reachable;
    vm_emit_block_t *block;
};

struct _object
{
    object_t *next;
    function_t *functions;
    hash_map_t locals;
    const char *path;
};

void codegen(obj_t *prog, object_t *object);
void *object_grow(void *buffer, size_t *capacity, size_t element_size);
void write_object(object_t *object, FILE *out);
object_t *read_object(const char *data, size_t size, const char *path);
const char *object_operands(uint32_t opcode);
void link_objects(object_t *objects, vm_emitter_t *app);

#endif
