/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include <CORE/fs.h>
#include <CORE/hal.h>
#include <CORE/ustar.h>
#include <TMPFS/tmpfs.h>
#include <string.h>

#define USTAR_BLOCK_SIZE 512u
#define USTAR_PATH_MAX 256u

typedef struct _tmpfs_node
{
    core_rsrc_kind_t kind;
    bool archived, archive_children_cached;
    union {
        uint8_t *data;
        const uint8_t *archive_data;
    };
    size_t size;
    struct _tmpfs_node *parent;
    struct _tmpfs_node *children;
    struct _tmpfs_node *next;
    char name[];
} _tmpfs_node_t;

struct _core_tmpfs
{
    _tmpfs_node_t *root;
    _tmpfs_node_t *detached;
    const uint8_t *archive;
    size_t archive_size;
    hal_lock_t lock;
};

typedef struct
{
    char path[USTAR_PATH_MAX + 1u];
    const uint8_t *data;
    size_t size;
    core_rsrc_kind_t kind;
} _archive_entry_t;

static _tmpfs_node_t *_insert_node(
    _tmpfs_node_t **link,
    _tmpfs_node_t *parent,
    const char *name,
    size_t name_size,
    core_rsrc_kind_t kind,
    const _archive_entry_t *entry)
{
    if (name_size > SIZE_MAX - sizeof(_tmpfs_node_t) - 1u)
        return NULL;
    _tmpfs_node_t *node = core_malloc(sizeof(*node) + name_size + 1u);
    if (node == NULL)
        return NULL;
    memset(node, 0, sizeof(*node));
    memcpy(node->name, name, name_size);
    node->name[name_size] = '\0';
    node->kind = kind;
    if (entry != NULL) {
        node->archived = true;
        node->archive_data = entry->data;
        node->size = entry->size;
    }
    node->parent = parent;
    node->next = *link;
    *link = node;
    return node;
}

static void _destroy_tree(_tmpfs_node_t *node)
{
    while (node != NULL) {
        _tmpfs_node_t *next = node->next;
        _destroy_tree(node->children);
        if (!node->archived)
            core_free(node->data);
        core_free(node);
        node = next;
    }
}

static void _destroy(void *context)
{
    core_tmpfs_t *mount = context;
    _destroy_tree(mount->root);
    _destroy_tree(mount->detached);
    core_free(mount);
}

static bool _name_is(const char *child, const char *name, size_t size)
{
    return strncmp(child, name, size) == 0 && child[size] == '\0';
}

static _tmpfs_node_t **_child_link(_tmpfs_node_t **link, const char *name, size_t name_size)
{
    while (*link != NULL && !_name_is((*link)->name, name, name_size))
        link = &(*link)->next;
    return link;
}

static bool _valid_name(const char *name, size_t name_size)
{
    return name != NULL && name_size != 0 && memchr(name, '/', name_size) == NULL
           && memchr(name, 0, name_size) == NULL;
}

static bool _ustar_parse_size(const char *field, size_t field_size, size_t *out_size)
{
    size_t index = 0, value = 0;
    while (index < field_size && (field[index] == ' ' || field[index] == '\0'))
        index++;
    while (index < field_size && field[index] >= '0' && field[index] <= '7') {
        unsigned int digit = (unsigned int) (field[index] - '0');
        if (value > ((size_t) -1 - digit) / 8u)
            return false;
        value = value * 8u + digit;
        index++;
    }
    while (index < field_size && (field[index] == ' ' || field[index] == '\0'))
        index++;
    if (index != field_size)
        return false;
    *out_size = value;
    return true;
}

static size_t _field_size(const char *field, size_t capacity)
{
    size_t size = 0;
    while (size < capacity && field[size] != '\0')
        size++;
    return size;
}

