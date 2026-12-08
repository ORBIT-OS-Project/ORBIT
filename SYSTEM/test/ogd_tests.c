#include "libtest.h"
#include "resource_utils.h"

#include "../src/GUI/internal.h"

static void _put_ogd_tree(uint8_t *buffer, uint32_t *size, uint32_t node_count)
{
    _put_word(buffer, size, OGD_MAGIC);
    _put_word(buffer, size, node_count);
}

static void _put_layout_node(uint8_t *buffer, uint32_t *size, ogd_node_t node)
{
    memcpy(buffer + *size, &node, sizeof(node));
    *size += sizeof(node);
}

static void _put_ogd_node(
    uint8_t *buffer,
    uint32_t *size,
    uint32_t type,
    uint32_t id,
    uint32_t children,
    uint32_t flags,
    uint32_t label_size)
{
    ogd_node_t node = {
        .type = type,
        .id = id,
        .flags = flags,
        .child_count = children,
        .label_size = label_size,
    };
    _put_layout_node(buffer, size, node);
}

static void _open_test_surface(vm_task_t *task, core_rsrc_handle_t *edit, core_rsrc_handle_t *events)
{
    const uint32_t program[] = {
        PROGRAM_HEADER(9),
        FUNCTION_HEADER(0, 1, 1, 0),
        INSTRUCTION0(VM_OPCODE_EXIT),
    };
    const gui_surface_info_t info = {0};
    core_rsrc_handle_t root;
    void *path;
    uint32_t size;

    _init_task(program, sizeof(program), task);
    assert(gui_surface_mount(task, 240, 160) == CORE_OK);
    assert(_open_path(task, "surface://", GUI_SURFACE_RIGHT_CREATE, &root) == CORE_OK);
    assert(
        _control_handle(task, root, GUI_SURFACE_OP_CREATE, &info, sizeof(info), 32, &path, &size)
        == CORE_OK);
    assert(_open_path(task, "surface://0", GUI_SURFACE_RIGHT_EDIT, edit) == CORE_OK);
    assert(_open_path(task, "surface://0", GUI_SURFACE_RIGHT_EVENTS, events) == CORE_OK);
}

static core_status_t _edit_document(
    vm_task_t *task, core_rsrc_handle_t handle, uint32_t op, const void *bytes, uint32_t size)
{
    void *output;
    uint32_t output_size;
    core_status_t status = _control_handle(task, handle, op, bytes, size, 0, &output, &output_size);
    return status;
}

static void _check_ogd_value(
    vm_task_t *task,
    core_rsrc_handle_t handle,
    uint32_t id,
    const void *value,
    uint32_t expected_size)
{
    void *output;
    uint32_t size;
    assert(
        _control_handle(
            task, handle, GUI_SURFACE_OP_GET_VALUE, &id, sizeof(id), expected_size, &output, &size)
        == CORE_OK);
    assert(size == expected_size);
    if (size != 0)
        assert(memcmp(output, value, size) == 0);
}

TEST("Surface document edits are atomic and enforce edit and events rights")
{
    vm_task_t task;
    core_rsrc_handle_t edit, events;
    uint8_t request[256];
    uint32_t size = 0, id = 7, root = 0, checked = 1;
    uint32_t text_id = 8, output_size;
    void *output;

    _open_test_surface(&task, &edit, &events);
    _put_word(request, &size, root);
    _put_word(request, &size, OGD_APPEND);
    _put_ogd_tree(request, &size, 3);
    _put_ogd_node(request, &size, OGD_NODE_BOX, 23, 2, OGD_NODE_FLAG_VERTICAL, 0);
    _put_word(request, &size, 0);
    _put_word(request, &size, OGD_ALIGNMENT_START);
    _put_ogd_node(request, &size, OGD_NODE_CHECKBOX, id, 0, 0, 0);
    _put_word(request, &size, checked);
    _put_ogd_node(request, &size, OGD_NODE_TEXT_INPUT, text_id, 0, 0, 0);
    _put_word(request, &size, 3);
    _put_word(request, &size, UTF8_WORD('a', 'b', 'c', 0xff));
    assert(
        _edit_document(&task, events, GUI_SURFACE_OP_ATTACH, request, size)
        == CORE_ERROR_PERMISSION_DENIED);
    assert(_edit_document(&task, edit, GUI_SURFACE_OP_ATTACH, request, size) == CORE_OK);
    _check_ogd_value(&task, events, root, NULL, 0);
    assert(
        _control_handle(
            &task, edit, GUI_SURFACE_OP_GET_VALUE, &id, sizeof(id), 4, &output, &output_size)
        == CORE_ERROR_PERMISSION_DENIED);
    assert(_edit_document(&task, edit, GUI_SURFACE_OP_SET_FOCUS, &id, sizeof(id)) == CORE_OK);
    assert(
        _edit_document(&task, edit, GUI_SURFACE_OP_SET_FOCUS, &root, sizeof(root))
        == CORE_ERROR_INVALID_ARGUMENT);

    assert(_edit_document(&task, edit, GUI_SURFACE_OP_DETACH, &id, sizeof(id)) == CORE_OK);
    size = 0;
    _put_word(request, &size, text_id);
    _put_word(request, &size, 0);
    _put_ogd_tree(request, &size, 1);
    _put_ogd_node(request, &size, OGD_NODE_CHECKBOX, id, 0, 0, 0);
    _put_word(request, &size, checked);
    assert(
        _edit_document(&task, edit, GUI_SURFACE_OP_ATTACH, request, size)
        == CORE_ERROR_INVALID_ARGUMENT);
    memcpy(request, &root, sizeof(root));
    assert(_edit_document(&task, edit, GUI_SURFACE_OP_ATTACH, request, size) == CORE_OK);

    size = 0;
    _put_word(request, &size, id);
    _put_ogd_tree(request, &size, 1);
    _put_ogd_node(request, &size, OGD_NODE_CHECKBOX, text_id, 0, 0, 0);
    _put_word(request, &size, 0);
    assert(
        _edit_document(&task, edit, GUI_SURFACE_OP_REPLACE, request, size)
        == CORE_ERROR_ALREADY_EXISTS);
    _check_ogd_value(&task, events, id, &checked, sizeof(checked));
    _check_ogd_value(&task, events, text_id, "abc", 3);
    memcpy(request + 4u + sizeof(ogd_tree_t) + 4u, &id, sizeof(id));
    assert(_edit_document(&task, edit, GUI_SURFACE_OP_REPLACE, request, size) == CORE_OK);
    checked = 0;
    _check_ogd_value(&task, events, id, &checked, sizeof(checked));

    size = 0;
    _put_word(request, &size, OGD_UPDATE_LABEL);
    _put_ogd_tree(request, &size, 1);
    _put_ogd_node(request, &size, OGD_NODE_CHECKBOX, id, 0, 0, 1);
    _put_word(request, &size, 1);
    _put_word(request, &size, UTF8_WORD('x', 0, 0, 0));
    assert(_edit_document(&task, edit, GUI_SURFACE_OP_UPDATE, request, size) == CORE_OK);
    _check_ogd_value(&task, events, id, &checked, sizeof(checked));
    {
        uint32_t fields = OGD_UPDATE_DATA;
        memcpy(request, &fields, sizeof(fields));
    }
    assert(_edit_document(&task, edit, GUI_SURFACE_OP_UPDATE, request, size) == CORE_OK);
    checked = 1;
    _check_ogd_value(&task, events, id, &checked, sizeof(checked));

    size = 0;
    _put_word(request, &size, OGD_UPDATE_FLAGS);
    _put_ogd_tree(request, &size, 1);
    _put_ogd_node(
        request, &size, OGD_NODE_BOX, 0, 0, OGD_NODE_FLAG_DISABLED | OGD_NODE_FLAG_VERTICAL, 0);
    _put_word(request, &size, 0);
    _put_word(request, &size, 0);
    assert(_edit_document(&task, edit, GUI_SURFACE_OP_UPDATE, request, size) == CORE_OK);
    assert(
        _edit_document(&task, edit, GUI_SURFACE_OP_SET_FOCUS, &id, sizeof(id))
        == CORE_ERROR_INVALID_ARGUMENT);
    assert(_edit_document(&task, edit, GUI_SURFACE_OP_DETACH, &root, sizeof(root)) == CORE_OK);
    assert(
        _control_handle(
            &task, events, GUI_SURFACE_OP_GET_VALUE, &id, sizeof(id), 4, &output, &output_size)
        == CORE_ERROR_NOT_FOUND);
    _destroy(&task);
}

