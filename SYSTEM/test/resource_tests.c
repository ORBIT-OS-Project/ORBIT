#include "libtest.h"
#include "resource_utils.h"
#include <CORE/tasks.h>
#include <INPUT/input.h>
#include <stdio.h>

static core_status_t _describe_path(vm_task_t *task, const char *path, core_fs_info_t *info)
{
    core_rsrc_request_t request
        = {.op = CORE_RSRC_DESCRIBE, .path = path, .max_bytes = sizeof(*info)};
    core_rsrc_result_t result;
    core_status_t status = core_rsrc_call(task, &request, &result);
    if (status == CORE_OK && result.byte_count >= sizeof(*info))
        memcpy(info, result.bytes, sizeof(*info));
    core_free(result.bytes);
    return status;
}

static core_status_t _read_path(
    vm_task_t *task, const char *path, void *buffer, uint32_t capacity, uint32_t *out_size)
{
    uint8_t input[12];
    uint64_t offset = 0;
    uint32_t count = capacity;
    core_rsrc_handle_t handle;
    void *bytes = NULL;
    uint32_t byte_count = 0;
    core_status_t status = _open_path(task, path, CORE_FS_RIGHT_READ, &handle);
    if (status != CORE_OK)
        return status;
    memcpy(input, &offset, sizeof(offset));
    memcpy(input + sizeof(offset), &count, sizeof(count));
    status = _control_handle(
        task, handle, CORE_FS_OP_READ, input, sizeof(input), capacity, &bytes, &byte_count);
    _close_handle(task, handle);
    if (status == CORE_OK && byte_count != 0)
        memcpy(buffer, bytes, byte_count);
    core_free(bytes);
    *out_size = byte_count;
    return status;
}

