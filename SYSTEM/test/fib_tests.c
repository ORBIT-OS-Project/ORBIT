#include "libtest.h"

#include "utils.h"

TEST("Recursive fibonacci computes fib(30)")
{
    enum { MAIN = 9, FIB = 21, RECURSE = 31 };
    const uint32_t program[] = {
        PROGRAM_HEADER(MAIN),
        FUNCTION_HEADER(0, 1, 7, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 30, 0),
        INSTRUCTION2(VM_OPCODE_CALL, BYTE_OFFSET(FIB), 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
        FUNCTION_HEADER(1, 3, 26, 1),
        INSTRUCTION3(VM_OPCODE_JGERI, 0, 2, BYTE_OFFSET(RECURSE)),
        INSTRUCTION0(VM_OPCODE_RET),
        INSTRUCTION1(VM_OPCODE_DEC, 0),
        INSTRUCTION2(VM_OPCODE_MOVRR, 0, 1),
        INSTRUCTION2(VM_OPCODE_CALL, BYTE_OFFSET(FIB), 1),
        INSTRUCTION1(VM_OPCODE_DEC, 0),
        INSTRUCTION2(VM_OPCODE_MOVRR, 0, 2),
        INSTRUCTION2(VM_OPCODE_CALL, BYTE_OFFSET(FIB), 2),
        INSTRUCTION3(VM_OPCODE_ADD, 1, 2, 0),
        INSTRUCTION0(VM_OPCODE_RET),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.current_function == BYTE_OFFSET(MAIN));
    assert(task.locals[0] == 832040u);
    assert(task.frame_top == task.frames);
    _destroy(&task);
}
