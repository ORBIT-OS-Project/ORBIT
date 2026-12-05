#include "../src/GUI/internal.h"
#include "libtest.h"
#include "resource_utils.h"

TEST("Surface creation, description and close")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 1, 1, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    gui_surface_info_t info = {0, 500, GUI_SURFACE_RESIZABLE};
    core_rsrc_handle_t root, surface, events;
    core_rsrc_result_t result;
    core_rsrc_request_t describe = {
        .op = CORE_RSRC_DESCRIBE,
        .path = "surface://0",
        .max_bytes = sizeof(info),
    };
    void *output;
    uint32_t size;

    _init_task(program, sizeof(program), &task);
    assert(gui_surface_mount(&task, 240, 160) == CORE_OK);
    assert(
        _open_path(&task, "surface://", GUI_SURFACE_RIGHT_EDIT, &root)
        == CORE_ERROR_PERMISSION_DENIED);
    assert(_open_path(&task, "surface://", GUI_SURFACE_RIGHT_CREATE, &root) == CORE_OK);
    assert(
        _control_handle(
            &task,
            root,
            GUI_SURFACE_OP_CREATE,
            &info,
            sizeof(info),
            sizeof("surface://0") - 2u,
            &output,
            &size)
        == CORE_ERROR_OUT_OF_RANGE);
    info.flags = UINT32_MAX;
    assert(
        _control_handle(&task, root, GUI_SURFACE_OP_CREATE, &info, sizeof(info), 32, &output, &size)
        == CORE_ERROR_INVALID_ARGUMENT);
    info.flags = GUI_SURFACE_RESIZABLE;
    assert(
        _control_handle(&task, root, GUI_SURFACE_OP_CREATE, &info, sizeof(info), 32, &output, &size)
        == CORE_OK);
    assert(size == sizeof("surface://0") - 1u && memcmp(output, "surface://0", size) == 0);
    assert(core_rsrc_call(&task, &describe, &result, _scratch()) == CORE_OK);
    assert(result.byte_count == sizeof(info));
    memcpy(&info, result.bytes, sizeof(info));
    assert(info.width > 0 && info.height > 0 && (info.flags & GUI_SURFACE_RESIZABLE) != 0);
    assert(_open_path(&task, "surface://0", GUI_SURFACE_RIGHT_EVENTS, &events) == CORE_OK);
    assert(_open_path(&task, "surface://0", GUI_SURFACE_RIGHT_EDIT, &surface) == CORE_OK);
    assert(_close_handle(&task, surface) == CORE_OK);
    assert(_open_path(&task, "surface://0", GUI_SURFACE_RIGHT_EDIT, &surface) == CORE_OK);
    assert(
        _control_handle(&task, events, GUI_SURFACE_OP_REQUEST_CLOSE, NULL, 0, 0, &output, &size)
        == CORE_ERROR_PERMISSION_DENIED);
    assert(
        _control_handle(
            &task, surface, GUI_SURFACE_OP_REQUEST_CLOSE, &info, sizeof(info), 0, &output, &size)
        == CORE_ERROR_INVALID_ARGUMENT);
    assert(
        _control_handle(&task, surface, GUI_SURFACE_OP_REQUEST_CLOSE, NULL, 0, 0, &output, &size)
        == CORE_OK);
    assert(
        _control_handle(&task, surface, GUI_SURFACE_OP_REQUEST_CLOSE, NULL, 0, 0, &output, &size)
        == CORE_ERROR_BAD_HANDLE);
    assert(
        _control_handle(&task, root, GUI_SURFACE_OP_CREATE, &info, sizeof(info), 32, &output, &size)
        == CORE_OK);
    assert(
        _open_path(&task, "surface://0", GUI_SURFACE_RIGHT_EDIT, &surface) == CORE_ERROR_NOT_FOUND);
    _destroy(&task);
}

static vm_task_t *_surface_parent;

static void _check_spawned_surface(void *context)
{
    vm_task_t *task = context;
    core_rsrc_handle_t handle;
    vm_run(_surface_parent);
    assert(
        _open_path(task, "surface://0", GUI_SURFACE_RIGHT_EDIT, &handle)
        == CORE_ERROR_PERMISSION_DENIED);
    assert(
        _open_path(task, "task://self/resources/surface", GUI_SURFACE_RIGHT_EVENTS, &handle)
        == CORE_ERROR_PERMISSION_DENIED);
    assert(
        _open_path(task, "task://self/resources/surface", GUI_SURFACE_RIGHT_EDIT, &handle)
        == CORE_OK);
}

