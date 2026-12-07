/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include <CORE/fs.h>
#include <orbit/draw.h>
#include <orbit/rsrc.h>
#include <orbit/task.h>
#include <orbit/ui.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define ROOT_PATH "file://"
#define SURFACE_ROOT_PATH "surface://"
#define APP_TITLE "Files"

enum {
    FS_KIND_FILE = 1u,
    FS_KIND_DIR = 2u,
    PATH_CAP = 512u,
    NAME_CAP = 128u,
    STATUS_CAP = 256u,
    LIST_BUF_CAP = 4096u,
    MAX_ENTRIES = 128u,
    ICON_W = 32u,
    ICON_H = 32u,
    TILE_W = 80,
    TILE_H = 60,
    LABEL_LINE_H = 16,
    GRID_PAD = 10,
    GRID_GAP_X = 8,
    GRID_GAP_Y = 8,
};

enum {
    ID_UP = 1,
    ID_REFRESH,
    ID_PATH_INPUT,
    ID_GO,
    ID_CANVAS,
    ID_STATUS,
};

typedef struct
{
    char name[NAME_CAP];
    uint32_t kind;
    uint64_t size;
    uint64_t child_count;
    int32_t x;
    int32_t y;
} _entry_t;

static const uint8_t _folder_bits[128] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x03, 0x80, 0x00, 0x00,
    0x0e, 0x60, 0x00, 0x00, 0x0b, 0x18, 0x00, 0x00, 0x08, 0xc6, 0x00, 0x00, 0x08, 0x31, 0x9c, 0x00,
    0x08, 0x0c, 0x63, 0x00, 0x08, 0x03, 0x00, 0xc0, 0x08, 0x00, 0xc0, 0x40, 0x08, 0x00, 0x30, 0x40,
    0x08, 0x00, 0x0c, 0x30, 0x08, 0x00, 0x03, 0x10, 0x08, 0x00, 0x00, 0xd0, 0x08, 0x00, 0x00, 0x50,
    0x08, 0x00, 0x00, 0x50, 0x08, 0x00, 0x00, 0x50, 0x08, 0x00, 0x00, 0x50, 0x08, 0x00, 0x00, 0x50,
    0x0c, 0x00, 0x00, 0x50, 0x03, 0x00, 0x00, 0x50, 0x00, 0xc0, 0x00, 0x50, 0x00, 0x30, 0x00, 0x50,
    0x00, 0x0c, 0x00, 0x50, 0x00, 0x03, 0x00, 0x50, 0x00, 0x00, 0xc0, 0x50, 0x00, 0x00, 0x30, 0x50,
    0x00, 0x00, 0x0c, 0x50, 0x00, 0x00, 0x03, 0x60, 0x00, 0x00, 0x00, 0xc0, 0x00, 0x00, 0x00, 0x00,
};

static const uint8_t _app_bits[128] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x80, 0x00, 0x00, 0x06, 0x60, 0x00,
    0x00, 0x1c, 0x18, 0x00, 0x00, 0x63, 0x06, 0x00, 0x01, 0xc0, 0xc1, 0x80, 0x06, 0x30, 0x30, 0x60,
    0x18, 0x0c, 0x0c, 0x18, 0x20, 0x03, 0x03, 0x06, 0x38, 0x00, 0xc0, 0xda, 0x26, 0x00, 0x30, 0x62,
    0x21, 0x80, 0x0d, 0xa2, 0x20, 0x60, 0x07, 0x22, 0x20, 0x18, 0x19, 0x22, 0x20, 0x06, 0x61, 0x22,
    0x20, 0x01, 0x81, 0x22, 0x20, 0x00, 0x81, 0xc2, 0x24, 0x00, 0x81, 0x02, 0x23, 0x00, 0x80, 0x02,
    0x24, 0xc0, 0x80, 0x02, 0x23, 0x20, 0x80, 0x02, 0x30, 0x80, 0x80, 0x02, 0x0c, 0x00, 0x80, 0x0c,
    0x03, 0x00, 0x80, 0x30, 0x00, 0xc0, 0x80, 0xc0, 0x00, 0x30, 0x83, 0x00, 0x00, 0x0c, 0x8c, 0x00,
    0x00, 0x03, 0xb0, 0x00, 0x00, 0x00, 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