static core_status_t _archive_next(
    const uint8_t *archive, size_t size, size_t *offset, _archive_entry_t *entry)
{
    if (size - *offset < USTAR_BLOCK_SIZE)
        return CORE_ERROR_NOT_FOUND;
    const ustar_block_t *block = (const ustar_block_t *) (archive + *offset);
    if (memcmp(block->magic, "ustar", 5u) != 0)
        return CORE_ERROR_NOT_FOUND;
    if (block->flag != USTAR_NORMAL && block->flag != USTAR_DIRECTORY && block->flag != 0)
        return CORE_ERROR_NOT_SUPPORTED;

    size_t file_size;
    if (!_ustar_parse_size(block->size, sizeof(block->size), &file_size))
        return CORE_ERROR_INVALID_ARGUMENT;
    if (file_size > UINT32_MAX || file_size > SIZE_MAX - (USTAR_BLOCK_SIZE - 1u))
        return CORE_ERROR_OUT_OF_RANGE;
    size_t padded_size = (file_size + USTAR_BLOCK_SIZE - 1u) & ~(USTAR_BLOCK_SIZE - 1u);
    if (padded_size > size - *offset - USTAR_BLOCK_SIZE)
        return CORE_ERROR_OUT_OF_RANGE;

    size_t name_size = _field_size(block->filename, sizeof(block->filename));
    size_t prefix_size = _field_size(block->prefix, sizeof(block->prefix));
    char *path = entry->path;
    if (prefix_size != 0) {
        memcpy(path, block->prefix, prefix_size);
        path[prefix_size++] = '/';
    }
    memcpy(path + prefix_size, block->filename, name_size);
    size_t path_size = prefix_size + name_size;
    size_t start = 0;
    if (path_size >= 2u && path[0] == '.' && path[1] == '/')
        start = 2u;
    else if (path_size != 0 && path[0] == '/')
        start = 1u;
    bool directory = block->flag == USTAR_DIRECTORY;
    if (directory && path_size > start && path[path_size - 1u] == '/')
        path_size--;
    path_size -= start;
    if (start != 0)
        memmove(path, path + start, path_size);
    if (path_size == 1u && path[0] == '.')
        path_size = 0;
    path[path_size] = '\0';

    entry->kind = directory ? CORE_RSRC_KIND_DIRECTORY : CORE_RSRC_KIND_RESOURCE;
    entry->data = directory ? NULL : archive + *offset + USTAR_BLOCK_SIZE;
    entry->size = directory ? 0 : file_size;
    *offset += USTAR_BLOCK_SIZE + padded_size;
    return CORE_OK;
}

typedef struct
{
    const char *prefix;
    size_t prefix_size, offset;
} _archive_scan_t;

static _archive_scan_t _archive_scan(
    const core_tmpfs_t *mount, const _tmpfs_node_t *parent, char *buffer)
{
    if (mount->archive == NULL || parent->archive_children_cached
        || (parent != mount->root && !parent->archived))
        return (_archive_scan_t){0};
    char *end = buffer + USTAR_PATH_MAX + 1u;
    char *prefix = end;
    *prefix = '\0';
    for (; parent != mount->root; parent = parent->parent) {
        size_t length = strlen(parent->name);
        *--prefix = '/';
        prefix -= length;
        memcpy(prefix, parent->name, length);
    }
    return (_archive_scan_t){.prefix = prefix, .prefix_size = (size_t) (end - prefix)};
}

static const char *_archive_next_child(
    const uint8_t *archive, size_t end, _archive_scan_t *scan, _archive_entry_t *entry)
{
    while (_archive_next(archive, end, &scan->offset, entry) == CORE_OK) {
        if (strncmp(entry->path, scan->prefix, scan->prefix_size) != 0)
            continue;
        char *name = entry->path + scan->prefix_size;
        if (*name == '\0')
            continue;
        char *slash = strchr(name, '/');
        if (slash != NULL) {
            *slash = '\0';
            entry->kind = CORE_RSRC_KIND_DIRECTORY;
            entry->data = NULL;
            entry->size = 0;
        }
        return name;
    }
    return NULL;
}

static bool _archive_find(
    const uint8_t *archive,
    size_t end,
    _archive_scan_t scan,
    const char *name,
    size_t name_size,
    _archive_entry_t *out)
{
    _archive_entry_t scratch;
    _archive_entry_t *entry = out != NULL ? out : &scratch;
    scan.offset = 0;
    const char *child;
    while ((child = _archive_next_child(archive, end, &scan, entry)) != NULL)
        if (_name_is(child, name, name_size))
            return true;
    return false;
}

static bool _archive_lookup(
    const core_tmpfs_t *mount,
    const _tmpfs_node_t *parent,
    const char *name,
    size_t name_size,
    _archive_entry_t *entry)
{
    char buffer[USTAR_PATH_MAX + 2u];
    _archive_scan_t scan = _archive_scan(mount, parent, buffer);
    return scan.prefix != NULL
           && _archive_find(mount->archive, mount->archive_size, scan, name, name_size, entry);
}

