/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include <string.h>

#include "internal.h"

#define OGD_MAX_DEPTH 32u
#define OGD_MAX_TREE_BYTES (256u * 1024u)
#define OGD_UPDATE_MASK ((OGD_UPDATE_BORDER_WIDTH << 1u) - 1u)

typedef struct
{
    const uint8_t *bytes;
    uint32_t size;
    uint32_t nodes_left;
} _ogd_reader_t;

typedef struct
{
    ogd_node_t header;
    uint32_t data_size;
    const uint8_t *data;
} _ogd_record_t;

typedef struct
{
    uint32_t data_size;
    uint32_t child_limit;
    uint32_t flags;
} _ogd_type_t;

static const _ogd_type_t _types[OGD_NODE_SEPARATOR + 1] = {
    [OGD_NODE_COLUMN] = {sizeof(ogd_layout_data_t), OGD_MAX_NODES, 0},
    [OGD_NODE_ROW] = {sizeof(ogd_layout_data_t), OGD_MAX_NODES, 0},
    [OGD_NODE_CONTAINER] = {sizeof(ogd_container_data_t), 1, OGD_NODE_FLAG_SCROLLABLE},
    [OGD_NODE_TEXT] = {.flags = OGD_NODE_FLAG_WRAP | OGD_NODE_FLAG_CENTER_TEXT},
    [OGD_NODE_CHECKBOX] = {.data_size = sizeof(ogd_checkbox_data_t)},
    [OGD_NODE_TEXT_INPUT]
    = {.data_size = sizeof(ogd_text_input_data_t),
       .flags = OGD_NODE_FLAG_MULTILINE | OGD_NODE_FLAG_READ_ONLY},
    [OGD_NODE_SLIDER] = {.data_size = sizeof(ogd_range_data_t), .flags = OGD_NODE_FLAG_VERTICAL},
    [OGD_NODE_PROGRESS] = {.data_size = sizeof(ogd_range_data_t), .flags = OGD_NODE_FLAG_VERTICAL},
    [OGD_NODE_SEPARATOR] = {.flags = OGD_NODE_FLAG_VERTICAL},
};

static bool _valid_utf8(const uint8_t *bytes, uint32_t size)
{
    while (size != 0) {
        uint32_t lead = *bytes++, continuation;
        size--;
        if (lead == 0)
            return false;
        if (lead < 0x80u)
            continue;
        if (lead < 0xc2u || lead > 0xf4u)
            return false;
        continuation = lead < 0xe0u ? 1u : lead < 0xf0u ? 2u : 3u;
        if (size < continuation)
            return false;
        if ((lead == 0xe0u && *bytes < 0xa0u) || (lead == 0xedu && *bytes >= 0xa0u)
            || (lead == 0xf0u && *bytes < 0x90u) || (lead == 0xf4u && *bytes >= 0x90u))
            return false;
        size -= continuation;
        while (continuation-- != 0)
            if ((*bytes++ & 0xc0u) != 0x80u)
                return false;
    }
    return true;
}

static bool _valid_size(ogd_semantic_size_t size)
{
    if (size.strictness > 100 || size.type > OGD_SEMANTIC_SIZE_TEXT)
        return false;
    if (size.type == OGD_SEMANTIC_SIZE_FIXED)
        return true;
    return size.type == OGD_SEMANTIC_SIZE_PERCENTAGE ? size.value <= 100 : size.value == 0;
}

