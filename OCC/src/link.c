#include "object.h"

static void _emit_function(vm_emitter_t *app, function_t *fn)
{
    vm_emit_block_t **blocks = calloc(fn->code_count, sizeof(*blocks));
    if (!blocks)
        error("out of memory linking ORBIT package");

    uint32_t at = 0;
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

void link_objects(object_t *objects, vm_emitter_t *app)
{
    hash_map_t globals = {};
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

    function_t *entry = hashmap_get(&globals, "main");
    if (!entry)
        error("ORBIT package requires a definition of main");
    if (entry->args)
        error("%s: ORBIT entry function must take no arguments", entry->object->path);

    function_t *tail = entry;
    entry->reachable = true;
    for (function_t *fn = entry; fn; fn = fn->link_next) {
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

    const char *name = "app";
    const char *author = "";
    uint64_t constants_size = 2 * sizeof(uint32_t) + strlen(name) + strlen(author);
    uint64_t functions_size = 0;
    for (function_t *fn = entry; fn; fn = fn->link_next) {
        constants_size += sizeof(uint32_t) + strlen(fn->name);
        functions_size += sizeof(vm_func_header_t) + (uint64_t) fn->code_count * sizeof(uint32_t);
    }
    constants_size = (constants_size + 3) & ~(uint64_t) 3;
    if (constants_size > VM_STACK_BASE - VM_CONST_BASE
        || sizeof(vm_header_t) + constants_size + functions_size > UINT32_MAX)
        error("linked ORBIT package is too large");

    if (!init_vm_emitter(app, name, author, 0, 0))
        error("out of memory initializing ORBIT bytecode emitter");
    for (function_t *fn = entry; fn; fn = fn->link_next) {
        fn->block = new_vm_function(app, fn->name, fn->args, fn->regs, fn->returns);
        if (!fn->block)
            error("out of memory linking ORBIT package");
    }
    set_entry_point(app, entry->block);
    for (function_t *fn = entry; fn; fn = fn->link_next)
        _emit_function(app, fn);

    free(globals.buckets);
    for (object_t *obj = objects; obj; obj = obj->next)
        free(obj->locals.buckets);
}
