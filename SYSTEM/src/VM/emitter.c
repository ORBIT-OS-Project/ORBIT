/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include <VM/emitter.h>
#include <libmemory.h>
#include <string.h>

static void _link_app(vm_emitter_t *app, vm_emit_block_t *block)
{
    app->tail->next = block;
    app->tail = block;
}

static void _link_code(vm_emit_block_t *func, vm_emit_block_t *block, uint32_t inc)
{
    if (func->data.function.head == NULL)
        func->data.function.head = block;
    else
        func->data.function.tail->next = block;
    func->data.function.tail = block;
    func->data.function.size += inc;
}

static vm_emit_block_t *_new_code(vm_emitter_t *app, vm_emit_block_type_t type)
{
    vm_emit_block_t *block;
    block = mem_arena_alloc(&app->arena, sizeof(*block));
    if (block == NULL)
        return NULL;
    block->type = type;
    block->location = VM_EMIT_UNLOCATED;
    block->next = NULL;
    return block;
}

vm_emit_block_t *new_vm_constant(vm_emitter_t *app, const void *data, size_t size)
{
    vm_emit_block_t *constant = mem_arena_alloc(&app->arena, sizeof(*constant) + size);
    if (constant == NULL)
        return NULL;
    constant->type = VM_EMIT_CONSTANT;
    constant->data.constant.data = (char *) constant + sizeof(*constant);
    constant->data.constant.size = size;
    constant->location = VM_EMIT_UNLOCATED;
    constant->next = NULL;
    if (size != 0)
        memcpy(constant->data.constant.data, data, size);
    _link_app(app, constant);
    return constant;
}

vm_emit_block_t *new_vm_function(
    vm_emitter_t *app, const char *name, uint32_t args, uint32_t regs, uint32_t return_size)
{
    vm_emit_block_t *function, *name_constant = new_vm_constant(app, name, strlen(name));
    if (name_constant == NULL)
        return NULL;
    function = mem_arena_alloc(&app->arena, sizeof(*function));
    if (function == NULL)
        return NULL;
    function->type = VM_EMIT_FUNCTION;
    function->data.function.name = name_constant;
    function->data.function.args = args;
    function->data.function.regs = regs;
    function->data.function.size = 0;
    function->data.function.return_size = return_size;
    function->data.function.head = NULL;
    function->data.function.tail = NULL;
    function->location = VM_EMIT_UNLOCATED;
    function->next = NULL;
    _link_app(app, function);
    return function;
}

void set_entry_point(vm_emitter_t *app, vm_emit_block_t *function)
{
    app->header->data.header.entrypoint = function;
}

void set_stack_size(vm_emitter_t *app, uint32_t size)
{
    app->header->data.header.stack_size = size;
}

vm_emit_block_t *push_vm_word(vm_emitter_t *app, vm_emit_block_t *function, uint32_t word)
{
    vm_emit_block_t *block = _new_code(app, VM_EMIT_WORD);
    if (block == NULL)
        return NULL;
    block->data.word = word;
    _link_code(function, block, sizeof(uint32_t));
    return block;
}

vm_emit_block_t *push_vm_dword(vm_emitter_t *app, vm_emit_block_t *function, uint64_t dword)
{
    vm_emit_block_t *block = _new_code(app, VM_EMIT_DWORD);
    if (block == NULL)
        return NULL;
    block->data.dword = dword;
    _link_code(function, block, sizeof(uint64_t));
    return block;
}

vm_emit_block_t *push_vm_address(
    vm_emitter_t *app, vm_emit_block_t *function, vm_emit_block_t *address)
{
    vm_emit_block_t *block = _new_code(app, VM_EMIT_ADDRESS);
    if (block == NULL)
        return NULL;
    block->data.address.address = address;
    block->data.address.relocated_address = 0;
    _link_code(function, block, sizeof(uint32_t));
    return block;
}

bool init_vm_emitter(
    vm_emitter_t *program,
    mem_allocator_t allocator,
    const char *name,
    const char *author,
    uint32_t version_major,
    uint32_t version_minor)
{
    vm_emit_block_t *header;

    *program = (vm_emitter_t){0};
    mem_arena_init(&program->arena, allocator);
    header = mem_arena_alloc(&program->arena, sizeof(*header));
    if (header == NULL)
        return false;
    program->header = header;
    program->tail = header;
    *header = (vm_emit_block_t){
        .type = VM_EMIT_HEADER,
        .data = {
            .header = {
                .name = NULL,
                .author = NULL,
                .entrypoint = NULL,
                .version_major = version_major,
                .version_minor = version_minor,
                .global_registers = 0,
                .stack_size = 0,
            },
        },
        .location = 0,
        .next = NULL,
    };
    header->data.header.name = new_vm_constant(program, name, strlen(name));
    header->data.header.author = new_vm_constant(program, author, strlen(author));
    if (header->data.header.name == NULL || header->data.header.author == NULL) {
        free_vm_emitter(program);
        return false;
    }
    return true;
}

void free_vm_emitter(vm_emitter_t *program)
{
    mem_arena_deinit(&program->arena);
    *program = (vm_emitter_t){0};
}

static void _push_slice(
    uint8_t *buffer, size_t base, size_t capacity, size_t *cursor, const void *data, size_t size)
{
    size_t start = *cursor, end = start + size, from, to;
    *cursor = end;
    if (end <= base || start >= base + capacity)
        return;
    from = start < base ? base - start : 0;
    to = end > base + capacity ? base + capacity - start : size;
    memcpy(buffer + start + from - base, (const uint8_t *) data + from, to - from);
}