static const uint8_t _file_bits[128] = {
    0x00, 0x80, 0x00, 0x00, 0x00, 0xe0, 0x00, 0x00, 0x00, 0x98, 0x00, 0x00, 0x00, 0x86, 0x00, 0x00,
    0x00, 0x81, 0x80, 0x00, 0x00, 0x80, 0x60, 0x00, 0x00, 0x80, 0x30, 0x00, 0x00, 0x80, 0x30, 0x00,
    0x00, 0x80, 0x28, 0x00, 0x00, 0x80, 0x24, 0x00, 0x00, 0x80, 0x24, 0x00, 0x00, 0x98, 0x22, 0x00,
    0x00, 0x86, 0x19, 0x00, 0x00, 0x81, 0x87, 0x00, 0x00, 0x80, 0x01, 0x80, 0x00, 0x90, 0x00, 0x80,
    0x00, 0x8c, 0x00, 0x80, 0x00, 0x83, 0x00, 0x80, 0x00, 0x80, 0xc0, 0x80, 0x00, 0x98, 0x30, 0x80,
    0x00, 0x86, 0x0c, 0x80, 0x00, 0x81, 0x80, 0x80, 0x00, 0x80, 0x60, 0x80, 0x00, 0xc0, 0x00, 0x80,
    0x00, 0x30, 0x00, 0x80, 0x00, 0x0c, 0x00, 0x80, 0x00, 0x03, 0x00, 0x80, 0x00, 0x00, 0xc0, 0x80,
    0x00, 0x00, 0x30, 0x80, 0x00, 0x00, 0x0c, 0x80, 0x00, 0x00, 0x03, 0x80, 0x00, 0x00, 0x00, 0x80,
};

static rsrc_handle_t _surface;
static ui_draw_t _draw;
static ogd_expose_event_t _expose;
static bool _has_expose;
static uint32_t _img_folder;
static uint32_t _img_app;
static uint32_t _img_file;

static char _cwd[PATH_CAP];
static char _status[STATUS_CAP];

static _entry_t _entries[MAX_ENTRIES];
static uint32_t _entry_count;
static bool _truncated;

static struct
{
    int32_t x, y, width, height;
} _selection_bounds;
static int32_t _selected = -1;

static void _buf_append(char *dst, uint32_t cap, uint32_t *pos, const char *src)
{
    if (cap == 0 || src == NULL)
        return;
    while (*src != '\0' && *pos + 1u < cap)
        dst[(*pos)++] = *src++;
    dst[*pos] = '\0';
}

static void _buf_append_u64(char *dst, uint32_t cap, uint32_t *pos, uint64_t value)
{
    char digits[24];
    uint32_t count = 0;
    do {
        digits[count++] = (char) ('0' + (value % 10u));
        value /= 10u;
    } while (value != 0);
    while (count != 0 && *pos + 1u < cap)
        dst[(*pos)++] = digits[--count];
    if (cap != 0)
        dst[*pos] = '\0';
}

static void _format_size(uint64_t size, char *out, uint32_t cap)
{
    uint32_t pos = 0;
    out[0] = '\0';
    if (size < 1024u) {
        _buf_append_u64(out, cap, &pos, size);
        _buf_append(out, cap, &pos, " B");
    } else if (size < 1024u * 1024u) {
        _buf_append_u64(out, cap, &pos, size / 1024u);
        _buf_append(out, cap, &pos, " KB");
    } else {
        _buf_append_u64(out, cap, &pos, size / (1024u * 1024u));
        _buf_append(out, cap, &pos, " MB");
    }
}

static const char *_status_message(orbit_status_t status)
{
    if (status == ORBIT_OK)
        return "OK";
    if (status == ORBIT_ERR_NOT_FOUND)
        return "Not found";
    if (status == ORBIT_ERR_PERMISSION_DENIED)
        return "Permission denied";
    if (status == ORBIT_ERR_ALREADY_EXISTS)
        return "Already exists";
    if (status == ORBIT_ERR_NOT_DIRECTORY)
        return "Not a directory";
    if (status == ORBIT_ERR_IS_DIRECTORY)
        return "Is a directory";
    if (status == ORBIT_ERR_NOT_SUPPORTED)
        return "Not supported";
    if (status == ORBIT_ERR_NO_MEMORY)
        return "Out of memory";
    if (status == ORBIT_ERR_INVALID_ARGUMENT)
        return "Invalid argument";
    return "Operation failed";
}

