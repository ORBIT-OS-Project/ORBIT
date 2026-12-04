#include "object.h"

enum { OBJECT_MAGIC = 0x4f43434f, OBJECT_VERSION = 4 };

typedef struct
{
    const unsigned char *data;
    size_t size;
    const char *path;
} object_reader_t;

const char *object_operands(uint32_t opcode)
{
    static const char *const operands[] = {
#define OPCODE(name, value, words, format) [VM_OPCODE_##name] = format,
        VM_FOR_EACH_OPCODE(OPCODE)
#undef OPCODE
    };
    return opcode < VM_OPCODE_COUNT ? operands[opcode] : NULL;
}

void *object_grow(void *buffer, size_t *capacity, size_t element_size)
{
    if (*capacity > SIZE_MAX / 2 / element_size)
        error("ORBIT object is too large");
    size_t count = *capacity ? *capacity * 2 : 16;
    void *larger = realloc(buffer, count * element_size);
    if (!larger)
        error("out of memory building ORBIT object");
    *capacity = count;
    return larger;
}

static void _write(FILE *out, const void *data, size_t size)
{
    if (fwrite(data, 1, size, out) != size)
        error("cannot write ORBIT object: %s", strerror(errno));
}

static void _write_word(FILE *out, uint32_t value)
{
    unsigned char data[] = {value, value >> 8, value >> 16, value >> 24};
    _write(out, data, sizeof(data));
}

static void _write_name(FILE *out, const char *name)
{
    size_t size = strlen(name);
    if (size > UINT32_MAX)
        error("ORBIT symbol name is too long");
    _write_word(out, (uint32_t) size);
    _write(out, name, size);
}

static void _write_refs(FILE *out, data_ref_t *refs, uint32_t count)
{
    for (uint32_t i = 0; i < count; i++) {
        data_ref_t *ref = &refs[i];
        _write_name(out, ref->name);
        _write_word(out, ref->offset);
        _write_word(out, ref->addend);
        _write_word(out, ref->width);
        _write_word(out, ref->is_local);
        _write_word(out, ref->is_literal);
    }
}

void write_object(object_t *object, FILE *out)
{
    uint32_t count = 0;
    for (function_t *fn = object->functions; fn; fn = fn->next)
        count++;
    uint32_t data_count = 0;
    for (data_symbol_t *data = object->data; data; data = data->next)
        data_count++;
    _write_word(out, OBJECT_MAGIC);
    _write_word(out, OBJECT_VERSION);
    _write_word(out, count);
    _write_word(out, data_count);
    for (function_t *fn = object->functions; fn; fn = fn->next) {
        _write_name(out, fn->name);
        _write_word(out, fn->is_local);
        _write_word(out, fn->args);
        _write_word(out, fn->regs);
        _write_word(out, fn->returns);
        _write_word(out, fn->takes_main_args);
        _write_word(out, fn->code_count);
        _write_word(out, fn->call_count);
        _write_word(out, fn->ref_count);
        for (uint32_t i = 0; i < fn->code_count; i++)
            _write_word(out, fn->code[i]);
        for (uint32_t i = 0; i < fn->call_count; i++) {
            call_ref_t *call = &fn->calls[i];
            _write_name(out, call->name);
            _write_word(out, call->is_local);
            _write_word(out, call->args);
            _write_word(out, call->returns);
        }
        _write_refs(out, fn->refs, fn->ref_count);
    }
    for (data_symbol_t *data = object->data; data; data = data->next) {
        _write_name(out, data->name);
        _write_word(out, data->size);
        _write_word(out, data->align);
        _write_word(out, data->is_local);
        _write_word(out, data->is_literal);
        _write_word(out, data->init != NULL);
        _write_word(out, data->ref_count);
        _write_word(out, data->field_count);
        if (data->init)
            _write(out, data->init, data->size);
        _write_refs(out, data->refs, data->ref_count);
        for (uint32_t i = 0; i < data->field_count; i++) {
            _write_word(out, data->fields[i].offset);
            _write_word(out, data->fields[i].width);
        }
    }
}

static noreturn void _invalid(object_reader_t *reader)
{
    error("%s: invalid ORBIT object", reader->path);
}

static const unsigned char *_take(object_reader_t *reader, size_t size)
{
    if (size > reader->size)
        _invalid(reader);
    const unsigned char *data = reader->data;
    reader->data += size;
    reader->size -= size;
    return data;
}

