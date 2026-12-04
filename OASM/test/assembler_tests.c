#include "libtest.h"
#include <assert.h>
#include <oasm.h>
#include <string.h>

static uint32_t word_at(const unsigned char *bytes, size_t offset)
{
    uint32_t word;
    memcpy(&word, bytes + offset, sizeof(word));
    return word;
}

TEST("Assemble calls to later functions")
{
    oasm_context_t context = oasm_context_init_from_string(
        ".entry main\n"
        ".func main, args=0, regs=1, returns=0\n"
        "call later, r0\nexit\n.end\n"
        ".func later, args=0, regs=0, returns=0\nret\n.end\n");
    vm_emitter_t app;
    unsigned char bytes[256];
    size_t size;
    vm_header_t header;
    vm_func_header_t function;
    size_t later;

    assert(oasm_parse(&context).status == OASM_OK);
    assert(assembler_build(&context, &app).status == OASM_OK);
    assert(emit_vm_bytecode(&app, bytes, sizeof(bytes), &size));
    memcpy(&header, bytes, sizeof(header));
    assert(header.version_major == 0 && header.version_minor == 0);
    memcpy(&function, bytes + header.entry_point, sizeof(function));
    later = header.entry_point + sizeof(function) + function.code_size;
    assert(word_at(bytes, header.entry_point + sizeof(function)) == VM_OPCODE_CALL);
    assert(word_at(bytes, header.entry_point + sizeof(function) + 4) == later);
    assert(word_at(bytes, header.entry_point + sizeof(function) + 8) == 0);
    assert(word_at(bytes, later + sizeof(function)) == VM_OPCODE_RET);
    free_vm_emitter(&app);
    oasm_context_deinit(&context);
}

TEST("Resolve local labels and named immediates")
{
    oasm_context_t context = oasm_context_init_from_string(
        ".entry main\n.equ LIMIT, 10\n"
        ".func main, args=0, regs=1, returns=0\n"
        ".loop:\ninc r0\njlt.i32 r0, LIMIT, .loop\nexit\n.end\n");
    vm_emitter_t app;
    unsigned char bytes[256];
    size_t size, code;
    vm_header_t header;

    assert(oasm_parse(&context).status == OASM_OK);
    assert(assembler_build(&context, &app).status == OASM_OK);
    assert(emit_vm_bytecode(&app, bytes, sizeof(bytes), &size));
    memcpy(&header, bytes, sizeof(header));
    code = header.entry_point + sizeof(vm_func_header_t);
    assert(word_at(bytes, code) == VM_OPCODE_INC);
    assert(word_at(bytes, code + 8) == VM_OPCODE_JLTRI);
    assert(word_at(bytes, code + 16) == 10);
    assert(word_at(bytes, code + 20) == code);
    free_vm_emitter(&app);
    oasm_context_deinit(&context);
}

TEST("Preserve large hexadecimal constants")
{
    static const unsigned char expected[] = {
        0x12,
        0x34,
        0x56,
        0x78,
        0x9a,
        0xbc,
        0xde,
        0xf0,
        0x01,
        0x23,
        0x45,
        0x67,
        0x89,
        0xab,
        0xcd,
        0xef,
    };
    oasm_context_t context = oasm_context_init_from_string(
        ".entry main\n.const signature 0x123456789ABCDEF00123456789ABCDEF\n"
        ".func main, args=0, regs=2, returns=0\n"
        "mov signature, r0\nexit\n.end\n");
    vm_emitter_t app;
    unsigned char bytes[256];
    size_t size, constant;
    vm_header_t header;

    assert(oasm_parse(&context).status == OASM_OK);
    assert(assembler_build(&context, &app).status == OASM_OK);
    assert(emit_vm_bytecode(&app, bytes, sizeof(bytes), &size));
    memcpy(&header, bytes, sizeof(header));
    constant = sizeof(header) + word_at(bytes, sizeof(header)) + 4;
    constant += word_at(bytes, constant) + 4;
    assert(word_at(bytes, constant) == sizeof(expected));
    assert(memcmp(bytes + constant + 4, expected, sizeof(expected)) == 0);
    free_vm_emitter(&app);
    oasm_context_deinit(&context);
}

