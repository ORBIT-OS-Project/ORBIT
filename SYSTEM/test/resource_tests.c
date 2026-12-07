#include "libtest.h"
#include "resource_utils.h"
#include <CORE/tasks.h>
#include <CORE/timer.h>
#include <INPUT/input.h>
#include <stdio.h>

static core_status_t _describe_path(vm_task_t *task, const char *path, core_fs_info_t *info)
{
    core_rsrc_request_t request
        = {.op = CORE_RSRC_DESCRIBE, .path = path, .max_bytes = sizeof(*info)};
    core_rsrc_result_t result;
    core_status_t status = core_rsrc_call(task, &request, &result, _scratch());
    if (status == CORE_OK && result.byte_count >= sizeof(*info))
        memcpy(info, result.bytes, sizeof(*info));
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
    *out_size = byte_count;
    return status;
}

TEST("Task arguments can be replaced")
{
    enum { MAIN = 9 };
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
    assert(_describe_path(&task, "task://self/args", &info) == CORE_OK);
    assert(info.child_count == 2);
    assert(_read_path(&task, "task://self/args/0", buffer, sizeof(buffer), &size) == CORE_OK);
    assert(size == 3 && memcmp(buffer, "one", 3) == 0);
    assert(_read_path(&task, "task://self/args/1", buffer, sizeof(buffer), &size) == CORE_OK);
    assert(size == 3 && memcmp(buffer, "two", 3) == 0);
    _destroy(&task);
}

TEST("Resource instructions with out-of-range registers are rejected")
{
    const uint32_t open[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 4, 6, 0),
        INSTRUCTION4(VM_OPCODE_OPEN, 0, 2, 4, 6),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    const uint32_t spawn[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 6, 5, 0),
        INSTRUCTION3(VM_OPCODE_SPAWN, 5, 0, 1),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    assert(!_loads(open, sizeof(open)));
    assert(!_loads(spawn, sizeof(spawn)));
}