static void _set_status(const char *msg)
{
    uint32_t pos = 0;
    _status[0] = '\0';
    _buf_append(_status, sizeof(_status), &pos, msg);
}

static void _set_status_action(const char *prefix, const char *target, orbit_status_t status)
{
    uint32_t pos = 0;
    _status[0] = '\0';
    _buf_append(_status, sizeof(_status), &pos, prefix);
    if (target != NULL && target[0] != '\0') {
        _buf_append(_status, sizeof(_status), &pos, " ");
        _buf_append(_status, sizeof(_status), &pos, target);
    }
    if (status != ORBIT_OK) {
        _buf_append(_status, sizeof(_status), &pos, ": ");
        _buf_append(_status, sizeof(_status), &pos, _status_message(status));
    }
}

static char _ascii_lower(char ch)
{
    return (ch >= 'A' && ch <= 'Z') ? (char) (ch + ('a' - 'A')) : ch;
}

static int _casecmp(const char *a, const char *b)
{
    while (*a != '\0' && *b != '\0') {
        char la = _ascii_lower(*a);
        char lb = _ascii_lower(*b);
        if (la != lb)
            return la < lb ? -1 : 1;
        a++;
        b++;
    }
    return *a == *b ? 0 : (*a == '\0' ? -1 : 1);
}

static bool _ends_with_orb(const char *name)
{
    size_t len = strlen(name);
    return len >= 4u && _casecmp(name + len - 4u, ".orb") == 0;
}

static bool _is_root(const char *path)
{
    return strcmp(path, ROOT_PATH) == 0;
}

static bool _join_path(const char *dir, const char *name, char *out, uint32_t cap)
{
    uint32_t pos = 0;
    size_t dir_len = strlen(dir);
    size_t name_len = strlen(name);
    bool need_slash = dir_len > 0 && dir[dir_len - 1u] != '/';
    if (dir_len + (need_slash ? 1u : 0u) + name_len + 1u > cap)
        return false;
    out[0] = '\0';
    _buf_append(out, cap, &pos, dir);
    if (need_slash)
        _buf_append(out, cap, &pos, "/");
    _buf_append(out, cap, &pos, name);
    return true;
}

static bool _parent_path(const char *path, char *out, uint32_t cap)
{
    size_t root_len = strlen(ROOT_PATH);
    size_t len = strlen(path);
    if (len <= root_len || strncmp(path, ROOT_PATH, root_len) != 0)
        return false;
    size_t cut = len;
    while (cut > root_len && path[cut - 1u] != '/')
        cut--;
    if (cut > root_len && path[cut - 1u] == '/')
        cut--;
    if (cut < root_len)
        cut = root_len;
    if (cut + 1u > cap)
        return false;
    memcpy(out, path, cut);
    out[cut] = '\0';
    return true;
}

static bool _normalize_path(const char *raw, char *out, uint32_t cap)
{
    size_t root_len = strlen(ROOT_PATH);
    while (*raw == ' ' || *raw == '\t')
        raw++;
    size_t len = strlen(raw);
    while (len > 0 && (raw[len - 1u] == ' ' || raw[len - 1u] == '\t'))
        len--;
    if (len == 0) {
        if (strlen(ROOT_PATH) + 1u > cap)
            return false;
        strcpy(out, ROOT_PATH);
        return true;
    }
    if (len < root_len || strncmp(raw, ROOT_PATH, root_len) != 0)
        return false;
    while (len > root_len && raw[len - 1u] == '/')
        len--;
    if (len + 1u > cap)
        return false;
    memcpy(out, raw, len);
    out[len] = '\0';
    return true;
}

static void _sort_entries(void)
{
    for (uint32_t i = 1u; i < _entry_count; ++i) {
        _entry_t key = _entries[i];
        uint32_t j = i;
        while (j > 0) {
            const _entry_t *prev = &_entries[j - 1u];
            bool prev_dir = prev->kind == FS_KIND_DIR;
            bool key_dir = key.kind == FS_KIND_DIR;
            if (prev_dir != key_dir ? prev_dir : _casecmp(prev->name, key.name) <= 0)
                break;
            _entries[j] = _entries[j - 1u];
            j--;
        }
        _entries[j] = key;
    }
}