static core_status_t _type_data_size(
    uint32_t type, const uint8_t *data, uint32_t available, uint32_t *out_size)
{
    uint32_t size = _types[type].data_size;
    if (available < size)
        return CORE_ERROR_INVALID_ARGUMENT;
    switch (type) {
    case OGD_NODE_COLUMN:
    case OGD_NODE_ROW:
        if (ogd_word(data + 4u) > OGD_ALIGNMENT_STRETCH)
            return CORE_ERROR_INVALID_ARGUMENT;
        break;
    case OGD_NODE_CONTAINER:
        if (ogd_word(data) > OGD_ALIGNMENT_STRETCH)
            return CORE_ERROR_INVALID_ARGUMENT;
        break;
    case OGD_NODE_CHECKBOX:
        if (ogd_word(data) > 1u)
            return CORE_ERROR_INVALID_ARGUMENT;
        break;
    case OGD_NODE_TEXT_INPUT: {
        uint32_t text_size = ogd_word(data);
        const uint8_t *text = data + size;
        if (text_size > OGD_MAX_STRING_BYTES)
            return CORE_ERROR_OUT_OF_RANGE;
        size += ogd_padded_size(text_size);
        if (available < size || !_valid_utf8(text, text_size))
            return CORE_ERROR_INVALID_ARGUMENT;
        break;
    }
    case OGD_NODE_SLIDER:
    case OGD_NODE_PROGRESS: {
        int64_t minimum = ogd_signed_word(data), maximum = ogd_signed_word(data + 4u);
        int64_t current = ogd_signed_word(data + 8u);
        if (current < minimum || current > maximum || ogd_signed_word(data + 12u) <= 0)
            return CORE_ERROR_INVALID_ARGUMENT;
        break;
    }
    default:
        break;
    }
    *out_size = size;
    return CORE_OK;
}

static _ogd_node_t *_find(_ogd_node_t *root, const _ogd_node_t *excluded, uint32_t id)
{
    if (root == NULL || root == excluded)
        return NULL;
    if (id == OGD_ANONYMOUS || root->header.id == id)
        return root;
    for (_ogd_node_t *child = root->first_child; child != NULL; child = child->next_sibling) {
        _ogd_node_t *found = _find(child, excluded, id);
        if (found != NULL)
            return found;
    }
    return NULL;
}

static uint32_t _subtree_count(const _ogd_node_t *root)
{
    uint32_t count = 1;
    for (const _ogd_node_t *child = root->first_child; child != NULL; child = child->next_sibling)
        count += _subtree_count(child);
    return count;
}

static void _free_subtree(mem_freelist_t *heap, mem_pool_t *nodes, _ogd_node_t *root)
{
    for (_ogd_node_t *child = root->first_child; child != NULL;) {
        _ogd_node_t *next = child->next_sibling;
        _free_subtree(heap, nodes, child);
        child = next;
    }
    mem_freelist_free(heap, root->payload);
    mem_pool_free(nodes, root);
}

static core_status_t _read_tree(_ogd_reader_t *reader, const uint8_t *bytes, uint32_t size)
{
    if (size < sizeof(ogd_tree_t) || ogd_word(bytes) != OGD_MAGIC)
        return CORE_ERROR_INVALID_ARGUMENT;
    *reader = (_ogd_reader_t){
        .bytes = bytes + sizeof(ogd_tree_t),
        .size = size - sizeof(ogd_tree_t),
        .nodes_left = ogd_word(bytes + 4u),
    };
    if (size > OGD_MAX_TREE_BYTES || reader->nodes_left > OGD_MAX_NODES)
        return CORE_ERROR_OUT_OF_RANGE;
    if (reader->nodes_left == 0 || reader->nodes_left > reader->size / sizeof(ogd_node_t))
        return CORE_ERROR_INVALID_ARGUMENT;
    return CORE_OK;
}

