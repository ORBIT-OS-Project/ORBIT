/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#ifndef VM_EMITTER_H
#define VM_EMITTER_H

#include <VM/vm.h>
#include <libmemory.h>
#include <stdbool.h>
#include <stdint.h>

#define VM_EMIT_UNLOCATED UINT32_MAX

typedef struct _vm_emit_block vm_emit_block_t;

typedef struct
{
    vm_emit_block_t *name;
    vm_emit_block_t *author;
    vm_emit_block_t *entrypoint;
    uint32_t version_major;
    uint32_t version_minor;
    uint32_t global_registers;
    uint32_t stack_size;
} vm_emit_header_t;

typedef struct
{
    void *data;
    size_t size;
    uint8_t *big_endian_data;
} vm_emit_constant_t;

typedef struct
{
    vm_emit_block_t *name;
    uint32_t args, regs, size, return_size;
    vm_emit_block_t *head, *tail;
} vm_emit_function_t;

typedef struct
{
    vm_emit_block_t *address;
    uint32_t relocated_address;
} vm_emit_address_t;

typedef enum {
    VM_EMIT_HEADER,
    VM_EMIT_CONSTANT,
    VM_EMIT_FUNCTION,
    VM_EMIT_WORD,
    VM_EMIT_DWORD,
    VM_EMIT_ADDRESS,
} vm_emit_block_type_t;

struct _vm_emit_block
{
    vm_emit_block_type_t type;
    union {
        vm_emit_header_t header;
        vm_emit_constant_t constant;
        vm_emit_function_t function;
        uint32_t word;
        uint64_t dword;
        vm_emit_address_t address;
    } data;
    uint32_t location;
    vm_emit_block_t *next;
};

typedef struct
{
    mem_arena_t arena;
    vm_emit_block_t *header;
    vm_emit_block_t *tail;

    uint32_t constant_variants_size;
    bool is_done;
    size_t offset;
} vm_emitter_t;

bool init_vm_emitter(
    vm_emitter_t *program,
    mem_allocator_t allocator,
    const char *name,
    const char *author,
    uint32_t version_major,
    uint32_t version_minor);

vm_emit_block_t *new_vm_constant(vm_emitter_t *app, const void *data, size_t size);

vm_emit_block_t *new_vm_endian_constant(
    vm_emitter_t *app, const void *little_endian_data, const void *big_endian_data, size_t size);

vm_emit_block_t *new_vm_typed_constant(
    vm_emitter_t *app,
    const void *data,
    size_t size,
    const vm_const_field_t *fields,
    uint32_t field_count);

vm_emit_block_t *new_vm_function(
    vm_emitter_t *app, const char *name, uint32_t args, uint32_t regs, uint32_t return_size);

vm_emit_block_t *push_vm_word(vm_emitter_t *app, vm_emit_block_t *function, uint32_t word);

vm_emit_block_t *push_vm_dword(vm_emitter_t *app, vm_emit_block_t *function, uint64_t dword);

vm_emit_block_t *push_vm_address(
    vm_emitter_t *app, vm_emit_block_t *function, vm_emit_block_t *address);

void set_entry_point(vm_emitter_t *app, vm_emit_block_t *function);
void set_stack_size(vm_emitter_t *app, uint32_t size);

bool emit_vm_bytecode(vm_emitter_t *app, void *buf, size_t buf_len, size_t *out_written);

void free_vm_emitter(vm_emitter_t *program);

#endif