static void _layout_icons(void)
{
    int32_t width = _has_expose ? (int32_t) _expose.width : 360;
    int32_t cols = (width - 2 * GRID_PAD + GRID_GAP_X) / (TILE_W + GRID_GAP_X);
    if (cols < 1)
        cols = 1;
    for (uint32_t i = 0; i < _entry_count; ++i) {
        int32_t col = (int32_t) (i % (uint32_t) cols);
        int32_t row = (int32_t) (i / (uint32_t) cols);
        _entries[i].x = GRID_PAD + col * (TILE_W + GRID_GAP_X);
        _entries[i].y = GRID_PAD + row * (TILE_H + GRID_GAP_Y);
    }
}

static void _set_default_status(void)
{
    uint32_t pos = 0;
    _status[0] = '\0';
    if (_selected >= 0 && (uint32_t) _selected < _entry_count) {
        const _entry_t *e = &_entries[_selected];
        _buf_append(_status, sizeof(_status), &pos, e->name);
        if (e->kind == FS_KIND_DIR) {
            _buf_append(_status, sizeof(_status), &pos, " (Folder, ");
            _buf_append_u64(_status, sizeof(_status), &pos, e->child_count);
            _buf_append(_status, sizeof(_status), &pos, e->child_count == 1u ? " item)" : " items)");
        } else {
            char size_str[32];
            _format_size(e->size, size_str, sizeof(size_str));
            _buf_append(
                _status,
                sizeof(_status),
                &pos,
                _ends_with_orb(e->name) ? " (Application, " : " (File, ");
            _buf_append(_status, sizeof(_status), &pos, size_str);
            _buf_append(_status, sizeof(_status), &pos, ")");
        }
        return;
    }
    _buf_append_u64(_status, sizeof(_status), &pos, _entry_count);
    _buf_append(_status, sizeof(_status), &pos, _entry_count == 1u ? " item in " : " items in ");
    _buf_append(_status, sizeof(_status), &pos, _cwd);
    if (_truncated)
        _buf_append(_status, sizeof(_status), &pos, " (truncated)");
}

static orbit_status_t _load_directory(const char *path)
{
    static uint8_t list_buf[LIST_BUF_CAP];
    rsrc_handle_t dir = RSRC_INVALID;
    orbit_status_t status = rsrc_open(path, CORE_FS_RIGHT_LIST, &dir);
    if (status != ORBIT_OK) {
        _set_status_action("Cannot open", path, status);
        return status;
    }

    uint32_t count = 0;
    bool truncated = false;
    uint64_t cursor = 0;
    for (;;) {
        uint32_t written = 0;
        status = rsrc_list(dir, cursor, list_buf, sizeof(list_buf), &written);
        if (status != ORBIT_OK) {
            rsrc_close(dir);
            _set_status_action("Cannot list", path, status);
            return status;
        }
        if (written == 0)
            break;
        uint32_t offset = 0;
        while (offset + 8u <= written) {
            uint32_t entry_size = 0, kind = 0;
            memcpy(&entry_size, list_buf + offset, 4u);
            memcpy(&kind, list_buf + offset + 4u, 4u);
            if (entry_size < 8u || entry_size > written - offset)
                break;
            uint32_t name_len = entry_size - 8u;
            if (count < MAX_ENTRIES && name_len > 0 && name_len < NAME_CAP) {
                _entry_t *e = &_entries[count++];
                memcpy(e->name, list_buf + offset + 8u, name_len);
                e->name[name_len] = '\0';
                e->kind = kind;
                e->size = 0;
                e->child_count = 0;
            } else if (count >= MAX_ENTRIES) {
                truncated = true;
            }
            offset += entry_size;
        }
        cursor += written;
        if (truncated)
            break;
    }
    rsrc_close(dir);

    for (uint32_t i = 0; i < count; ++i) {
        char child_path[PATH_CAP];
        if (!_join_path(path, _entries[i].name, child_path, sizeof(child_path)))
            continue;
        core_fs_info_t info;
        uint32_t desc_written = 0;
        if (rsrc_describe(child_path, &info, sizeof(info), &desc_written) == ORBIT_OK
            && desc_written >= sizeof(info)) {
            _entries[i].kind = info.kind;
            _entries[i].size = info.size;
            _entries[i].child_count = info.child_count;
        }
    }

    if (path != _cwd)
        strcpy(_cwd, path);
    _entry_count = count;
    _truncated = truncated;
    _sort_entries();
    _layout_icons();
    _selected = -1;
    _set_default_status();
    return ORBIT_OK;
}

