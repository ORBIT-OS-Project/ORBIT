#ifndef OASM_FRAGMENT_H
#define OASM_FRAGMENT_H

#include <VM/emitter.h>

typedef struct
{
    enum {
        OASM_OK = 0,
        OASM_ERROR,
    } status;
    size_t line, column;
    const char *message;
} oasm_status_t;

typedef struct
{
    vm_emit_block_t *first;
    vm_emit_block_t *end;
} oasm_fragment_t;

mem_allocator_t oasm_host_allocator(void);
oasm_status_t oasm_assemble_fragment(
    const char *source, uint32_t regs, vm_emitter_t *app, oasm_fragment_t *fragment);

#endif