TEST("A surface survives its creator until the last holder exits")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 1, 1, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    uint8_t request[12u + 12u + 7u];
    uint32_t offset = 0, size;
    const gui_surface_info_t info = {0};
    core_rsrc_handle_t root, surface, package, child;
    vm_task_t task;
    void *output;

    _init_task_with_tmpfs(program, sizeof(program), &task);
    assert(_create_child(&task, "file://system", CORE_RSRC_KIND_RESOURCE, "child.exe") == CORE_OK);
    assert(_write_path(&task, "file://system/child.exe", program, sizeof(program)) == CORE_OK);
    assert(_open_path(&task, "file://system/child.exe", CORE_FS_RIGHT_READ, &package) == CORE_OK);
    assert(gui_surface_mount(&task, 240, 160) == CORE_OK);
    assert(_open_path(&task, "surface://", GUI_SURFACE_RIGHT_CREATE, &root) == CORE_OK);
    assert(
        _control_handle(&task, root, GUI_SURFACE_OP_CREATE, &info, sizeof(info), 32, &output, &size)
        == CORE_OK);
    assert(_open_path(&task, "surface://0", GUI_SURFACE_RIGHT_EDIT, &surface) == CORE_OK);
    _put_word(request, &offset, package);
    _put_word(request, &offset, 0);
    _put_word(request, &offset, 1);
    _put_word(request, &offset, 7);
    _put_word(request, &offset, GUI_SURFACE_RIGHT_EDIT | GUI_SURFACE_RIGHT_EVENTS);
    _put_word(request, &offset, surface);
    memcpy(request + offset, "surface", 7);

    _surface_parent = &task;
    _worker_start = _check_spawned_surface;
    assert(core_task_spawn_request(&task, request, sizeof(request), &child) == CORE_OK);
    _worker_start = NULL;
    assert(
        _open_path(&task, "surface://0", GUI_SURFACE_RIGHT_EDIT, &surface) == CORE_ERROR_NOT_FOUND);
    _destroy(&task);
}

static gui_surface_info_t _describe_surface(vm_task_t *task, const char *path)
{
    gui_surface_info_t info;
    core_rsrc_result_t result;
    core_rsrc_request_t request
        = {.op = CORE_RSRC_DESCRIBE, .path = path, .max_bytes = sizeof(info)};
    assert(core_rsrc_call(task, &request, &result, _scratch()) == CORE_OK);
    assert(result.byte_count == sizeof(info));
    memcpy(&info, result.bytes, sizeof(info));
    return info;
}

TEST("Surface presentation and compositor close requests are visible to the owner")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 1, 1, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    vm_task_t task;
    core_rsrc_handle_t root, surface;
    void *output;
    uint32_t size;

    _init_task(program, sizeof(program), &task);
    vm_task_t compositor = {.core = task.core};
    assert(gui_surface_mount(&task, 240, 160) == CORE_OK);
    assert(_open_path(&task, "surface://", GUI_SURFACE_RIGHT_CREATE, &root) == CORE_OK);
    for (unsigned i = 0; i < 2; ++i) {
        gui_surface_info_t create = {100, 60, i == 0 ? GUI_SURFACE_RESIZABLE : 0};
        assert(
            _control_handle(
                &task, root, GUI_SURFACE_OP_CREATE, &create, sizeof(create), 32, &output, &size)
            == CORE_OK);
    }

    gfx_rect_t viewport = {5, 25, 100, 60};
    gui_surface_present(task.core, 0, viewport, GUI_SURFACE_VISIBLE | GUI_SURFACE_FOCUSED);
    gui_surface_present(task.core, 1, viewport, GUI_SURFACE_VISIBLE);
    gui_surface_info_t info = _describe_surface(&task, "surface://0");
    assert(info.flags == (GUI_SURFACE_VISIBLE | GUI_SURFACE_FOCUSED | GUI_SURFACE_RESIZABLE));

    viewport.width = 120;
    gui_surface_present(task.core, 0, viewport, GUI_SURFACE_VISIBLE);
    gui_surface_present(task.core, 1, viewport, GUI_SURFACE_VISIBLE | GUI_SURFACE_FOCUSED);
    info = _describe_surface(&task, "surface://0");
    assert(info.width == 120 && info.flags == (GUI_SURFACE_VISIBLE | GUI_SURFACE_RESIZABLE));
    info = _describe_surface(&task, "surface://1");
    assert(info.width == 100 && info.flags == (GUI_SURFACE_VISIBLE | GUI_SURFACE_FOCUSED));
    gui_surface_present(task.core, 1, viewport, 0);
    assert(_describe_surface(&task, "surface://1").flags == 0);

    assert(_open_path(&task, "surface://0", GUI_SURFACE_RIGHT_EDIT, &surface) == CORE_OK);
    gui_surface_request_close(&compositor, 0, 100);
    gui_surface_present(task.core, 0, viewport, GUI_SURFACE_VISIBLE | GUI_SURFACE_FOCUSED);
    assert((_describe_surface(&task, "surface://0").flags & GUI_SURFACE_CLOSE_REQUESTED) != 0);
    assert(
        _control_handle(&task, surface, GUI_SURFACE_OP_REQUEST_CLOSE, NULL, 0, 0, &output, &size)
        == CORE_OK);
    assert(
        _open_path(&task, "surface://0", GUI_SURFACE_RIGHT_EDIT, &surface) == CORE_ERROR_NOT_FOUND);

    assert(_open_path(&task, "surface://1", GUI_SURFACE_RIGHT_EDIT, &surface) == CORE_OK);
    gui_surface_request_close(&compositor, 1, 200);
    gui_surface_expire(task.core, 201);
    assert(_describe_surface(&task, "surface://1").flags == GUI_SURFACE_CLOSE_REQUESTED);
    gui_surface_request_close(&compositor, 1, 10100);
    gui_surface_expire(task.core, 10100);
    assert(
        _control_handle(&task, surface, GUI_SURFACE_OP_REQUEST_CLOSE, NULL, 0, 0, &output, &size)
        == CORE_ERROR_BAD_HANDLE);
    _destroy(&task);
}