TEST("Surface document validation rejects malformed trees")
{
    vm_task_t task;
    core_rsrc_handle_t edit, events;
    uint8_t request[256];
    uint32_t size = 0, root = 0, id = 5;

    _open_test_surface(&task, &edit, &events);
    _put_word(request, &size, root);
    _put_word(request, &size, 0);
    _put_ogd_tree(request, &size, 3);
    _put_ogd_node(request, &size, OGD_NODE_BOX, 0, 2, 0, 0);
    _put_word(request, &size, 0);
    _put_word(request, &size, 0);
    _put_ogd_node(request, &size, OGD_NODE_BUTTON, id, 0, 0, 0);
    _put_ogd_node(request, &size, OGD_NODE_BUTTON, id, 0, 0, 0);
    assert(_edit_document(&task, edit, GUI_SURFACE_OP_ATTACH, request, size) != CORE_OK);

    size = 8;
    _put_ogd_tree(request, &size, 1);
    _put_ogd_node(request, &size, OGD_NODE_TEXT, id, 0, 0, 2);
    _put_word(request, &size, UTF8_WORD(0xc0, 0x80, 0, 0));
    assert(
        _edit_document(&task, edit, GUI_SURFACE_OP_ATTACH, request, size)
        == CORE_ERROR_INVALID_ARGUMENT);
    size -= 4;
    _put_word(request, &size, UTF8_WORD(0xc3, 0xa9, 0xff, 0xff));
    assert(
        _edit_document(&task, edit, GUI_SURFACE_OP_ATTACH, request, size - 1u)
        == CORE_ERROR_INVALID_ARGUMENT);
    assert(_edit_document(&task, edit, GUI_SURFACE_OP_ATTACH, request, size) == CORE_OK);
    _destroy(&task);
}