static core_status_t _read_node(_ogd_reader_t *reader, _ogd_record_t *record)
{
    ogd_node_t *header = &record->header;
    uint32_t words[sizeof(*header) / sizeof(uint32_t)];
    uint32_t i, flags, label_size;
    core_status_t status;
    if (reader->nodes_left == 0 || reader->size < sizeof(*header))
        return CORE_ERROR_INVALID_ARGUMENT;
    for (i = 0; i < sizeof(words) / sizeof(*words); i++)
        words[i] = ogd_word(reader->bytes + i * sizeof(*words));
    memcpy(header, words, sizeof(*header));
    reader->bytes += sizeof(*header);
    reader->size -= sizeof(*header);
    reader->nodes_left--;
    if (header->type < OGD_NODE_COLUMN || header->type > OGD_NODE_SEPARATOR)
        return CORE_ERROR_INVALID_ARGUMENT;
    flags = _types[header->type].flags | OGD_NODE_FLAG_HIDDEN | OGD_NODE_FLAG_DISABLED;
    if (header->type == OGD_NODE_TEXT_INPUT)
        flags |= (header->flags & OGD_NODE_FLAG_MULTILINE) ? OGD_NODE_FLAG_WRAP
                                                           : OGD_NODE_FLAG_PASSWORD;
    if (header->child_count > _types[header->type].child_limit
        || header->child_count > reader->nodes_left || !_valid_size(header->width)
        || !_valid_size(header->height) || (header->flags & ~flags) != 0
        || header->foreground > OGD_COLOR_OUTLINE || header->background > OGD_COLOR_OUTLINE)
        return CORE_ERROR_INVALID_ARGUMENT;
    if (header->label_size > OGD_MAX_STRING_BYTES)
        return CORE_ERROR_OUT_OF_RANGE;
    record->data = reader->bytes;
    status = _type_data_size(header->type, record->data, reader->size, &record->data_size);
    if (status != CORE_OK)
        return status;
    label_size = ogd_padded_size(header->label_size);
    if (label_size > reader->size - record->data_size
        || !_valid_utf8(record->data + record->data_size, header->label_size))
        return CORE_ERROR_INVALID_ARGUMENT;
    reader->bytes += record->data_size + label_size;
    reader->size -= record->data_size + label_size;
    return CORE_OK;
}

static core_status_t _copy_payload(
    mem_freelist_t *heap,
    const uint8_t *data,
    uint32_t data_size,
    const uint8_t *label,
    uint32_t label_size,
    uint8_t **out_payload)
{
    uint8_t *payload = NULL;
    if (data_size + label_size != 0) {
        payload = mem_freelist_alloc(heap, data_size + label_size);
        if (payload == NULL)
            return CORE_ERROR_NO_MEMORY;
        if (data_size != 0)
            memcpy(payload, data, data_size);
        if (label_size != 0)
            memcpy(payload + data_size, label, label_size);
    }
    *out_payload = payload;
    return CORE_OK;
}

typedef struct
{
    mem_freelist_t *heap;
    mem_pool_t *nodes;
    _ogd_reader_t reader;
    _ogd_node_t *existing, *root;
    const _ogd_node_t *excluded;
} _ogd_parser_t;

static core_status_t _parse_node(
    _ogd_parser_t *parser, _ogd_node_t **link, _ogd_node_t *parent, uint32_t depth)
{
    if (parser->reader.nodes_left == 0)
        return CORE_ERROR_INVALID_ARGUMENT;
    if (depth >= OGD_MAX_DEPTH)
        return CORE_ERROR_OUT_OF_RANGE;

    _ogd_record_t record;
    core_status_t status = _read_node(&parser->reader, &record);
    if (status != CORE_OK)
        return status;
    uint32_t id = record.header.id;
    if (id != OGD_ANONYMOUS
        && (_find(parser->existing, parser->excluded, id) != NULL
            || _find(parser->root, NULL, id) != NULL))
        return CORE_ERROR_ALREADY_EXISTS;

    _ogd_node_t *node = mem_pool_alloc(parser->nodes);
    if (node == NULL)
        return CORE_ERROR_NO_MEMORY;
    node->header = record.header;
    node->data_size = record.data_size;
    node->parent = parent;
    *link = node;
    status = _copy_payload(
        parser->heap,
        record.data,
        record.data_size,
        record.data + record.data_size,
        record.header.label_size,
        &node->payload);
    if (status != CORE_OK)
        return status;

    _ogd_node_t **child = &node->first_child;
    for (uint32_t i = 0; i < node->header.child_count; ++i) {
        status = _parse_node(parser, child, node, depth + 1u);
        if (status != CORE_OK)
            return status;
        child = &(*child)->next_sibling;
    }
    return CORE_OK;
}

