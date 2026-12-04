#include "object.h"
#include <oasm_fragment.h>

static void _emit_function(vm_emitter_t *app, function_t *fn)
{
    vm_emit_block_t **blocks = calloc(fn->code_count, sizeof(*blocks));
    if (!blocks)
        error("out of memory linking ORBIT package");

    uint32_t at = 0, data_ref = 0;
    while (at < fn->code_count) {
        uint32_t opcode = fn->code[at];
        blocks[at] = push_vm_word(app, fn->block, opcode);
        if (!blocks[at++])
            error("out of memory linking ORBIT package");

        const char *operands = object_operands(opcode);
        for (; *operands; operands++) {
            uint32_t word = fn->code[at];
            switch (*operands) {
            case 'a':
                blocks[at] = push_vm_address(app, fn->block, NULL);
                break;
            case 'f':
                blocks[at] = push_vm_address(app, fn->block, fn->calls[word].target->block);
                break;
            case 'i':
                if (data_ref < fn->ref_count && fn->refs[data_ref].offset == at) {
                    data_symbol_t *data = fn->refs[data_ref++].target;
                    blocks[at] = data->is_literal ? push_vm_address(app, fn->block, data->block)
                                                  : push_vm_word(app, fn->block, data->offset);
                    break;
                }
                blocks[at] = push_vm_word(app, fn->block, word);
                break;
            case 'q':
                blocks[at] = push_vm_dword(app, fn->block, (uint64_t) fn->code[at + 1] << 32 | word);
                break;
            default:
                blocks[at] = push_vm_word(app, fn->block, word);
                break;
            }
            if (!blocks[at])
                error("out of memory linking ORBIT package");
            at += *operands == 'q' ? 2 : 1;
        }
    }

    for (at = 0; at < fn->code_count; at++)
        if (blocks[at] && blocks[at]->type == VM_EMIT_ADDRESS && !blocks[at]->data.address.address)
            blocks[at]->data.address.address = blocks[fn->code[at]];
    free(blocks);
}

typedef struct
{
    hash_map_t globals;
    data_symbol_t *first;
    data_symbol_t **tail;
} data_link_t;

static void _resolve_data(data_link_t *link, object_t *object, data_ref_t *refs, uint32_t count)
{
    for (uint32_t i = 0; i < count; i++) {
        data_ref_t *ref = &refs[i];
        hash_map_t *scope = ref->is_local ? &object->local_data : &link->globals;
        data_symbol_t *target = hashmap_get(scope, ref->name);
        if (!target)
            error("%s: undefined data symbol: %s", object->path, ref->name);
        if (!ref->width && ref->is_literal != target->is_literal)
            error("%s: incompatible data reference: %s", object->path, ref->name);
        ref->target = target;
        if (!target->reachable) {
            target->reachable = true;
            *link->tail = target;
            link->tail = &target->link_next;
        }
    }
}

vm_emit_block_t *link_emit_words(
    vm_emitter_t *app, vm_emit_block_t *function, const uint32_t *words, size_t count)
{
    vm_emit_block_t *first = NULL;
    for (size_t i = 0; i < count; i++) {
        vm_emit_block_t *block = push_vm_word(app, function, words[i]);
        if (!block)
            error("out of memory linking ORBIT package");
        if (!first)
            first = block;
    }
    return first;
}

vm_emit_block_t *link_emit_address(
    vm_emitter_t *app, vm_emit_block_t *function, vm_emit_block_t *target)
{
    vm_emit_block_t *operand = push_vm_address(app, function, target);
    if (!operand)
        error("out of memory linking ORBIT package");
    return operand;
}

static bool _has_initial_bytes(data_symbol_t *data)
{
    if (!data->init)
        return false;
    for (uint32_t i = 0; i < data->size; i++)
        if (data->init[i])
            return true;
    return false;
}

static vm_emit_block_t *_constant(vm_emitter_t *app, const void *bytes, size_t size)
{
    vm_emit_block_t *block = new_vm_constant(app, bytes, size);
    if (!block)
        error("out of memory linking ORBIT package");
    return block;
}

static void _layout_data(vm_emitter_t *app, data_symbol_t *data, uint64_t pool_size)
{
    static const char _padding[sizeof(uint32_t)] = {0};
    for (; data; data = data->link_next) {
        if (data->is_literal) {
            uint64_t payload_offset = pool_size + sizeof(uint32_t);
            uint32_t padding = (uint32_t) (-payload_offset & (data->align - 1));
            if (padding) {
                _constant(app, _padding, padding);
                pool_size += sizeof(uint32_t) + padding;
            }
        } else if (!_has_initial_bytes(data)) {
            continue;
        }
        data->block
            = new_vm_typed_constant(app, data->init, data->size, data->fields, data->field_count);
        if (!data->block)
            error("cannot emit initializer for ORBIT data: %s", data->name);
        pool_size += sizeof(uint32_t) + data->size;
    }
}