TEST("POLL with unknown subscription reports INVALID_ARGUMENT")
{
    enum { MAIN = 9 };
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
    enum { MAIN = 14 };
    const uint32_t program[] = {
        PROGRAM_HEADER_CONSTANTS(MAIN, 20),
        13u,
        UTF8_WORD('f', 'i', 'l', 'e'),
        UTF8_WORD(':', '/', '/', 's'),
        UTF8_WORD('y', 's', 't', 'e'),
        UTF8_WORD('m', 0, 0, 0),
        FUNCTION_HEADER(0, 14, 19, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, VM_CONST_BASE + 4u, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 13, 1),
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
    enum { MAIN = 9 };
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
    enum { MAIN = 9 };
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
    enum { MAIN = 11 };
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
    assert(_describe_path(&task, "task://self/args", &info) == CORE_OK);
    assert(info.child_count == 1);
    assert(_read_path(&task, "task://self/args/0", buffer, sizeof(buffer), &size) == CORE_OK);
    assert(size == 4 && memcmp(buffer, "prog", 4) == 0);
    (void) snprintf(path, sizeof(path), "task://%u/args", task.id);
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
    assert(_describe_path(task, "task://self/args", &info) == CORE_OK);
    assert(info.child_count == 3);
    assert(_read_path(task, "task://self/args/0", buffer, sizeof(buffer), &size) == CORE_OK);
    assert(size == 5 && memcmp(buffer, "child", 5) == 0);
    assert(_read_path(task, "task://self/args/1", buffer, sizeof(buffer), &size) == CORE_OK);
    assert(size == 3 && memcmp(buffer, "one", 3) == 0);
    assert(_read_path(task, "task://self/args/2", buffer, sizeof(buffer), &size) == CORE_OK);
    assert(size == 0);
    (void) snprintf(path, sizeof(path), "task://%u/args", task->id);
    assert(_describe_path(task, path, &info) == CORE_ERROR_NOT_FOUND);
    assert(_describe_path(task, "task://self/resources", &info) == CORE_OK);
    assert(info.kind == CORE_RSRC_KIND_DIRECTORY && info.child_count == 2);
    assert(_read_path(task, "task://self/resources/data", buffer, sizeof(buffer), &size) == CORE_OK);
    assert(size == 4 && memcmp(buffer, "data", 4) == 0);
    assert(
        _read_path(task, "task://self/resources/dir/data", buffer, sizeof(buffer), &size)
        == CORE_OK);
    assert(size == 5 && memcmp(buffer, "world", 5) == 0);
    (void) snprintf(path, sizeof(path), "task://%u/resources", task->id);
    assert(_describe_path(task, path, &info) == CORE_ERROR_NOT_FOUND);
    assert(
        _open_path(task, "task://self/resources/data", CORE_FS_RIGHT_WRITE, &handle)
        == CORE_ERROR_PERMISSION_DENIED);
    assert(handle == CORE_RSRC_INVALID);
}

TEST("SPAWN creates a task from a package handle")
{
    enum { MAIN = 9 };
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
    assert(_create_child(&task, "file://system", CORE_RSRC_KIND_RESOURCE, "child.exe") == CORE_OK);
    assert(
        _write_path(&task, "file://system/child.exe", child_program, sizeof(child_program))
        == CORE_OK);
    assert(_create_child(&task, "file://system", CORE_RSRC_KIND_RESOURCE, "data") == CORE_OK);
    assert(_write_path(&task, "file://system/data", "data", 4) == CORE_OK);
    assert(
        _open_path(&task, "file://system/child.exe", CORE_FS_RIGHT_READ, &package_handle)
        == CORE_OK);
    assert(_open_path(&task, "file://system/data", CORE_FS_RIGHT_READ, &resource_handle) == CORE_OK);

    assert(_create_child(&task, "file://system", CORE_RSRC_KIND_DIRECTORY, "dir") == CORE_OK);
    assert(_create_child(&task, "file://system/dir", CORE_RSRC_KIND_RESOURCE, "data") == CORE_OK);
    assert(_write_path(&task, "file://system/dir/data", "world", 5) == CORE_OK);
    assert(_open_path(&task, "file://system/dir", CORE_FS_RIGHT_READ, &directory_handle) == CORE_OK);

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
    _close_handle(&task, child_handle);
    _close_handle(&task, directory_handle);
    _close_handle(&task, resource_handle);
    _close_handle(&task, package_handle);
    _destroy(&task);
}

TEST("SPAWN instruction creates a task")
{
    enum { MAIN = 16 };
    const uint32_t program[] = {
        PROGRAM_HEADER_CONSTANTS(MAIN, 28),
        23u,
        UTF8_WORD('f', 'i', 'l', 'e'),
        UTF8_WORD(':', '/', '/', 's'),
        UTF8_WORD('y', 's', 't', 'e'),
        UTF8_WORD('m', '/', 'c', 'h'),
        UTF8_WORD('i', 'l', 'd', '.'),
        UTF8_WORD('e', 'x', 'e', 0),
        FUNCTION_HEADER(0, 12, 49, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, VM_CONST_BASE + 4u, 0),
        INSTRUCTION2(VM_OPCODE_MOVIR, 23, 1),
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
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 1, 1, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;

    _init_task_with_tmpfs(program, sizeof(program), &task);
    assert(_create_child(&task, "file://system", CORE_RSRC_KIND_RESOURCE, "child.exe") == CORE_OK);
    assert(
        _write_path(&task, "file://system/child.exe", child_program, sizeof(child_program))
        == CORE_OK);
    vm_run(&task);
    assert(task.locals[5] == 0);
    assert(task.locals[4] != CORE_RSRC_INVALID);
    _destroy(&task);
}

TEST("Timer exposes ticks and frequency through separate operations")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 1, 1, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    const uint8_t expected[] = {2, 0, 0, 0, 1, 0, 0, 0};
    const uint8_t frequency[] = {0xe8, 3, 0, 0};
    const uint8_t unconfigured[sizeof(expected)] = {0};
    vm_task_t task;
    core_rsrc_handle_t handle;
    void *output;
    uint32_t size;

    _init_task(program, sizeof(program), &task);
    assert(
        _open_path(&task, CORE_TIMER_PATH "/child", CORE_FS_RIGHT_READ, &handle)
        == CORE_ERROR_NOT_FOUND);
    assert(
        _open_path(&task, CORE_TIMER_PATH, CORE_FS_RIGHT_WRITE, &handle)
        == CORE_ERROR_PERMISSION_DENIED);
    assert(_open_path(&task, CORE_TIMER_PATH, CORE_FS_RIGHT_READ, &handle) == CORE_OK);

    core_timer_tick(task.core, 1);
    assert(
        _control_handle(
            &task, handle, CORE_TIMER_OP_READ, NULL, 0, sizeof(unconfigured), &output, &size)
        == CORE_OK);
    assert(size == sizeof(unconfigured) && memcmp(output, unconfigured, size) == 0);
    assert(
        _control_handle(
            &task, handle, CORE_TIMER_OP_GET_FREQUENCY, NULL, 0, sizeof(frequency), &output, &size)
        == CORE_OK);
    assert(size == sizeof(frequency) && memcmp(output, unconfigured, size) == 0);

    assert(core_timer_set_frequency(task.core, 0) == CORE_ERROR_INVALID_ARGUMENT);
    assert(core_timer_set_frequency(task.core, 1000) == CORE_OK);
    core_timer_tick(task.core, UINT64_C(0x100000000));
    assert(core_timer_set_frequency(task.core, 1000) == CORE_OK);
    assert(core_timer_set_frequency(task.core, 100) == CORE_ERROR_BUSY);
    core_timer_tick(task.core, 2);

    assert(
        _control_handle(
            &task, handle, CORE_TIMER_OP_READ, NULL, 0, sizeof(expected) - 1, &output, &size)
        == CORE_ERROR_OUT_OF_RANGE);
    assert(
        _control_handle(
            &task, handle, CORE_TIMER_OP_READ, expected, 1, sizeof(expected), &output, &size)
        == CORE_ERROR_INVALID_ARGUMENT);
    for (unsigned i = 0; i < 2; ++i) {
        assert(
            _control_handle(
                &task, handle, CORE_TIMER_OP_READ, NULL, 0, sizeof(expected), &output, &size)
            == CORE_OK);
        assert(size == sizeof(expected) && memcmp(output, expected, size) == 0);
    }
    assert(
        _control_handle(
            &task, handle, CORE_TIMER_OP_GET_FREQUENCY, NULL, 0, sizeof(frequency), &output, &size)
        == CORE_OK);
    assert(size == sizeof(frequency) && memcmp(output, frequency, size) == 0);
    _destroy(&task);
}

static vm_task_t *_timer_task;
static core_rsrc_handle_t _timer_handle;
static core_rsrc_sub_t _timer_wait_sub, _timer_read_sub;

static void _check_timer_read(void)
{
    core_status_t status;
    assert(core_rsrc_wait(_timer_task, &_timer_read_sub, 1, 0, &status) == CORE_OK);
    assert(status == CORE_OK);
    assert(core_rsrc_wait(_timer_task, &_timer_wait_sub, 1, 0, &status) == CORE_OK);
    assert(status == CORE_ERROR_BUSY);
    _wait_hook = NULL;
}

static void _queue_timer_read(void)
{
    core_status_t status;
    const core_rsrc_request_t request
        = {.op = CORE_RSRC_CONTROL, .handle = _timer_handle, .command = CORE_TIMER_OP_READ};
    assert(core_rsrc_wait(_timer_task, &_timer_wait_sub, 1, 0, &status) == CORE_OK);
    assert(status == CORE_ERROR_BUSY);
    assert(core_rsrc_submit(_timer_task, &request, &_timer_read_sub) == CORE_OK);
    _wait_hook = _check_timer_read;
}

TEST("Timer waits use milliseconds and leave other operations runnable")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 1, 1, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    const uint8_t zero[4] = {0};
    const uint8_t duration[4] = {25, 0, 0, 0};
    vm_task_t task;
    void *output;
    uint32_t size;
    core_rsrc_result_t result;

    _init_task(program, sizeof(program), &task);
    _timer_task = &task;
    assert(_open_path(&task, CORE_TIMER_PATH, CORE_FS_RIGHT_READ, &_timer_handle) == CORE_OK);
    _monotonic_ms = 100;
    assert(
        _control_handle(&task, _timer_handle, CORE_TIMER_OP_WAIT, duration, 1, 0, &output, &size)
        == CORE_ERROR_INVALID_ARGUMENT);
    assert(
        _control_handle(&task, _timer_handle, CORE_TIMER_OP_WAIT, zero, sizeof(zero), 0, &output, &size)
        == CORE_OK);
    assert(_monotonic_ms == 100 && size == 0);
    assert(
        _control_handle(
            &task, _timer_handle, CORE_TIMER_OP_WAIT, duration, sizeof(duration), 0, &output, &size)
        == CORE_OK);
    assert(_monotonic_ms == 125 && size == 0);

    const core_rsrc_request_t request
        = {.op = CORE_RSRC_CONTROL,
           .handle = _timer_handle,
           .command = CORE_TIMER_OP_WAIT,
           .bytes = duration,
           .byte_count = sizeof(duration)};
    _defer_workers = true;
    assert(core_rsrc_submit(&task, &request, &_timer_wait_sub) == CORE_OK);
    _wait_hook = _queue_timer_read;
    _run_pending_workers();
    _defer_workers = false;
    assert(_wait_hook == NULL && _monotonic_ms == 150);
    assert(core_rsrc_take(&task, _timer_wait_sub, 0, &result, _scratch()) == CORE_OK);
    assert(result.status == CORE_OK && result.byte_count == 0);
    _destroy(&task);
}

