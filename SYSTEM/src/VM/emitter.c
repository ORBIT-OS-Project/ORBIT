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

static vm_emit_block_t *_new_constant(
    vm_emitter_t *app, const void *data, size_t size, bool has_variant)
{
    vm_emit_block_t *constant;
    size_t variant_size = 0;

    if (size > VM_STACK_BASE - VM_CONST_BASE || (size != 0u && data == NULL))
        return NULL;
    if (has_variant) {
        variant_size = 2u * sizeof(uint32_t) + MEM_ALIGN_TO(size, sizeof(uint32_t));
        if (variant_size > VM_STACK_BASE - VM_CONST_BASE - app->constant_variants_size)
            return NULL;
    }

    constant = mem_arena_alloc(&app->arena, sizeof(*constant) + size + (has_variant ? size : 0u));
    if (constant == NULL)
        return NULL;
    constant->type = VM_EMIT_CONSTANT;
    constant->data.constant.data = constant + 1;
    constant->data.constant.size = size;
    constant->data.constant.big_endian_data = has_variant ? (uint8_t *) (constant + 1) + size
                                                          : NULL;
    constant->location = VM_EMIT_UNLOCATED;
    constant->next = NULL;
    if (size != 0u)
        memcpy(constant->data.constant.data, data, size);
    app->constant_variants_size += (uint32_t) variant_size;
    _link_app(app, constant);
    return constant;
}

vm_emit_block_t *new_vm_constant(vm_emitter_t *app, const void *data, size_t size)
{
    return _new_constant(app, data, size, false);
}

vm_emit_block_t *new_vm_endian_constant(
    vm_emitter_t *app, const void *little_endian_data, const void *big_endian_data, size_t size)
{
    vm_emit_block_t *constant;
    if (size == 0u)
        return new_vm_constant(app, little_endian_data, 0u);
    if (big_endian_data == NULL)
        return NULL;
    constant = _new_constant(app, little_endian_data, size, true);
    if (constant != NULL)
        memcpy(constant->data.constant.big_endian_data, big_endian_data, size);
    return constant;
}

vm_emit_block_t *new_vm_typed_constant(
    vm_emitter_t *app,
    const void *data,
    size_t size,
    const vm_const_field_t *fields,
    uint32_t field_count)
{
    uint32_t i, byte, previous_end = 0;
    vm_emit_block_t *constant;
    uint8_t *variant;
    const uint8_t *little_endian_data = data;

    if (field_count == 0u)
        return new_vm_constant(app, data, size);
    if (fields == NULL || size > VM_STACK_BASE - VM_CONST_BASE || field_count > size / 4u)
        return NULL;
    for (i = 0; i < field_count; i++) {
        vm_const_field_t field = fields[i];
        if ((field.width != 4u && field.width != 8u) || field.offset < previous_end
            || field.offset > size || field.width > size - field.offset)
            return NULL;
        previous_end = field.offset + field.width;
    }

    constant = _new_constant(app, data, size, true);
    if (constant == NULL)
        return NULL;
    variant = constant->data.constant.big_endian_data;
    memcpy(variant, data, size);
    for (i = 0; i < field_count; i++) {
        vm_const_field_t field = fields[i];
        for (byte = 0; byte < field.width; byte++)
            variant[field.offset + byte]
                = little_endian_data[field.offset + field.width - byte - 1u];
    }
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

static void _push_words(
    uint8_t *buffer, size_t base, size_t capacity, size_t *cursor, const void *data, size_t size)
{
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    const uint8_t *bytes = data;
    size_t i;
    uint32_t word;
    for (i = 0; i < size; i += sizeof(word)) {
        memcpy(&word, bytes + i, sizeof(word));
        word = __builtin_bswap32(word);
        _push_slice(buffer, base, capacity, cursor, &word, sizeof(word));
    }
#else
    _push_slice(buffer, base, capacity, cursor, data, size);
#endif
}

static size_t _layout(vm_emitter_t *app, size_t *constants_end)
{
    vm_emit_block_t *entry, *code;
    size_t cursor = sizeof(vm_header_t);

    for (entry = app->header->next; entry != NULL; entry = entry->next) {
        size_t size;
        if (entry->type != VM_EMIT_CONSTANT)
            continue;
        size = sizeof(uint32_t) + entry->data.constant.size;
        if (size > VM_STACK_BASE - VM_CONST_BASE - (cursor - sizeof(vm_header_t)))
            return 0;
        entry->location = (uint32_t) cursor;
        cursor += size;
    }
    cursor = MEM_ALIGN_TO(cursor, sizeof(uint32_t));
    *constants_end = cursor;
    if (app->constant_variants_size != 0u) {
        size_t trailer_size = app->constant_variants_size + sizeof(uint32_t);
        if (trailer_size > VM_STACK_BASE - VM_CONST_BASE - (cursor - sizeof(vm_header_t)))
            return 0;
        cursor += trailer_size;
    }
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
    if (total == 0)
        return false;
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

    if (app->constant_variants_size != 0u) {
        header.constants_size += app->constant_variants_size + (uint32_t) sizeof(uint32_t);
        header.constants_size |= VM_CONSTANT_VARIANTS_FLAG;
    }

    offset = app->offset;
    cursor = 0;
    _push_words(buffer, offset, buf_len, &cursor, &header, sizeof(header));
    for (entry = app->header->next; entry != NULL; entry = entry->next) {
        if (entry->type != VM_EMIT_CONSTANT)
            continue;
        size = (uint32_t) entry->data.constant.size;
        _push_words(buffer, offset, buf_len, &cursor, &size, sizeof(size));
        if (size != 0)
            _push_slice(buffer, offset, buf_len, &cursor, entry->data.constant.data, size);
    }
    if (cursor < constants_end)
        _push_slice(buffer, offset, buf_len, &cursor, padding, constants_end - cursor);
    if (app->constant_variants_size != 0u) {
        for (entry = app->header->next; entry != NULL; entry = entry->next) {
            size_t pad;
            if (entry->type != VM_EMIT_CONSTANT || entry->data.constant.big_endian_data == NULL)
                continue;
            size = (uint32_t) entry->data.constant.size;
            words[0] = entry->location - (uint32_t) sizeof(header) + (uint32_t) sizeof(uint32_t);
            words[1] = size;
            _push_words(buffer, offset, buf_len, &cursor, words, sizeof(words));
            _push_slice(buffer, offset, buf_len, &cursor, entry->data.constant.big_endian_data, size);
            pad = MEM_ALIGN_TO(size, sizeof(uint32_t)) - size;
            if (pad != 0u)
                _push_slice(buffer, offset, buf_len, &cursor, padding, pad);
        }
        _push_words(buffer, offset, buf_len, &cursor, &app->constant_variants_size, sizeof(uint32_t));
    }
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
        _push_words(buffer, offset, buf_len, &cursor, &func, sizeof(func));
        for (code = entry->data.function.head; code != NULL; code = code->next) {
            if (code->type == VM_EMIT_DWORD) {
                words[0] = (uint32_t) (code->data.dword & 0xffffffffu);
                words[1] = (uint32_t) ((code->data.dword >> 32) & 0xffffffffu);
                _push_words(buffer, offset, buf_len, &cursor, words, sizeof(words));
            } else {
                word = code->type == VM_EMIT_WORD ? code->data.word
                                                  : code->data.address.relocated_address;
                _push_words(buffer, offset, buf_len, &cursor, &word, sizeof(word));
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