static vm_emit_block_t *_startup(
    vm_emitter_t *app, function_t *entry, data_symbol_t *symbols, uint32_t size, uint32_t align)
{
    enum { BASE = 0, TEMP = 1, VALUE = 2, SIZE = 3, DEST = 4, REGS = 5 };
    vm_emit_block_t *start = new_vm_function(app, ".start", 0, REGS, entry->returns);
    if (!start)
        error("out of memory linking ORBIT package");

#define EMIT(...) \
    link_emit_words( \
        app, \
        start, \
        (const uint32_t[]){__VA_ARGS__}, \
        sizeof((const uint32_t[]){__VA_ARGS__}) / sizeof(uint32_t))

    vm_emit_block_t *allocation_failed = NULL;
    if (size) {
        EMIT(VM_OPCODE_ALLOCI, size + align - 1, BASE, VM_OPCODE_JERI, BASE, 0);
        allocation_failed = link_emit_address(app, start, NULL);
        EMIT(
            VM_OPCODE_MOVIR,
            align - 1,
            TEMP,
            VM_OPCODE_ADD,
            BASE,
            TEMP,
            BASE,
            VM_OPCODE_MOVIR,
            ~(align - 1),
            TEMP,
            VM_OPCODE_AND,
            BASE,
            TEMP,
            BASE,
            VM_OPCODE_MOVRG,
            BASE,
            DATA_BASE_REGISTER);
    }

    for (data_symbol_t *data = symbols; data; data = data->link_next) {
        if (data->is_literal)
            continue;
        if (data->block) {
            EMIT(VM_OPCODE_MOVIR, data->offset, TEMP, VM_OPCODE_ADD, BASE, TEMP, DEST, VM_OPCODE_MOVIR);
            link_emit_address(app, start, data->block);
            EMIT(VALUE, VM_OPCODE_MOVIR, data->size, SIZE, VM_OPCODE_COPY, DEST, VALUE, SIZE);
        }
        for (uint32_t i = 0; i < data->ref_count; i++) {
            data_ref_t *ref = &data->refs[i];
            data_symbol_t *target = ref->target;
            EMIT(VM_OPCODE_MOVIR, data->offset + ref->offset, TEMP, VM_OPCODE_ADD, BASE, TEMP, DEST);
            if (target->is_literal) {
                EMIT(VM_OPCODE_MOVIR);
                link_emit_address(app, start, target->block);
                EMIT(VALUE, VM_OPCODE_MOVIR, ref->addend, TEMP, VM_OPCODE_ADD, VALUE, TEMP, VALUE);
            } else {
                EMIT(
                    VM_OPCODE_MOVIR,
                    target->offset + ref->addend,
                    VALUE,
                    VM_OPCODE_ADD,
                    BASE,
                    VALUE,
                    VALUE);
            }
            if (ref->width == 8)
                EMIT(VM_OPCODE_UTOUL, VALUE, VALUE);
            EMIT(
                VM_OPCODE_MOVIR,
                0,
                TEMP,
                ref->width == 8 ? VM_OPCODE_OWATL : VM_OPCODE_OWAT,
                DEST,
                TEMP,
                VALUE);
        }
    }

    if (entry->takes_main_args) {
        vm_emit_block_t *arguments = emit_main_arguments(app);
        EMIT(VM_OPCODE_CALL);
        link_emit_address(app, start, arguments);
        EMIT(BASE);
    }
    EMIT(VM_OPCODE_CALL);
    link_emit_address(app, start, entry->block);
    EMIT(BASE, VM_OPCODE_RET);
    if (allocation_failed)
        allocation_failed->data.address.address = EMIT(VM_OPCODE_EXIT);
#undef EMIT
    return start;
}

