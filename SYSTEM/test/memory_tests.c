#include "libtest.h"

#include "utils.h"

#define CODE(words) BYTE_OFFSET(14u + (words))

static uint8_t *_heap_bytes(vm_task_t *task, uint32_t address)
{
    assert(address >= VM_HEAP_BASE && address - VM_HEAP_BASE < task->heap_size);
    uint32_t offset = address - VM_HEAP_BASE;
    return task->heap_pages[offset / MEM_PAGE_SIZE] + offset % MEM_PAGE_SIZE;
}

TEST("ALLOCI returns a zeroed heap pointer")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 1, 4, 0),
        INSTRUCTION2(VM_OPCODE_ALLOCI, 8, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    uint32_t i;
    _run(program, sizeof(program), &task);

    assert(task.locals[0] > VM_HEAP_BASE);
    assert(task.locals[0] % 8u == 0u);
    for (i = 0; i < 8u; i++)
        assert(_heap_bytes(&task, task.locals[0])[i] == 0u);
    _destroy(&task);
}

TEST("ALLOCR returns distinct non-overlapping allocations")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 3, 10, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 16, 1),
        INSTRUCTION2(VM_OPCODE_ALLOCR, 1, 0),
        INSTRUCTION2(VM_OPCODE_ALLOCR, 1, 2),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[0] != 0u && task.locals[2] != 0u);
    assert(task.locals[2] >= task.locals[0] + 16u || task.locals[0] >= task.locals[2] + 16u);
    _destroy(&task);
}

TEST("OWAT and ORAT store and read a word at an offset")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 7, 21, 0),
        INSTRUCTION2(VM_OPCODE_ALLOCI, 8, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 4, 4),
        INSTRUCTION2(VM_OPCODE_MOVIR, 42, 5),
        INSTRUCTION3(VM_OPCODE_OWAT, 0, 4, 5),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0, 6),
        INSTRUCTION3(VM_OPCODE_ORAT, 0, 4, 6),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    uint32_t word;
    _run(program, sizeof(program), &task);

    assert(task.locals[6] == 42u);
    memcpy(&word, _heap_bytes(&task, task.locals[0] + 4u), sizeof(word));
    assert(word == 42u);
    _destroy(&task);
}

TEST("OWATL and ORATL store and read a long word at an offset")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 10, 25, 0),
        INSTRUCTION2(VM_OPCODE_ALLOCI, 8, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0, 4),
        INSTRUCTION3(VM_OPCODE_MOVIRL, 0xdeadbeef, 0xcafebabe, 6),
        INSTRUCTION3(VM_OPCODE_OWATL, 0, 4, 6),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0, 8),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0, 9),
        INSTRUCTION3(VM_OPCODE_ORATL, 0, 4, 8),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    uint32_t words[2];
    _run(program, sizeof(program), &task);

    assert(task.locals[8] == 0xdeadbeefu);
    assert(task.locals[9] == 0xcafebabeu);
    memcpy(words, _heap_bytes(&task, task.locals[0]), sizeof(words));
    assert(words[0] == 0xdeadbeefu && words[1] == 0xcafebabeu);
    _destroy(&task);
}

TEST("OWATB and ORATB access individual bytes")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 7, 21, 0),
        INSTRUCTION2(VM_OPCODE_ALLOCI, 8, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 5, 4),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0x123456ab, 5),
        INSTRUCTION3(VM_OPCODE_OWATB, 0, 4, 5),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0, 6),
        INSTRUCTION3(VM_OPCODE_ORATB, 0, 4, 6),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(_heap_bytes(&task, task.locals[0])[5] == 0xabu);
    assert(_heap_bytes(&task, task.locals[0])[4] == 0u);
    assert(task.locals[6] == 0xabu);
    _destroy(&task);
}

TEST("REALLOCI grows an allocation in place and keeps its contents")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 7, 27, 0),
        INSTRUCTION2(VM_OPCODE_ALLOCI, 8, 0),
        INSTRUCTION2(VM_OPCODE_MOVRR, 0, 1),
        INSTRUCTION2(VM_OPCODE_MOVIR, 4, 4),
        INSTRUCTION2(VM_OPCODE_MOVIR, 42, 5),
        INSTRUCTION3(VM_OPCODE_OWAT, 0, 4, 5),
        INSTRUCTION2(VM_OPCODE_REALLOCI, 0, 64),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0, 6),
        INSTRUCTION3(VM_OPCODE_ORAT, 0, 4, 6),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[0] == task.locals[1]);
    assert(task.locals[6] == 42u);
    assert(task.current_instruction == CODE(26));
    _destroy(&task);
}