TEST("OGD lays out box children and clips scrollable overflow")
{
    ogd_document_t *document = NULL;
    _ogd_events_t events = {0};
    mem_freelist_t heap;
    mem_freelist_init(&heap, _root());
    mem_pool_t nodes;
    mem_pool_init(&nodes, _root(), sizeof(_ogd_node_t));
    gfx_rect_t viewport = {4, 3, 36, 30};
    uint8_t request[512];
    uint32_t size = 0;

    _put_word(request, &size, 0);
    _put_word(request, &size, OGD_APPEND);
    _put_ogd_tree(request, &size, 7);
    _put_layout_node(
        request,
        &size,
        (ogd_node_t){
            .type = OGD_NODE_BOX,
            .flags = OGD_NODE_FLAG_VERTICAL,
            .child_count = 2,
            .padding = 2,
            .width = {OGD_SEMANTIC_SIZE_PERCENTAGE, 100},
            .height = {OGD_SEMANTIC_SIZE_PERCENTAGE, 100},
        });
    _put_word(request, &size, 0);
    _put_word(request, &size, OGD_ALIGNMENT_START);
    _put_layout_node(
        request,
        &size,
        (ogd_node_t){
            .type = OGD_NODE_BOX,
            .child_count = 3,
            .width = {OGD_SEMANTIC_SIZE_PERCENTAGE, 100},
            .height = {OGD_SEMANTIC_SIZE_FIXED, 8},
        });
    _put_word(request, &size, 2);
    _put_word(request, &size, OGD_ALIGNMENT_END);
    _put_layout_node(
        request,
        &size,
        (ogd_node_t){
            .type = OGD_NODE_TEXT,
            .width = {OGD_SEMANTIC_SIZE_FIXED, 14},
            .height = {OGD_SEMANTIC_SIZE_FIXED, 4}});
    _put_layout_node(
        request,
        &size,
        (ogd_node_t){
            .type = OGD_NODE_TEXT,
            .width = {OGD_SEMANTIC_SIZE_FIXED, 100},
            .height = {OGD_SEMANTIC_SIZE_FIXED, 4},
            .flags = OGD_NODE_FLAG_HIDDEN});
    _put_layout_node(
        request,
        &size,
        (ogd_node_t){
            .type = OGD_NODE_TEXT,
            .width = {OGD_SEMANTIC_SIZE_FIXED, 12},
            .height = {OGD_SEMANTIC_SIZE_FIXED, 4}});
    _put_layout_node(
        request,
        &size,
        (ogd_node_t){
            .type = OGD_NODE_BOX,
            .child_count = 1,
            .flags = OGD_NODE_FLAG_SCROLLABLE,
            .width = {OGD_SEMANTIC_SIZE_FIXED, 12},
            .height = {OGD_SEMANTIC_SIZE_FIXED, 8}});
    _put_word(request, &size, 0);
    _put_word(request, &size, OGD_ALIGNMENT_START);
    _put_layout_node(
        request,
        &size,
        (ogd_node_t){
            .type = OGD_NODE_TEXT,
            .width = {OGD_SEMANTIC_SIZE_FIXED, 24},
            .height = {OGD_SEMANTIC_SIZE_FIXED, 8}});
    assert(
        ogd_document_control(
            &heap, &nodes, NULL, &document, &events, GUI_SURFACE_OP_ATTACH, request, size, 0, NULL, NULL)
        == CORE_OK);

    _ogd_box_t *boxes = ogd_document_layout(_scratch(), document, viewport, viewport);
    assert(boxes != NULL);
    assert(boxes[2].area.width == 14 && boxes[4].area.width == 12);
    assert(boxes[2].area.x == boxes[1].inner.x);
    assert(boxes[4].area.x == boxes[2].area.x + boxes[2].area.width + 2);
    assert(boxes[3].clip.width == 0 && boxes[3].clip.height == 0);
    assert(boxes[6].area.width == 24 && boxes[5].scroll_max[OGD_X] == 12);
    assert(boxes[6].clip.x == boxes[5].inner.x && boxes[6].clip.width == boxes[5].inner.width);
    mem_pool_deinit(&nodes);
    mem_freelist_deinit(&heap);
}

TEST("OGD reflows wrapped text when its resolved width changes")
{
    ogd_document_t *document = NULL;
    _ogd_events_t events = {0};
    mem_freelist_t heap;
    mem_freelist_init(&heap, _root());
    mem_pool_t nodes;
    mem_pool_init(&nodes, _root(), sizeof(_ogd_node_t));
    const char label[] = "WW WW WW";
    const int word_width = gfx_text_width("WW");
    gfx_rect_t viewport = {0, 0, gfx_text_width(label), 100};
    uint8_t request[256];
    uint32_t size = 0;

    _put_word(request, &size, 0);
    _put_word(request, &size, OGD_APPEND);
    _put_ogd_tree(request, &size, 2);
    _put_layout_node(
        request,
        &size,
        (ogd_node_t){
            .type = OGD_NODE_BOX,
            .flags = OGD_NODE_FLAG_VERTICAL,
            .child_count = 1,
            .label_size = 4,
            .width = {OGD_SEMANTIC_SIZE_PERCENTAGE, 100},
            .height = {OGD_SEMANTIC_SIZE_AUTO, 0}});
    _put_word(request, &size, 0);
    _put_word(request, &size, OGD_ALIGNMENT_START);
    memcpy(request + size, "Wrap", 4);
    size += 4;
    _put_layout_node(
        request,
        &size,
        (ogd_node_t){
            .type = OGD_NODE_TEXT,
            .id = 10,
            .flags = OGD_NODE_FLAG_WRAP,
            .label_size = sizeof(label) - 1,
            .width = {OGD_SEMANTIC_SIZE_FIXED, (uint32_t) word_width},
            .height = {OGD_SEMANTIC_SIZE_AUTO, 0}});
    memcpy(request + size, label, sizeof(label) - 1);
    size += sizeof(label) - 1;
    assert(
        ogd_document_control(
            &heap, &nodes, NULL, &document, &events, GUI_SURFACE_OP_ATTACH, request, size, 0, NULL, NULL)
        == CORE_OK);

    char title[8];
    ogd_document_title(document, title, sizeof(title));
    assert(strcmp(title, "Wrap") == 0);
    _ogd_box_t *boxes = ogd_document_layout(_scratch(), document, viewport, viewport);
    assert(boxes != NULL && boxes[1].area.width == word_width);
    int wrapped_height = boxes[1].area.height;
    assert(boxes[0].area.height == wrapped_height);

    size = 0;
    _put_word(request, &size, OGD_UPDATE_WIDTH);
    _put_ogd_tree(request, &size, 1);
    _put_layout_node(
        request,
        &size,
        (ogd_node_t){.type = OGD_NODE_TEXT, .id = 10, .width = {OGD_SEMANTIC_SIZE_PERCENTAGE, 100}});
    assert(
        ogd_document_control(
            &heap, &nodes, NULL, &document, &events, GUI_SURFACE_OP_UPDATE, request, size, 0, NULL, NULL)
        == CORE_OK);

    boxes = ogd_document_layout(_scratch(), document, viewport, viewport);
    assert(boxes != NULL && boxes[1].area.width == viewport.width);
    assert(boxes[1].area.height > 0 && boxes[1].area.height < wrapped_height);
    assert(boxes[0].area.height == boxes[1].area.height);
    mem_pool_deinit(&nodes);
    mem_freelist_deinit(&heap);
}

