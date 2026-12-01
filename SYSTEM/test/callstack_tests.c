#include "libtest.h"

#include "utils.h"

TEST("Void calls run in a window of the caller registers and restore the caller")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(8),
        FUNCTION_HEADER(0, 3, 13, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 7, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 5, 1),
        INSTRUCTION2(VM_OPCODE_CALL, BYTE_OFFSET(26), 1),
        INSTRUCTION2(VM_OPCODE_MOVIR, 9, 2),
        INSTRUCTION0(VM_OPCODE_EXIT),
        FUNCTION_HEADER(1, 1, 3, 0),
        INSTRUCTION1(VM_OPCODE_INC, 0),
        INSTRUCTION0(VM_OPCODE_RET),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[0] == 7u);
    assert(task.locals[1] == 6u);
    assert(task.locals[2] == 9u);
    assert(task.frame_count == 0u);
    assert(task.current_function == BYTE_OFFSET(8));
    assert(task.current_instruction == BYTE_OFFSET(25));
    _destroy(&task);
}

TEST("Arguments are read in place and results replace them")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(8),
        FUNCTION_HEADER(0, 3, 13, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 1, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 40, 1),
        INSTRUCTION2(VM_OPCODE_MOVIR, 2, 2),
        INSTRUCTION2(VM_OPCODE_CALL, BYTE_OFFSET(26), 1),
        INSTRUCTION0(VM_OPCODE_EXIT),
        FUNCTION_HEADER(2, 2, 5, 1),
        INSTRUCTION3(VM_OPCODE_ADD, 0, 1, 0),
        INSTRUCTION0(VM_OPCODE_RET),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[0] == 1u);
    assert(task.locals[1] == 42u);
    _destroy(&task);
}

TEST("Callee registers above the arguments start zeroed")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(8),
        FUNCTION_HEADER(0, 4, 13, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 99, 2),
        INSTRUCTION2(VM_OPCODE_MOVIR, 77, 3),
        INSTRUCTION2(VM_OPCODE_MOVIR, 3, 1),
        INSTRUCTION2(VM_OPCODE_CALL, BYTE_OFFSET(26), 1),
        INSTRUCTION0(VM_OPCODE_EXIT),
        FUNCTION_HEADER(1, 3, 5, 1),
        INSTRUCTION3(VM_OPCODE_ADD, 1, 2, 0),
        INSTRUCTION0(VM_OPCODE_RET),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[1] == 0u);
    assert(task.locals[2] == 0u);
    assert(task.locals[3] == 0u);
    _destroy(&task);
}

TEST("Nested calls restore each caller frame")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(8),
        FUNCTION_HEADER(0, 2, 7, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 5, 1),
        INSTRUCTION2(VM_OPCODE_CALL, BYTE_OFFSET(20), 1),
        INSTRUCTION0(VM_OPCODE_EXIT),
        FUNCTION_HEADER(1, 3, 13, 1),
        INSTRUCTION2(VM_OPCODE_MOVRR, 0, 1),
        INSTRUCTION1(VM_OPCODE_INC, 1),
        INSTRUCTION2(VM_OPCODE_CALL, BYTE_OFFSET(38), 1),
        INSTRUCTION3(VM_OPCODE_ADD, 0, 1, 0),
        INSTRUCTION0(VM_OPCODE_RET),
        FUNCTION_HEADER(1, 1, 5, 1),
        INSTRUCTION3(VM_OPCODE_ADD, 0, 0, 0),
        INSTRUCTION0(VM_OPCODE_RET),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[0] == 0u);
    assert(task.locals[1] == 17u);
    assert(task.frame_count == 0u);
    assert(task.frame_pointer == 0u);
    _destroy(&task);
}

TEST("CALLR calls the function whose address is in a register")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(8),
        FUNCTION_HEADER(0, 3, 10, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, BYTE_OFFSET(23), 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 21, 1),
        INSTRUCTION2(VM_OPCODE_CALLR, 0, 1),
        INSTRUCTION0(VM_OPCODE_EXIT),
        FUNCTION_HEADER(1, 1, 5, 1),
        INSTRUCTION3(VM_OPCODE_ADD, 0, 0, 0),
        INSTRUCTION0(VM_OPCODE_RET),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[0] == BYTE_OFFSET(23));
    assert(task.locals[1] == 42u);
    _destroy(&task);
}

TEST("CALLR stops on targets that are not functions or windows that do not fit")
{
    const uint32_t cases[][2]
        = {{BYTE_OFFSET(25), 0}, {BYTE_OFFSET(20) + 1u, 0}, {BYTE_OFFSET(20), 1}};
    unsigned int i;
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        uint32_t program[] = {
            PROGRAM_HEADER(8),
            FUNCTION_HEADER(0, 2, 7, 0),
            INSTRUCTION2(VM_OPCODE_MOVIR, 0, 0),
            INSTRUCTION2(VM_OPCODE_CALLR, 0, 0),
            INSTRUCTION0(VM_OPCODE_EXIT),
            FUNCTION_HEADER(2, 2, 1, 1),
            INSTRUCTION0(VM_OPCODE_RET),
        };
        vm_task_t task;
        program[14] = cases[i][0];
        program[18] = cases[i][1];
        _run(program, sizeof(program), &task);
        assert(task.current_instruction == BYTE_OFFSET(16));
        assert(task.frame_count == 0u);
        _destroy(&task);
    }
}

