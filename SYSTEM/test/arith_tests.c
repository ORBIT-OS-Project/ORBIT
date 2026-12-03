#include "libtest.h"

#include "utils.h"

TEST("INC and DEC adjust a word register")
{
    enum { MAIN = 9 };
    const uint32_t program[] = {
        PROGRAM_HEADER(MAIN),
        FUNCTION_HEADER(0, 1, 8, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 10, 0),
        INSTRUCTION1(VM_OPCODE_INC, 0),
        INSTRUCTION1(VM_OPCODE_DEC, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[0] == 10u);
    _destroy(&task);
}

TEST("INCL and DECL adjust a long register")
{
    enum { MAIN = 9 };
    const uint32_t program[] = {
        PROGRAM_HEADER(MAIN),
        FUNCTION_HEADER(0, 3, 9, 0),
        INSTRUCTION3(VM_OPCODE_MOVIRL, 0xffffffff, 0, 0),
        INSTRUCTION1(VM_OPCODE_INCL, 0),
        INSTRUCTION1(VM_OPCODE_DECL, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[0] == 0xffffffffu);
    assert(task.locals[1] == 0u);
    _destroy(&task);
}

TEST("ADD and SUB operate on integers")
{
    enum { MAIN = 9 };
    const uint32_t program[] = {
        PROGRAM_HEADER(MAIN),
        FUNCTION_HEADER(0, 5, 19, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 40, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 2, 1),
        INSTRUCTION3(VM_OPCODE_ADD, 0, 1, 2),
        INSTRUCTION3(VM_OPCODE_SUB, 0, 1, 3),
        INSTRUCTION3(VM_OPCODE_MUL, 0, 1, 4),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[2] == 42u);
    assert(task.locals[3] == 38u);
    assert(task.locals[4] == 80u);
    _destroy(&task);
}

TEST("MUL, DIVI and MODI operate on signed integers")
{
    enum { MAIN = 9 };
    const uint32_t program[] = {
        PROGRAM_HEADER(MAIN),
        FUNCTION_HEADER(0, 6, 23, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 17, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 5, 1),
        INSTRUCTION3(VM_OPCODE_MUL, 0, 1, 2),
        INSTRUCTION3(VM_OPCODE_DIVI, 0, 1, 3),
        INSTRUCTION3(VM_OPCODE_MODI, 0, 1, 4),
        INSTRUCTION3(VM_OPCODE_DIVU, 0, 1, 5),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert((int32_t) task.locals[2] == 85);
    assert((int32_t) task.locals[3] == 3);
    assert((int32_t) task.locals[4] == 2);
    assert(task.locals[5] == 3u);
    _destroy(&task);
}

TEST("ADDL and MULL operate on longs")
{
    enum { MAIN = 9 };
    const uint32_t program[] = {
        PROGRAM_HEADER(MAIN),
        FUNCTION_HEADER(0, 8, 17, 0),
        INSTRUCTION3(VM_OPCODE_MOVIRL, 0, 0x00000001, 0),
        INSTRUCTION3(VM_OPCODE_MOVIRL, 0, 0x00000002, 2),
        INSTRUCTION3(VM_OPCODE_ADDL, 0, 2, 4),
        INSTRUCTION3(VM_OPCODE_MULL, 0, 2, 6),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[4] == 0u);
    assert(task.locals[5] == 0x00000003u);
    assert(task.locals[6] == 0u);
    assert(task.locals[7] == 0u);
    _destroy(&task);
}

TEST("SHR and SHL shift word registers")
{
    enum { MAIN = 9 };
    const uint32_t program[] = {
        PROGRAM_HEADER(MAIN),
        FUNCTION_HEADER(0, 4, 15, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0x0000000f, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 2, 1),
        INSTRUCTION3(VM_OPCODE_SHL, 0, 1, 2),
        INSTRUCTION3(VM_OPCODE_SHR, 2, 1, 3),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[2] == 0x0000003cu);
    assert(task.locals[3] == 0x0000000fu);
    _destroy(&task);
}

TEST("AND, OR, XOR and NOT apply bitwise operations")
{
    enum { MAIN = 9 };
    const uint32_t program[] = {
        PROGRAM_HEADER(MAIN),
        FUNCTION_HEADER(0, 4, 14, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0x0f0f, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0x00ff, 1),
        INSTRUCTION3(VM_OPCODE_AND, 0, 1, 2),
        INSTRUCTION2(VM_OPCODE_NOT, 0, 3),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[2] == 0x000f);
    assert(task.locals[3] == 0xfffff0f0u);
    _destroy(&task);
}

TEST("ADDF and ADDD operate on floats and doubles")
{
    enum { MAIN = 9 };
    const uint32_t program[] = {
        PROGRAM_HEADER(MAIN),
        FUNCTION_HEADER(0, 8, 13, 0),
        INSTRUCTION3(VM_OPCODE_MOVIRL, 0x00000000, 0x40000000, 0),
        INSTRUCTION3(VM_OPCODE_MOVIRL, 0x00000000, 0x3ff00000, 2),
        INSTRUCTION3(VM_OPCODE_ADDD, 0, 2, 4),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    double value;
    memcpy(&value, &task.locals[4], sizeof(value));
    assert(value == 3.0);
    _destroy(&task);
}

TEST("Numeric conversions read overlapping locals before writing the result")
{
    static const struct
    {
        vm_opcode_t opcode;
        uint64_t input;
        uint64_t expected;
    } cases[] = {
        {VM_OPCODE_ITOF, 0xffffffefULL, 0xc1880000ULL},
        {VM_OPCODE_ITOD, 0xffffffefULL, 0xc031000000000000ULL},
        {VM_OPCODE_UTOF, 0x80000100ULL, 0x4f000001ULL},
        {VM_OPCODE_UTOD, 0x80000100ULL, 0x41e0000020000000ULL},
        {VM_OPCODE_LTOF, 0xffffff8000000000ULL, 0xd3000000ULL},
        {VM_OPCODE_LTOD, 0xffffff8000000000ULL, 0xc260000000000000ULL},
        {VM_OPCODE_ULTOF, 0x8000040000000000ULL, 0x5f000004ULL},
        {VM_OPCODE_ULTOD, 0x8000040000000000ULL, 0x43e0000080000000ULL},
        {VM_OPCODE_FTOI, 0xc18f0000ULL, 0xffffffefULL},
        {VM_OPCODE_FTOU, 0x4f000001ULL, 0x80000100ULL},
        {VM_OPCODE_FTOL, 0xd3000000ULL, 0xffffff8000000000ULL},
        {VM_OPCODE_FTOUL, 0x5f000004ULL, 0x8000040000000000ULL},
        {VM_OPCODE_DTOI, 0xc031e00000000000ULL, 0xffffffefULL},
        {VM_OPCODE_DTOU, 0x41e0000020000000ULL, 0x80000100ULL},
        {VM_OPCODE_DTOL, 0xc260000000000000ULL, 0xffffff8000000000ULL},
        {VM_OPCODE_DTOUL, 0x43e0000080000000ULL, 0x8000040000000000ULL},
        {VM_OPCODE_DTOI, 0xc1e0000000180000ULL, 0x80000000ULL},
        {VM_OPCODE_DTOU, 0xbfec000000000000ULL, 0x0ULL},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        const uint64_t input = cases[i].input;
        const uint32_t program[] = {
            PROGRAM_HEADER(9),
            FUNCTION_HEADER(0, 3, 8, 0),
            INSTRUCTION3(VM_OPCODE_MOVIRL, (uint32_t) input, (uint32_t) (input >> 32), 0),
            INSTRUCTION2(cases[i].opcode, 0, 1),
            INSTRUCTION0(VM_OPCODE_EXIT),
        };
        vm_task_t task;
        _run(program, sizeof(program), &task);
        assert(task.locals[1] == (uint32_t) cases[i].expected);
        assert(task.locals[2] == (uint32_t) (cases[i].expected >> 32));
        _destroy(&task);
    }
}

TEST("Unrepresentable conversions stop before writing")
{
    static const struct
    {
        vm_opcode_t opcode;
        uint64_t input;
    } cases[] = {
        {VM_OPCODE_FTOI, 0x7fc00000},
        {VM_OPCODE_DTOI, 0xfff0000000000000ULL},
        {VM_OPCODE_FTOU, 0xbf800000},
        {VM_OPCODE_FTOL, 0x5f000000},
        {VM_OPCODE_DTOUL, 0x43f0000000000000ULL},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        const uint64_t input = cases[i].input;
        const uint32_t program[] = {
            PROGRAM_HEADER(9),
            FUNCTION_HEADER(0, 4, 12, 0),
            INSTRUCTION3(VM_OPCODE_MOVIRL, (uint32_t) input, (uint32_t) (input >> 32), 0),
            INSTRUCTION2(cases[i].opcode, 0, 2),
            INSTRUCTION3(VM_OPCODE_MOVIRL, 1, 1, 2),
            INSTRUCTION0(VM_OPCODE_EXIT),
        };
        vm_task_t task;
        _run(program, sizeof(program), &task);
        assert(task.locals[2] == 0 && task.locals[3] == 0);
        assert(task.program[task.current_instruction / sizeof(uint32_t)] == cases[i].opcode);
        _destroy(&task);
    }
}

TEST("Integer division by zero and signed overflow stop before writing")
{
    static const struct
    {
        vm_opcode_t opcode;
        uint64_t a, b, expected;
        bool stops;
    } cases[] = {
        {VM_OPCODE_DIVU, 7, 0, 0, true},
        {VM_OPCODE_DIVI, 7, 0, 0, true},
        {VM_OPCODE_DIVI, 0x80000000u, 0xffffffffu, 0, true},
        {VM_OPCODE_DIVL, 7, 0, 0, true},
        {VM_OPCODE_DIVL, 0x8000000000000000ULL, UINT64_MAX, 0, true},
        {VM_OPCODE_DIVUL, 7, 0, 0, true},
        {VM_OPCODE_MODU, 7, 0, 0, true},
        {VM_OPCODE_MODI, 7, 0, 0, true},
        {VM_OPCODE_MODI, 0x80000000u, 0xffffffffu, 0, true},
        {VM_OPCODE_MODL, 0x8000000000000000ULL, UINT64_MAX, 0, true},
        {VM_OPCODE_MODUL, 7, 0, 0, true},
        {VM_OPCODE_DIVU, 0, 0xffffffffu, 0, false},
        {VM_OPCODE_DIVUL, 7, UINT64_MAX, 0, false},
        {VM_OPCODE_DIVI, 0x80000000u, 1, 0x80000000u, false},
        {VM_OPCODE_MODI, 7, 0xffffffffu, 0, false},
        {VM_OPCODE_DIVL, 0x8000000000000000ULL, 2, 0xc000000000000000ULL, false},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        const uint32_t program[] = {
            PROGRAM_HEADER(9),
            FUNCTION_HEADER(0, 6, 13, 0),
            INSTRUCTION3(VM_OPCODE_MOVIRL, (uint32_t) cases[i].a, (uint32_t) (cases[i].a >> 32), 0),
            INSTRUCTION3(VM_OPCODE_MOVIRL, (uint32_t) cases[i].b, (uint32_t) (cases[i].b >> 32), 2),
            INSTRUCTION3(cases[i].opcode, 0, 2, 4),
            INSTRUCTION0(VM_OPCODE_EXIT),
        };
        vm_task_t task;
        _run(program, sizeof(program), &task);
        assert(task.current_instruction == BYTE_OFFSET(cases[i].stops ? 22 : 26));
        assert(task.locals[4] == (uint32_t) cases[i].expected);
        if (cases[i].opcode == VM_OPCODE_DIVL || cases[i].opcode == VM_OPCODE_DIVUL
            || cases[i].opcode == VM_OPCODE_MODL || cases[i].opcode == VM_OPCODE_MODUL)
            assert(task.locals[5] == (uint32_t) (cases[i].expected >> 32));
        _destroy(&task);
    }
}