static void _launch_app(const _entry_t *e)
{
    char full_path[PATH_CAP];
    if (!_join_path(_cwd, e->name, full_path, sizeof(full_path))) {
        _set_status("Path too long");
        return;
    }

    rsrc_handle_t pkg = RSRC_INVALID;
    orbit_status_t status = rsrc_open(full_path, CORE_FS_RIGHT_READ, &pkg);
    if (status != ORBIT_OK) {
        _set_status_action("Cannot open", e->name, status);
        return;
    }

    rsrc_handle_t surf_root = RSRC_INVALID;
    status = rsrc_open(SURFACE_ROOT_PATH, GUI_SURFACE_RIGHT_CREATE, &surf_root);
    if (status != ORBIT_OK) {
        rsrc_close(pkg);
        _set_status_action("Cannot create tab for", e->name, status);
        return;
    }

    gui_surface_info_t info
        = {.width = 0, .height = 0, .flags = GUI_SURFACE_RESIZABLE | GUI_SURFACE_TAB};
    char surf_path[32];
    uint32_t surf_path_len = 0;
    status = rsrc_control(
        surf_root,
        GUI_SURFACE_OP_CREATE,
        &info,
        sizeof(info),
        surf_path,
        sizeof(surf_path) - 1u,
        &surf_path_len);
    rsrc_close(surf_root);
    if (status != ORBIT_OK) {
        rsrc_close(pkg);
        _set_status_action("Cannot create surface for", e->name, status);
        return;
    }
    surf_path[surf_path_len] = '\0';

    const uint32_t rights = GUI_SURFACE_RIGHT_EDIT | GUI_SURFACE_RIGHT_EVENTS;
    rsrc_handle_t child_surf = RSRC_INVALID;
    status = rsrc_open(surf_path, rights, &child_surf);
    if (status != ORBIT_OK) {
        rsrc_close(pkg);
        _set_status_action("Cannot open surface for", e->name, status);
        return;
    }

    const char binding[] = "surface";
    uint32_t words[6] = {pkg, 0u, 1u, (uint32_t) (sizeof(binding) - 1u), rights, child_surf};
    uint8_t spawn_req[sizeof(words) + sizeof(binding) - 1u];
    memcpy(spawn_req, words, sizeof(words));
    memcpy(spawn_req + sizeof(words), binding, sizeof(binding) - 1u);

    rsrc_handle_t child_task = RSRC_INVALID;
    status = task_spawn(spawn_req, sizeof(spawn_req), &child_task);
    if (status != ORBIT_OK)
        ui_request_close(child_surf);
    rsrc_close(child_surf);
    rsrc_close(pkg);
    if (status == ORBIT_OK) {
        rsrc_close(child_task);
        _set_status_action("Launched", e->name, ORBIT_OK);
    } else {
        _set_status_action("Failed to launch", e->name, status);
    }
}

static bool _activate_entry(uint32_t idx)
{
    if (idx >= _entry_count)
        return false;
    const _entry_t *e = &_entries[idx];
    if (e->kind == FS_KIND_DIR) {
        char next_path[PATH_CAP];
        if (_join_path(_cwd, e->name, next_path, sizeof(next_path)))
            _load_directory(next_path);
        else
            _set_status("Path too long");
        return true;
    }
    if (_ends_with_orb(e->name)) {
        _launch_app(e);
        ui_set_text(_surface, ID_STATUS, _status);
    }
    return false;
}

static const uint8_t _font_advance[95] = {
    5,  4, 7, 7, 8, 7, 8, 4, 5, 5, 5, 7, 4, 6, 4, 5, 7, 6, 7, 7, 8, 7, 7, 7, 7, 7, 4, 4, 8, 6, 8, 8,
    10, 8, 8, 8, 8, 8, 7, 8, 8, 6, 7, 8, 7, 9, 8, 8, 8, 8, 8, 8, 7, 8, 8, 9, 8, 7, 8, 5, 5, 5, 6, 8,
    2,  8, 8, 8, 8, 8, 7, 8, 8, 4, 7, 8, 5, 9, 8, 8, 8, 8, 7, 8, 6, 8, 8, 9, 8, 8, 8, 6, 4, 6, 6,
};