TEST("REALLOCR moves an allocation blocked by its neighbour")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 7, 30, 0),
        INSTRUCTION2(VM_OPCODE_ALLOCI, 8, 0),
        INSTRUCTION2(VM_OPCODE_ALLOCI, 8, 3),
        INSTRUCTION2(VM_OPCODE_MOVRR, 0, 1),
        INSTRUCTION2(VM_OPCODE_MOVIR, 4, 4),
        INSTRUCTION2(VM_OPCODE_MOVIR, 7, 5),
        INSTRUCTION3(VM_OPCODE_OWAT, 0, 4, 5),
        INSTRUCTION2(VM_OPCODE_MOVIR, 64, 2),
        INSTRUCTION2(VM_OPCODE_REALLOCR, 0, 2),
        INSTRUCTION3(VM_OPCODE_ORAT, 0, 4, 6),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[0] != 0u && task.locals[0] != task.locals[1]);
    assert(task.locals[6] == 7u);
    assert(task.current_instruction == CODE(29));
    _destroy(&task);
}

TEST("REALLOCI that fails clears the register and keeps the allocation")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 6, 17, 0),
        INSTRUCTION2(VM_OPCODE_ALLOCI, 8, 0),
        INSTRUCTION2(VM_OPCODE_MOVRR, 0, 1),
        INSTRUCTION2(VM_OPCODE_REALLOCI, 0, UINT32_MAX),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0, 4),
        INSTRUCTION3(VM_OPCODE_ORAT, 1, 4, 5),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[0] == 0u);
    assert(task.current_instruction == CODE(16));
    _destroy(&task);
}

TEST("ALLOCI that cannot fit returns the null pointer")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 1, 7, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 1, 0),
        INSTRUCTION2(VM_OPCODE_ALLOCI, UINT32_MAX - 8u, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[0] == 0u);
    assert(task.current_instruction == CODE(6));
    _destroy(&task);
}

TEST("FREE ignores the null pointer and stops on a double free")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 2, 10, 0),
        INSTRUCTION1(VM_OPCODE_FREE, 1),
        INSTRUCTION2(VM_OPCODE_ALLOCI, 8, 0),
        INSTRUCTION1(VM_OPCODE_FREE, 0),
        INSTRUCTION1(VM_OPCODE_FREE, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.current_instruction == CODE(7));
    _destroy(&task);
}

TEST("FREE and REALLOCI reject pointers that do not start an allocation")
{
    const uint32_t free[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 1, 8, 0),
        INSTRUCTION2(VM_OPCODE_ALLOCI, 32, 0),
        INSTRUCTION1(VM_OPCODE_INC, 0),
        INSTRUCTION1(VM_OPCODE_FREE, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    const uint32_t resize[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 1, 9, 0),
        INSTRUCTION2(VM_OPCODE_ALLOCI, 32, 0),
        INSTRUCTION1(VM_OPCODE_INC, 0),
        INSTRUCTION2(VM_OPCODE_REALLOCI, 0, 8),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(free, sizeof(free), &task);
    assert(task.current_instruction == CODE(5));
    _destroy(&task);
    _run(resize, sizeof(resize), &task);
    assert(task.current_instruction == CODE(5));
    _destroy(&task);
}

TEST("Freed memory is reused and neighbours merge")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 5, 20, 0),
        INSTRUCTION2(VM_OPCODE_ALLOCI, 16, 0),
        INSTRUCTION2(VM_OPCODE_ALLOCI, 16, 1),
        INSTRUCTION2(VM_OPCODE_ALLOCI, 16, 2),
        INSTRUCTION1(VM_OPCODE_FREE, 0),
        INSTRUCTION1(VM_OPCODE_FREE, 1),
        INSTRUCTION2(VM_OPCODE_ALLOCI, 40, 3),
        INSTRUCTION2(VM_OPCODE_ALLOCI, 8, 4),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[3] == task.locals[0]);
    assert(task.locals[4] > task.locals[2]);
    _destroy(&task);
}

TEST("The heap grows for large allocations and stops at their end")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 4, 21, 0),
        INSTRUCTION2(VM_OPCODE_ALLOCI, 100000, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 99999, 1),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0x5a, 2),
        INSTRUCTION3(VM_OPCODE_OWATB, 0, 1, 2),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0x7fffffff, 1),
        INSTRUCTION3(VM_OPCODE_ORATB, 0, 1, 3),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.heap_size >= 100000u);
    assert(*_heap_bytes(&task, task.locals[0] + 99999) == 0x5au);
    assert(task.current_instruction == CODE(16));
    _destroy(&task);
}