static core_status_t _walk(core_tmpfs_t *mount, const char *path, _tmpfs_node_t **out)
{
    _tmpfs_node_t *node = mount->root;
    const char *cursor = path;
    if (*cursor == '/')
        cursor++;
    while (*cursor != '\0') {
        const char *slash = strchr(cursor, '/');
        size_t name_size = slash == NULL ? strlen(cursor) : (size_t) (slash - cursor);
        _tmpfs_node_t *child;
        if (node->kind != CORE_RSRC_KIND_DIRECTORY)
            return CORE_ERROR_NOT_DIRECTORY;
        child = *_child_link(&node->children, cursor, name_size);
        if (child == NULL) {
            _archive_entry_t entry;
            if (!_archive_lookup(mount, node, cursor, name_size, &entry))
                return CORE_ERROR_NOT_FOUND;
            child = _insert_node(&node->children, node, cursor, name_size, entry.kind, &entry);
            if (child == NULL)
                return CORE_ERROR_NO_MEMORY;
        }
        node = child;
        if (slash == NULL)
            break;
        cursor = slash + 1;
    }
    *out = node;
    return CORE_OK;
}

static core_status_t _resolve(
    void *context,
    vm_task_t *caller,
    const char *path,
    void **out_resource,
    core_rsrc_kind_t *out_kind)
{
    core_tmpfs_t *mount = context;
    _tmpfs_node_t *node;
    core_status_t status;
    (void) caller;
    if (path == NULL || (path[0] != '\0' && path[0] != '/'))
        return CORE_ERROR_INVALID_ARGUMENT;
    hal_lock_acquire(&mount->lock);
    status = _walk(mount, path, &node);
    if (status == CORE_OK) {
        *out_resource = node;
        *out_kind = node->kind;
    }
    hal_lock_release(&mount->lock);
    return status;
}

static core_status_t _write(_tmpfs_node_t *node, uint64_t offset, const void *data, size_t count)
{
    if (node->kind != CORE_RSRC_KIND_RESOURCE)
        return CORE_ERROR_IS_DIRECTORY;
    if (node->archived)
        return CORE_ERROR_PERMISSION_DENIED;
    if (count == 0)
        return CORE_OK;
    if (offset > SIZE_MAX - count)
        return CORE_ERROR_OUT_OF_RANGE;
    size_t end = (size_t) offset + count;
    if (end > node->size) {
        uint8_t *buffer = core_realloc(node->data, end);
        if (buffer == NULL)
            return CORE_ERROR_NO_MEMORY;
        if (offset > node->size)
            memset(buffer + node->size, 0, (size_t) offset - node->size);
        node->data = buffer;
        node->size = end;
    }
    memcpy(node->data + (size_t) offset, data, count);
    return CORE_OK;
}

static core_status_t _cache_archive_children(core_tmpfs_t *mount, _tmpfs_node_t *directory)
{
    char prefix_buffer[USTAR_PATH_MAX + 2u];
    _archive_scan_t scan = _archive_scan(mount, directory, prefix_buffer);
    if (scan.prefix == NULL)
        return CORE_OK;

    _tmpfs_node_t *ordered = NULL, **tail = &ordered;
    _archive_entry_t entry;
    const char *name;
    core_status_t status = CORE_OK;
    while ((name = _archive_next_child(mount->archive, mount->archive_size, &scan, &entry))
           != NULL) {
        size_t size = strlen(name);
        if (*_child_link(&ordered, name, size) != NULL)
            continue;

        _tmpfs_node_t **link = _child_link(&directory->children, name, size);
        if (*link != NULL) {
            *tail = *link;
            *link = (*link)->next;
            (*tail)->next = NULL;
        } else if (_insert_node(tail, directory, name, size, entry.kind, &entry) == NULL) {
            status = CORE_ERROR_NO_MEMORY;
            break;
        }
        tail = &(*tail)->next;
    }
    _tmpfs_node_t **remaining = &directory->children;
    while (*remaining != NULL)
        remaining = &(*remaining)->next;
    *remaining = ordered;
    directory->archive_children_cached = status == CORE_OK;
    return status;
}

static uint64_t _count_children(const core_tmpfs_t *mount, const _tmpfs_node_t *directory)
{
    uint64_t count = 0;
    char prefix_buffer[USTAR_PATH_MAX + 2u];
    _archive_scan_t scan = _archive_scan(mount, directory, prefix_buffer);
    for (const _tmpfs_node_t *child = directory->children; child != NULL; child = child->next)
        if (scan.prefix == NULL || !child->archived)
            count++;
    if (scan.prefix == NULL)
        return count;
    _archive_entry_t entry;
    const char *name;
    size_t previous = 0;
    while ((name = _archive_next_child(mount->archive, mount->archive_size, &scan, &entry))
           != NULL) {
        if (!_archive_find(mount->archive, previous, scan, name, strlen(name), NULL))
            count++;
        previous = scan.offset;
    }
    return count;
}

