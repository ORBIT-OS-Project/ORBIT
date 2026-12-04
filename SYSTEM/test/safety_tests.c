#include "libtest.h"

#include "utils.h"

TEST("Entry addresses that do not point to a function are rejected")
{
    const uint32_t entries[]
        = {0u, BYTE_OFFSET(9) + 1u, BYTE_OFFSET(14), BYTE_OFFSET(15), UINT32_MAX - 3u, UINT32_MAX};
    unsigned int i;
    for (i = 0; i < sizeof(entries) / sizeof(entries[0]); i++) {
        uint32_t program[] = {
            PROGRAM_HEADER(9),
            FUNCTION_HEADER(0, 1, 1, 0),
            INSTRUCTION0(VM_OPCODE_EXIT),
        };
        assert(_loads(program, sizeof(program)));
        program[1] = entries[i];
        assert(!_loads(program, sizeof(program)));
    }
}

TEST("Malformed function headers are rejected")
{
    const uint32_t fields[][2] = {
        {10, 2},
        {13, 2},
        {12, 0},
        {12, 2},
        {12, BYTE_OFFSET(2)},
        {12, UINT32_MAX - 3u},
    };
    unsigned int i;
    for (i = 0; i < sizeof(fields) / sizeof(fields[0]); i++) {
        uint32_t program[] = {
            PROGRAM_HEADER(9),
            FUNCTION_HEADER(0, 1, 1, 0),
            INSTRUCTION0(VM_OPCODE_EXIT),
        };
        program[fields[i][0]] = fields[i][1];
        assert(!_loads(program, sizeof(program)));
    }
}

TEST("Trailing words that do not form a function are rejected")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 1, 1, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
        0,
        0,
    };
    assert(!_loads(program, sizeof(program)));
}

TEST("Functions must end with EXIT, RET, JUMP or JUMPR")
{
    const uint32_t terminators[][2] = {
        {VM_OPCODE_EXIT, 0},
        {VM_OPCODE_RET, 0},
        {VM_OPCODE_JUMP, BYTE_OFFSET(14)},
        {VM_OPCODE_JUMPR, 0},
    };
    const uint32_t increment[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 1, 2, 0),
        INSTRUCTION1(VM_OPCODE_INC, 0),
    };
    const uint32_t branch[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 1, 3, 0),
        INSTRUCTION2(VM_OPCODE_JIT, 0, BYTE_OFFSET(14)),
    };
    unsigned int i;
    for (i = 0; i < sizeof(terminators) / sizeof(terminators[0]); i++) {
        uint32_t program[] = {
            PROGRAM_HEADER(9),
            FUNCTION_HEADER(0, 1, 2, 0),
            terminators[i][0],
            terminators[i][1],
        };
        if (terminators[i][0] == VM_OPCODE_EXIT || terminators[i][0] == VM_OPCODE_RET)
            program[12] = BYTE_OFFSET(1);
        assert(_loads(program, program[12] == BYTE_OFFSET(1) ? BYTE_OFFSET(15) : sizeof(program)));
    }
    assert(!_loads(increment, sizeof(increment)));
    assert(!_loads(branch, sizeof(branch)));
}

TEST("Instructions that do not fit inside their function are rejected")
{
    unsigned int words;
    for (words = 1; words < 3; words++) {
        uint32_t program[] = {
            PROGRAM_HEADER(9),
            FUNCTION_HEADER(0, 1, 4, 0),
            INSTRUCTION2(VM_OPCODE_MOVIR, 1, 0),
            INSTRUCTION0(VM_OPCODE_EXIT),
        };
        program[12] = BYTE_OFFSET(words);
        assert(!_loads(program, BYTE_OFFSET(14 + words)));
    }
}

TEST("Unknown opcodes are rejected")
{
    const uint32_t opcodes[] = {VM_OPCODE_COUNT, UINT32_MAX};
    unsigned int i;
    for (i = 0; i < 2; i++) {
        uint32_t program[] = {
            PROGRAM_HEADER(9),
            FUNCTION_HEADER(0, 0, 2, 0),
            0,
            INSTRUCTION0(VM_OPCODE_EXIT),
        };
        program[14] = opcodes[i];
        assert(!_loads(program, sizeof(program)));
    }
}

