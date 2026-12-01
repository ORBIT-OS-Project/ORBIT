#include "libtest.h"

#include "utils.h"

TEST("Entry addresses that do not point to a function are rejected")
{
    const uint32_t entries[]
        = {0u, BYTE_OFFSET(8) + 1u, BYTE_OFFSET(13), BYTE_OFFSET(14), UINT32_MAX - 3u, UINT32_MAX};
    unsigned int i;
    for (i = 0; i < sizeof(entries) / sizeof(entries[0]); i++) {
        uint32_t program[] = {
            PROGRAM_HEADER(8),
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
        {9, 2},
        {12, 2},
        {11, 0},
        {11, 2},
        {11, BYTE_OFFSET(2)},
        {11, UINT32_MAX - 3u},
    };
    unsigned int i;
    for (i = 0; i < sizeof(fields) / sizeof(fields[0]); i++) {
        uint32_t program[] = {
            PROGRAM_HEADER(8),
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
        PROGRAM_HEADER(8),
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
        {VM_OPCODE_JUMP, BYTE_OFFSET(13)},
        {VM_OPCODE_JUMPR, 0},
    };
    const uint32_t increment[] = {
        PROGRAM_HEADER(8),
        FUNCTION_HEADER(0, 1, 2, 0),
        INSTRUCTION1(VM_OPCODE_INC, 0),
    };
    const uint32_t branch[] = {
        PROGRAM_HEADER(8),
        FUNCTION_HEADER(0, 1, 3, 0),
        INSTRUCTION2(VM_OPCODE_JIT, 0, BYTE_OFFSET(13)),
    };
    unsigned int i;
    for (i = 0; i < sizeof(terminators) / sizeof(terminators[0]); i++) {
        uint32_t program[] = {
            PROGRAM_HEADER(8),
            FUNCTION_HEADER(0, 1, 2, 0),
            terminators[i][0],
            terminators[i][1],
        };
        if (terminators[i][0] == VM_OPCODE_EXIT || terminators[i][0] == VM_OPCODE_RET)
            program[11] = BYTE_OFFSET(1);
        assert(_loads(program, program[11] == BYTE_OFFSET(1) ? BYTE_OFFSET(14) : sizeof(program)));
    }
    assert(!_loads(increment, sizeof(increment)));
    assert(!_loads(branch, sizeof(branch)));
}

TEST("Instructions that do not fit inside their function are rejected")
{
    unsigned int words;
    for (words = 1; words < 3; words++) {
        uint32_t program[] = {
            PROGRAM_HEADER(8),
            FUNCTION_HEADER(0, 1, 4, 0),
            INSTRUCTION2(VM_OPCODE_MOVIR, 1, 0),
            INSTRUCTION0(VM_OPCODE_EXIT),
        };
        program[11] = BYTE_OFFSET(words);
        assert(!_loads(program, BYTE_OFFSET(13 + words)));
    }
}

TEST("Unknown opcodes are rejected")
{
    const uint32_t opcodes[] = {VM_OPCODE_COUNT, UINT32_MAX};
    unsigned int i;
    for (i = 0; i < 2; i++) {
        uint32_t program[] = {
            PROGRAM_HEADER(8),
            FUNCTION_HEADER(0, 0, 2, 0),
            0,
            INSTRUCTION0(VM_OPCODE_EXIT),
        };
        program[13] = opcodes[i];
        assert(!_loads(program, sizeof(program)));
    }
}

TEST("Register operands outside of the declared registers are rejected")
{
    const uint32_t local[] = {
        PROGRAM_HEADER(8),
        FUNCTION_HEADER(0, 2, 4, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 1, 2),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    const uint32_t local_long[] = {
        PROGRAM_HEADER(8),
        FUNCTION_HEADER(0, 2, 4, 0),
        INSTRUCTION2(VM_OPCODE_MOVRRL, 0, 1),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    const uint32_t global[] = {
        PROGRAM_HEADER_GREGS(8, 1),
        FUNCTION_HEADER(0, 0, 4, 0),
        INSTRUCTION2(VM_OPCODE_MOVIG, 1, 1),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    const uint32_t global_long[] = {
        PROGRAM_HEADER_GREGS(8, 1),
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
        = {BYTE_OFFSET(8), BYTE_OFFSET(13) + 1u, BYTE_OFFSET(14), BYTE_OFFSET(18), UINT32_MAX - 3u};
    unsigned int i;
    for (i = 0; i < sizeof(targets) / sizeof(targets[0]); i++) {
        uint32_t program[] = {
            PROGRAM_HEADER(8),
            FUNCTION_HEADER(0, 1, 5, 0),
            INSTRUCTION2(VM_OPCODE_JIT, 0, BYTE_OFFSET(16)),
            INSTRUCTION1(VM_OPCODE_JUMP, BYTE_OFFSET(13)),
        };
        assert(_loads(program, sizeof(program)));
        program[15] = targets[i];
        assert(!_loads(program, sizeof(program)));
    }
}

TEST("CALL targets must be functions whose window fits the caller registers")
{
    const uint32_t fields[][2] = {
        {14, BYTE_OFFSET(22)},
        {14, BYTE_OFFSET(13)},
        {15, 1},
        {15, 2},
    };
    unsigned int i;
    for (i = 0; i < sizeof(fields) / sizeof(fields[0]); i++) {
        uint32_t program[] = {
            PROGRAM_HEADER(8),
            FUNCTION_HEADER(0, 2, 4, 0),
            INSTRUCTION2(VM_OPCODE_CALL, BYTE_OFFSET(17), 0),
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
        PROGRAM_HEADER_CONSTANTS(9, 2),
        0,
        FUNCTION_HEADER(0, 0, 1, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    assert(!_loads(program, sizeof(program)));
}

TEST("Malformed constants load but terminate when accessed beyond their pool")
{
    const uint32_t program[] = {
        PROGRAM_HEADER_CONSTANTS(9, BYTE_OFFSET(1)),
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
    assert(task.current_instruction == BYTE_OFFSET(27));
    _destroy(&task);
}

TEST("JUMPR targets are checked at runtime")
{
    const uint32_t targets[] = {BYTE_OFFSET(14), BYTE_OFFSET(23), BYTE_OFFSET(13) + 2u};
    unsigned int i;
    for (i = 0; i < sizeof(targets) / sizeof(targets[0]); i++) {
        uint32_t program[] = {
            PROGRAM_HEADER(8),
            FUNCTION_HEADER(0, 1, 5, 0),
            INSTRUCTION2(VM_OPCODE_MOVIR, 0, 0),
            INSTRUCTION1(VM_OPCODE_JUMPR, 0),
            FUNCTION_HEADER(0, 0, 1, 0),
            INSTRUCTION0(VM_OPCODE_EXIT),
        };
        vm_task_t task;
        program[14] = targets[i];
        _run(program, sizeof(program), &task);
        assert(task.current_instruction == BYTE_OFFSET(16));
        _destroy(&task);
    }
}

TEST("Frames larger than the stack region stop before allocating")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(8),
        FUNCTION_HEADER(0, UINT32_MAX, 1, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);
    assert(task.stack == NULL);
    assert(task.current_function == VM_NO_FRAME);
    _destroy(&task);
}