TEST("OGD routes captured pointer and keyboard input through clipped controls")
{
    vm_task_t task;
    core_rsrc_handle_t edit, events;
    gfx_rect_t viewport = {10, 8, 60, 54};
    uint8_t request[640];
    uint32_t size = 0;
    _open_test_surface(&task, &edit, &events);

    _put_word(request, &size, 0);
    _put_word(request, &size, OGD_APPEND);
    _put_ogd_tree(request, &size, 6);
    _put_layout_node(
        request,
        &size,
        (ogd_node_t){
            .type = OGD_NODE_BOX,
            .flags = OGD_NODE_FLAG_VERTICAL,
            .child_count = 3,
            .width = {OGD_SEMANTIC_SIZE_PERCENTAGE, 100},
            .height = {OGD_SEMANTIC_SIZE_PERCENTAGE, 100}});
    _put_word(request, &size, 0);
    _put_word(request, &size, OGD_ALIGNMENT_START);
    _put_layout_node(
        request,
        &size,
        (ogd_node_t){
            .type = OGD_NODE_BOX,
            .child_count = 1,
            .flags = OGD_NODE_FLAG_SCROLLABLE | OGD_NODE_FLAG_VERTICAL,
            .width = {OGD_SEMANTIC_SIZE_FIXED, 40},
            .height = {OGD_SEMANTIC_SIZE_FIXED, 16}});
    _put_word(request, &size, 0);
    _put_word(request, &size, OGD_ALIGNMENT_START);
    _put_layout_node(
        request,
        &size,
        (ogd_node_t){
            .type = OGD_NODE_BOX,
            .flags = OGD_NODE_FLAG_VERTICAL,
            .child_count = 1,
            .padding = 20,
            .width = {OGD_SEMANTIC_SIZE_FIXED, 60},
            .height = {OGD_SEMANTIC_SIZE_FIXED, 60}});
    _put_word(request, &size, 0);
    _put_word(request, &size, OGD_ALIGNMENT_START);
    _put_layout_node(
        request,
        &size,
        (ogd_node_t){
            .type = OGD_NODE_CHECKBOX,
            .id = 11,
            .width = {OGD_SEMANTIC_SIZE_FIXED, 20},
            .height = {OGD_SEMANTIC_SIZE_FIXED, 20}});
    _put_word(request, &size, 0);
    _put_layout_node(
        request,
        &size,
        (ogd_node_t){
            .type = OGD_NODE_SLIDER,
            .id = 12,
            .width = {OGD_SEMANTIC_SIZE_FIXED, 40},
            .height = {OGD_SEMANTIC_SIZE_FIXED, 12}});
    const uint32_t slider[] = {0, 100, 10, 5};
    for (size_t i = 0; i < sizeof(slider) / sizeof(*slider); ++i)
        _put_word(request, &size, slider[i]);
    _put_layout_node(
        request,
        &size,
        (ogd_node_t){
            .type = OGD_NODE_TEXT_INPUT,
            .id = 13,
            .flags = OGD_NODE_FLAG_MULTILINE,
            .width = {OGD_SEMANTIC_SIZE_FIXED, 60},
            .height = {OGD_SEMANTIC_SIZE_FIXED, 26}});
    _put_word(request, &size, 0);
    assert(_edit_document(&task, edit, GUI_SURFACE_OP_ATTACH, request, size) == CORE_OK);
    gui_surface_present(task.core, 0, viewport, GUI_SURFACE_VISIBLE | GUI_SURFACE_FOCUSED);

    gui_surface_pointer(task.core, 0, viewport, 31, 18, OGD_POINTER_PRESS, 0);
    gui_surface_pointer(task.core, 0, viewport, 31, 18, OGD_POINTER_RELEASE, 0);
    uint32_t checked = 0;
    _check_ogd_value(&task, events, 11, &checked, sizeof(checked));
    gui_surface_pointer(task.core, 0, viewport, 15, 22, OGD_POINTER_PRESS, 0);
    gui_surface_pointer(task.core, 0, viewport, 15, 0, OGD_POINTER_MOVE, 0);
    gui_surface_pointer(task.core, 0, viewport, 15, 0, OGD_POINTER_RELEASE, 0);
    gui_surface_pointer(task.core, 0, viewport, 31, 12, OGD_POINTER_PRESS, 0);
    gui_surface_pointer(task.core, 0, viewport, 31, 12, OGD_POINTER_RELEASE, 0);
    checked = 1;
    _check_ogd_value(&task, events, 11, &checked, sizeof(checked));

    gui_surface_key(task.core, 0, viewport, (input_key_event_t){INPUT_KEY_PAGE_UP, 1}, 0);
    gui_surface_pointer(task.core, 0, viewport, 31, 12, OGD_POINTER_PRESS, 0);
    gui_surface_pointer(task.core, 0, viewport, 31, 12, OGD_POINTER_RELEASE, 0);
    _check_ogd_value(&task, events, 11, &checked, sizeof(checked));
    gui_surface_key(task.core, 0, viewport, (input_key_event_t){INPUT_KEY_PAGE_DOWN, 1}, 0);
    gui_surface_pointer(task.core, 0, viewport, 31, 12, OGD_POINTER_PRESS, 0);
    gui_surface_pointer(task.core, 0, viewport, 31, 12, OGD_POINTER_RELEASE, 0);
    checked = 0;
    _check_ogd_value(&task, events, 11, &checked, sizeof(checked));

    gui_surface_key(task.core, 0, viewport, (input_key_event_t){INPUT_KEY_TAB, 1}, 0);
    gui_surface_key(task.core, 0, viewport, (input_key_event_t){INPUT_KEY_RIGHT, 1}, 0);
    const uint32_t incremented[] = {0, 100, 15, 5};
    _check_ogd_value(&task, events, 12, incremented, sizeof(incremented));
    gui_surface_pointer(task.core, 0, viewport, 12, 27, OGD_POINTER_PRESS, 0);
    gui_surface_pointer(task.core, 0, viewport, 90, 27, OGD_POINTER_RELEASE, 0);
    const uint32_t dragged[] = {0, 100, 100, 5};
    _check_ogd_value(&task, events, 12, dragged, sizeof(dragged));

    gui_surface_key(task.core, 0, viewport, (input_key_event_t){INPUT_KEY_TAB, 1}, 0);
    gui_surface_key(task.core, 0, viewport, (input_key_event_t){'a', 1}, OGD_MOD_SHIFT);
    gui_surface_key(task.core, 0, viewport, (input_key_event_t){0x1f600, 1}, 0);
    gui_surface_key(task.core, 0, viewport, (input_key_event_t){INPUT_KEY_ENTER, 1}, 0);
    _check_ogd_value(&task, events, 13, "A\xf0\x9f\x98\x80\n", 6);
    gui_surface_key(task.core, 0, viewport, (input_key_event_t){INPUT_KEY_LEFT, 1}, OGD_MOD_SHIFT);
    gui_surface_key(task.core, 0, viewport, (input_key_event_t){INPUT_KEY_BACKSPACE, 1}, 0);
    gui_surface_key(task.core, 0, viewport, (input_key_event_t){INPUT_KEY_BACKSPACE, 1}, 0);
    _check_ogd_value(&task, events, 13, "A", 1);
    _destroy(&task);
}