TEST("Assemble endian variants at one constant address")
{
    oasm_context_t context = oasm_context_init_from_string(
        ".entry main\n.const value \"LE!\", \"BE?\"\n"
        ".func main, args=0, regs=2, returns=0\n"
        "mov value, r0\nmov sizeof value, r1\nexit\n.end\n");
    vm_emitter_t app;
    unsigned char bytes[256];
    size_t written;

    assert(oasm_parse(&context).status == OASM_OK);
    assert(assembler_build(&context, &app).status == OASM_OK);
    assert(emit_vm_bytecode(&app, bytes, sizeof(bytes), &written));

    uint32_t pool_size = word_at(bytes, offsetof(vm_header_t, constants_size));
    assert((pool_size & VM_CONSTANT_FLAGS) == VM_CONSTANT_VARIANTS_FLAG);
    size_t entry = sizeof(vm_header_t) + (pool_size & ~VM_CONSTANT_FLAGS);
    size_t variants = entry - 4u - word_at(bytes, entry - 4u);
    uint32_t payload = word_at(bytes, variants);
    assert(word_at(bytes, variants + 4u) == 3u);
    assert(memcmp(bytes + sizeof(vm_header_t) + payload, "LE!", 3u) == 0);
    assert(memcmp(bytes + variants + 8u, "BE?", 3u) == 0);
    assert(word_at(bytes, entry + sizeof(vm_func_header_t) + 4u) == VM_CONST_BASE + payload);
    assert(word_at(bytes, entry + sizeof(vm_func_header_t) + 16u) == 3u);

    free_vm_emitter(&app);
    oasm_context_deinit(&context);
}

TEST("Reject endian variants of different sizes")
{
    oasm_context_t context = oasm_context_init_from_string(
        ".entry main\n.const value 0x01, 0x0001\n"
        ".func main, args=0, regs=0, returns=0\nexit\n.end\n");
    vm_emitter_t app;

    assert(oasm_parse(&context).status == OASM_OK);
    assert(assembler_build(&context, &app).status != OASM_OK);
    oasm_context_deinit(&context);
}

TEST("Assemble SPAWN instruction")
{
    oasm_context_t context = oasm_context_init_from_string(
        ".entry main\n.func main, args=0, regs=8, returns=0\n"
        "spawn r0, r4, r5\nexit\n.end\n");
    const uint32_t expected[] = {
        VM_OPCODE_SPAWN,
        0,
        4,
        5,
        VM_OPCODE_EXIT,
    };
    vm_emitter_t app;
    unsigned char bytes[256];
    size_t size, code;
    vm_header_t header;

    assert(oasm_parse(&context).status == OASM_OK);
    assert(assembler_build(&context, &app).status == OASM_OK);
    assert(emit_vm_bytecode(&app, bytes, sizeof(bytes), &size));
    memcpy(&header, bytes, sizeof(header));
    code = header.entry_point + sizeof(vm_func_header_t);
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++)
        assert(word_at(bytes, code + i * sizeof(uint32_t)) == expected[i]);
    free_vm_emitter(&app);
    oasm_context_deinit(&context);
}

TEST("Assemble resource instructions with five operands")
{
    oasm_context_t context = oasm_context_init_from_string(
        ".entry main\n.func main, args=0, regs=8, returns=0\n"
        "control r0, r1, r2, r5, r6\n"
        "wait r0, r2, r3, r4, r6\nexit\n.end\n");
    const uint32_t expected[] = {
        VM_OPCODE_CONTROL,
        0,
        1,
        2,
        5,
        6,
        VM_OPCODE_WAIT,
        0,
        2,
        3,
        4,
        6,
        VM_OPCODE_EXIT,
    };
    vm_emitter_t app;
    unsigned char bytes[256];
    size_t size, code;
    vm_header_t header;

    assert(oasm_parse(&context).status == OASM_OK);
    assert(assembler_build(&context, &app).status == OASM_OK);
    assert(emit_vm_bytecode(&app, bytes, sizeof(bytes), &size));
    memcpy(&header, bytes, sizeof(header));
    code = header.entry_point + sizeof(vm_func_header_t);
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++)
        assert(word_at(bytes, code + i * sizeof(uint32_t)) == expected[i]);
    free_vm_emitter(&app);
    oasm_context_deinit(&context);
}