static const uint8_t _font_right[95] = {
    1, 3, 6, 6, 7, 6, 7, 3, 4, 4, 4, 6, 3, 5, 3, 4, 6, 5, 6, 6, 7, 6, 6, 6, 6, 6, 3, 3, 7, 5, 7, 7,
    9, 7, 7, 7, 7, 7, 7, 7, 7, 5, 7, 7, 6, 8, 7, 7, 7, 7, 7, 7, 7, 7, 7, 8, 7, 7, 7, 4, 4, 4, 6, 7,
    1, 7, 7, 7, 7, 7, 6, 7, 7, 3, 7, 7, 4, 8, 7, 7, 7, 7, 7, 7, 6, 7, 7, 8, 7, 7, 7, 5, 3, 5, 5,
};

static int32_t _glyph_width(unsigned char ch)
{
    if (ch < 32u || ch > 126u)
        ch = '?';
    return (int32_t) _font_advance[ch - 32u];
}

static int32_t _text_width(const char *str)
{
    int32_t width = 0, trailing = 0;
    while (*str != '\0') {
        unsigned char ch = (unsigned char) *str++;
        if (ch < 32u || ch > 126u)
            ch = '?';
        width += (int32_t) _font_advance[ch - 32u];
        trailing = (int32_t) _font_advance[ch - 32u] - (int32_t) _font_right[ch - 32u];
    }
    return width - trailing;
}

static void _draw_entry_image(uint32_t icon_id, int32_t ix, int32_t iy, uint32_t ink)
{
    if (icon_id != 0)
        ui_draw_image(&_draw, icon_id, ix, iy, ink);
    else
        ui_draw_rect(&_draw, ix, iy, ICON_W, ICON_H, ink);
}

static void _draw_selected_tile(
    const _entry_t *entry, uint32_t icon_id, uint32_t ink, uint32_t background)
{
    int32_t width = _text_width(entry->name) + 8;
    if (width < TILE_W)
        width = TILE_W;
    if (width > (int32_t) _expose.width)
        width = (int32_t) _expose.width;
    int32_t x = entry->x + (TILE_W - width) / 2;
    if (x + width > (int32_t) _expose.width)
        x = (int32_t) _expose.width - width;
    if (x < 0)
        x = 0;

    uint32_t breaks[NAME_CAP + 1] = {0};
    uint32_t lines = 0, offset = 0;
    while (entry->name[offset]) {
        int32_t used = 0;
        do {
            used += _glyph_width((unsigned char) entry->name[offset++]);
        } while (entry->name[offset]
                 && used + _glyph_width((unsigned char) entry->name[offset]) <= width - 3);
        breaks[++lines] = offset;
    }
    int32_t height = TILE_H + (lines > 1 ? (int32_t) (lines - 1) * LABEL_LINE_H : 0);
    int32_t y = entry->y;
    if (y + height > (int32_t) _expose.height)
        y = (int32_t) _expose.height - height;
    if (y < 0)
        y = 0;
    _selection_bounds.x = x;
    _selection_bounds.y = y;
    _selection_bounds.width = width;
    _selection_bounds.height = height;
    ui_draw_fill(&_draw, x, y, width, height, background);
    _draw_entry_image(icon_id, x + (width - (int32_t) ICON_W) / 2, y + 6, ink);
    char line[NAME_CAP];
    for (uint32_t i = 0; i < lines; ++i) {
        uint32_t len = breaks[i + 1] - breaks[i];
        memcpy(line, entry->name + breaks[i], len);
        line[len] = '\0';
        int32_t tx = x + (width - _text_width(line) + 1) / 2;
        ui_draw_text_n(
            &_draw, tx, y + 7 + (int32_t) ICON_H + (int32_t) i * LABEL_LINE_H, ink, line, len);
    }
}