static bool _enabled(const _ogd_node_t *node)
{
    for (; node != NULL; node = node->parent)
        if ((node->header.flags & (OGD_NODE_FLAG_HIDDEN | OGD_NODE_FLAG_DISABLED)) != 0)
            return false;
    return true;
}

bool ogd_focusable(const _ogd_node_t *node)
{
    switch (node->header.type) {
    case OGD_NODE_BUTTON:
    case OGD_NODE_CHECKBOX:
    case OGD_NODE_TEXT_INPUT:
    case OGD_NODE_SLIDER:
        return _enabled(node);
    default:
        return false;
    }
}

bool ogd_set_focus(ogd_document_t *doc, _ogd_node_t *node)
{
    if (doc->focus == node)
        return false;
    doc->focus = node;
    if (doc->pressed != node)
        doc->pressed = NULL;
    doc->key_pressed = NULL;
    doc->caret = node != NULL && node->header.type == OGD_NODE_TEXT_INPUT ? ogd_word(node->payload)
                                                                          : 0;
    doc->anchor = doc->caret;
    return true;
}

void ogd_reset_pointer(ogd_document_t *doc)
{
    doc->hover = NULL;
    doc->pressed = NULL;
    doc->key_pressed = NULL;
}

static bool _contains(const _ogd_node_t *root, const _ogd_node_t *node)
{
    for (; node != NULL; node = node->parent)
        if (node == root)
            return true;
    return false;
}

static void _forget_subtree(ogd_document_t *doc, _ogd_events_t *events, _ogd_node_t *root)
{
    uint32_t kept = 0;
    for (uint32_t i = 0; i < events->count; ++i) {
        ogd_event_t event = events->records[i];
        if (event.id == OGD_ANONYMOUS || _find(root, NULL, event.id) == NULL)
            events->records[kept++] = event;
    }
    events->count = kept;
    if (_contains(root, doc->focus))
        ogd_set_focus(doc, NULL);
    if (_contains(root, doc->hover))
        doc->hover = NULL;
    if (_contains(root, doc->pressed))
        doc->pressed = NULL;
    if (_contains(root, doc->key_pressed))
        doc->key_pressed = NULL;
}