TEST("Accesses outside of the valid regions stop safely")
{
    const uint32_t addresses[] = {
        0u,
        VM_CONST_BASE - 1u,
        VM_CONST_BASE,
        VM_STACK_BASE - 4u,
        VM_HEAP_BASE,
        VM_STACK_BASE + 8u,
        UINT32_MAX,
    };
    unsigned int i;
    for (i = 0; i < sizeof(addresses) / sizeof(addresses[0]); i++) {
        uint32_t program[] = {
            PROGRAM_HEADER(9),
            FUNCTION_HEADER(0, 2, 8, 0),
            INSTRUCTION2(VM_OPCODE_MOVIR, 0, 0),
            INSTRUCTION3(VM_OPCODE_ORAT, 0, 1, 1),
            INSTRUCTION0(VM_OPCODE_EXIT),
        };
        vm_task_t task;
        program[15] = addresses[i];
        _run(program, sizeof(program), &task);
        assert(task.current_instruction == CODE(3));
        _destroy(&task);
    }
}

TEST("Constants are readable in memory and reject writes")
{
    const uint32_t program[] = {
        PROGRAM_HEADER_CONSTANTS(12, 12),
        8,
        0x11223344,
        0x55667788,
        FUNCTION_HEADER(0, 4, 18, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, VM_CONST_BASE + 4u, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 4, 1),
        INSTRUCTION3(VM_OPCODE_ORAT, 0, 1, 2),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0xdeadbeef, 3),
        INSTRUCTION3(VM_OPCODE_OWAT, 0, 1, 3),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[2] == 0x55667788u);
    assert(task.program[11] == 0x55667788u);
    assert(task.current_instruction == BYTE_OFFSET(17u + 13u));
    _destroy(&task);
}

TEST("ADDR points to a local register in memory")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 5, 21, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0x1234, 3),
        INSTRUCTION2(VM_OPCODE_ADDR, 3, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0, 1),
        INSTRUCTION3(VM_OPCODE_ORAT, 0, 1, 2),
        INSTRUCTION2(VM_OPCODE_MOVIR, 99, 4),
        INSTRUCTION3(VM_OPCODE_OWAT, 0, 1, 4),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[0] == VM_STACK_BASE + 12u);
    assert(task.locals[2] == 0x1234u);
    assert(task.locals[3] == 99u);
    assert(task.current_instruction == CODE(20));
    _destroy(&task);
}

TEST("COPY moves bytes between regions and rejects writes to constants")
{
    const uint32_t program[] = {
        PROGRAM_HEADER_CONSTANTS(12, 12),
        8,
        0x64636261,
        0x68676665,
        FUNCTION_HEADER(0, 3, 18, 0),
        INSTRUCTION2(VM_OPCODE_ALLOCI, 8, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, VM_CONST_BASE + 4u, 1),
        INSTRUCTION2(VM_OPCODE_MOVIR, 8, 2),
        INSTRUCTION3(VM_OPCODE_COPY, 0, 1, 2),
        INSTRUCTION3(VM_OPCODE_COPY, 1, 0, 2),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(memcmp(_heap_bytes(&task, task.locals[0]), "abcdefgh", 8) == 0);
    assert(task.current_instruction == BYTE_OFFSET(17u + 13u));
    _destroy(&task);
}

TEST("Corrupted allocator data cannot escape the heap")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 6, 34, 0),
        INSTRUCTION2(VM_OPCODE_ALLOCI, 8, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 8, 1),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0x7ffffff8, 2),
        INSTRUCTION3(VM_OPCODE_OWAT, 0, 1, 2),
        INSTRUCTION2(VM_OPCODE_MOVIR, 12, 1),
        INSTRUCTION3(VM_OPCODE_OWAT, 0, 1, 2),
        INSTRUCTION2(VM_OPCODE_ALLOCI, 8, 3),
        INSTRUCTION2(VM_OPCODE_ALLOCI, 8, 4),
        INSTRUCTION2(VM_OPCODE_ALLOCI, 5000, 5),
        INSTRUCTION1(VM_OPCODE_FREE, 3),
        INSTRUCTION1(VM_OPCODE_FREE, 5),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _run(program, sizeof(program), &task);

    assert(task.locals[5] != 0u);
    _destroy(&task);
}
