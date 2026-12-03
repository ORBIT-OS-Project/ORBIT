#include "libtest.h"
#include <VM/emitter.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>

static void *_host_proc(void *data, mem_mode_t mode, void *old, size_t old_size, size_t size)
{
    (void) data;
    (void) old_size;
    if (mode == MEM_FREE) {
        free(old);
        return NULL;
    }
    return realloc(old, size);
}

static mem_allocator_t _host(void)
{
    mem_allocator_t allocator;
    allocator.proc = _host_proc;
    allocator.data = NULL;
    return allocator;
}

TEST("Empty program")
{
    vm_emitter_t program = {0};
    uint32_t fixture[] = {
        VM_MAGIC,
        0,  /* entry_point: none */
        0,  /* name */
        8,  /* author */
        1,  /* version_major */
        0,  /* version_minor */
        0,  /* global_registers */
        20, /* constants_size */
        0,
        4,          /* "name" constant size */
        0x656d616e, /* "name" */
        6,          /* "author" constant size */
        0x68747561, /* "author"[0:4] */
        0x0000726f, /* "or"*/
    };
    uint32_t result[256] = {0};
    size_t program_size = 0;

    assert(init_vm_emitter(&program, _host(), "name", "author", 1, 0));
    assert(emit_vm_bytecode(&program, result, sizeof(result), &program_size));
    assert(program_size == sizeof(fixture));
    assert(memcmp(result, fixture, sizeof(fixture)) == 0);
    assert(program.is_done);
    assert(program.offset == program_size);
    free_vm_emitter(&program);
}

TEST("Single function with words")
{
    vm_emitter_t program = {0};
    vm_emit_block_t *func;
    uint32_t fixture[] = {
        VM_MAGIC,
        64, /* entry_point: main */
        0,  /* name */
        8,  /* author */
        1,  /* version_major */
        0,  /* version_minor */
        0,  /* global_registers */
        28, /* constants_size */
        0,
        4,          /* "name" size */
        0x656d616e, /* "name" */
        6,          /* "author" size */
        0x68747561, /* "author"[0:4] */
        0x0004726f, /* "or" + "main" size */
        0x616d0000, /* "ma" */
        0x00006e69, /* "in" + pad */
        18,         /* function name: pool offset of "main" */
        0,          /* args */
        1,          /* regs */
        16,         /* code_size */
        0,          /* return_size */
        VM_OPCODE_MOVIR,
        42,
        0,
        VM_OPCODE_EXIT,
    };
    uint32_t result[256] = {0};
    size_t program_size = 0;

    assert(init_vm_emitter(&program, _host(), "name", "author", 1, 0));
    func = new_vm_function(&program, "main", 0, 1, 0);
    assert(func != NULL);
    set_entry_point(&program, func);
    assert(push_vm_word(&program, func, VM_OPCODE_MOVIR) != NULL);
    assert(push_vm_word(&program, func, 42) != NULL);
    assert(push_vm_word(&program, func, 0) != NULL);
    assert(push_vm_word(&program, func, VM_OPCODE_EXIT) != NULL);
    assert(emit_vm_bytecode(&program, result, sizeof(result), &program_size));
    assert(program_size == sizeof(fixture));
    assert(memcmp(result, fixture, sizeof(fixture)) == 0);
    free_vm_emitter(&program);
}

