#ifndef USERSPACE_UI_H
#define USERSPACE_UI_H

#include <GUI/ogd.h>
#include <GUI/surface.h>
#include <stddef.h>

#define UI_TEXT_SIZE(text) (sizeof(text) - 1)
#define UI_PAD(size) (((size) + 3u) & ~3u)

#define UI_PERCENT {OGD_SEMANTIC_SIZE_PERCENTAGE, 100}
#define UI_AUTO {OGD_SEMANTIC_SIZE_AUTO, 0}
#define UI_FIXED(value) {OGD_SEMANTIC_SIZE_FIXED, value}

#define UI_NODE(kind, node_id, node_flags, children, node_width, node_height, inset, border, size) \
    { \
        .type = kind, \
        .id = node_id, \
        .flags = node_flags, \
        .child_count = children, \
        .width = node_width, \
        .height = node_height, \
        .padding = inset, \
        .border_width = border, \
        .label_size = size, \
    }

#define UI_DATA_RECORD(data_type) \
    struct \
    { \
        ogd_node_t node; \
        data_type data; \
    }
#define UI_LABEL_RECORD(text) \
    struct \
    { \
        ogd_node_t node; \
        char label[UI_PAD(UI_TEXT_SIZE(text))]; \
    }
#define UI_DATA_LABEL_RECORD(data_type, text) \
    struct \
    { \
        ogd_node_t node; \
        data_type data; \
        char label[UI_PAD(UI_TEXT_SIZE(text))]; \
    }

enum {
    UI_EVENT_WORDS = sizeof(ogd_event_t) / sizeof(uint32_t),
    UI_EVENT_TYPE = offsetof(ogd_event_t, type) / sizeof(uint32_t),
    UI_EVENT_ID = offsetof(ogd_event_t, id) / sizeof(uint32_t),
    UI_INFO_WORDS = sizeof(gui_surface_info_t) / sizeof(uint32_t),
    UI_INFO_FLAGS = offsetof(gui_surface_info_t, flags) / sizeof(uint32_t),
};

static const char _surface_path[] = "task://self/resources/surface";

static inline int _ui_open_resource(
    const char *path, uint32_t size, uint32_t rights, uint32_t *handle)
{
    asm("opens r0, r2, r4, r5\n"
        "mov 0, r6\n"
        "owat r3, r6, r4\n"
        "mov r5, r0\n"
        "ret");
    return -1;
}

static inline int _ui_describe_resource(
    const char *path, uint32_t size, void *info, uint32_t capacity)
{
    asm("describes r0, r2, r0\nret");
    return -1;
}

static inline int _ui_control(
    uint32_t handle,
    uint32_t op,
    const void *input,
    uint32_t input_size,
    void *output,
    uint32_t capacity,
    uint32_t *written)
{
    asm("controls r0, r1, r2, r4, r7\n"
        "mov 0, r8\n"
        "owat r6, r8, r5\n"
        "mov r7, r0\n"
        "ret");
    return -1;
}

static inline int _ui_control_async(
    uint32_t handle, uint32_t op, const void *input, uint32_t input_size, uint32_t *sub)
{
    asm("control r0, r1, r2, r5, r6\n"
        "mov 0, r7\n"
        "owat r4, r7, r5\n"
        "mov r6, r0\n"
        "ret");
    return -1;
}

static inline int _ui_wait(const uint32_t *subs, uint32_t count, uint32_t wait_all, int32_t *statuses)
{
    asm("wait r0, r1, r2, r3, r0\nret");
    return -1;
}

static inline int _ui_result(uint32_t sub, void *output, uint32_t capacity, uint32_t *written)
{
    asm("result r0, r1, r4\n"
        "mov 0, r5\n"
        "owat r3, r5, r2\n"
        "mov r4, r0\n"
        "ret");
    return -1;
}

static inline void _ui_close_handle(uint32_t handle)
{
    asm("closes r0, r0\nret");
}

static inline int _ui_open(uint32_t *handle)
{
    return _ui_open_resource(
        _surface_path,
        UI_TEXT_SIZE(_surface_path),
        GUI_SURFACE_RIGHT_EDIT | GUI_SURFACE_RIGHT_EVENTS,
        handle);
}

static inline int _ui_edit(uint32_t surface, uint32_t op, const void *input, uint32_t size)
{
    uint32_t ignored;
    return _ui_control(surface, op, input, size, &ignored, 0, &ignored);
}

static inline int _ui_event(uint32_t surface, uint32_t *event)
{
    uint32_t ignored, written;
    int status = _ui_control(
        surface, GUI_SURFACE_OP_READ_EVENTS, &ignored, 0, event, sizeof(ogd_event_t), &written);
    return status ? status : written == sizeof(ogd_event_t) ? 0 : -1;
}

static inline int _ui_close_requested(void)
{
    uint32_t info[UI_INFO_WORDS];
    int status
        = _ui_describe_resource(_surface_path, UI_TEXT_SIZE(_surface_path), info, sizeof(info));
    return status ? status : (info[UI_INFO_FLAGS] & GUI_SURFACE_CLOSE_REQUESTED) != 0;
}

static inline int _ui_close_surface(uint32_t surface)
{
    uint32_t ignored;
    return _ui_edit(surface, GUI_SURFACE_OP_REQUEST_CLOSE, &ignored, 0);
}

static inline int _ui_draw(uint32_t surface, const void *commands, uint32_t size)
{
    return _ui_edit(surface, GUI_SURFACE_OP_DRAW, commands, size);
}

static inline int _ui_create_image(
    uint32_t surface, const void *input, uint32_t size, uint32_t *image_id)
{
    uint32_t written;
    int status = _ui_control(
        surface, GUI_SURFACE_OP_CREATE_IMAGE, input, size, image_id, sizeof(*image_id), &written);
    return status ? status : written == sizeof(*image_id) ? 0 : -1;
}

static inline int _ui_destroy_image(uint32_t surface, uint32_t image_id)
{
    return _ui_edit(surface, GUI_SURFACE_OP_DESTROY_IMAGE, &image_id, sizeof(image_id));
}

#endif