TEST("OGD reports interactions and discards events from a replaced subtree")
{
    vm_task_t task;
    core_rsrc_handle_t edit, events;
    uint8_t request[256];
    uint32_t size = 0;
    void *output;
    uint32_t output_size;
    gfx_rect_t viewport = {0, 0, 100, 80};
    _open_test_surface(&task, &edit, &events);

    _put_word(request, &size, 0);
    _put_word(request, &size, OGD_APPEND);
    _put_ogd_tree(request, &size, 3);
    _put_ogd_node(request, &size, OGD_NODE_BOX, 1, 2, OGD_NODE_FLAG_VERTICAL, 0);
    _put_word(request, &size, 0);
    _put_word(request, &size, OGD_ALIGNMENT_START);
    _put_ogd_node(request, &size, OGD_NODE_BUTTON, 2, 0, 0, 0);
    _put_ogd_node(request, &size, OGD_NODE_TEXT_INPUT, 3, 0, 0, 0);
    _put_word(request, &size, 0);
    assert(_edit_document(&task, edit, GUI_SURFACE_OP_ATTACH, request, size) == CORE_OK);

    uint32_t id = 2;
    assert(_edit_document(&task, edit, GUI_SURFACE_OP_SET_FOCUS, &id, sizeof(id)) == CORE_OK);
    gui_surface_key(task.core, 0, viewport, (input_key_event_t){' ', 1}, 0);
    gui_surface_key(task.core, 0, viewport, (input_key_event_t){' ', 0}, 0);
    id = 3;
    assert(_edit_document(&task, edit, GUI_SURFACE_OP_SET_FOCUS, &id, sizeof(id)) == CORE_OK);
    gui_surface_key(task.core, 0, viewport, (input_key_event_t){'a', 1}, 0);
    gui_surface_key(task.core, 0, viewport, (input_key_event_t){'b', 1}, 0);
    gui_surface_key(task.core, 0, viewport, (input_key_event_t){INPUT_KEY_ENTER, 1}, 0);

    size = 0;
    _put_word(request, &size, 2);
    _put_ogd_tree(request, &size, 1);
    _put_ogd_node(request, &size, OGD_NODE_BUTTON, 2, 0, 0, 0);
    assert(_edit_document(&task, edit, GUI_SURFACE_OP_REPLACE, request, size) == CORE_OK);
    const ogd_event_t expected[] = {
        {.type = OGD_EVENT_FOCUS_IN, .id = 3},
        {.type = OGD_EVENT_CHANGE, .id = 3, .data.text_input = {2}},
        {.type = OGD_EVENT_ACTIVATE, .id = 3},
    };
    assert(
        _control_handle(
            &task,
            events,
            GUI_SURFACE_OP_READ_EVENTS,
            NULL,
            0,
            sizeof(expected) - 1,
            &output,
            &output_size)
        == CORE_OK);
    assert(output_size == 2 * sizeof(ogd_event_t) && memcmp(output, expected, output_size) == 0);
    assert(
        _control_handle(
            &task, events, GUI_SURFACE_OP_READ_EVENTS, NULL, 0, sizeof(expected), &output, &output_size)
        == CORE_OK);
    assert(output_size == sizeof(ogd_event_t) && memcmp(output, expected + 2, output_size) == 0);
    _check_ogd_value(&task, events, id, "ab", 2);

    for (unsigned i = 0; i < OGD_EVENT_CAPACITY + 3u; ++i)
        gui_surface_key(task.core, 0, viewport, (input_key_event_t){INPUT_KEY_ENTER, 1}, 0);
    assert(
        _control_handle(
            &task, events, GUI_SURFACE_OP_READ_EVENTS, NULL, 0, UINT32_MAX, &output, &output_size)
        == CORE_OK);
    assert(output_size == (OGD_EVENT_CAPACITY + 1u) * sizeof(ogd_event_t));
    ogd_event_t *batch = output;
    for (unsigned i = 0; i < OGD_EVENT_CAPACITY; ++i)
        assert(batch[i].type == OGD_EVENT_ACTIVATE && batch[i].id == id);
    assert(
        batch[OGD_EVENT_CAPACITY].type == OGD_EVENT_OVERFLOW && batch[OGD_EVENT_CAPACITY].id == 0);
    _destroy(&task);
}