static uint32_t _read_word(object_reader_t *reader)
{
    const unsigned char *data = _take(reader, sizeof(uint32_t));
    return (uint32_t) data[0] | (uint32_t) data[1] << 8 | (uint32_t) data[2] << 16
           | (uint32_t) data[3] << 24;
}

static char *_read_name(object_reader_t *reader)
{
    uint32_t size = _read_word(reader);
    const unsigned char *data = _take(reader, size);
    if (!size || memchr(data, 0, size))
        _invalid(reader);
    char *name = strndup((const char *) data, size);
    if (!name)
        error("out of memory reading ORBIT object");
    return name;
}

static bool _read_binding(object_reader_t *reader)
{
    uint32_t binding = _read_word(reader);
    if (binding > 1)
        _invalid(reader);
    return binding;
}

static data_ref_t *_read_refs(object_reader_t *reader, uint32_t count)
{
    if (!count)
        return NULL;
    if (count > reader->size / (6 * sizeof(uint32_t) + 1))
        _invalid(reader);
    data_ref_t *refs = calloc(count, sizeof(*refs));
    if (!refs)
        error("out of memory reading ORBIT object");
    for (uint32_t i = 0; i < count; i++) {
        refs[i].name = _read_name(reader);
        refs[i].offset = _read_word(reader);
        refs[i].addend = _read_word(reader);
        refs[i].width = _read_word(reader);
        refs[i].is_local = _read_binding(reader);
        refs[i].is_literal = _read_binding(reader);
    }
    return refs;
}

static void _read_data(object_reader_t *reader, object_t *object, uint32_t count, uint32_t version)
{
    data_symbol_t **next = &object->data;
    for (uint32_t i = 0; i < count; i++) {
        data_symbol_t *data = calloc(1, sizeof(*data));
        if (!data)
            error("out of memory reading ORBIT object");
        data->object = object;
        data->name = _read_name(reader);
        data->size = _read_word(reader);
        data->align = _read_word(reader);
        data->is_local = _read_binding(reader);
        data->is_literal = _read_binding(reader);
        bool has_init = _read_binding(reader);
        data->ref_count = _read_word(reader);
        if (version >= 4u)
            data->field_count = _read_word(reader);
        if (!data->align || (data->align & (data->align - 1))
            || (data->is_literal
                && (!data->is_local || !has_init || data->ref_count
                    || data->align > sizeof(uint32_t))))
            _invalid(reader);
        if (has_init) {
            const unsigned char *bytes = _take(reader, data->size);
            char *init = malloc(data->size ? data->size : 1);
            if (!init)
                error("out of memory reading ORBIT object");
            memcpy(init, bytes, data->size);
            data->init = init;
        }
        if ((data->ref_count || data->field_count) && !has_init)
            _invalid(reader);
        data->refs = _read_refs(reader, data->ref_count);
        for (uint32_t j = 0; j < data->ref_count; j++) {
            data_ref_t *ref = &data->refs[j];
            if ((ref->width != 4 && ref->width != 8) || ref->offset > data->size
                || ref->width > data->size - ref->offset)
                _invalid(reader);
        }
        if (data->field_count != 0u) {
            if (data->field_count > reader->size / (2u * sizeof(uint32_t)))
                _invalid(reader);
            data->fields = calloc(data->field_count, sizeof(*data->fields));
            if (!data->fields)
                error("out of memory reading ORBIT object");
            uint32_t end = 0;
            for (uint32_t j = 0; j < data->field_count; j++) {
                uint32_t offset = _read_word(reader);
                uint32_t width = _read_word(reader);
                if ((width != 4u && width != 8u) || offset < end || offset > data->size
                    || width > data->size - offset)
                    _invalid(reader);
                data->fields[j] = (vm_const_field_t){offset, width};
                end = offset + width;
            }
        }
        *next = data;
        next = &data->next;
    }
}