static core_status_t _splice(
    mem_freelist_t *heap,
    mem_pool_t *nodes,
    ogd_document_t **document,
    _ogd_events_t *events,
    uint32_t op,
    uint32_t id,
    uint32_t index,
    const uint8_t *bytes,
    uint32_t size)
{
    ogd_document_t *doc = *document;
    _ogd_node_t *root = doc == NULL ? NULL : doc->root;
    _ogd_node_t *target = _find(root, NULL, id);
    if (target == NULL && (op != GUI_SURFACE_OP_ATTACH || id != OGD_ANONYMOUS))
        return CORE_ERROR_NOT_FOUND;

    bool attach = op == GUI_SURFACE_OP_ATTACH;
    _ogd_node_t *removed = attach ? NULL : target;
    _ogd_node_t *parent = attach ? target : target->parent;
    _ogd_node_t **link = parent == NULL ? &root : &parent->first_child;
    uint32_t count = doc == NULL ? 0 : doc->count;
    if (attach) {
        uint32_t children = parent == NULL ? 0 : parent->header.child_count;
        if (index == OGD_APPEND)
            index = children;
        if (index > children
            || (parent != NULL && children == _types[parent->header.type].child_limit))
            return CORE_ERROR_INVALID_ARGUMENT;
        for (uint32_t i = 0; i < index; ++i)
            link = &(*link)->next_sibling;
    } else {
        count -= _subtree_count(removed);
        while (*link != removed)
            link = &(*link)->next_sibling;
    }

    _ogd_node_t *added = NULL;
    if (op != GUI_SURFACE_OP_DETACH) {
        _ogd_parser_t parser = {.heap = heap, .nodes = nodes, .existing = root, .excluded = removed};
        core_status_t status = _read_tree(&parser.reader, bytes, size);
        if (status != CORE_OK)
            return status;
        if (parser.reader.nodes_left > OGD_MAX_NODES - count)
            return CORE_ERROR_OUT_OF_RANGE;
        count += parser.reader.nodes_left;

        uint32_t depth = 0;
        for (const _ogd_node_t *ancestor = parent; ancestor != NULL; ancestor = ancestor->parent)
            ++depth;
        status = _parse_node(&parser, &parser.root, parent, depth);
        added = parser.root;
        if (status == CORE_OK && (parser.reader.nodes_left != 0 || parser.reader.size != 0))
            status = CORE_ERROR_INVALID_ARGUMENT;
        if (status != CORE_OK) {
            if (added != NULL)
                _free_subtree(heap, nodes, added);
            return status;
        }
    }

    if (doc == NULL) {
        doc = mem_freelist_alloc(heap, sizeof(*doc));
        if (doc == NULL) {
            _free_subtree(heap, nodes, added);
            return CORE_ERROR_NO_MEMORY;
        }
        *doc = (ogd_document_t){0};
        *document = doc;
    }

    _ogd_node_t *next = removed != NULL ? removed->next_sibling : *link;
    if (added != NULL)
        added->next_sibling = next;
    *link = added != NULL ? added : next;
    if (removed != NULL) {
        _forget_subtree(doc, events, removed);
        _free_subtree(heap, nodes, removed);
    }
    if (parent != NULL)
        parent->header.child_count += attach - (op == GUI_SURFACE_OP_DETACH);
    doc->root = root;
    doc->count = count;
    if (root == NULL) {
        mem_freelist_free(heap, doc);
        *document = NULL;
    }
    return CORE_OK;
}

static core_status_t _update(
    mem_freelist_t *heap,
    ogd_document_t *document,
    uint32_t fields,
    const uint8_t *bytes,
    uint32_t size)
{
    _ogd_reader_t reader;
    _ogd_record_t record;
    const ogd_node_t *new_header = &record.header;
    _ogd_node_t *node;
    ogd_node_t *header;
    core_status_t status = _read_tree(&reader, bytes, size);
    if (status != CORE_OK)
        return status;
    if (reader.nodes_left != 1)
        return CORE_ERROR_INVALID_ARGUMENT;
    status = _read_node(&reader, &record);
    if (status != CORE_OK)
        return status;
    if (reader.size != 0 || fields == 0 || (fields & ~OGD_UPDATE_MASK) != 0)
        return CORE_ERROR_INVALID_ARGUMENT;
    node = _find(document == NULL ? NULL : document->root, NULL, new_header->id);
    if (node == NULL)
        return CORE_ERROR_NOT_FOUND;
    header = &node->header;
    if (header->type != new_header->type)
        return CORE_ERROR_INVALID_ARGUMENT;
    if ((fields & (OGD_UPDATE_DATA | OGD_UPDATE_LABEL)) != 0) {
        bool update_data = (fields & OGD_UPDATE_DATA) != 0;
        bool update_label = (fields & OGD_UPDATE_LABEL) != 0;
        uint32_t data_size = update_data ? record.data_size : node->data_size;
        uint32_t label_size = update_label ? new_header->label_size : header->label_size;
        const uint8_t *data = update_data ? record.data : node->payload;
        const uint8_t *label = update_label
                                   ? record.data + record.data_size
                                   : (header->label_size != 0 ? node->payload + node->data_size
                                                              : NULL);
        uint8_t *payload;
        status = _copy_payload(heap, data, data_size, label, label_size, &payload);
        if (status != CORE_OK)
            return status;
        mem_freelist_free(heap, node->payload);
        node->payload = payload;
        node->data_size = data_size;
        header->label_size = label_size;
    }
    if ((fields & OGD_UPDATE_FLAGS) != 0)
        header->flags = new_header->flags;
    if ((fields & OGD_UPDATE_WIDTH) != 0)
        header->width = new_header->width;
    if ((fields & OGD_UPDATE_HEIGHT) != 0)
        header->height = new_header->height;
    if ((fields & OGD_UPDATE_PADDING) != 0)
        header->padding = new_header->padding;
    if ((fields & OGD_UPDATE_FOREGROUND) != 0)
        header->foreground = new_header->foreground;
    if ((fields & OGD_UPDATE_BACKGROUND) != 0)
        header->background = new_header->background;
    if ((fields & OGD_UPDATE_BORDER_WIDTH) != 0)
        header->border_width = new_header->border_width;
    if (document->focus != NULL && !ogd_focusable(document->focus))
        ogd_set_focus(document, NULL);
    if (document->focus == node && header->type == OGD_NODE_TEXT_INPUT
        && (fields & OGD_UPDATE_DATA) != 0)
        document->anchor = document->caret = ogd_word(node->payload);
    if (!_enabled(document->pressed))
        document->pressed = NULL;
    return CORE_OK;
}