TEST("Returning from the entry function ends the task with its results")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(8),
        FUNCTION_HEADER(0, 1, 4, 1),
        INSTRUCTION2(VM_OPCODE_MOVIR, 42, 0),
        INSTRUCTION0(VM_OPCODE_RET),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[0] == 42u);
    assert(task.current_instruction == BYTE_OFFSET(16));
    assert(task.current_function == BYTE_OFFSET(8));
    _destroy(&task);
}

TEST("Deep recursion grows the register stack and the call frames")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(8),
        FUNCTION_HEADER(0, 1, 7, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 10000, 0),
        INSTRUCTION2(VM_OPCODE_CALL, BYTE_OFFSET(20), 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
        FUNCTION_HEADER(1, 2, 18, 1),
        INSTRUCTION3(VM_OPCODE_JERI, 0, 0, BYTE_OFFSET(42)),
        INSTRUCTION2(VM_OPCODE_MOVRR, 0, 1),
        INSTRUCTION1(VM_OPCODE_DEC, 1),
        INSTRUCTION2(VM_OPCODE_CALL, BYTE_OFFSET(20), 1),
        INSTRUCTION1(VM_OPCODE_INC, 1),
        INSTRUCTION2(VM_OPCODE_MOVRR, 1, 0),
        INSTRUCTION0(VM_OPCODE_RET),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[0] == 10000u);
    assert(task.stack_size > 10000u);
    assert(task.frame_capacity > 10000u);
    assert(task.current_instruction == BYTE_OFFSET(19));
    _destroy(&task);
}

TEST("Callers registers above the call window stay addressable")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(8),
        FUNCTION_HEADER(0, 4, 10, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0x55, 3),
        INSTRUCTION2(VM_OPCODE_ADDR, 3, 1),
        INSTRUCTION2(VM_OPCODE_CALL, BYTE_OFFSET(23), 1),
        INSTRUCTION0(VM_OPCODE_EXIT),
        FUNCTION_HEADER(1, 2, 5, 1),
        INSTRUCTION3(VM_OPCODE_ORAT, 0, 1, 0),
        INSTRUCTION0(VM_OPCODE_RET),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[1] == 0x55u);
    assert(task.current_instruction == BYTE_OFFSET(22));
    _destroy(&task);
}

TEST("Pointers to the registers of a returned call stop safely")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(8),
        FUNCTION_HEADER(0, 3, 8, 0),
        INSTRUCTION2(VM_OPCODE_CALL, BYTE_OFFSET(21), 1),
        INSTRUCTION3(VM_OPCODE_ORAT, 1, 0, 2),
        INSTRUCTION0(VM_OPCODE_EXIT),
        FUNCTION_HEADER(0, 3, 4, 1),
        INSTRUCTION2(VM_OPCODE_ADDR, 2, 0),
        INSTRUCTION0(VM_OPCODE_RET),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[1] == VM_STACK_BASE + 12u);
    assert(task.stack_top == 3u);
    assert(task.current_instruction == BYTE_OFFSET(16));
    _destroy(&task);
}

TEST("MOVIR stores an immediate value in a register")
{
    enum { MAIN = 8 };
    const uint32_t program[]
        = {PROGRAM_HEADER(MAIN),
           FUNCTION_HEADER(0, 2, 4, 0),
           INSTRUCTION2(VM_OPCODE_MOVIR, 123, 1),
           INSTRUCTION0(VM_OPCODE_EXIT)};
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[1] == 123u);
    assert(task.locals[0] == 0u);
    _destroy(&task);
}

TEST("MOVIRL stores an immediate long value in a register")
{
    enum { MAIN = 8 };
    const uint32_t program[]
        = {PROGRAM_HEADER(MAIN),
           FUNCTION_HEADER(0, 4, 5, 0),
           INSTRUCTION3(VM_OPCODE_MOVIRL, 0xdeadbeef, 0xcafebabe, 2),
           INSTRUCTION0(VM_OPCODE_EXIT)};
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[2] == 0xdeadbeefu);
    assert(task.locals[3] == 0xcafebabeu);
    assert(task.locals[0] == 0u);
    _destroy(&task);
}

TEST("MOVIG stores an immediate value in a global register")
{
    enum { MAIN = 8 };
    const uint32_t program[]
        = {PROGRAM_HEADER_GREGS(MAIN, 2),
           FUNCTION_HEADER(0, 1, 4, 0),
           INSTRUCTION2(VM_OPCODE_MOVIG, 123, 1),
           INSTRUCTION0(VM_OPCODE_EXIT)};
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.globals[1] == 123u);
    assert(task.globals[0] == 0u);
    _destroy(&task);
}