static size_t _layout(vm_emitter_t *app, size_t *constants_end)
{
    vm_emit_block_t *entry, *code;
    size_t cursor = sizeof(vm_header_t);

    for (entry = app->header->next; entry != NULL; entry = entry->next) {
        if (entry->type != VM_EMIT_CONSTANT)
            continue;
        entry->location = (uint32_t) cursor;
        cursor += sizeof(uint32_t) + entry->data.constant.size;
    }
    cursor = MEM_ALIGN_TO(cursor, sizeof(uint32_t));
    *constants_end = cursor;
    for (entry = app->header->next; entry != NULL; entry = entry->next) {
        if (entry->type != VM_EMIT_FUNCTION)
            continue;
        entry->location = (uint32_t) cursor;
        cursor += sizeof(vm_func_header_t);
        for (code = entry->data.function.head; code != NULL; code = code->next) {
            code->location = (uint32_t) cursor;
            cursor += code->type == VM_EMIT_DWORD ? sizeof(uint64_t) : sizeof(uint32_t);
        }
        entry->data.function.size
            = (uint32_t) (cursor - ((size_t) entry->location + sizeof(vm_func_header_t)));
    }
    for (entry = app->header->next; entry != NULL; entry = entry->next) {
        if (entry->type != VM_EMIT_FUNCTION)
            continue;
        for (code = entry->data.function.head; code != NULL; code = code->next) {
            vm_emit_block_t *target;
            uint32_t relocated_address;
            if (code->type != VM_EMIT_ADDRESS)
                continue;
            target = code->data.address.address;
            if (target == NULL)
                relocated_address = 0;
            else if (target->type == VM_EMIT_CONSTANT)
                relocated_address = VM_CONST_BASE + target->location
                                    - (uint32_t) sizeof(vm_header_t) + (uint32_t) sizeof(uint32_t);
            else
                relocated_address = target->location;
            code->data.address.relocated_address = relocated_address;
        }
    }
    return MEM_ALIGN_TO(cursor, sizeof(uint32_t));
}

bool emit_vm_bytecode(vm_emitter_t *app, void *buffer, size_t buf_len, size_t *out_written)
{
    vm_header_t header;
    vm_func_header_t func;
    vm_emit_header_t *meta;
    vm_emit_block_t *entry, *code;
    size_t cursor, total, offset, written, constants_end;
    uint32_t size, word, words[2];
    static const uint8_t padding[4] = {0};

    if (app->is_done) {
        *out_written = 0;
        return true;
    }

    total = _layout(app, &constants_end);
    meta = &app->header->data.header;

    header = (vm_header_t){
        .magic = VM_MAGIC,
        .entry_point = meta->entrypoint != NULL ? meta->entrypoint->location : 0,
        .name = meta->name != NULL ? meta->name->location - (uint32_t) sizeof(header) : 0,
        .author = meta->author != NULL ? meta->author->location - (uint32_t) sizeof(header) : 0,
        .version_major = meta->version_major,
        .version_minor = meta->version_minor,
        .global_regs = meta->global_registers,
        .stack_size = meta->stack_size,
        .constants_size = (uint32_t) (constants_end - sizeof(header)),
    };

    offset = app->offset;
    cursor = 0;
    _push_slice(buffer, offset, buf_len, &cursor, &header, sizeof(header));
    for (entry = app->header->next; entry != NULL; entry = entry->next) {
        if (entry->type != VM_EMIT_CONSTANT)
            continue;
        size = (uint32_t) entry->data.constant.size;
        _push_slice(buffer, offset, buf_len, &cursor, &size, sizeof(size));
        if (size != 0)
            _push_slice(buffer, offset, buf_len, &cursor, entry->data.constant.data, size);
    }
    if (cursor < constants_end)
        _push_slice(buffer, offset, buf_len, &cursor, padding, constants_end - cursor);
    for (entry = app->header->next; entry != NULL; entry = entry->next) {
        if (entry->type != VM_EMIT_FUNCTION)
            continue;
        func = (vm_func_header_t){
            .name = entry->data.function.name->location - (uint32_t) sizeof(header),
            .args = entry->data.function.args,
            .regs = entry->data.function.regs,
            .code_size = entry->data.function.size,
            .return_size = entry->data.function.return_size,
        };
        _push_slice(buffer, offset, buf_len, &cursor, &func, sizeof(func));
        for (code = entry->data.function.head; code != NULL; code = code->next) {
            if (code->type == VM_EMIT_DWORD) {
                words[0] = (uint32_t) (code->data.dword & 0xffffffffu);
                words[1] = (uint32_t) ((code->data.dword >> 32) & 0xffffffffu);
                _push_slice(buffer, offset, buf_len, &cursor, words, sizeof(words));
            } else {
                word = code->type == VM_EMIT_WORD ? code->data.word
                                                  : code->data.address.relocated_address;
                _push_slice(buffer, offset, buf_len, &cursor, &word, sizeof(word));
            }
        }
    }
    if (cursor < total)
        _push_slice(buffer, offset, buf_len, &cursor, padding, total - cursor);

    written = total <= offset ? 0 : total - offset < buf_len ? total - offset : buf_len;
    *out_written = written;
    app->offset = offset + written;
    app->is_done = app->offset >= total;
    return true;
}
