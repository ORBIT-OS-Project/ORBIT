#ifndef OCC_OBJECT_H
#define OCC_OBJECT_H

#include "occ.h"

typedef struct _object object_t;
typedef struct _function function_t;
typedef struct _data_symbol data_symbol_t;

enum { DATA_BASE_REGISTER = 0 };

typedef struct
{
    char *name;
    uint32_t offset;
    uint32_t addend;
    uint32_t width;
    bool is_local;
    bool is_literal;
    data_symbol_t *target;
} data_ref_t;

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
    bool takes_main_args;

    uint32_t *code;
    uint32_t code_count;
    size_t code_capacity;
    call_ref_t *calls;
    uint32_t call_count;
    size_t call_capacity;
    data_ref_t *refs;
    uint32_t ref_count;
    size_t ref_capacity;

    bool reachable;
    vm_emit_block_t *block;
};

struct _data_symbol
{
    data_symbol_t *next;
    data_symbol_t *link_next;
    object_t *object;
    char *name;
    uint32_t size;
    uint32_t align;
    uint32_t offset;
    bool is_local;
    bool is_literal;
    bool reachable;
    const char *init;
    vm_const_field_t *fields;
    uint32_t field_count;
    data_ref_t *refs;
    uint32_t ref_count;
    vm_emit_block_t *block;
};

struct _object
{
    object_t *next;
    function_t *functions;
    hash_map_t locals;
    data_symbol_t *data;
    hash_map_t local_data;
    const char *path;
};

void codegen(obj_t *prog, object_t *object);
void *object_grow(void *buffer, size_t *capacity, size_t element_size);
void write_object(object_t *object, FILE *out);
object_t *read_object(const char *data, size_t size, const char *path);
const char *object_operands(uint32_t opcode);
typedef struct
{
    const char *name;
    const char *author;
    uint32_t major;
    uint32_t minor;
    uint32_t stack_size;
} package_metadata_t;

void link_objects(object_t *objects, vm_emitter_t *app, const package_metadata_t *metadata);
vm_emit_block_t *emit_main_arguments(vm_emitter_t *app);
vm_emit_block_t *link_emit_words(
    vm_emitter_t *app, vm_emit_block_t *function, const uint32_t *words, size_t count);
vm_emit_block_t *link_emit_address(
    vm_emitter_t *app, vm_emit_block_t *function, vm_emit_block_t *target);

#endif