TEST("MOVIGL stores an immediate long value in a global register")
{
    enum { MAIN = 8 };
    const uint32_t program[]
        = {PROGRAM_HEADER_GREGS(MAIN, 4),
           FUNCTION_HEADER(0, 1, 5, 0),
           INSTRUCTION3(VM_OPCODE_MOVIGL, 0xdeadbeef, 0xcafebabe, 1),
           INSTRUCTION0(VM_OPCODE_EXIT)};
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.globals[1] == 0xdeadbeefu);
    assert(task.globals[2] == 0xcafebabeu);
    assert(task.globals[0] == 0u);
    _destroy(&task);
}

TEST("MOVRR copies a value between registers")
{
    enum { MAIN = 8 };
    const uint32_t program[]
        = {PROGRAM_HEADER(MAIN),
           FUNCTION_HEADER(0, 3, 7, 0),
           INSTRUCTION2(VM_OPCODE_MOVIR, 111, 0),
           INSTRUCTION2(VM_OPCODE_MOVRR, 0, 2),
           INSTRUCTION0(VM_OPCODE_EXIT)};
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[0] == 111u);
    assert(task.locals[2] == 111u);
    assert(task.locals[1] == 0u);
    _destroy(&task);
}

TEST("MOVRRL copies a long value between registers")
{
    enum { MAIN = 8 };
    const uint32_t program[]
        = {PROGRAM_HEADER(MAIN),
           FUNCTION_HEADER(0, 5, 8, 0),
           INSTRUCTION3(VM_OPCODE_MOVIRL, 0xdeadbeef, 0xcafebabe, 0),
           INSTRUCTION2(VM_OPCODE_MOVRRL, 0, 3),
           INSTRUCTION0(VM_OPCODE_EXIT)};
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[0] == 0xdeadbeefu);
    assert(task.locals[1] == 0xcafebabeu);
    assert(task.locals[3] == 0xdeadbeefu);
    assert(task.locals[4] == 0xcafebabeu);
    assert(task.locals[2] == 0u);
    _destroy(&task);
}

TEST("MOVGR copies a global register to a local register")
{
    enum { MAIN = 8 };
    const uint32_t program[]
        = {PROGRAM_HEADER_GREGS(MAIN, 2),
           FUNCTION_HEADER(0, 3, 7, 0),
           INSTRUCTION2(VM_OPCODE_MOVIG, 456, 1),
           INSTRUCTION2(VM_OPCODE_MOVGR, 1, 2),
           INSTRUCTION0(VM_OPCODE_EXIT)};
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.globals[1] == 456u);
    assert(task.locals[2] == 456u);
    _destroy(&task);
}

TEST("MOVRG copies a local register to a global register")
{
    enum { MAIN = 8 };
    const uint32_t program[]
        = {PROGRAM_HEADER_GREGS(MAIN, 3),
           FUNCTION_HEADER(0, 1, 7, 0),
           INSTRUCTION2(VM_OPCODE_MOVIR, 789, 0),
           INSTRUCTION2(VM_OPCODE_MOVRG, 0, 2),
           INSTRUCTION0(VM_OPCODE_EXIT)};
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[0] == 789u);
    assert(task.globals[2] == 789u);
    assert(task.globals[0] == 0u);
    _destroy(&task);
}

TEST("MOVGRL copies a long value from a global register to a local register")
{
    enum { MAIN = 8 };
    const uint32_t program[]
        = {PROGRAM_HEADER_GREGS(MAIN, 3),
           FUNCTION_HEADER(0, 4, 8, 0),
           INSTRUCTION3(VM_OPCODE_MOVIGL, 0xdeadbeef, 0xcafebabe, 1),
           INSTRUCTION2(VM_OPCODE_MOVGRL, 1, 2),
           INSTRUCTION0(VM_OPCODE_EXIT)};
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.globals[1] == 0xdeadbeefu);
    assert(task.globals[2] == 0xcafebabeu);
    assert(task.locals[2] == 0xdeadbeefu);
    assert(task.locals[3] == 0xcafebabeu);
    _destroy(&task);
}

TEST("MOVRGL copies a long value from a local register to a global register")
{
    enum { MAIN = 8 };
    const uint32_t program[]
        = {PROGRAM_HEADER_GREGS(MAIN, 4),
           FUNCTION_HEADER(0, 2, 8, 0),
           INSTRUCTION3(VM_OPCODE_MOVIRL, 0xdeadbeef, 0xcafebabe, 0),
           INSTRUCTION2(VM_OPCODE_MOVRGL, 0, 2),
           INSTRUCTION0(VM_OPCODE_EXIT)};
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[0] == 0xdeadbeefu);
    assert(task.locals[1] == 0xcafebabeu);
    assert(task.globals[2] == 0xdeadbeefu);
    assert(task.globals[3] == 0xcafebabeu);
    _destroy(&task);
}