TEST("Assemble constant addresses, constant sizes and local addresses")
{
    oasm_context_t context = oasm_context_init_from_string(
        ".entry main\n.const greeting \"hi!\"\n"
        ".func main, args=0, regs=3, returns=0\n"
        "mov greeting, r0\nmov sizeof greeting, r1\naddr r1, r2\nexit\n.end\n");
    vm_emitter_t app;
    unsigned char bytes[256];
    size_t size, code, constant;
    vm_header_t header;

    assert(oasm_parse(&context).status == OASM_OK);
    assert(assembler_build(&context, &app).status == OASM_OK);
    assert(emit_vm_bytecode(&app, bytes, sizeof(bytes), &size));
    memcpy(&header, bytes, sizeof(header));
    constant = sizeof(header) + word_at(bytes, sizeof(header)) + 4;
    constant += word_at(bytes, constant) + 4;
    const uint32_t expected[] = {
        VM_OPCODE_MOVIR,
        VM_CONST_BASE + (uint32_t) (constant - sizeof(header)) + 4u,
        0,
        VM_OPCODE_MOVIR,
        3,
        1,
        VM_OPCODE_ADDR,
        1,
        2,
        VM_OPCODE_EXIT,
    };
    code = header.entry_point + sizeof(vm_func_header_t);
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); i++)
        assert(word_at(bytes, code + i * sizeof(uint32_t)) == expected[i]);
    free_vm_emitter(&app);
    oasm_context_deinit(&context);
}

TEST("Reject sizeof without a constant")
{
    oasm_context_t context = oasm_context_init_from_string(
        ".entry main\n.func main, args=0, regs=1, returns=0\n"
        "mov sizeof missing, r0\n.end\n");
    vm_emitter_t app;
    oasm_status_t status;

    assert(oasm_parse(&context).status == OASM_OK);
    status = assembler_build(&context, &app);
    assert(status.status == OASM_ERROR);
    assert(!strcmp(status.message, "undefined constant"));
    oasm_context_deinit(&context);
}

TEST("Reject undefined symbols and invalid registers")
{
    oasm_context_t missing = oasm_context_init_from_string(
        ".entry main\n.func main, args=0, regs=1, returns=0\n"
        "call missing, r0\n.end\n");
    oasm_context_t register_error = oasm_context_init_from_string(
        ".entry main\n.func main, args=0, regs=1, returns=0\n"
        "inc r1\n.end\n");
    vm_emitter_t app;
    oasm_status_t status;

    assert(oasm_parse(&missing).status == OASM_OK);
    status = assembler_build(&missing, &app);
    assert(status.status == OASM_ERROR);
    assert(!strcmp(status.message, "undefined function"));
    assert(oasm_parse(&register_error).status == OASM_OK);
    status = assembler_build(&register_error, &app);
    assert(status.status == OASM_ERROR);
    assert(!strcmp(status.message, "register index is out of range"));
    oasm_context_deinit(&missing);
    oasm_context_deinit(&register_error);
}

TEST("Assemble mixed-width numeric conversions")
{
    oasm_context_t context = oasm_context_init_from_string(
        ".entry main\n.func main, args=0, regs=3, returns=0\n"
        "itod r2, r0\ndtoul r0, r1\nultof r1, r2\nftoi r2, r2\nexit\n.end\n");
    const uint32_t expected[] = {
        VM_OPCODE_ITOD,
        2,
        0,
        VM_OPCODE_DTOUL,
        0,
        1,
        VM_OPCODE_ULTOF,
        1,
        2,
        VM_OPCODE_FTOI,
        2,
        2,
        VM_OPCODE_EXIT,
    };
    vm_emitter_t app;
    unsigned char bytes[256];
    size_t size;
    vm_header_t header;

    assert(oasm_parse(&context).status == OASM_OK);
    assert(assembler_build(&context, &app).status == OASM_OK);
    assert(emit_vm_bytecode(&app, bytes, sizeof(bytes), &size));
    memcpy(&header, bytes, sizeof(header));
    assert(
        memcmp(bytes + header.entry_point + sizeof(vm_func_header_t), expected, sizeof(expected))
        == 0);
    free_vm_emitter(&app);
    oasm_context_deinit(&context);
}

TEST("Reject conversion operands that overrun the local register file")
{
    const char *programs[] = {
        ".entry main\n.func main, args=0, regs=2, returns=0\ndtoi r1, r0\n.end\n",
        ".entry main\n.func main, args=0, regs=2, returns=0\nftol r0, r1\n.end\n",
    };
    for (size_t i = 0; i < sizeof(programs) / sizeof(programs[0]); i++) {
        oasm_context_t context = oasm_context_init_from_string(programs[i]);
        vm_emitter_t app;
        assert(oasm_parse(&context).status == OASM_OK);
        assert(assembler_build(&context, &app).status == OASM_ERROR);
        oasm_context_deinit(&context);
    }
}