TEST("Raw input devices are available to native clients only")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(9),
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
        PROGRAM_HEADER(9),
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

TEST("Namespace roots list and describe mounted children")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 1, 1, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    core_rsrc_handle_t root;
    core_rsrc_result_t result;
    core_fs_info_t info;

    _init_task_with_tmpfs(program, sizeof(program), &task);
    core_rsrc_request_t desc = {
        .op = CORE_RSRC_DESCRIBE,
        .path = "file://",
        .max_bytes = sizeof(info),
    };
    assert(core_rsrc_call(&task, &desc, &result, _scratch()) == CORE_OK);
    assert(result.byte_count == sizeof(info));
    memcpy(&info, result.bytes, sizeof(info));
    assert(info.kind == CORE_RSRC_KIND_DIRECTORY && info.child_count == 1);

    assert(_open_path(&task, "file://", CORE_FS_RIGHT_LIST, &root) == CORE_OK);
    core_rsrc_request_t list = {
        .op = CORE_RSRC_LIST,
        .handle = root,
        .cursor = 0,
        .max_bytes = 64,
    };
    assert(core_rsrc_call(&task, &list, &result, _scratch()) == CORE_OK);
    assert(result.byte_count == 8u + 6u);
    uint32_t entry_size = 0, kind = 0;
    memcpy(&entry_size, result.bytes, 4u);
    memcpy(&kind, (const uint8_t *) result.bytes + 4u, 4u);
    assert(entry_size == 14u && kind == CORE_RSRC_KIND_DIRECTORY);
    assert(memcmp((const uint8_t *) result.bytes + 8u, "system", 6u) == 0);
    _destroy(&task);
}