static vm_task_t *_reading_task;
static core_rsrc_handle_t _reading_handle;
static bool _force_close;

static void _resolve_read(void)
{
    void *output;
    uint32_t size;
    _wait_hook = NULL;
    assert(
        _control_handle(
            _reading_task,
            _reading_handle,
            GUI_SURFACE_OP_READ_EVENTS,
            NULL,
            0,
            sizeof(ogd_event_t),
            &output,
            &size)
        == CORE_ERROR_BUSY);
    vm_task_t compositor = {.core = _reading_task->core};
    gui_surface_request_close(&compositor, 0, 0);
    if (_force_close)
        gui_surface_expire(compositor.core, UINT64_MAX);
}

TEST("A waiting surface read wakes for close state or destruction")
{
    const uint32_t program[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 1, 1, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    for (unsigned i = 0; i < 2; ++i) {
        vm_task_t task;
        core_rsrc_handle_t root;
        void *output;
        uint32_t size;
        const gui_surface_info_t info = {100, 60, 0};
        _init_task(program, sizeof(program), &task);
        assert(gui_surface_mount(&task, 240, 160) == CORE_OK);
        assert(_open_path(&task, "surface://", GUI_SURFACE_RIGHT_CREATE, &root) == CORE_OK);
        assert(
            _control_handle(&task, root, GUI_SURFACE_OP_CREATE, &info, sizeof(info), 32, &output, &size)
            == CORE_OK);
        assert(
            _open_path(&task, "surface://0", GUI_SURFACE_RIGHT_EVENTS, &_reading_handle) == CORE_OK);
        assert(
            _control_handle(
                &task,
                _reading_handle,
                GUI_SURFACE_OP_READ_EVENTS,
                NULL,
                0,
                sizeof(ogd_event_t) - 1u,
                &output,
                &size)
            == CORE_ERROR_OUT_OF_RANGE);
        _reading_task = &task;
        _force_close = i != 0;
        _wait_hook = _resolve_read;
        core_status_t status = _control_handle(
            &task,
            _reading_handle,
            GUI_SURFACE_OP_READ_EVENTS,
            NULL,
            0,
            sizeof(ogd_event_t),
            &output,
            &size);
        if (_force_close)
            assert(status == CORE_ERROR_BAD_HANDLE);
        else {
            ogd_event_t event;
            memset(&event, 0, sizeof(event));
            event.type = OGD_EVENT_STATE;
            event.data.state = (ogd_state_event_t){100, 60, GUI_SURFACE_CLOSE_REQUESTED};
            assert(
                status == CORE_OK && size == sizeof(event)
                && memcmp(output, &event, sizeof(event)) == 0);
        }
        _destroy(&task);
    }
}

static core_rsrc_sub_t _submit_read(vm_task_t *task, core_rsrc_handle_t handle)
{
    core_rsrc_request_t request
        = {.op = CORE_RSRC_CONTROL, .handle = handle, .command = GUI_SURFACE_OP_READ_EVENTS};
    core_rsrc_sub_t sub;
    assert(core_rsrc_submit(task, &request, &sub) == CORE_OK);
    _run_pending_workers();
    return sub;
}

static core_status_t _poll_read(vm_task_t *task, core_rsrc_sub_t sub)
{
    core_status_t status;
    assert(core_rsrc_wait(task, &sub, 1, 0, &status) == CORE_OK);
    return status;
}

static void _open_surface(vm_task_t *task, core_rsrc_handle_t *root, core_rsrc_handle_t *events)
{
    const uint32_t program[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 1, 1, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    const gui_surface_info_t info = {100, 60, 0};
    void *output;
    uint32_t size;
    _init_task(program, sizeof(program), task);
    assert(gui_surface_mount(task, 240, 160) == CORE_OK);
    assert(_open_path(task, "surface://", GUI_SURFACE_RIGHT_CREATE, root) == CORE_OK);
    assert(
        _control_handle(task, *root, GUI_SURFACE_OP_CREATE, &info, sizeof(info), 32, &output, &size)
        == CORE_OK);
    assert(_open_path(task, "surface://0", GUI_SURFACE_RIGHT_EVENTS, events) == CORE_OK);
}

TEST("A submitted surface read parks its worker until an event or task exit")
{
    vm_task_t task;
    core_rsrc_handle_t root, events;
    core_rsrc_result_t result;
    ogd_event_t state;
    memset(&state, 0, sizeof(state));
    state.type = OGD_EVENT_STATE;
    state.data.state = (ogd_state_event_t){100, 60, GUI_SURFACE_VISIBLE};
    _open_surface(&task, &root, &events);
    _defer_workers = true;

    core_rsrc_sub_t sub = _submit_read(&task, events);
    assert(_poll_read(&task, sub) == CORE_ERROR_BUSY && _pending_worker_count == 0);
    gui_surface_present(task.core, 0, (gfx_rect_t){0, 0, 100, 60}, GUI_SURFACE_VISIBLE);
    assert(_pending_worker_count == 1);
    assert(!_blocks(&task) && _blocks(&task));
    _run_pending_workers();
    assert(!_blocks(&task));
    assert(_poll_read(&task, sub) == CORE_OK);
    assert(core_rsrc_take(&task, sub, sizeof(state), &result, _scratch()) == CORE_OK);
    assert(result.byte_count == sizeof(state) && memcmp(result.bytes, &state, sizeof(state)) == 0);

    sub = _submit_read(&task, events);
    assert(_poll_read(&task, sub) == CORE_ERROR_BUSY);
    _defer_workers = false;
    _destroy(&task);
}

TEST("Unmounting surfaces wakes readers and invalidates handles")
{
    vm_task_t task;
    core_rsrc_handle_t root, events;
    core_rsrc_result_t result;
    const gui_surface_info_t info = {0};
    void *output;
    uint32_t size;
    _open_surface(&task, &root, &events);
    _defer_workers = true;

    core_rsrc_sub_t sub = _submit_read(&task, events);
    gui_surface_unmount(task.core);
    _run_pending_workers();
    assert(_poll_read(&task, sub) == CORE_ERROR_BAD_HANDLE);
    assert(core_rsrc_take(&task, sub, 0, &result, _scratch()) == CORE_OK);
    assert(result.status == CORE_ERROR_BAD_HANDLE);
    assert(
        _control_handle(&task, root, GUI_SURFACE_OP_CREATE, &info, sizeof(info), 32, &output, &size)
        == CORE_ERROR_BAD_HANDLE);
    assert(_open_path(&task, "surface://", GUI_SURFACE_RIGHT_CREATE, &root) == CORE_ERROR_NOT_FOUND);
    assert(gui_surface_mount(&task, 240, 160) == CORE_OK);
    assert(
        _open_path(&task, "surface://0", GUI_SURFACE_RIGHT_EVENTS, &events) == CORE_ERROR_NOT_FOUND);
    _defer_workers = false;
    _destroy(&task);
}

TEST("Surface changes wake the compositor until the next close deadline")
{
    vm_task_t task;
    core_rsrc_handle_t root, events;
    _open_surface(&task, &root, &events);
    vm_task_t compositor = {.core = task.core};

    assert(!_blocks(&task) && _blocks(&task));
    gui_surface_present(task.core, 0, (gfx_rect_t){0, 0, 100, 60}, GUI_SURFACE_VISIBLE);
    assert(!_blocks(&task) && _blocks(&task));
    assert(gui_surface_expire(task.core, 0) == UINT64_MAX);
    gui_surface_request_close(&compositor, 0, 100);
    assert(!_blocks(&task));
    assert(gui_surface_expire(task.core, 200) == 1600);
    assert(gui_surface_expire(task.core, 1600) == UINT64_MAX);
    assert(!_blocks(&task));
    assert(
        _open_path(&task, "surface://0", GUI_SURFACE_RIGHT_EVENTS, &events) == CORE_ERROR_NOT_FOUND);
    _destroy(&task);
}