void link_objects(object_t *objects, vm_emitter_t *app, const package_metadata_t *metadata)
{
    hash_map_t globals = {};
    data_link_t data = {0};
    data.tail = &data.first;
    for (object_t *obj = objects; obj; obj = obj->next) {
        for (function_t *fn = obj->functions; fn; fn = fn->next) {
            hash_map_t *symbols = fn->is_local ? &obj->locals : &globals;
            function_t *previous = hashmap_get(symbols, fn->name);
            if (previous)
                error(
                    "%s: duplicate definition of %s (also in %s)",
                    obj->path,
                    fn->name,
                    previous->object->path);
            hashmap_put(symbols, fn->name, fn);
        }
    }

    for (object_t *obj = objects; obj; obj = obj->next) {
        for (data_symbol_t *symbol = obj->data; symbol; symbol = symbol->next) {
            hash_map_t *scope = symbol->is_local ? &obj->local_data : &data.globals;
            hash_map_t *functions = symbol->is_local ? &obj->locals : &globals;
            data_symbol_t *previous = hashmap_get(scope, symbol->name);
            function_t *function = hashmap_get(functions, symbol->name);
            if (previous || function)
                error(
                    "%s: duplicate definition of %s (also in %s)",
                    obj->path,
                    symbol->name,
                    previous ? previous->object->path : function->object->path);
            hashmap_put(scope, symbol->name, symbol);
        }
    }

    function_t *entry = hashmap_get(&globals, "main");
    if (!entry)
        error("ORBIT package requires a definition of main");
    if (entry->args && !entry->takes_main_args)
        error("%s: ORBIT main must take no arguments or (int argc, char **argv)", entry->object->path);

    function_t *tail = entry;
    entry->reachable = true;
    for (function_t *fn = entry; fn; fn = fn->link_next) {
        _resolve_data(&data, fn->object, fn->refs, fn->ref_count);
        for (uint32_t i = 0; i < fn->call_count; i++) {
            call_ref_t *call = &fn->calls[i];
            hash_map_t *scope = call->is_local ? &fn->object->locals : &globals;
            function_t *target = hashmap_get(scope, call->name);
            if (!target)
                error(
                    "%s: undefined function: %s (called by %s)",
                    fn->object->path,
                    call->name,
                    fn->name);
            if (call->args != target->args || call->returns != target->returns)
                error(
                    "%s: incompatible call to %s (defined in %s)",
                    fn->object->path,
                    call->name,
                    target->object->path);
            call->target = target;
            if (!target->reachable) {
                target->reachable = true;
                tail->link_next = target;
                tail = target;
            }
        }
    }

    uint64_t data_size = 0;
    uint32_t data_align = 1;
    for (data_symbol_t *symbol = data.first; symbol; symbol = symbol->link_next) {
        _resolve_data(&data, symbol->object, symbol->refs, symbol->ref_count);
        if (symbol->is_literal)
            continue;
        data_size = (data_size + symbol->align - 1) & ~((uint64_t) symbol->align - 1);
        if (data_size > UINT32_MAX)
            error("linked ORBIT data is too large");
        symbol->offset = (uint32_t) data_size;
        data_size += MAX(1u, symbol->size);
        data_align = MAX(data_align, symbol->align);
    }
    if (data_size + data_align - 1 > (uint64_t) UINT32_MAX - VM_HEAP_BASE + 1)
        error("linked ORBIT data exceeds the VM heap");

    if (!init_vm_emitter(
            app,
            oasm_host_allocator(),
            metadata->name,
            metadata->author,
            metadata->major,
            metadata->minor))
        error("out of memory initializing ORBIT bytecode emitter");
    _layout_data(
        app, data.first, 2 * sizeof(uint32_t) + strlen(metadata->name) + strlen(metadata->author));

    for (function_t *fn = entry; fn; fn = fn->link_next) {
        fn->block = new_vm_function(app, fn->name, fn->args, fn->regs, fn->returns);
        if (!fn->block)
            error("out of memory linking ORBIT package");
    }
    for (function_t *fn = entry; fn; fn = fn->link_next)
        _emit_function(app, fn);
    set_stack_size(app, metadata->stack_size);
    if (data_size)
        app->header->data.header.global_registers = DATA_BASE_REGISTER + 1;
    if (data_size || entry->takes_main_args)
        set_entry_point(app, _startup(app, entry, data.first, (uint32_t) data_size, data_align));
    else {
        set_entry_point(app, entry->block);
    }

    uint64_t constants_size = 0, functions_size = 0;
    for (vm_emit_block_t *block = app->header->next; block; block = block->next) {
        if (block->type == VM_EMIT_CONSTANT)
            constants_size += sizeof(uint32_t) + block->data.constant.size;
        else
            functions_size += sizeof(vm_func_header_t) + block->data.function.size;
    }
    constants_size = (constants_size + 3) & ~(uint64_t) 3;
    if (app->constant_variants_size != 0u)
        constants_size += app->constant_variants_size + sizeof(uint32_t);
    if (constants_size > VM_STACK_BASE - VM_CONST_BASE
        || sizeof(vm_header_t) + constants_size + functions_size > UINT32_MAX)
        error("linked ORBIT package is too large");

    free(globals.buckets);
    free(data.globals.buckets);
    for (object_t *obj = objects; obj; obj = obj->next) {
        free(obj->locals.buckets);
        free(obj->local_data.buckets);
    }
}
