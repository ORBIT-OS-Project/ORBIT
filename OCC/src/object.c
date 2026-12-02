#include "object.h"

enum { OBJECT_MAGIC = 0x4f43434f, OBJECT_VERSION = 1 };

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

void write_object(object_t *object, FILE *out)
{
    uint32_t count = 0;
    for (function_t *fn = object->functions; fn; fn = fn->next)
        count++;
    _write_word(out, OBJECT_MAGIC);
    _write_word(out, OBJECT_VERSION);
    _write_word(out, count);
    for (function_t *fn = object->functions; fn; fn = fn->next) {
        _write_name(out, fn->name);
        _write_word(out, fn->is_local);
        _write_word(out, fn->args);
        _write_word(out, fn->regs);
        _write_word(out, fn->returns);
        _write_word(out, fn->code_count);
        _write_word(out, fn->call_count);
        for (uint32_t i = 0; i < fn->code_count; i++)
            _write_word(out, fn->code[i]);
        for (uint32_t i = 0; i < fn->call_count; i++) {
            call_ref_t *call = &fn->calls[i];
            _write_name(out, call->name);
            _write_word(out, call->is_local);
            _write_word(out, call->args);
            _write_word(out, call->returns);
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

static void _validate_code(object_reader_t *reader, function_t *fn)
{
    unsigned char *starts = calloc(fn->code_count, 1);
    if (!starts)
        error("out of memory validating ORBIT object");

    uint32_t at = 0, calls = 0, last = 0;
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
                _invalid(reader);
            }
            at += width;
        }
    }
    if (calls != fn->call_count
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
    if (_read_word(&reader) != OBJECT_VERSION)
        error("%s: unsupported ORBIT object version", path);
    uint32_t count = _read_word(&reader);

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
        fn->code_count = _read_word(&reader);
        fn->call_count = _read_word(&reader);
        if (fn->args > fn->regs || fn->returns > fn->regs || !fn->code_count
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
        _validate_code(&reader, fn);
        *next = fn;
        next = &fn->next;
    }
    if (reader.size)
        _invalid(&reader);
    return object;
}