TEST("OGD viewports emit EXPOSE, clip drawing and support DRAW command streams")
{
    vm_task_t task;
    core_rsrc_handle_t edit, events;
    uint8_t fb_bytes[64u * 64u * 4u] = {0};
    display_settings_t display = {
        .mode = DISPLAY_MODE_TRUECOLOR,
        .width = 64,
        .height = 64,
        .pitch = 64u * 4u,
        .bpp = 32,
        .scale = 1,
        .format.truecolor = {16, 8, 8, 8, 0, 8, 24, 8},
    };
    gfx_framebuffer_t screen;
    assert(gfx_framebuffer_init(&screen, &display, fb_bytes));

    _open_test_surface(&task, &edit, &events);
    gui_surface_set_screen(task.core, &screen);

    uint8_t request[256];
    uint32_t size = 0;
    _put_word(request, &size, 0);
    _put_word(request, &size, OGD_APPEND);
    _put_ogd_tree(request, &size, 2);
    _put_layout_node(
        request,
        &size,
        (ogd_node_t){
            .type = OGD_NODE_BOX,
            .flags = OGD_NODE_FLAG_VERTICAL,
            .child_count = 1,
            .padding = 2,
            .width = {OGD_SEMANTIC_SIZE_PERCENTAGE, 100},
            .height = {OGD_SEMANTIC_SIZE_PERCENTAGE, 100}});
    _put_word(request, &size, 0);
    _put_word(request, &size, OGD_ALIGNMENT_START);
    _put_layout_node(
        request,
        &size,
        (ogd_node_t){
            .type = OGD_NODE_VIEWPORT,
            .id = 42,
            .width = {OGD_SEMANTIC_SIZE_FIXED, 20},
            .height = {OGD_SEMANTIC_SIZE_FIXED, 16}});
    assert(_edit_document(&task, edit, GUI_SURFACE_OP_ATTACH, request, size) == CORE_OK);
    _check_ogd_value(&task, events, 42, NULL, 0);

    gfx_rect_t surface_vp = {10, 10, 40, 30};
    gfx_rect_t occluder = {22, 12, 20, 20};
    gui_surface_present(task.core, 0, surface_vp, GUI_SURFACE_VISIBLE | GUI_SURFACE_FOCUSED);
    gui_surface_sync_viewports(task.core, 0, surface_vp, &occluder, 1, true);

    void *output;
    uint32_t output_size;
    assert(
        _control_handle(
            &task, events, GUI_SURFACE_OP_READ_EVENTS, NULL, 0, UINT32_MAX, &output, &output_size)
        == CORE_OK);
    assert(output_size == 2u * sizeof(ogd_event_t));
    ogd_event_t *evs = output;
    assert(evs[0].type == OGD_EVENT_STATE && evs[0].data.state.width == 40);
    assert(evs[1].type == OGD_EVENT_EXPOSE && evs[1].id == 42);
    assert(evs[1].data.expose.width == 20 && evs[1].data.expose.height == 16);
    assert(evs[1].data.expose.expose_x == 0 && evs[1].data.expose.expose_y == 0);
    assert(evs[1].data.expose.expose_width == 20 && evs[1].data.expose.expose_height == 16);
    assert(evs[1].data.expose.mode == DISPLAY_MODE_TRUECOLOR && evs[1].data.expose.bpp == 32);

    uint8_t draw[256];
    size = 0;
    _put_word(draw, &size, 42);
    _put_word(draw, &size, GUI_DRAW_CMD_CLIP);
    _put_word(draw, &size, 2);
    _put_word(draw, &size, 2);
    _put_word(draw, &size, 10);
    _put_word(draw, &size, 6);
    _put_word(draw, &size, GUI_DRAW_CMD_FILL);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 20);
    _put_word(draw, &size, 16);
    _put_word(draw, &size, 0xff112233u);
    _put_word(draw, &size, GUI_DRAW_CMD_CLEAR_CLIP);
    _put_word(draw, &size, GUI_DRAW_CMD_LINE);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 3);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 0xffaabbccu);
    assert(_edit_document(&task, edit, GUI_SURFACE_OP_DRAW, draw, size) == CORE_OK);

    uint32_t pixel;
    memcpy(&pixel, fb_bytes + (14u * 64u + 14u) * 4u, 4);
    assert(pixel == 0xff112233u);
    memcpy(&pixel, fb_bytes + (14u * 64u + 22u) * 4u, 4);
    assert(pixel == 0u);
    memcpy(&pixel, fb_bytes + (12u * 64u + 12u) * 4u, 4);
    assert(pixel == 0xffaabbccu);
    memcpy(&pixel, fb_bytes + (12u * 64u + 16u) * 4u, 4);
    assert(pixel == 0u);

    _gui_damage_t flush;
    assert(gui_surface_take_flush(task.core, &flush));
    assert(flush.count > 0 || flush.full);

    size = 0;
    _put_word(draw, &size, 42);
    _put_word(draw, &size, GUI_DRAW_CMD_FILL);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 5);
    _put_word(draw, &size, 5);
    _put_word(draw, &size, 0xffffffffu);
    _put_word(draw, &size, 99u);
    assert(
        _edit_document(&task, edit, GUI_SURFACE_OP_DRAW, draw, size) == CORE_ERROR_INVALID_ARGUMENT);
    memcpy(&pixel, fb_bytes + (12u * 64u + 12u) * 4u, 4);
    assert(pixel == 0xffaabbccu);

    _destroy(&task);
}

