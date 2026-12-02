#include <stdio.h>

#include "utils.h"

int main(int argc, char **argv)
{
    assert(argc == 2);
    FILE *file = fopen(argv[1], "rb");
    assert(file);
    assert(fseek(file, 0, SEEK_END) == 0);
    long size = ftell(file);
    assert(size > 0 && (uint64_t) size <= UINT32_MAX);
    rewind(file);

    uint32_t *program = malloc((size_t) size);
    assert(program);
    assert(fread(program, 1, (size_t) size, file) == (size_t) size);
    assert(fclose(file) == 0);

    vm_task_t task;
    _run(program, (uint32_t) size, &task);
    uint32_t opcode = task.program[task.current_instruction / sizeof(uint32_t)];
    uint32_t result = task.locals[0];
    _destroy(&task);
    free(program);

    if (opcode != VM_OPCODE_RET || result != 42) {
        fprintf(
            stderr, "%s: expected return value 42, got %u at opcode 0x%x\n", argv[1], result, opcode);
        return 1;
    }
    printf("PASS: ORBIT VM ran %s and returned %u\n", argv[1], result);
    return 0;
}