static core_status_t _describe(
    core_rsrc_job_t *job, void *context, void *resource, void **out_bytes, uint32_t *out_size)
{
    core_tmpfs_t *mount = context;
    _tmpfs_node_t *node = resource;
    core_fs_info_t *info;
    (void) job;
    info = core_malloc(sizeof(*info));
    if (info == NULL)
        return CORE_ERROR_NO_MEMORY;
    hal_lock_acquire(&mount->lock);
    info->kind = (uint32_t) node->kind;
    info->size = node->size;
    info->child_count = node->kind == CORE_RSRC_KIND_DIRECTORY ? _count_children(mount, node) : 0;
    hal_lock_release(&mount->lock);
    *out_bytes = info;
    *out_size = sizeof(*info);
    return CORE_OK;
}

static core_status_t _list(
    core_rsrc_job_t *job,
    void *context,
    void *resource,
    uint64_t cursor,
    uint32_t requested,
    void **out_bytes,
    uint32_t *out_size)
{
    core_tmpfs_t *mount = context;
    _tmpfs_node_t *directory = resource;
    uint8_t *buffer;
    uint32_t written = 0;
    (void) job;
    if (directory->kind != CORE_RSRC_KIND_DIRECTORY)
        return CORE_ERROR_NOT_DIRECTORY;
    if (requested == 0)
        return core_rsrc_copy_out(NULL, 0, out_bytes, out_size);
    buffer = core_malloc(requested);
    if (buffer == NULL)
        return CORE_ERROR_NO_MEMORY;
    hal_lock_acquire(&mount->lock);
    core_status_t status = _cache_archive_children(mount, directory);
    if (status == CORE_OK) {
        uint64_t position = 0;
        for (const _tmpfs_node_t *child = directory->children; child != NULL; child = child->next)
            if (core_rsrc_list_add(
                    buffer, requested, &written, &position, cursor, child->kind, child->name)
                < 0)
                break;
    }
    hal_lock_release(&mount->lock);
    if (status != CORE_OK) {
        core_free(buffer);
        return status;
    }
    *out_bytes = buffer;
    *out_size = written;
    return CORE_OK;
}

static core_status_t _remove(
    core_tmpfs_t *mount, _tmpfs_node_t *parent, const char *name, size_t name_size)
{
    _tmpfs_node_t **cursor = _child_link(&parent->children, name, name_size);
    _tmpfs_node_t *removed;
    if (*cursor == NULL)
        return _archive_lookup(mount, parent, name, name_size, NULL) ? CORE_ERROR_PERMISSION_DENIED
                                                                     : CORE_ERROR_NOT_FOUND;
    if ((*cursor)->archived)
        return CORE_ERROR_PERMISSION_DENIED;
    if ((*cursor)->children != NULL)
        return CORE_ERROR_NOT_SUPPORTED;
    removed = *cursor;
    *cursor = removed->next;

    removed->next = mount->detached;
    mount->detached = removed;
    return CORE_OK;
}