TEST("Surface images support native and 1-bit mask drawing and format invalidation")
{
    vm_task_t task;
    core_rsrc_handle_t edit, events;
    uint8_t fb_bytes[32u * 32u * 4u] = {0};
    display_settings_t display = {
        .mode = DISPLAY_MODE_TRUECOLOR,
        .width = 32,
        .height = 32,
        .pitch = 32u * 4u,
        .bpp = 32,
        .scale = 1,
        .format.truecolor = {16, 8, 8, 8, 0, 8, 24, 8},
    };
    gfx_framebuffer_t screen;
    assert(gfx_framebuffer_init(&screen, &display, fb_bytes));

    _open_test_surface(&task, &edit, &events);
    gui_surface_set_screen(task.core, &screen);

    uint8_t request[256];
    uint32_t size = 0;
    _put_word(request, &size, 0);
    _put_word(request, &size, OGD_APPEND);
    _put_ogd_tree(request, &size, 1);
    _put_layout_node(
        request,
        &size,
        (ogd_node_t){
            .type = OGD_NODE_VIEWPORT,
            .id = 10,
            .width = {OGD_SEMANTIC_SIZE_FIXED, 16},
            .height = {OGD_SEMANTIC_SIZE_FIXED, 16}});
    assert(_edit_document(&task, edit, GUI_SURFACE_OP_ATTACH, request, size) == CORE_OK);
    gfx_rect_t vp = {4, 4, 16, 16};
    gui_surface_present(task.core, 0, vp, GUI_SURFACE_VISIBLE);
    gui_surface_sync_viewports(task.core, 0, vp, NULL, 0, true);

    uint8_t img_req[64];
    uint32_t img_size = 0, out_size;
    void *out;
    _put_word(img_req, &img_size, GUI_IMAGE_FORMAT_NATIVE);
    _put_word(img_req, &img_size, 2);
    _put_word(img_req, &img_size, 1);
    _put_word(img_req, &img_size, 0xff010203u);
    _put_word(img_req, &img_size, 0xff040506u);
    assert(
        _control_handle(&task, edit, GUI_SURFACE_OP_CREATE_IMAGE, img_req, img_size, 4, &out, &out_size)
        == CORE_OK);
    assert(out_size == 4);
    uint32_t native_id = ogd_word(out);
    assert(native_id != 0);

    img_size = 0;
    _put_word(img_req, &img_size, GUI_IMAGE_FORMAT_MASK);
    _put_word(img_req, &img_size, 2);
    _put_word(img_req, &img_size, 1);
    img_req[img_size++] = 0x80u;
    assert(
        _control_handle(&task, edit, GUI_SURFACE_OP_CREATE_IMAGE, img_req, img_size, 4, &out, &out_size)
        == CORE_OK);
    uint32_t mask_id = ogd_word(out);
    assert(mask_id != 0 && mask_id != native_id);

    uint8_t draw[128];
    size = 0;
    _put_word(draw, &size, 10);
    _put_word(draw, &size, GUI_DRAW_CMD_IMAGE);
    _put_word(draw, &size, native_id);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, GUI_DRAW_CMD_IMAGE);
    _put_word(draw, &size, mask_id);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 2);
    _put_word(draw, &size, 1);
    _put_word(draw, &size, 0xffabcdefu);
    assert(_edit_document(&task, edit, GUI_SURFACE_OP_DRAW, draw, size) == CORE_OK);

    uint32_t p0, p1;
    memcpy(&p0, fb_bytes + (4u * 32u + 4u) * 4u, 4);
    memcpy(&p1, fb_bytes + (4u * 32u + 5u) * 4u, 4);
    assert(p0 == 0xffabcdefu);
    assert(p1 == 0xff040506u);

    gui_surface_display_changed(task.core, &display);
    size = 0;
    _put_word(draw, &size, 10);
    _put_word(draw, &size, GUI_DRAW_CMD_IMAGE);
    _put_word(draw, &size, native_id);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 0);
    assert(_edit_document(&task, edit, GUI_SURFACE_OP_DRAW, draw, size) == CORE_ERROR_NOT_FOUND);

    size = 0;
    _put_word(draw, &size, 10);
    _put_word(draw, &size, GUI_DRAW_CMD_IMAGE);
    _put_word(draw, &size, mask_id);
    _put_word(draw, &size, 1);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 0);
    _put_word(draw, &size, 0xff778899u);
    assert(_edit_document(&task, edit, GUI_SURFACE_OP_DRAW, draw, size) == CORE_OK);
    memcpy(&p1, fb_bytes + (4u * 32u + 5u) * 4u, 4);
    assert(p1 == 0xff778899u);

    assert(
        _edit_document(&task, edit, GUI_SURFACE_OP_DESTROY_IMAGE, &mask_id, sizeof(mask_id))
        == CORE_OK);
    assert(
        _edit_document(&task, edit, GUI_SURFACE_OP_DESTROY_IMAGE, &mask_id, sizeof(mask_id))
        == CORE_ERROR_NOT_FOUND);

    _destroy(&task);
}