TEST("Task arguments can be replaced")
{
    enum { MAIN = 8 };
    const uint32_t program[] = {
        PROGRAM_HEADER(MAIN),
        FUNCTION_HEADER(0, 1, 1, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    core_task_arg_t args[] = {{"one", 3}, {"two", 3}};
    core_fs_info_t info;
    vm_task_t task;
    uint8_t buffer[8];
    uint32_t size = 0;

    _init_task(program, sizeof(program), &task);
    assert(core_task_set_args(&task, args, 2) == CORE_OK);
    assert(_describe_path(&task, "/task/self/args", &info) == CORE_OK);
    assert(info.child_count == 2);
    assert(_read_path(&task, "/task/self/args/0", buffer, sizeof(buffer), &size) == CORE_OK);
    assert(size == 3 && memcmp(buffer, "one", 3) == 0);
    assert(_read_path(&task, "/task/self/args/1", buffer, sizeof(buffer), &size) == CORE_OK);
    assert(size == 3 && memcmp(buffer, "two", 3) == 0);
    _destroy(&task);
}

TEST("Resource instructions with out-of-range registers are rejected")
{
    const uint32_t open[] = {
        PROGRAM_HEADER(8),
        FUNCTION_HEADER(0, 4, 6, 0),
        INSTRUCTION4(VM_OPCODE_OPEN, 0, 2, 4, 6),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    const uint32_t spawn[] = {
        PROGRAM_HEADER(8),
        FUNCTION_HEADER(0, 6, 5, 0),
        INSTRUCTION3(VM_OPCODE_SPAWN, 5, 0, 1),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    assert(!_loads(open, sizeof(open)));
    assert(!_loads(spawn, sizeof(spawn)));
}

TEST("POLL with unknown subscription reports INVALID_ARGUMENT")
{
    enum { MAIN = 8 };
    const uint32_t program[] = {
        PROGRAM_HEADER(MAIN),
        FUNCTION_HEADER(0, 6, 7, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 999, 0),
        INSTRUCTION2(VM_OPCODE_POLL, 0, 2),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _init_task_with_tmpfs(program, sizeof(program), &task);
    vm_run(&task);
    assert(task.locals[2] == (uint32_t) CORE_ERROR_INVALID_ARGUMENT);
    _destroy(&task);
}

TEST("REQUEST with zero rights reports INVALID_ARGUMENT")
{
    enum { MAIN = 13 };
    const uint32_t program[] = {
        PROGRAM_HEADER_CONSTANTS(MAIN, 20),
        16u,
        UTF8_WORD('/', 'f', 'i', 'l'),
        UTF8_WORD('e', '/', 's', 'y'),
        UTF8_WORD('s', 't', 'e', 'm'),
        UTF8_WORD('/', 't', 'm', 'p'),
        FUNCTION_HEADER(0, 14, 19, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, VM_CONST_BASE + 4u, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 16, 1),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0, 4),
        INSTRUCTION2(VM_OPCODE_MOVIR, 1, 6),
        INSTRUCTION5(VM_OPCODE_REQUEST, 0, 4, 6, 8, 10),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _init_task_with_tmpfs(program, sizeof(program), &task);
    vm_run(&task);
    assert(task.locals[8] == CORE_RSRC_INVALID);
    assert(task.locals[10] == (uint32_t) CORE_ERROR_INVALID_ARGUMENT);
    _destroy(&task);
}

TEST("WAIT validates its pointer arguments")
{
    enum { MAIN = 8 };
    const uint32_t program[] = {
        PROGRAM_HEADER(MAIN),
        FUNCTION_HEADER(0, 16, 19, 0),
        INSTRUCTION2(VM_OPCODE_ALLOCI, 8, 0),
        INSTRUCTION2(VM_OPCODE_ALLOCI, 8, 4),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0, 8),
        INSTRUCTION2(VM_OPCODE_MOVIR, 1, 10),
        INSTRUCTION5(VM_OPCODE_WAIT, 0, 8, 10, 4, 12),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _init_task_with_tmpfs(program, sizeof(program), &task);
    vm_run(&task);
    assert(task.locals[12] == (uint32_t) CORE_ERROR_INVALID_ARGUMENT);
    _destroy(&task);
}

TEST("RESULT with unknown subscription reports INVALID_ARGUMENT")
{
    enum { MAIN = 8 };
    const uint32_t program[] = {
        PROGRAM_HEADER(MAIN),
        FUNCTION_HEADER(0, 10, 14, 0),
        INSTRUCTION2(VM_OPCODE_ALLOCI, 16, 2),
        INSTRUCTION2(VM_OPCODE_MOVIR, 16, 3),
        INSTRUCTION2(VM_OPCODE_MOVIR, 999, 0),
        INSTRUCTION3(VM_OPCODE_RESULT, 0, 2, 6),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    _init_task_with_tmpfs(program, sizeof(program), &task);
    vm_run(&task);
    assert(task.locals[6] == (uint32_t) CORE_ERROR_INVALID_ARGUMENT);
    _destroy(&task);
}

TEST("Task arguments are private and readable")
{
    enum { MAIN = 10 };
    const uint32_t program[] = {
        PROGRAM_HEADER_CONSTANTS(MAIN, 8),
        4u,
        UTF8_WORD('p', 'r', 'o', 'g'),
        FUNCTION_HEADER(0, 1, 1, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    core_fs_info_t info;
    vm_task_t task;
    char path[64];
    uint8_t buffer[8];
    uint32_t size = 0;

    _init_task(program, sizeof(program), &task);
    assert(_describe_path(&task, "/task/self/args", &info) == CORE_OK);
    assert(info.child_count == 1);
    assert(_read_path(&task, "/task/self/args/0", buffer, sizeof(buffer), &size) == CORE_OK);
    assert(size == 4 && memcmp(buffer, "prog", 4) == 0);
    (void) snprintf(path, sizeof(path), "/task/%u/args", task.id);
    assert(_describe_path(&task, path, &info) == CORE_ERROR_NOT_FOUND);

    _destroy(&task);
}

static void _check_spawned(void *context)
{
    vm_task_t *task = context;
    core_fs_info_t info;
    core_rsrc_handle_t handle = CORE_RSRC_INVALID;
    uint8_t buffer[8];
    uint32_t size;
    char path[64];
    assert(_describe_path(task, "/task/self/args", &info) == CORE_OK);
    assert(info.child_count == 3);
    assert(_read_path(task, "/task/self/args/0", buffer, sizeof(buffer), &size) == CORE_OK);
    assert(size == 5 && memcmp(buffer, "child", 5) == 0);
    assert(_read_path(task, "/task/self/args/1", buffer, sizeof(buffer), &size) == CORE_OK);
    assert(size == 3 && memcmp(buffer, "one", 3) == 0);
    assert(_read_path(task, "/task/self/args/2", buffer, sizeof(buffer), &size) == CORE_OK);
    assert(size == 0);
    (void) snprintf(path, sizeof(path), "/task/%u/args", task->id);
    assert(_describe_path(task, path, &info) == CORE_ERROR_NOT_FOUND);
    assert(_describe_path(task, "/task/self/resources", &info) == CORE_OK);
    assert(info.kind == CORE_RSRC_KIND_DIRECTORY && info.child_count == 2);
    assert(_read_path(task, "/task/self/resources/data", buffer, sizeof(buffer), &size) == CORE_OK);
    assert(size == 4 && memcmp(buffer, "data", 4) == 0);
    assert(
        _read_path(task, "/task/self/resources/dir/data", buffer, sizeof(buffer), &size) == CORE_OK);
    assert(size == 5 && memcmp(buffer, "world", 5) == 0);
    (void) snprintf(path, sizeof(path), "/task/%u/resources", task->id);
    assert(_describe_path(task, path, &info) == CORE_ERROR_NOT_FOUND);
    assert(
        _open_path(task, "/task/self/resources/data", CORE_FS_RIGHT_WRITE, &handle)
        == CORE_ERROR_PERMISSION_DENIED);
    assert(handle == CORE_RSRC_INVALID);
}

TEST("SPAWN creates a task from a package handle")
{
    enum { MAIN = 8 };
    const uint32_t child_program[] = {
        PROGRAM_HEADER(MAIN),
        FUNCTION_HEADER(0, 1, 1, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    uint8_t request[128];
    uint32_t offset = 0;
    core_rsrc_handle_t package_handle = CORE_RSRC_INVALID;
    core_rsrc_handle_t resource_handle = CORE_RSRC_INVALID;
    core_rsrc_handle_t child_handle = CORE_RSRC_INVALID;
    core_rsrc_handle_t directory_handle = CORE_RSRC_INVALID;
    vm_task_t task;
    void *result = NULL;
    uint32_t result_size = 0;
    uint32_t i;

    _init_task_with_tmpfs(child_program, sizeof(child_program), &task);
    assert(_create_child(&task, "/file/system", CORE_RSRC_KIND_RESOURCE, "child.exe") == CORE_OK);
    assert(
        _write_path(&task, "/file/system/child.exe", child_program, sizeof(child_program))
        == CORE_OK);
    assert(_create_child(&task, "/file/system", CORE_RSRC_KIND_RESOURCE, "data") == CORE_OK);
    assert(_write_path(&task, "/file/system/data", "data", 4) == CORE_OK);
    assert(
        _open_path(&task, "/file/system/child.exe", CORE_FS_RIGHT_READ, &package_handle) == CORE_OK);
    assert(_open_path(&task, "/file/system/data", CORE_FS_RIGHT_READ, &resource_handle) == CORE_OK);

    assert(_create_child(&task, "/file/system", CORE_RSRC_KIND_DIRECTORY, "dir") == CORE_OK);
    assert(_create_child(&task, "/file/system/dir", CORE_RSRC_KIND_RESOURCE, "data") == CORE_OK);
    assert(_write_path(&task, "/file/system/dir/data", "world", 5) == CORE_OK);
    assert(_open_path(&task, "/file/system/dir", CORE_FS_RIGHT_READ, &directory_handle) == CORE_OK);

    _put_word(request, &offset, package_handle);
    _put_word(request, &offset, 3u);
    _put_word(request, &offset, 2u);
    _put_word(request, &offset, 5u);
    memcpy(request + offset, "child", 5u);
    offset += 5u;
    _put_word(request, &offset, 3u);
    memcpy(request + offset, "one", 3u);
    offset += 3u;
    _put_word(request, &offset, 0u);
    _put_word(request, &offset, 4u);
    _put_word(request, &offset, CORE_FS_RIGHT_READ);
    _put_word(request, &offset, resource_handle);
    memcpy(request + offset, "data", 4u);
    offset += 4u;
    _put_word(request, &offset, 3u);
    _put_word(request, &offset, CORE_FS_RIGHT_READ);
    _put_word(request, &offset, directory_handle);
    memcpy(request + offset, "dir", 3u);
    offset += 3u;

    for (i = 0; i < offset; i++) {
        assert(
            core_task_spawn_request(&task, request, i, &child_handle)
            == CORE_ERROR_INVALID_ARGUMENT);
        assert(child_handle == CORE_RSRC_INVALID);
    }
    request[offset] = 0;
    assert(
        core_task_spawn_request(&task, request, offset + 1u, &child_handle)
        == CORE_ERROR_INVALID_ARGUMENT);
    request[offset - 1u] = '/';
    assert(
        core_task_spawn_request(&task, request, offset, &child_handle)
        == CORE_ERROR_INVALID_ARGUMENT);
    request[offset - 1u] = 0;
    assert(
        core_task_spawn_request(&task, request, offset, &child_handle)
        == CORE_ERROR_INVALID_ARGUMENT);
    request[offset - 1u] = 'r';

    _worker_start = _check_spawned;
    assert(core_task_spawn_request(&task, request, offset, &child_handle) == CORE_OK);
    _worker_start = NULL;
    assert(child_handle != CORE_RSRC_INVALID);
    assert(
        _control_handle(&task, child_handle, CORE_TASK_OP_WAIT, NULL, 0, 0, &result, &result_size)
        == CORE_OK);
    core_free(result);
    _close_handle(&task, child_handle);
    _close_handle(&task, directory_handle);
    _close_handle(&task, resource_handle);
    _close_handle(&task, package_handle);
    _destroy(&task);
}

TEST("SPAWN instruction creates a task")
{
    enum { MAIN = 15 };
    const uint32_t program[] = {
        PROGRAM_HEADER_CONSTANTS(MAIN, 28),
        22u,
        UTF8_WORD('/', 'f', 'i', 'l'),
        UTF8_WORD('e', '/', 's', 'y'),
        UTF8_WORD('s', 't', 'e', 'm'),
        UTF8_WORD('/', 'c', 'h', 'i'),
        UTF8_WORD('l', 'd', '.', 'e'),
        UTF8_WORD('x', 'e', 0, 0),
        FUNCTION_HEADER(0, 12, 49, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, VM_CONST_BASE + 4u, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 22, 1),
        INSTRUCTION2(VM_OPCODE_MOVIR, CORE_FS_RIGHT_READ, 4),
        INSTRUCTION4(VM_OPCODE_OPENS, 0, 4, 5, 6),
        INSTRUCTION2(VM_OPCODE_ALLOCI, 12, 8),
        INSTRUCTION2(VM_OPCODE_MOVIR, 12, 9),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0, 0),
        INSTRUCTION3(VM_OPCODE_OWAT, 8, 0, 5),
        INSTRUCTION2(VM_OPCODE_MOVIR, 0, 2),
        INSTRUCTION2(VM_OPCODE_MOVIR, 4, 0),
        INSTRUCTION3(VM_OPCODE_OWAT, 8, 0, 2),
        INSTRUCTION2(VM_OPCODE_MOVIR, 8, 0),
        INSTRUCTION3(VM_OPCODE_OWAT, 8, 0, 2),
        INSTRUCTION3(VM_OPCODE_SPAWN, 8, 4, 5),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    const uint32_t child_program[] = {
        PROGRAM_HEADER(8),
        FUNCTION_HEADER(0, 1, 1, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;

    _init_task_with_tmpfs(program, sizeof(program), &task);
    assert(_create_child(&task, "/file/system", CORE_RSRC_KIND_RESOURCE, "child.exe") == CORE_OK);
    assert(
        _write_path(&task, "/file/system/child.exe", child_program, sizeof(child_program))
        == CORE_OK);
    vm_run(&task);
    assert(task.locals[5] == 0);
    assert(task.locals[4] != CORE_RSRC_INVALID);
    _destroy(&task);
}

TEST("Raw input devices are available to native clients only")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(8),
        FUNCTION_HEADER(0, 1, 1, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    core_rsrc_handle_t keyboard, mouse, handle;
    _init_task(program, sizeof(program), &task);
    assert(input_init(task.core) == CORE_OK);
    vm_task_t driver = {.core = task.core};
    assert(core_rsrc_task_init(&driver) == CORE_OK);
    assert(_open_path(&driver, INPUT_KEYBOARD_PATH, 1, &keyboard) == CORE_OK);
    assert(_open_path(&driver, INPUT_MOUSE_PATH, 1, &mouse) == CORE_OK);
    assert(_open_path(&task, INPUT_KEYBOARD_PATH, 1, &handle) == CORE_ERROR_PERMISSION_DENIED);
    assert(_open_path(&task, INPUT_MOUSE_PATH, 1, &handle) == CORE_ERROR_PERMISSION_DENIED);
    assert(input_send_key(&driver, keyboard, 'a', true));
    assert(input_send_mouse(&driver, mouse, 2, 1, true));
    core_rsrc_task_destroy(&driver);
    _destroy(&task);
}

TEST("Input writes wake the reading task until it exits")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(8),
        FUNCTION_HEADER(0, 1, 1, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    core_rsrc_handle_t driver_keyboard, reader_keyboard;
    void *output;
    uint32_t size;
    _init_task(program, sizeof(program), &task);
    assert(input_init(task.core) == CORE_OK);
    vm_task_t driver = {.core = task.core}, reader = {.core = task.core};
    assert(core_rsrc_task_init(&driver) == CORE_OK);
    assert(core_rsrc_task_init(&reader) == CORE_OK);
    assert(_open_path(&driver, INPUT_KEYBOARD_PATH, 1, &driver_keyboard) == CORE_OK);
    assert(_open_path(&reader, INPUT_KEYBOARD_PATH, 1, &reader_keyboard) == CORE_OK);
    assert(
        _control_handle(&reader, reader_keyboard, INPUT_OP_READ, NULL, 0, UINT32_MAX, &output, &size)
        == CORE_OK);
    assert(size == 0 && _blocks(&reader));
    assert(input_send_key(&driver, driver_keyboard, 'a', true));
    assert(!_blocks(&reader) && _blocks(&reader));
    core_rsrc_task_destroy(&reader);
    assert(input_send_key(&driver, driver_keyboard, 'b', true));
    core_rsrc_task_destroy(&driver);
    _destroy(&task);
}