static core_status_t _control(
    core_rsrc_job_t *job,
    void *context,
    vm_task_t *caller,
    void *resource,
    uint32_t op,
    const void *input,
    uint32_t input_size,
    uint32_t max_bytes,
    void **out_bytes,
    uint32_t *out_size)
{
    core_tmpfs_t *mount = context;
    _tmpfs_node_t *node = resource;
    core_status_t status = CORE_ERROR_INVALID_ARGUMENT;
    uint64_t offset;
    (void) job;
    (void) caller;
    *out_bytes = NULL;
    *out_size = 0;
    hal_lock_acquire(&mount->lock);
    if (op == CORE_FS_OP_READ) {
        if (input_size != 12u)
            goto done;
        uint32_t requested;
        memcpy(&offset, input, 8u);
        memcpy(&requested, (const uint8_t *) input + 8u, 4u);
        if (node->kind != CORE_RSRC_KIND_RESOURCE) {
            status = CORE_ERROR_IS_DIRECTORY;
            goto done;
        }
        if (offset >= node->size) {
            status = CORE_OK;
            goto done;
        }
        if (requested > node->size - (size_t) offset)
            requested = (uint32_t) (node->size - (size_t) offset);
        if (requested > max_bytes) {
            status = CORE_ERROR_OUT_OF_RANGE;
            goto done;
        }
        const uint8_t *data = node->archived ? node->archive_data : node->data;
        status = core_rsrc_copy_out(data + (size_t) offset, requested, out_bytes, out_size);
        goto done;
    }
    if (op == CORE_FS_OP_WRITE) {
        if (input_size < 8u)
            goto done;
        uint32_t written = input_size - 8u;
        if (max_bytes < sizeof(written)) {
            status = CORE_ERROR_OUT_OF_RANGE;
            goto done;
        }
        memcpy(&offset, input, 8u);
        status = _write(node, offset, (const uint8_t *) input + 8u, written);
        if (status == CORE_OK)
            status = core_rsrc_copy_out(&written, 4u, out_bytes, out_size);
        goto done;
    }
    if (op != CORE_FS_OP_CREATE && op != CORE_FS_OP_REMOVE) {
        status = CORE_ERROR_NOT_SUPPORTED;
        goto done;
    }
    if (node->kind != CORE_RSRC_KIND_DIRECTORY) {
        status = CORE_ERROR_NOT_DIRECTORY;
        goto done;
    }
    if (op == CORE_FS_OP_CREATE) {
        if (input_size < 5u)
            goto done;
        uint32_t kind;
        memcpy(&kind, input, sizeof(kind));
        const char *name = (const char *) input + sizeof(kind);
        size_t name_size = input_size - sizeof(kind);
        if (!_valid_name(name, name_size)
            || (kind != CORE_RSRC_KIND_RESOURCE && kind != CORE_RSRC_KIND_DIRECTORY))
            goto done;
        status = CORE_ERROR_ALREADY_EXISTS;
        if (*_child_link(&node->children, name, name_size) != NULL
            || _archive_lookup(mount, node, name, name_size, NULL))
            goto done;
        _tmpfs_node_t *child
            = _insert_node(&node->children, node, name, name_size, (core_rsrc_kind_t) kind, NULL);
        status = child != NULL ? CORE_OK : CORE_ERROR_NO_MEMORY;
    } else if (_valid_name(input, input_size))
        status = _remove(mount, node, input, input_size);
done:
    hal_lock_release(&mount->lock);
    return status;
}

static core_status_t _access(vm_task_t *caller, void *resource, uint32_t rights, bool shared)
{
    const _tmpfs_node_t *node = resource;
    (void) caller;
    (void) shared;
    if (node->kind == CORE_RSRC_KIND_RESOURCE && node->archived && (rights & CORE_FS_RIGHT_WRITE))
        return CORE_ERROR_PERMISSION_DENIED;
    return CORE_OK;
}

static const core_rsrc_ops_t _ops = {
    .resolve = _resolve,
    .describe = _describe,
    .list = _list,
    .control = _control,
    .destroy = _destroy,
    .access = _access,
};

core_tmpfs_t *core_tmpfs_mount(core_t *core, const char *path)
{
    core_tmpfs_t *mount;
    mount = core_malloc(sizeof(*mount));
    if (mount == NULL)
        return NULL;
    memset(mount, 0, sizeof(*mount));
    if (_insert_node(&mount->root, NULL, "", 0, CORE_RSRC_KIND_DIRECTORY, NULL) == NULL
        || core_rsrc_mount(core, path, &_ops, mount) != CORE_OK) {
        _destroy(mount);
        return NULL;
    }
    return mount;
}

core_status_t core_tmpfs_from_initrd(core_tmpfs_t *mount, const void *archive, size_t size)
{
    if (mount == NULL || archive == NULL)
        return CORE_ERROR_INVALID_ARGUMENT;

    size_t offset = 0;
    _archive_entry_t entry;
    core_status_t status;
    while ((status = _archive_next(archive, size, &offset, &entry)) == CORE_OK) {
        if (entry.path[0] == '/')
            return CORE_ERROR_INVALID_ARGUMENT;
        for (const char *slash = strchr(entry.path, '/'); slash != NULL;
             slash = strchr(slash + 1, '/'))
            if (slash[1] == '/' || slash[1] == '\0')
                return CORE_ERROR_INVALID_ARGUMENT;
    }
    if (status != CORE_ERROR_NOT_FOUND)
        return status;
    if (offset == 0)
        return CORE_ERROR_INVALID_ARGUMENT;

    hal_lock_acquire(&mount->lock);
    if (mount->archive != NULL || mount->root->children != NULL)
        status = CORE_ERROR_ALREADY_EXISTS;
    else {
        mount->archive = archive;
        mount->archive_size = offset;
        status = CORE_OK;
    }
    hal_lock_release(&mount->lock);
    return status;
}