TEST("VIEWPORT emits POINTER events with double-click")
{
    vm_task_t task;
    core_rsrc_handle_t edit, events;
    uint8_t request[512];
    uint32_t size = 0, out_size = 0;
    void *out = NULL;
    gfx_rect_t viewport = {0, 0, 220, 120};
    const ogd_event_t *list;

    _open_test_surface(&task, &edit, &events);
    _put_word(request, &size, OGD_ANONYMOUS);
    _put_word(request, &size, OGD_APPEND);
    _put_ogd_tree(request, &size, 1);
    ogd_node_t vp_node = {
        .type = OGD_NODE_VIEWPORT,
        .id = 3,
        .width = {OGD_SEMANTIC_SIZE_PERCENTAGE, 100},
        .height = {OGD_SEMANTIC_SIZE_PERCENTAGE, 100},
    };
    memcpy(request + size, &vp_node, sizeof(vp_node));
    size += sizeof(vp_node);
    assert(_edit_document(&task, edit, GUI_SURFACE_OP_ATTACH, request, size) == CORE_OK);

    gui_surface_pointer(task.core, 0, viewport, 10, 20, OGD_POINTER_PRESS, 0);
    gui_surface_pointer(task.core, 0, viewport, 15, 25, OGD_POINTER_MOVE, 0);
    gui_surface_pointer(task.core, 0, viewport, 20, 30, OGD_POINTER_MOVE, 0);
    gui_surface_pointer(task.core, 0, viewport, 20, 30, OGD_POINTER_RELEASE, 0);
    assert(
        _control_handle(&task, events, GUI_SURFACE_OP_READ_EVENTS, NULL, 0, UINT32_MAX, &out, &out_size)
        == CORE_OK);
    list = out;
    assert(out_size == 3u * sizeof(*list));
    assert(list[0].type == OGD_EVENT_POINTER && list[0].id == 3);
    assert(list[0].data.pointer.kind == OGD_POINTER_EVENT_PRESS && list[0].data.pointer.clicks == 1);
    assert(list[0].data.pointer.x == 10 && list[0].data.pointer.y == 20);
    assert(list[1].type == OGD_EVENT_POINTER && list[1].data.pointer.kind == OGD_POINTER_EVENT_MOVE);
    assert(list[1].data.pointer.x == 20 && list[1].data.pointer.y == 30);
    assert(
        list[2].type == OGD_EVENT_POINTER && list[2].data.pointer.kind == OGD_POINTER_EVENT_RELEASE);

    gui_surface_pointer(task.core, 0, viewport, 11, 21, OGD_POINTER_PRESS, 0);
    gui_surface_pointer(task.core, 0, viewport, 11, 21, OGD_POINTER_RELEASE, 0);
    assert(
        _control_handle(&task, events, GUI_SURFACE_OP_READ_EVENTS, NULL, 0, UINT32_MAX, &out, &out_size)
        == CORE_OK);
    list = out;
    assert(out_size == 2u * sizeof(*list));
    assert(list[0].type == OGD_EVENT_POINTER && list[0].data.pointer.clicks == 2);

    core_rsrc_handle_t root;
    const gui_surface_info_t tab_info = {.flags = GUI_SURFACE_RESIZABLE | GUI_SURFACE_TAB};
    void *path_out = NULL;
    uint32_t path_size = 0;
    assert(_open_path(&task, "surface://", GUI_SURFACE_RIGHT_CREATE, &root) == CORE_OK);
    assert(
        _control_handle(
            &task, root, GUI_SURFACE_OP_CREATE, &tab_info, sizeof(tab_info), 32, &path_out, &path_size)
        == CORE_OK);
    uint64_t rev = 0;
    _gui_surface_view_t *views = NULL;
    size_t view_count = 0;
    assert(gui_surface_snapshot(task.core, _scratch(), &rev, &views, &view_count));
    assert(view_count == 2);
    assert(views[1].number == 1 && views[1].parent_surface == 0);

    _destroy(&task);
}

TEST("TEXT_WIDTH measures default font strings and validates input")
{
    vm_task_t task;
    core_rsrc_handle_t edit, events;
    void *out = NULL;
    uint32_t out_size = 0;

    _open_test_surface(&task, &edit, &events);

    assert(
        _control_handle(&task, edit, GUI_SURFACE_OP_TEXT_WIDTH, NULL, 0, 4, &out, &out_size)
        == CORE_OK);
    assert(out_size == 4u && ogd_word(out) == 0u);

    const char *sample = "Hello, ORBIT!";
    assert(
        _control_handle(
            &task,
            edit,
            GUI_SURFACE_OP_TEXT_WIDTH,
            sample,
            (uint32_t) strlen(sample),
            4,
            &out,
            &out_size)
        == CORE_OK);
    assert(out_size == 4u && ogd_word(out) == (uint32_t) gfx_text_width(sample));

    const char utf8[] = "a\xc3\xa9"
                        "b";
    assert(
        _control_handle(
            &task,
            edit,
            GUI_SURFACE_OP_TEXT_WIDTH,
            utf8,
            (uint32_t) (sizeof(utf8) - 1u),
            4,
            &out,
            &out_size)
        == CORE_OK);
    assert(out_size == 4u && ogd_word(out) == (uint32_t) gfx_text_width("a?b"));

    const uint8_t bad_utf8[1] = {0xffu};
    assert(
        _control_handle(&task, edit, GUI_SURFACE_OP_TEXT_WIDTH, bad_utf8, 1u, 4, &out, &out_size)
        == CORE_ERROR_INVALID_ARGUMENT);

    const uint8_t with_nul[3] = {'a', 0u, 'b'};
    assert(
        _control_handle(&task, edit, GUI_SURFACE_OP_TEXT_WIDTH, with_nul, 3u, 4, &out, &out_size)
        == CORE_ERROR_INVALID_ARGUMENT);

    assert(
        _control_handle(
            &task,
            edit,
            GUI_SURFACE_OP_TEXT_WIDTH,
            sample,
            (uint32_t) strlen(sample),
            2,
            &out,
            &out_size)
        == CORE_ERROR_OUT_OF_RANGE);

    assert(
        _control_handle(
            &task,
            events,
            GUI_SURFACE_OP_TEXT_WIDTH,
            sample,
            (uint32_t) strlen(sample),
            4,
            &out,
            &out_size)
        == CORE_ERROR_PERMISSION_DENIED);

    _destroy(&task);
}