static void _draw_icon_tile(uint32_t index, bool selected)
{
    const _entry_t *e = &_entries[index];
    uint32_t bg = ui_color_rgb(&_expose, 255, 255, 255);
    uint32_t fg = ui_color_rgb(&_expose, 0, 0, 0);
    uint32_t icon_id = e->kind == FS_KIND_DIR    ? _img_folder
                       : _ends_with_orb(e->name) ? _img_app
                                                 : _img_file;
    if (selected) {
        _draw_selected_tile(e, icon_id, bg, fg);
        return;
    }

    int32_t ix = e->x + (TILE_W - (int32_t) ICON_W) / 2;
    int32_t iy = e->y + 6;
    _draw_entry_image(icon_id, ix, iy, fg);

    char short_name[NAME_CAP];
    int32_t max_w = TILE_W - 4;
    int32_t text_w = _text_width(e->name);
    if (text_w <= max_w) {
        strcpy(short_name, e->name);
    } else {
        int32_t dots_w = _text_width("..");
        int32_t acc = 0;
        uint32_t len = 0;
        while (e->name[len] != '\0' && len + 3u < sizeof(short_name)) {
            int32_t gw = _glyph_width((unsigned char) e->name[len]);
            if (acc + gw + dots_w > max_w)
                break;
            short_name[len] = e->name[len];
            acc += gw;
            len++;
        }
        short_name[len] = '.';
        short_name[len + 1u] = '.';
        short_name[len + 2u] = '\0';
        text_w = _text_width(short_name);
    }
    int32_t tx = e->x + (TILE_W - text_w + 1) / 2;
    if (tx < e->x + 2)
        tx = e->x + 2;
    ui_draw_text(&_draw, tx, iy + (int32_t) ICON_H + 1, fg, short_name);
}

static void _render_canvas(void)
{
    if (!_has_expose || _expose.width == 0 || _expose.height == 0)
        return;
    uint32_t bg = ui_color_rgb(&_expose, 255, 255, 255);
    uint32_t fg = ui_color_rgb(&_expose, 0, 0, 0);

    _selection_bounds.width = 0;
    UI_DRAW(_surface, &_draw, ID_CANVAS)
    {
        ui_draw_fill(&_draw, 0, 0, _expose.width, _expose.height, bg);
        if (_entry_count == 0) {
            ui_draw_text(&_draw, 12, 12, fg, "Empty directory.");
        } else {
            for (uint32_t i = 0; i < _entry_count; ++i)
                if ((int32_t) i != _selected && _entries[i].y < (int32_t) _expose.height)
                    _draw_icon_tile(i, false);
            if (_selected >= 0 && (uint32_t) _selected < _entry_count)
                _draw_icon_tile((uint32_t) _selected, true);
        }
    }
}

static int32_t _hit_icon(int32_t x, int32_t y)
{
    if (_selected >= 0 && x >= _selection_bounds.x
        && x < _selection_bounds.x + _selection_bounds.width && y >= _selection_bounds.y
        && y < _selection_bounds.y + _selection_bounds.height)
        return _selected;
    for (uint32_t i = 0; i < _entry_count; ++i) {
        const _entry_t *e = &_entries[i];
        if (x >= e->x && x < e->x + TILE_W && y >= e->y && y < e->y + TILE_H)
            return (int32_t) i;
    }
    return -1;
}

static void _build_document(ui_tree_t *tree)
{
    uint32_t up_flags = _is_root(_cwd) ? OGD_NODE_FLAG_DISABLED : 0u;

    UI_BOX(
        tree,
        .flags = OGD_NODE_FLAG_VERTICAL,
        .width = UI_FULL,
        .height = UI_FULL,
        .padding = 6,
        .gap = 5,
        .align = OGD_ALIGNMENT_STRETCH,
        .label = APP_TITLE)
    {
        UI_BOX(tree, .width = UI_FULL, .gap = 4, .align = OGD_ALIGNMENT_CENTER)
        {
            UI_BUTTON(tree, .id = ID_UP, .flags = up_flags, .padding = 2, .border = 1, .label = "Up");
            UI_BUTTON(tree, .id = ID_REFRESH, .padding = 2, .border = 1, .label = "Refresh");
            UI_TEXT_INPUT(
                tree, .id = ID_PATH_INPUT, .width = UI_FULL, .height = UI_PX(27), .text = _cwd);
            UI_BUTTON(tree, .id = ID_GO, .padding = 2, .border = 1, .label = "Go");
        }

        UI_VIEWPORT(tree, .id = ID_CANVAS, .width = UI_FULL, .height = UI_FULL, .border = 1);

        UI_TEXT(
            tree, .id = ID_STATUS, .flags = OGD_NODE_FLAG_WRAP, .width = UI_FULL, .label = _status);
    }
}