TEST("Single function with dword")
{
    vm_emitter_t program = {0};
    vm_emit_block_t *func;
    uint32_t fixture[] = {
        VM_MAGIC,
        64, /* entry_point: main */
        0,  /* name */
        8,  /* author */
        1,  /* version_major */
        0,  /* version_minor */
        0,  /* global_registers */
        28, /* constants_size */
        0,
        4,          /* "name" size */
        0x656d616e, /* "name" */
        6,          /* "author" size */
        0x68747561, /* "author"[0:4] */
        0x0004726f, /* "or" + "main" size */
        0x616d0000, /* "ma" */
        0x00006e69, /* "in" + pad */
        18,         /* function name */
        0,          /* args */
        2,          /* regs */
        20,         /* code_size */
        0,          /* return_size */
        VM_OPCODE_MOVIRL,
        0xdeadbeef, /* dword low */
        0xcafebabe, /* dword high */
        0,
        VM_OPCODE_EXIT, /* EXIT instruction */
    };
    uint32_t result[256] = {0};
    size_t program_size = 0;

    assert(init_vm_emitter(&program, _host(), "name", "author", 1, 0));
    func = new_vm_function(&program, "main", 0, 2, 0);
    assert(func != NULL);
    set_entry_point(&program, func);
    assert(push_vm_word(&program, func, VM_OPCODE_MOVIRL) != NULL);
    assert(push_vm_dword(&program, func, ((uint64_t) 0xcafebabeu << 32) | 0xdeadbeefu) != NULL);
    assert(push_vm_word(&program, func, 0) != NULL);
    assert(push_vm_word(&program, func, VM_OPCODE_EXIT) != NULL);
    assert(emit_vm_bytecode(&program, result, sizeof(result), &program_size));
    assert(program_size == sizeof(fixture));
    assert(memcmp(result, fixture, sizeof(fixture)) == 0);
    free_vm_emitter(&program);
}

TEST("Call relocates to callee")
{
    vm_emitter_t program = {0};
    vm_emit_block_t *main_func;
    vm_emit_block_t *callee;
    vm_emit_block_t *slot;
    uint32_t fixture[] = {
        VM_MAGIC,
        72, /* entry_point: main */
        0,  /* name */
        8,  /* author */
        1,  /* version_major */
        0,  /* version_minor */
        0,  /* global_registers */
        36, /* constants_size */
        0,
        4,          /* "name" size */
        0x656d616e, /* "name" */
        6,          /* "author" size */
        0x68747561, /* "author"[0:4] */
        0x0004726f, /* "or" + "main" size */
        0x616d0000, /* "ma" */
        0x00046e69, /* "in" + "calc" size */
        0x61630000, /* "ca" */
        0x0000636c, /* "lc" + pad */
        18,         /* main name */
        0,          /* args */
        1,          /* regs */
        28,         /* code_size */
        0,          /* return_size */
        VM_OPCODE_MOVIR,
        10,
        0,
        VM_OPCODE_CALL, /* CALL instruction */
        120,            /* callee offset */
        0,
        VM_OPCODE_EXIT, /* EXIT instruction */
        26,             /* calc name */
        0,              /* args */
        1,              /* regs */
        16,             /* code_size */
        1,              /* return_size */
        VM_OPCODE_MOVIR,
        42,
        0,
        VM_OPCODE_RET, /* RET instruction */
    };
    uint32_t result[256] = {0};
    size_t program_size = 0;

    assert(init_vm_emitter(&program, _host(), "name", "author", 1, 0));
    main_func = new_vm_function(&program, "main", 0, 1, 0);
    callee = new_vm_function(&program, "calc", 0, 1, 1);
    assert(main_func != NULL && callee != NULL);
    set_entry_point(&program, main_func);
    assert(push_vm_word(&program, main_func, VM_OPCODE_MOVIR) != NULL);
    assert(push_vm_word(&program, main_func, 10) != NULL);
    assert(push_vm_word(&program, main_func, 0) != NULL);
    assert(push_vm_word(&program, main_func, VM_OPCODE_CALL) != NULL);
    slot = push_vm_address(&program, main_func, callee);
    assert(slot != NULL);
    assert(push_vm_word(&program, main_func, 0) != NULL);
    assert(push_vm_word(&program, main_func, VM_OPCODE_EXIT) != NULL);
    assert(push_vm_word(&program, callee, VM_OPCODE_MOVIR) != NULL);
    assert(push_vm_word(&program, callee, 42) != NULL);
    assert(push_vm_word(&program, callee, 0) != NULL);
    assert(push_vm_word(&program, callee, VM_OPCODE_RET) != NULL);
    assert(emit_vm_bytecode(&program, result, sizeof(result), &program_size));
    assert(program_size == sizeof(fixture));
    assert(memcmp(result, fixture, sizeof(fixture)) == 0);
    free_vm_emitter(&program);
}

