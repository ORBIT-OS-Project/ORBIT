#include "libtest.h"

#include "utils.h"

TEST("Packages load from little-endian bytes with unaligned constant lengths")
{
    enum { MAIN = 12, TAKEN = 27 };
    const uint32_t words[] = {
        PROGRAM_HEADER_CONSTANTS(MAIN, 12),
        1u,
        0x00000341u,
        0x44434200u,
        FUNCTION_HEADER(0, 5, 21, 0),
        INSTRUCTION3(VM_OPCODE_MOVIRL, 0x12345678u, 0x3ff00000u, 0),
        INSTRUCTION4(VM_OPCODE_JEDRI, 0, 0x12345678u, 0x3ff00000u, BYTE_OFFSET(TAKEN)),
        INSTRUCTION0(VM_OPCODE_EXIT),
        INSTRUCTION2(VM_OPCODE_MOVIR, VM_CONST_BASE + 5u, 2),
        INSTRUCTION3(VM_OPCODE_ORAT, 2, 3, 4),
        INSTRUCTION2(VM_OPCODE_MOVIR, 1, 3),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    uint32_t package[sizeof(words) / sizeof(*words)];
    uint8_t *bytes = (uint8_t *) package;
    vm_task_t task;

    for (size_t i = 0; i < sizeof(words) / sizeof(*words); i++)
        for (size_t byte = 0; byte < sizeof(*words); byte++)
            bytes[i * sizeof(*words) + byte] = (uint8_t) (words[i] >> (8u * byte));

    _run(package, sizeof(package), &task);
    assert(task.locals[3] == 1u && task.locals[4] == 3u);
    assert(memcmp((const uint8_t *) task.program + sizeof(vm_header_t) + 9u, "BCD", 3) == 0);
    assert(bytes[sizeof(vm_header_t) + 5u] == 3u);
    _destroy(&task);
}

TEST("EQ and NE store the comparison result")
{
    enum { MAIN = 9 };
    const uint32_t program[] = {
        PROGRAM_HEADER(MAIN),
        FUNCTION_HEADER(0, 5, 18, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 10, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 10, 1),
        INSTRUCTION2(VM_OPCODE_MOVIR, 5, 2),
        INSTRUCTION3(VM_OPCODE_EQ, 0, 1, 3),
        INSTRUCTION3(VM_OPCODE_NE, 0, 2, 4),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[3] == 1u);
    assert(task.locals[4] == 1u);
    _destroy(&task);
}

TEST("GTI and GTU distinguish signed and unsigned words")
{
    enum { MAIN = 9 };
    const uint32_t program[] = {
        PROGRAM_HEADER(MAIN),
        FUNCTION_HEADER(0, 6, 23, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0xffffffff, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 1, 1),
        INSTRUCTION3(VM_OPCODE_GTI, 0, 1, 2),
        INSTRUCTION3(VM_OPCODE_GTU, 0, 1, 3),
        INSTRUCTION3(VM_OPCODE_LTI, 1, 0, 4),
        INSTRUCTION3(VM_OPCODE_GTEI, 0, 0, 5),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[2] == 0u);
    assert(task.locals[3] == 1u);
    assert(task.locals[4] == 0u);
    assert(task.locals[5] == 1u);
    _destroy(&task);
}

TEST("GTF and LTF compare floats")
{
    enum { MAIN = 9 };
    const uint32_t program[] = {
        PROGRAM_HEADER(MAIN),
        FUNCTION_HEADER(0, 6, 23, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0x40000000, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0x3f800000, 1),
        INSTRUCTION3(VM_OPCODE_GTF, 0, 1, 2),
        INSTRUCTION3(VM_OPCODE_LTF, 0, 1, 3),
        INSTRUCTION3(VM_OPCODE_EQ, 0, 1, 4),
        INSTRUCTION3(VM_OPCODE_NE, 0, 1, 5),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[2] == 1u);
    assert(task.locals[3] == 0u);
    assert(task.locals[4] == 0u);
    assert(task.locals[5] == 1u);
    _destroy(&task);
}

TEST("GTL and GTUL compare long values")
{
    enum { MAIN = 9 };
    const uint32_t program[] = {
        PROGRAM_HEADER(MAIN),
        FUNCTION_HEADER(0, 6, 17, 0),
        INSTRUCTION3(VM_OPCODE_MOVIRL, 0x00000000, 0xffffffff, 0),
        INSTRUCTION3(VM_OPCODE_MOVIRL, 0x00000001, 0x00000000, 2),
        INSTRUCTION3(VM_OPCODE_GTL, 0, 2, 4),
        INSTRUCTION3(VM_OPCODE_GTUL, 0, 2, 5),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[4] == 0u);
    assert(task.locals[5] == 1u);
    _destroy(&task);
}

TEST("GTD and LTD compare doubles")
{
    enum { MAIN = 9 };
    const uint32_t program[] = {
        PROGRAM_HEADER(MAIN),
        FUNCTION_HEADER(0, 5, 17, 0),
        INSTRUCTION3(VM_OPCODE_MOVIRL, 0x00000000, 0x40000000, 0),
        INSTRUCTION3(VM_OPCODE_MOVIRL, 0x00000000, 0x3ff00000, 2),
        INSTRUCTION3(VM_OPCODE_GTD, 0, 2, 4),
        INSTRUCTION3(VM_OPCODE_LTD, 2, 0, 4),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[4] == 1u);
    _destroy(&task);
}

TEST("JIT jumps to the literal address B if A is nonzero")
{
    enum { MAIN = 9, TARGET = 23 };
    const uint32_t program[] = {
        PROGRAM_HEADER(MAIN),
        FUNCTION_HEADER(0, 2, 10, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 1, 0),
        INSTRUCTION2(VM_OPCODE_JIT, 0, BYTE_OFFSET(TARGET)),
        INSTRUCTION2(VM_OPCODE_MOVIR, 42, 1),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[1] == 0u);
    _destroy(&task);
}

TEST("JIT falls through when A is zero")
{
    enum { MAIN = 9 };
    const uint32_t program[] = {
        PROGRAM_HEADER(MAIN),
        FUNCTION_HEADER(0, 2, 10, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0, 0),
        INSTRUCTION2(VM_OPCODE_JIT, 0, BYTE_OFFSET(23)),
        INSTRUCTION2(VM_OPCODE_MOVIR, 42, 1),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[1] == 42u);
    _destroy(&task);
}

/* Immediate opcode, register opcode, and whether to swap register operands. */
static const uint32_t _jump_pairs[][3] = {
    {VM_OPCODE_JGERI, VM_OPCODE_JLERR, 1},
    {VM_OPCODE_JERI, VM_OPCODE_JERR},
    {VM_OPCODE_JNERI, VM_OPCODE_JNERR},
    {VM_OPCODE_JGTRI, VM_OPCODE_JLTRR, 1},
    {VM_OPCODE_JLTRI, VM_OPCODE_JLTRR},
    {VM_OPCODE_JLERI, VM_OPCODE_JLERR},
    {VM_OPCODE_JGTURI, VM_OPCODE_JLTURR, 1},
    {VM_OPCODE_JLTURI, VM_OPCODE_JLTURR},
    {VM_OPCODE_JGEURI, VM_OPCODE_JLEURR, 1},
    {VM_OPCODE_JLEURI, VM_OPCODE_JLEURR},
};

TEST("RI and RR jumps cover all signed and unsigned comparisons")
{
    const uint32_t values[] = {0, 1, 2, 0xffffffffu, 0x80000000u, 0x7fffffffu};
    unsigned int i, j, k, mode;
    for (i = 0; i < sizeof(values) / sizeof(values[0]); i++) {
        for (j = 0; j < sizeof(values) / sizeof(values[0]); j++) {
            uint32_t program[] = {
                PROGRAM_HEADER(9),
                FUNCTION_HEADER(0, 3, 14, 0),
                INSTRUCTION2(VM_OPCODE_MOVIR, 0, 0),
                INSTRUCTION2(VM_OPCODE_MOVIR, 0, 1),
                INSTRUCTION3(VM_OPCODE_JGERI, 0, 0, BYTE_OFFSET(27)),
                INSTRUCTION2(VM_OPCODE_MOVIR, 42, 2),
                INSTRUCTION0(VM_OPCODE_EXIT),
            };
            vm_task_t task;
            int32_t a, b;
            program[15] = values[i];
            program[18] = values[j];
            memcpy(&a, &values[i], sizeof(a));
            memcpy(&b, &values[j], sizeof(b));
            {
                const int taken[] = {
                    a >= b,
                    a == b,
                    a != b,
                    a > b,
                    a<b, a <= b, values[i]> values[j],
                    values[i] < values[j],
                    values[i] >= values[j],
                    values[i] <= values[j],
                };
                for (k = 0; k < sizeof(_jump_pairs) / sizeof(_jump_pairs[0]); k++) {
                    for (mode = 0; mode < 2; mode++) {
                        program[20] = _jump_pairs[k][mode];
                        program[21] = mode && _jump_pairs[k][2] ? 1u : 0u;
                        program[22] = mode == 0 ? values[j] : (_jump_pairs[k][2] ? 0u : 1u);
                        _run(program, sizeof(program), &task);
                        assert(task.locals[0] == values[i]);
                        assert(task.locals[1] == values[j]);
                        assert(task.locals[2] == (taken[k] ? 0u : 42u));
                        _destroy(&task);
                    }
                }
            }
        }
    }
}