TEST("Register operands outside of the declared registers are rejected")
{
    const uint32_t local[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 2, 4, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 1, 2),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    const uint32_t local_long[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 2, 4, 0),
        INSTRUCTION2(VM_OPCODE_MOVRRL, 0, 1),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    const uint32_t global[] = {
        PROGRAM_HEADER_GREGS(9, 1),
        FUNCTION_HEADER(0, 0, 4, 0),
        INSTRUCTION2(VM_OPCODE_MOVIG, 1, 1),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    const uint32_t global_long[] = {
        PROGRAM_HEADER_GREGS(9, 1),
        FUNCTION_HEADER(0, 0, 5, 0),
        INSTRUCTION3(VM_OPCODE_MOVIGL, 1, 0, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    assert(!_loads(local, sizeof(local)));
    assert(!_loads(local_long, sizeof(local_long)));
    assert(!_loads(global, sizeof(global)));
    assert(!_loads(global_long, sizeof(global_long)));
}

TEST("Jump targets must start an instruction of the same function")
{
    const uint32_t targets[]
        = {BYTE_OFFSET(9), BYTE_OFFSET(14) + 1u, BYTE_OFFSET(15), BYTE_OFFSET(19), UINT32_MAX - 3u};
    unsigned int i;
    for (i = 0; i < sizeof(targets) / sizeof(targets[0]); i++) {
        uint32_t program[] = {
            PROGRAM_HEADER(9),
            FUNCTION_HEADER(0, 1, 5, 0),
            INSTRUCTION2(VM_OPCODE_JIT, 0, BYTE_OFFSET(17)),
            INSTRUCTION1(VM_OPCODE_JUMP, BYTE_OFFSET(14)),
        };
        assert(_loads(program, sizeof(program)));
        program[16] = targets[i];
        assert(!_loads(program, sizeof(program)));
    }
}

TEST("CALL targets must be functions whose window fits the caller registers")
{
    const uint32_t fields[][2] = {
        {15, BYTE_OFFSET(23)},
        {15, BYTE_OFFSET(14)},
        {16, 1},
        {16, 2},
    };
    unsigned int i;
    for (i = 0; i < sizeof(fields) / sizeof(fields[0]); i++) {
        uint32_t program[] = {
            PROGRAM_HEADER(9),
            FUNCTION_HEADER(0, 2, 4, 0),
            INSTRUCTION2(VM_OPCODE_CALL, BYTE_OFFSET(18), 0),
            INSTRUCTION0(VM_OPCODE_EXIT),
            FUNCTION_HEADER(2, 2, 1, 1),
            INSTRUCTION0(VM_OPCODE_RET),
        };
        assert(_loads(program, sizeof(program)));
        program[fields[i][0]] = fields[i][1];
        assert(!_loads(program, sizeof(program)));
    }
}

TEST("Constants pools that are not word aligned are rejected")
{
    const uint32_t program[] = {
        PROGRAM_HEADER_CONSTANTS(10, 2),
        0,
        FUNCTION_HEADER(0, 0, 1, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    assert(!_loads(program, sizeof(program)));
}

TEST("Malformed constants load but terminate when accessed beyond their pool")
{
    const uint32_t program[] = {
        PROGRAM_HEADER_CONSTANTS(10, BYTE_OFFSET(1)),
        UINT32_MAX,
        FUNCTION_HEADER(0, 4, 18, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, VM_CONST_BASE, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0, 1),
        INSTRUCTION3(VM_OPCODE_ORAT, 0, 1, 2),
        INSTRUCTION2(VM_OPCODE_MOVIR, 4, 1),
        INSTRUCTION3(VM_OPCODE_ORAT, 0, 1, 3),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);
    assert(task.locals[2] == UINT32_MAX);
    assert(task.current_instruction == BYTE_OFFSET(28));
    _destroy(&task);
}

TEST("Constant fields are loaded as native values and stay within their payloads")
{
    enum { FIRST_FIELD = 16, FIELD_COUNT = 20, MAIN = 21 };
    const uint32_t words[] = {
        PROGRAM_HEADER_CONSTANTS(MAIN, VM_CONSTANT_FIELDS_FLAG | 48u),
        1u,
        0x00001058u,
        0x22334400u,
        0x57415211u,
        0xabcdef21u,
        0x23456789u,
        0x00000001u,
        9u,
        4u,
        17u,
        8u,
        2u,
        FUNCTION_HEADER(0, 5, 15, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, VM_CONST_BASE + 9u, 0),
        INSTRUCTION3(VM_OPCODE_ORAT, 0, 1, 2),
        INSTRUCTION2(VM_OPCODE_MOVIR, 8u, 1),
        INSTRUCTION3(VM_OPCODE_ORATL, 0, 1, 3),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    uint32_t program[sizeof(words) / sizeof(*words)];
    uint8_t *bytes = (uint8_t *) program;
    for (size_t i = 0; i < sizeof(words) / sizeof(*words); i++)
        for (size_t byte = 0; byte < sizeof(*words); byte++)
            bytes[i * sizeof(*words) + byte] = (uint8_t) (words[i] >> (8u * byte));

    vm_task_t task;
    uint64_t wide;
    _run(program, sizeof(program), &task);
    memcpy(&wide, &task.locals[3], sizeof(wide));
    assert(task.locals[2] == 0x11223344u && wide == UINT64_C(0x0123456789abcdef));
    assert(memcmp((const uint8_t *) task.program + sizeof(vm_header_t) + 13u, "RAW!", 4) == 0);
    assert(((const vm_header_t *) task.program)->constants_size == 28u);
    _destroy(&task);

    bytes[BYTE_OFFSET(FIELD_COUNT)] = 0u;
    assert(!_loads(program, sizeof(program)));
    bytes[BYTE_OFFSET(FIELD_COUNT)] = 2u;
    bytes[BYTE_OFFSET(FIRST_FIELD)] = 5u;
    assert(!_loads(program, sizeof(program)));
    bytes[BYTE_OFFSET(FIRST_FIELD)] = 9u;
    bytes[BYTE_OFFSET(FIRST_FIELD + 1)] = 2u;
    assert(!_loads(program, sizeof(program)));
    bytes[BYTE_OFFSET(FIRST_FIELD + 1)] = 4u;
    bytes[BYTE_OFFSET(FIRST_FIELD + 2)] = 12u;
    assert(!_loads(program, sizeof(program)));
    bytes[BYTE_OFFSET(FIRST_FIELD + 2)] = 18u;
    assert(!_loads(program, sizeof(program)));
}

TEST("The loader selects a constant variant and validates its full payload range")
{
    enum { VARIANT = 11, MAIN = 15 };
    const uint32_t words[] = {
        PROGRAM_HEADER_CONSTANTS(MAIN, VM_CONSTANT_VARIANTS_FLAG | 24u),
        3u,
        0x0021454cu,
        4u,
        3u,
        0x003f4542u,
        12u,
        FUNCTION_HEADER(0, 0, 1, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    uint32_t program[sizeof(words) / sizeof(*words)];
    uint8_t *bytes = (uint8_t *) program;
    for (size_t i = 0; i < sizeof(words) / sizeof(*words); i++)
        for (size_t byte = 0; byte < sizeof(*words); byte++)
            bytes[i * sizeof(*words) + byte] = (uint8_t) (words[i] >> (8u * byte));

    vm_task_t task;
    _init_task(program, sizeof(program), &task);
    const vm_header_t *header = (const vm_header_t *) task.program;
    assert(header->constants_size == 8u);
    const char *payload = (const char *) task.program + sizeof(*header) + 4u;
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    assert(memcmp(payload, "BE?", 3u) == 0);
#else
    assert(memcmp(payload, "LE!", 3u) == 0);
#endif
    assert(memcmp(bytes + sizeof(*header) + 4u, "LE!", 3u) == 0);
    _destroy(&task);

    bytes[BYTE_OFFSET(VARIANT)] = 5u;
    assert(!_loads(program, sizeof(program)));
    bytes[BYTE_OFFSET(VARIANT)] = 4u;
    bytes[BYTE_OFFSET(VARIANT + 1)] = 2u;
    assert(!_loads(program, sizeof(program)));
    bytes[BYTE_OFFSET(VARIANT + 1)] = 3u;
    bytes[BYTE_OFFSET(VARIANT + 3)] = 8u;
    assert(!_loads(program, sizeof(program)));
    bytes[BYTE_OFFSET(VARIANT + 3)] = 12u;
    bytes[offsetof(vm_header_t, constants_size) + 3u] = 0xc0u;
    assert(!_loads(program, sizeof(program)));
}

TEST("JUMPR targets are checked at runtime")
{
    const uint32_t targets[] = {BYTE_OFFSET(15), BYTE_OFFSET(24), BYTE_OFFSET(14) + 2u};
    unsigned int i;
    for (i = 0; i < sizeof(targets) / sizeof(targets[0]); i++) {
        uint32_t program[] = {
            PROGRAM_HEADER(9),
            FUNCTION_HEADER(0, 1, 5, 0),
            INSTRUCTION2(VM_OPCODE_MOVIR, 0, 0),
            INSTRUCTION1(VM_OPCODE_JUMPR, 0),
            FUNCTION_HEADER(0, 0, 1, 0),
            INSTRUCTION0(VM_OPCODE_EXIT),
        };
        vm_task_t task;
        program[15] = targets[i];
        _run(program, sizeof(program), &task);
        assert(task.current_instruction == BYTE_OFFSET(17));
        _destroy(&task);
    }
}

TEST("Frames larger than the stack region stop before allocating")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, UINT32_MAX, 1, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);
    assert(task.current_function == VM_NO_FRAME);
    _destroy(&task);
}