TEST("Jump relocates to instruction")
{
    vm_emitter_t program = {0};
    vm_emit_block_t *func;
    vm_emit_block_t *slot;
    vm_emit_block_t *target;
    uint32_t fixture[] = {
        VM_MAGIC,
        64, /* entry_point: main */
        0,  /* name */
        8,  /* author */
        1,  /* version_major */
        0,  /* version_minor */
        0,  /* global_registers */
        28, /* constants_size */
        0,
        4,               /* "name" size */
        0x656d616e,      /* "name" */
        6,               /* "author" size */
        0x68747561,      /* "author"[0:4] */
        0x0004726f,      /* "or" + "main" size */
        0x616d0000,      /* "ma" */
        0x00006e69,      /* "in" + pad */
        18,              /* function name */
        0,               /* args */
        1,               /* regs */
        24,              /* code_size */
        0,               /* return_size */
        VM_OPCODE_JUMP,  /* JUMP instruction */
        104,             /* target: EXIT offset */
        VM_OPCODE_MOVIR, /* MOVIR instruction */
        1,               /* Immediate value 1 */
        0,               /* Register 0 */
        VM_OPCODE_EXIT,  /* EXIT instruction */
    };
    uint32_t result[256] = {0};
    size_t program_size = 0;

    assert(init_vm_emitter(&program, _host(), "name", "author", 1, 0));
    func = new_vm_function(&program, "main", 0, 1, 0);
    assert(func != NULL);
    set_entry_point(&program, func);
    assert(push_vm_word(&program, func, VM_OPCODE_JUMP) != NULL);
    slot = push_vm_address(&program, func, NULL);
    assert(slot != NULL);
    assert(push_vm_word(&program, func, VM_OPCODE_MOVIR) != NULL);
    assert(push_vm_word(&program, func, 1) != NULL);
    assert(push_vm_word(&program, func, 0) != NULL);
    target = push_vm_word(&program, func, VM_OPCODE_EXIT);
    assert(target != NULL);
    slot->data.address.address = target;
    assert(emit_vm_bytecode(&program, result, sizeof(result), &program_size));
    assert(program_size == sizeof(fixture));
    assert(memcmp(result, fixture, sizeof(fixture)) == 0);
    free_vm_emitter(&program);
}

TEST("Constant address relocates to memory")
{
    vm_emitter_t program = {0};
    vm_emit_block_t *func;
    vm_emit_block_t *constant;
    uint32_t fixture[] = {
        VM_MAGIC,
        72, /* entry_point: main */
        0,  /* name */
        8,  /* author */
        1,  /* version_major */
        0,  /* version_minor */
        0,  /* global_registers */
        36, /* constants_size */
        0,
        4,          /* "name" size */
        0x656d616e, /* "name" */
        6,          /* "author" size */
        0x68747561, /* "author"[0:4] */
        0x0004726f, /* "or" + "data" size */
        0x61640000, /* "da" */
        0x00046174, /* "ta" + "main" size */
        0x616d0000, /* "ma" */
        0x00006e69, /* "in" + pad */
        26,         /* function name */
        0,          /* args */
        4,          /* regs */
        16,         /* code_size */
        0,          /* return_size */
        VM_OPCODE_MOVIR,
        VM_CONST_BASE + 22,
        0,
        VM_OPCODE_EXIT, /* EXIT instruction */
    };
    uint32_t result[256] = {0};
    size_t program_size = 0;

    assert(init_vm_emitter(&program, _host(), "name", "author", 1, 0));
    constant = new_vm_constant(&program, "data", 4);
    assert(constant != NULL);
    func = new_vm_function(&program, "main", 0, 4, 0);
    assert(func != NULL);
    set_entry_point(&program, func);
    assert(push_vm_word(&program, func, VM_OPCODE_MOVIR) != NULL);
    assert(push_vm_address(&program, func, constant) != NULL);
    assert(push_vm_word(&program, func, 0) != NULL);
    assert(push_vm_word(&program, func, VM_OPCODE_EXIT) != NULL);
    assert(emit_vm_bytecode(&program, result, sizeof(result), &program_size));
    assert(program_size == sizeof(fixture));
    assert(memcmp(result, fixture, sizeof(fixture)) == 0);
    free_vm_emitter(&program);
}