static core_status_t _get_value(
    core_rsrc_job_t *job,
    const _ogd_node_t *node,
    uint32_t capacity,
    void **out_bytes,
    uint32_t *out_size)
{
    const uint8_t *data = node->payload;
    uint32_t size;
    switch (node->header.type) {
    case OGD_NODE_CHECKBOX:
    case OGD_NODE_SLIDER:
    case OGD_NODE_PROGRESS:
        size = node->data_size;
        break;
    case OGD_NODE_TEXT_INPUT:
        size = ogd_word(data);
        data += sizeof(ogd_text_input_data_t);
        break;
    default:
        return CORE_OK;
    }
    if (size > capacity)
        return CORE_ERROR_OUT_OF_RANGE;
    return core_rsrc_copy_out(job, data, size, out_bytes, out_size);
}

core_status_t ogd_document_control(
    mem_freelist_t *heap,
    mem_pool_t *nodes,
    core_rsrc_job_t *job,
    ogd_document_t **document,
    _ogd_events_t *events,
    uint32_t op,
    const uint8_t *input,
    uint32_t input_size,
    uint32_t max_bytes,
    void **out_bytes,
    uint32_t *out_size)
{
    uint32_t argument, prefix = op == GUI_SURFACE_OP_ATTACH ? 8u : 4u;
    if (input_size < prefix)
        return CORE_ERROR_INVALID_ARGUMENT;
    argument = ogd_word(input);
    switch (op) {
    case GUI_SURFACE_OP_ATTACH:
        return _splice(
            heap,
            nodes,
            document,
            events,
            op,
            argument,
            ogd_word(input + 4u),
            input + prefix,
            input_size - prefix);
    case GUI_SURFACE_OP_REPLACE:
        return _splice(
            heap, nodes, document, events, op, argument, 0, input + prefix, input_size - prefix);
    case GUI_SURFACE_OP_UPDATE:
        return _update(heap, *document, argument, input + prefix, input_size - prefix);
    }
    if (input_size != prefix)
        return CORE_ERROR_INVALID_ARGUMENT;
    if (op == GUI_SURFACE_OP_DETACH)
        return _splice(heap, nodes, document, events, op, argument, 0, NULL, 0);
    _ogd_node_t *node = _find(*document == NULL ? NULL : (*document)->root, NULL, argument);
    if (node == NULL)
        return CORE_ERROR_NOT_FOUND;
    switch (op) {
    case GUI_SURFACE_OP_SET_FOCUS:
        if (!ogd_focusable(node))
            return CORE_ERROR_INVALID_ARGUMENT;
        ogd_set_focus(*document, node);
        return CORE_OK;
    case GUI_SURFACE_OP_GET_VALUE:
        return _get_value(job, node, max_bytes, out_bytes, out_size);
    default:
        return CORE_ERROR_NOT_SUPPORTED;
    }
}