static orbit_status_t _render_ui(bool initial)
{
    orbit_status_t status = ORBIT_OK;
    ui_tree_t tree;
    UI_TREE(&tree)
    {
        _build_document(&tree);
        status = initial ? ui_set_root(_surface, &tree)
                         : ui_replace(_surface, OGD_ANONYMOUS, &tree);
    }
    return status;
}

static void _navigate_from_input(void)
{
    char raw[PATH_CAP], normalized[PATH_CAP];
    uint32_t len = 0;
    if (ui_get_text(_surface, ID_PATH_INPUT, raw, sizeof(raw), &len) != ORBIT_OK)
        return;
    if (!_normalize_path(raw, normalized, sizeof(normalized))) {
        _set_status("Path must start with file://");
        return;
    }
    _load_directory(normalized);
}

static void _handle_canvas_pointer(const ogd_pointer_event_t *ptr)
{
    if (ptr->kind != OGD_POINTER_EVENT_PRESS)
        return;
    int32_t idx = _hit_icon(ptr->x, ptr->y);
    if (idx >= 0 && ptr->clicks >= 2u) {
        _selected = idx;
        if (_activate_entry((uint32_t) idx))
            _render_ui(false);
        return;
    }
    if (_selected != idx) {
        _selected = idx;
        _set_default_status();
        ui_set_text(_surface, ID_STATUS, _status);
        _render_canvas();
    }
}

static int _handle_event(const ogd_event_t *ev)
{
    if (ev->type == OGD_EVENT_STATE) {
        if ((ev->data.state.flags & GUI_SURFACE_CLOSE_REQUESTED) != 0)
            return 1;
        if ((ev->data.state.flags & GUI_SURFACE_VISIBLE) != 0 && _has_expose) {
            _render_canvas();
        }
        return 0;
    }
    if (ev->type == OGD_EVENT_OVERFLOW) {
        if (ui_close_requested() != 0)
            return 1;
        _render_ui(false);
        return 0;
    }
    if (ev->type == OGD_EVENT_EXPOSE && ev->id == ID_CANVAS) {
        bool resized = !_has_expose || _expose.width != ev->data.expose.width
                       || _expose.height != ev->data.expose.height;
        _expose = ev->data.expose;
        _has_expose = true;
        if (resized)
            _layout_icons();
        _render_canvas();
        return 0;
    }
    if (ev->type == OGD_EVENT_POINTER && ev->id == ID_CANVAS) {
        _handle_canvas_pointer(&ev->data.pointer);
        return 0;
    }
    if (ev->type != OGD_EVENT_ACTIVATE)
        return 0;

    if (ev->id == ID_UP) {
        char parent[PATH_CAP];
        if (_parent_path(_cwd, parent, sizeof(parent)))
            _load_directory(parent);
    } else if (ev->id == ID_REFRESH) {
        _load_directory(_cwd);
    } else if (ev->id == ID_GO || ev->id == ID_PATH_INPUT) {
        _navigate_from_input();
    } else {
        return 0;
    }

    _render_ui(false);
    return 0;
}

static int _run_files(rsrc_handle_t surface)
{
    _surface = surface;
    ui_draw_init(&_draw);
    ui_image_create_mask(surface, ICON_W, ICON_H, _folder_bits, &_img_folder);
    ui_image_create_mask(surface, ICON_W, ICON_H, _app_bits, &_img_app);
    ui_image_create_mask(surface, ICON_W, ICON_H, _file_bits, &_img_file);

    strcpy(_cwd, ROOT_PATH);
    _load_directory(_cwd);
    if (_render_ui(true) != ORBIT_OK) {
        ui_draw_free(&_draw);
        return 1;
    }

    for (;;) {
        ogd_event_t ev;
        if (ui_next_event(surface, &ev) != ORBIT_OK)
            break;
        if (_handle_event(&ev) != 0) {
            ui_draw_free(&_draw);
            return ui_request_close(surface) != ORBIT_OK;
        }
        int closing = ui_close_requested();
        if (closing < 0)
            break;
        if (closing) {
            ui_draw_free(&_draw);
            return ui_request_close(surface) != ORBIT_OK;
        }
    }
    ui_draw_free(&_draw);
    return 1;
}

int main(void)
{
    rsrc_handle_t surface;
    if (ui_open(&surface) != ORBIT_OK)
        return 1;
    int status = _run_files(surface);
    rsrc_close(surface);
    return status;
}