static void _validate_code(object_reader_t *reader, function_t *fn)
{
    unsigned char *starts = calloc(fn->code_count, 1);
    if (!starts)
        error("out of memory validating ORBIT object");

    uint32_t at = 0, calls = 0, refs = 0, last = 0;
    while (at < fn->code_count) {
        starts[at] = 1;
        last = fn->code[at++];
        const char *operands = object_operands(last);
        if (!operands || last == VM_OPCODE_CALLR)
            _invalid(reader);
        for (; *operands; operands++) {
            uint32_t width = *operands == 'q' ? 2 : 1;
            if (width > fn->code_count - at)
                _invalid(reader);
            uint32_t value = fn->code[at];
            if (refs < fn->ref_count && fn->refs[refs].offset == at) {
                data_ref_t *ref = &fn->refs[refs++];
                if (last != VM_OPCODE_MOVIR || *operands != 'i' || ref->width || ref->addend
                    || (ref->is_literal && !ref->is_local))
                    _invalid(reader);
            }
            switch (*operands) {
            case 'a':
                if (value >= fn->code_count)
                    _invalid(reader);
                break;
            case 'f':
                if (value != calls || calls == fn->call_count || fn->code_count - at < 2)
                    _invalid(reader);
                call_ref_t *call = &fn->calls[calls++];
                uint32_t base = fn->code[at + 1];
                if (base >= fn->regs || MAX(call->args, call->returns) > fn->regs - base)
                    _invalid(reader);
                break;
            case 'r':
            case 'R':
                if (value >= fn->regs || (*operands == 'R' && fn->regs - value < 2))
                    _invalid(reader);
                break;
            case 'g':
            case 'G':
                if (last != VM_OPCODE_MOVGR || value != DATA_BASE_REGISTER)
                    _invalid(reader);
                break;
            }
            at += width;
        }
    }
    if (calls != fn->call_count || refs != fn->ref_count
        || (last != VM_OPCODE_RET && last != VM_OPCODE_EXIT && last != VM_OPCODE_JUMP
            && last != VM_OPCODE_JUMPR))
        _invalid(reader);
    for (at = 0; at < fn->code_count;) {
        const char *operands = object_operands(fn->code[at++]);
        for (; *operands; operands++) {
            if (*operands == 'a' && !starts[fn->code[at]])
                _invalid(reader);
            at += *operands == 'q' ? 2 : 1;
        }
    }
    free(starts);
}

object_t *read_object(const char *data, size_t size, const char *path)
{
    object_reader_t reader = {.data = (const unsigned char *) data, .size = size, .path = path};
    if (_read_word(&reader) != OBJECT_MAGIC)
        _invalid(&reader);
    uint32_t version = _read_word(&reader);
    if (version < 1 || version > OBJECT_VERSION)
        error("%s: unsupported ORBIT object version", path);
    uint32_t count = _read_word(&reader);
    uint32_t data_count = version == 1 ? 0 : _read_word(&reader);

    object_t *object = calloc(1, sizeof(*object));
    if (!object)
        error("out of memory reading ORBIT object");
    object->path = path;
    function_t **next = &object->functions;
    for (uint32_t i = 0; i < count; i++) {
        function_t *fn = calloc(1, sizeof(*fn));
        if (!fn)
            error("out of memory reading ORBIT object");
        fn->object = object;
        fn->name = _read_name(&reader);
        fn->is_local = _read_binding(&reader);
        fn->args = _read_word(&reader);
        fn->regs = _read_word(&reader);
        fn->returns = _read_word(&reader);
        fn->takes_main_args = version >= 3 && _read_binding(&reader);
        fn->code_count = _read_word(&reader);
        fn->call_count = _read_word(&reader);
        fn->ref_count = version == 1 ? 0 : _read_word(&reader);
        if ((fn->takes_main_args && (fn->args != 2 || fn->is_local || strcmp(fn->name, "main")))
            || fn->args > fn->regs || fn->returns > fn->regs || !fn->code_count
            || fn->code_count > UINT32_MAX / sizeof(uint32_t)
            || fn->code_count > reader.size / sizeof(uint32_t)
            || fn->call_count > fn->code_count / 3)
            _invalid(&reader);

        fn->code = malloc((size_t) fn->code_count * sizeof(*fn->code));
        if (!fn->code)
            error("out of memory reading ORBIT object");
        for (uint32_t j = 0; j < fn->code_count; j++)
            fn->code[j] = _read_word(&reader);

        if (fn->call_count) {
            if (fn->call_count > reader.size / (4 * sizeof(uint32_t) + 1))
                _invalid(&reader);
            fn->calls = calloc(fn->call_count, sizeof(*fn->calls));
            if (!fn->calls)
                error("out of memory reading ORBIT object");
        }
        for (uint32_t j = 0; j < fn->call_count; j++) {
            call_ref_t *call = &fn->calls[j];
            call->name = _read_name(&reader);
            call->is_local = _read_binding(&reader);
            call->args = _read_word(&reader);
            call->returns = _read_word(&reader);
        }
        fn->refs = _read_refs(&reader, fn->ref_count);
        _validate_code(&reader, fn);
        *next = fn;
        next = &fn->next;
    }
    _read_data(&reader, object, data_count, version);
    if (reader.size)
        _invalid(&reader);
    return object;
}
