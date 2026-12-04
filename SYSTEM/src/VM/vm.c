/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include <CORE/rsmgr.h>
#include <VM/vm.h>
#include <string.h>

#include "../CORE/internal.h"

#define VM_HEADER_SIZE ((uint32_t) sizeof(vm_header_t))
#define VM_WORD_SIZE ((uint32_t) sizeof(uint32_t))
#define _MAX_HEAP_SIZE (UINT32_MAX - VM_HEAP_BASE + 1u)
#define _HEAP_NONE UINT32_MAX
#define _HEAP_HEADER 8u
#define _HEAP_MIN 16u
#define _HEAP_USED 1u
#define _HEAP_EXACT_MAX 264u
#define _HEAP_EXACT_BINS (_HEAP_EXACT_MAX / _HEAP_HEADER - _HEAP_MIN / _HEAP_HEADER + 1u)
#define _FRAME_WORDS ((uint32_t) (sizeof(vm_frame_t) / VM_WORD_SIZE))

typedef struct
{
    uint32_t size;
    uint32_t previous;
} _heap_block_t;

static const uint8_t _instruction_words[VM_OPCODE_COUNT] = {
#define VM_OPCODE(name, value, words, operands) [VM_OPCODE_##name] = words,
    VM_FOR_EACH_OPCODE(VM_OPCODE)
#undef VM_OPCODE
};

static const char *const _instruction_operands[VM_OPCODE_COUNT] = {
#define VM_OPCODE(name, value, words, operands) [VM_OPCODE_##name] = operands,
    VM_FOR_EACH_OPCODE(VM_OPCODE)
#undef VM_OPCODE
};

static uint32_t _marks_size(const vm_task_t *task)
{
    return (task->program_size / VM_WORD_SIZE + 7u) / 8u;
}

static void _mark(uint8_t *marks, uint32_t address)
{
    marks[address / VM_WORD_SIZE / 8u] |= (uint8_t) (1u << (address / VM_WORD_SIZE % 8u));
}

static bool _marked(const uint8_t *marks, uint32_t address)
{
    return (marks[address / VM_WORD_SIZE / 8u] >> (address / VM_WORD_SIZE % 8u)) & 1u;
}

static bool _code_target(const vm_task_t *task, uint32_t target)
{
    uint32_t start = (uint32_t) ((uint8_t *) task->function - (uint8_t *) task->program)
                     + VM_FUNC_HEADER_SIZE;
    return target % VM_WORD_SIZE == 0u && target >= start
           && target - start < task->function->code_size && _marked(task->marks, target);
}

static bool _function_target(const vm_task_t *task, uint32_t target)
{
    return target % VM_WORD_SIZE == 0u && target < task->program_size
           && _marked(task->marks + _marks_size(task), target);
}

static bool _call_fits(
    const vm_task_t *task, const vm_func_header_t *caller, uint32_t function, uint32_t base)
{
    const vm_func_header_t *callee = (const vm_func_header_t *) ((const uint8_t *) task->program
                                                                 + function);
    uint32_t words = callee->args > callee->return_size ? callee->args : callee->return_size;
    return base < caller->regs && caller->regs - base >= words;
}

static bool _verify_operands(
    const vm_task_t *task, const vm_func_header_t *func, uint32_t start, const uint32_t *code)
{
    const char *operands = _instruction_operands[code[0]];
    uint32_t globals = ((const vm_header_t *) task->program)->global_regs;
    const uint32_t *operand = code + 1;
    for (; *operands != '\0'; operands++, operand++) {
        switch (*operands) {
        case 'r':
        case 'R':
            if (*operand >= func->regs || func->regs - *operand < (*operands == 'R' ? 2u : 1u))
                return false;
            break;
        case 'g':
        case 'G':
            if (*operand >= globals || globals - *operand < (*operands == 'G' ? 2u : 1u))
                return false;
            break;
        case 'q':
            operand++;
            break;
        case 'a':
            if (*operand < start || *operand - start >= func->code_size
                || *operand % VM_WORD_SIZE != 0u || !_marked(task->marks, *operand))
                return false;
            break;
        case 'f':
            if (!_function_target(task, *operand) || !_call_fits(task, func, operand[0], operand[1]))
                return false;
            break;
        }
    }
    return true;
}

#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
static void _swap_words(uint32_t *words, uint32_t count)
{
    for (uint32_t i = 0; i < count; i++)
        words[i] = __builtin_bswap32(words[i]);
}
#endif

bool vm_read_header(const void *program, uint32_t size, vm_header_t *header)
{
    if (program == NULL || size % VM_WORD_SIZE != 0u || size < VM_HEADER_SIZE)
        return false;
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    uint32_t words[sizeof(*header) / sizeof(uint32_t)];
    memcpy(words, program, sizeof(words));
    _swap_words(words, sizeof(words) / sizeof(*words));
    memcpy(header, words, sizeof(*header));
#else
    memcpy(header, program, sizeof(*header));
#endif
    uint32_t constants_size = header->constants_size & ~VM_CONSTANT_FLAGS;
    return header->magic == VM_MAGIC && constants_size % VM_WORD_SIZE == 0u
           && (header->constants_size & VM_CONSTANT_FLAGS) != VM_CONSTANT_FLAGS
           && constants_size <= size - VM_HEADER_SIZE
           && constants_size <= VM_STACK_BASE - VM_CONST_BASE
           && header->global_regs <= UINT32_MAX / VM_WORD_SIZE
           && header->stack_size % VM_WORD_SIZE == 0u
           && header->stack_size <= VM_HEAP_BASE - VM_STACK_BASE;
}

static uint32_t _read_little_word(const uint8_t *bytes)
{
    uint32_t word;
    memcpy(&word, bytes, sizeof(word));
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    word = __builtin_bswap32(word);
#endif
    return word;
}

static bool _prepare_constants(uint8_t *pool, uint32_t *pool_size, uint32_t flags)
{
    uint32_t size = *pool_size;
    uint32_t count = 0, remaining = 0;
    const uint8_t *fields = NULL, *variants = NULL;
    if (flags == VM_CONSTANT_FIELDS_FLAG) {
        if (size < VM_WORD_SIZE)
            return false;
        size -= VM_WORD_SIZE;
        count = _read_little_word(pool + size);
        if (count == 0u || count > size / sizeof(vm_const_field_t))
            return false;
        size -= count * (uint32_t) sizeof(vm_const_field_t);
        fields = pool + size;
    } else if (flags == VM_CONSTANT_VARIANTS_FLAG) {
        if (size < VM_WORD_SIZE)
            return false;
        size -= VM_WORD_SIZE;
        remaining = _read_little_word(pool + size);
        if (remaining == 0u || remaining > size || remaining % VM_WORD_SIZE != 0u)
            return false;
        size -= remaining;
        variants = pool + size;
    }
    *pool_size = size;
#if __BYTE_ORDER__ != __ORDER_BIG_ENDIAN__
    if (flags == 0u)
        return true;
#endif

    for (uint32_t at = 0; size - at >= VM_WORD_SIZE;) {
        uint32_t bytes = _read_little_word(pool + at);
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
        memcpy(pool + at, &bytes, sizeof(bytes));
#endif
        uint32_t payload = at + VM_WORD_SIZE;
        if (bytes > size - payload)
            return flags == 0u;
        at = payload + bytes;

        if (remaining != 0u) {
            if (remaining < 2u * VM_WORD_SIZE)
                return false;
            uint32_t offset = _read_little_word(variants);
            if (offset < at) {
                uint32_t length = _read_little_word(variants + VM_WORD_SIZE);
                uint32_t padded = MEM_ALIGN_TO(bytes, VM_WORD_SIZE);
                if (offset != payload || length != bytes || length == 0u
                    || padded > remaining - 2u * VM_WORD_SIZE)
                    return false;
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
                memcpy(pool + payload, variants + 2u * VM_WORD_SIZE, bytes);
#endif
                variants += padded + 2u * VM_WORD_SIZE;
                remaining -= padded + 2u * VM_WORD_SIZE;
            }
        }

        while (count != 0u) {
            uint32_t offset = _read_little_word(fields);
            uint32_t width = _read_little_word(fields + VM_WORD_SIZE);
            if (offset >= at)
                break;
            if ((width != 4u && width != 8u) || offset < payload || width > at - offset)
                return false;
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
            for (uint32_t i = 0; i < width / 2u; i++) {
                uint8_t first = pool[offset + i];
                pool[offset + i] = pool[offset + width - i - 1u];
                pool[offset + width - i - 1u] = first;
            }
#endif
            payload = offset + width;
            fields += sizeof(vm_const_field_t);
            count--;
        }
    }
    return count == 0u && remaining == 0u;
}

#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
static void _swap_operands(uint32_t *code, uint32_t opcode)
{
    const char *operands = _instruction_operands[opcode];
    uint32_t *word = code + 1;
    for (; *operands != '\0'; operands++, word++) {
        if (*operands == 'q') {
            uint32_t high = __builtin_bswap32(word[1]);
            word[1] = __builtin_bswap32(word[0]);
            word[0] = high;
            word++;
        } else
            *word = __builtin_bswap32(*word);
    }
}
#endif

bool vm_prepare(vm_task_t *task)
{
    vm_header_t *header = (vm_header_t *) task->program;
    const vm_func_header_t *func;
    uint32_t offset, start, end, at, opcode = VM_OPCODE_EXIT, pass;
    uint32_t constants_size = header->constants_size & ~VM_CONSTANT_FLAGS;
    uint32_t functions_start = VM_HEADER_SIZE + constants_size;

    if (!_prepare_constants(
            (uint8_t *) task->program + VM_HEADER_SIZE,
            &constants_size,
            header->constants_size & VM_CONSTANT_FLAGS))
        return false;
    header->constants_size = constants_size;
    task->marks = mem_arena_alloc(&task->arena, 2u * (size_t) _marks_size(task));
    if (task->marks == NULL)
        return false;
    for (pass = 0; pass < 2u; pass++) {
        for (offset = functions_start; offset < task->program_size; offset = end) {
            if (task->program_size - offset < VM_FUNC_HEADER_SIZE)
                return false;
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
            if (pass == 0u)
                _swap_words(&task->program[offset / VM_WORD_SIZE], VM_FUNC_HEADER_SIZE / VM_WORD_SIZE);
#endif
            func = (const vm_func_header_t *) ((const uint8_t *) task->program + offset);
            start = offset + VM_FUNC_HEADER_SIZE;
            if (func->args > func->regs || func->return_size > func->regs || func->code_size == 0u
                || func->code_size % VM_WORD_SIZE != 0u
                || func->code_size > task->program_size - start)
                return false;
            end = start + func->code_size;
            if (pass == 0u)
                _mark(task->marks + _marks_size(task), offset);
            for (at = start; at < end; at += _instruction_words[opcode] * VM_WORD_SIZE) {
                uint32_t *code = &task->program[at / VM_WORD_SIZE];
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
                if (pass == 0u)
                    *code = __builtin_bswap32(*code);
#endif
                opcode = *code;
                if (opcode >= VM_OPCODE_COUNT
                    || _instruction_words[opcode] * VM_WORD_SIZE > end - at)
                    return false;
                if (pass == 0u) {
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
                    _swap_operands(code, opcode);
#endif
                    _mark(task->marks, at);
                } else if (!_verify_operands(task, func, start, code))
                    return false;
            }
            if (opcode != VM_OPCODE_EXIT && opcode != VM_OPCODE_RET && opcode != VM_OPCODE_JUMP
                && opcode != VM_OPCODE_JUMPR)
                return false;
        }
    }
    return _function_target(task, header->entry_point);
}

bool vm_init_memory(vm_task_t *task)
{
    const vm_header_t *header = (const vm_header_t *) task->program;
    uint32_t stack_size = header->stack_size != 0u ? header->stack_size : VM_DEFAULT_STACK_SIZE;
    task->stack_size = MEM_ALIGN_TO(stack_size, (uint32_t) sizeof(vm_frame_t));
    task->stack = mem_alloc(task->core->allocator, task->stack_size);
    task->globals_size = header->global_regs;
    task->globals = mem_arena_alloc(&task->arena, (size_t) task->globals_size * sizeof(uint32_t));
    if (task->stack == NULL || task->globals == NULL)
        return false;
    task->locals = task->stack;
    task->frames = (vm_frame_t *) ((uint8_t *) task->stack + task->stack_size);
    task->frame_top = task->frames;
    return true;
}

void vm_release_memory(vm_task_t *task)
{
    mem_free(task->core->allocator, task->stack, task->stack_size);
    task->stack = NULL;
    task->locals = NULL;
    task->frames = NULL;
    task->frame_top = NULL;
    mem_free(task->core->allocator, task->heap, task->heap_capacity);
    task->heap = NULL;
    task->heap_capacity = 0;
    task->heap_size = 0;
}

VM_INLINE void _zero_locals(uint32_t *dst, uint32_t count)
{
    if (count > 3u) {
        do
            *dst++ = 0;
        while (--count != 0u);
        return;
    }
    dst[0] = 0;
    if (count > 1u)
        dst[1] = 0;
    if (count > 2u)
        dst[2] = 0;
}

VM_INLINE bool _call_function(vm_task_t *task, uint32_t function, uint32_t base, uint32_t return_ip)
{
    vm_func_header_t *func = (vm_func_header_t *) ((uint8_t *) task->program + function);
    uint32_t frame_pointer = task->frame_pointer + base;
    uint32_t room = (uint32_t) ((uint32_t *) task->frame_top - task->stack) - frame_pointer;
    uint32_t end;

    if (VM_UNLIKELY(room < _FRAME_WORDS || func->regs > room - _FRAME_WORDS))
        return false;
    end = frame_pointer + func->regs;
    *--task->frame_top = (vm_frame_t){
        task->frame_pointer,
        (uint32_t) ((uintptr_t) task->function - (uintptr_t) task->program),
        return_ip,
        task->stack_top,
    };
    if (func->regs > func->args)
        _zero_locals(&task->stack[frame_pointer + func->args], func->regs - func->args);

    task->frame_pointer = frame_pointer;
    task->locals = &task->stack[frame_pointer];
    if (end > task->stack_top)
        task->stack_top = (uint32_t) end;
    task->function = func;
    task->current_instruction = function + VM_FUNC_HEADER_SIZE;
    return true;
}

VM_INLINE bool _ret_function(vm_task_t *task)
{
    const vm_frame_t *frame;
    if (task->frame_top == task->frames)
        return false;
    frame = task->frame_top++;
    task->frame_pointer = frame->frame_pointer;
    task->locals = &task->stack[frame->frame_pointer];
    task->function = (vm_func_header_t *) ((uint8_t *) task->program + frame->function);
    task->current_instruction = frame->return_ip;
    task->stack_top = frame->stack_top;
    return true;
}

VM_INLINE bool _heap_range(const vm_task_t *task, uint32_t offset, uint32_t size)
{
    return offset <= task->heap_size && size <= task->heap_size - offset;
}

VM_INLINE uint8_t *_memory(const vm_task_t *task, uint32_t address, uint32_t size, bool write)
{
    uint8_t *base;
    uint32_t offset, limit;
    if (address >= VM_HEAP_BASE) {
        offset = address - VM_HEAP_BASE;
        if (!_heap_range(task, offset, size))
            return NULL;
        return task->heap != NULL ? task->heap + offset : (uint8_t *) task->frames;
    } else if (address >= VM_STACK_BASE) {
        base = (uint8_t *) task->stack;
        offset = address - VM_STACK_BASE;
        limit = task->stack_top * VM_WORD_SIZE;
    } else if (address >= VM_CONST_BASE && !write) {
        base = (uint8_t *) task->program + VM_HEADER_SIZE;
        offset = address - VM_CONST_BASE;
        limit = ((const vm_header_t *) task->program)->constants_size;
    } else
        return NULL;
    if (offset > limit || size > limit - offset)
        return NULL;
    return base + offset;
}

#define _READ_REG(reg, val, type) memcpy(&(val), &t.locals[reg], sizeof(type))

#define _WRITE_REG(reg, val, type, words) memcpy(&t.locals[reg], &(val), sizeof(type))

#define _ENTRY(op) [op] = &&_op_##op
#define _IP_WORD(index) \
    *(uint32_t *) ((uint8_t *) t.program + t.current_instruction + (index) * VM_WORD_SIZE)

#define _JUMP_TO(target) t.current_instruction = (target)

#define _NEXT_INSTRUCTION() goto *_vm_dispatch[_IP_WORD(0)]

#define _INSTRUCTION_CASE(op, step, body) \
    _op_##op : body; \
    t.current_instruction += (step) * VM_WORD_SIZE; \
    _NEXT_INSTRUCTION()

#define _RSRC_CALL(call) \
    do { \
        bool ok; \
        *task = t; \
        ok = (call); \
        t = *task; \
        if (!ok) \
            goto _vm_done; \
    } while (0)

#define _FITS_I32(x) ((x) > -2147483649.0 && (x) < 0x1p31)
#define _FITS_U32(x) ((x) > -1 && (x) < 0x1p32)
#define _FITS_I64(x) ((x) >= -0x1p63 && (x) < 0x1p63)
#define _FITS_U64(x) ((x) > -1 && (x) < 0x1p64)

#define _CONVERT_OP(op, source_type, dest_type, valid) \
    _INSTRUCTION_CASE(op, 3, { \
        source_type source; \
        dest_type result; \
        op1 = _IP_WORD(1); \
        op2 = _IP_WORD(2); \
        _READ_REG(op1, source, source_type); \
        if (!(valid)) \
            goto _vm_done; \
        result = (dest_type) source; \
        _WRITE_REG(op2, result, dest_type, sizeof(result) / VM_WORD_SIZE); \
    })

#define _UNARY_OP(op, type, words, expression) \
    _INSTRUCTION_CASE(op, 2, { \
        op1 = _IP_WORD(1); \
        { \
            type a; \
            _READ_REG(op1, a, type); \
            a = expression; \
            _WRITE_REG(op1, a, type, words); \
        } \
    })

#define _BINARY_OP(op, type, words, expression) \
    _INSTRUCTION_CASE(op, 4, { \
        op1 = _IP_WORD(1); \
        op2 = _IP_WORD(2); \
        op3 = _IP_WORD(3); \
        { \
            type a; \
            type b; \
            type c; \
            _READ_REG(op1, a, type); \
            _READ_REG(op2, b, type); \
            c = expression; \
            _WRITE_REG(op3, c, type, words); \
        } \
    })

#define _DIVIDE_OP(op, type, words, expression, overflow) \
    _INSTRUCTION_CASE(op, 4, { \
        op1 = _IP_WORD(1); \
        op2 = _IP_WORD(2); \
        op3 = _IP_WORD(3); \
        { \
            type a; \
            type b; \
            type c; \
            _READ_REG(op1, a, type); \
            _READ_REG(op2, b, type); \
            if (b == 0 || (overflow)) \
                goto _vm_done; \
            c = expression; \
            _WRITE_REG(op3, c, type, words); \
        } \
    })

#define _SHIFT_OP(op, type, words, right, mask) \
    _INSTRUCTION_CASE(op, 4, { \
        op1 = _IP_WORD(1); \
        op2 = _IP_WORD(2); \
        op3 = _IP_WORD(3); \
        { \
            type a; \
            type c; \
            uint32_t b; \
            _READ_REG(op1, a, type); \
            b = t.locals[op2]; \
            c = right ? (type) (a >> (b & mask)) : (type) (a << (b & mask)); \
            _WRITE_REG(op3, c, type, words); \
        } \
    })

#define _NOT_OP(op, type, words) \
    _INSTRUCTION_CASE(op, 3, { \
        op1 = _IP_WORD(1); \
        op2 = _IP_WORD(2); \
        { \
            type a; \
            type b; \
            _READ_REG(op1, a, type); \
            b = ~a; \
            _WRITE_REG(op2, b, type, words); \
        } \
    })

#define _COMPARE_OP(op, type, cmp) \
    _INSTRUCTION_CASE(op, 4, { \
        op1 = _IP_WORD(1); \
        op2 = _IP_WORD(2); \
        op3 = _IP_WORD(3); \
        { \
            type a; \
            type b; \
            uint32_t c; \
            _READ_REG(op1, a, type); \
            _READ_REG(op2, b, type); \
            c = (a cmp b) ? 1u : 0u; \
            _WRITE_REG(op3, c, uint32_t, 1); \
        } \
    })

#define _JUMP_OP(op, type, cmp, register_rhs) \
    _INSTRUCTION_CASE(op, 0, { \
        enum { words = (register_rhs) ? 4 : 3 + sizeof(type) / VM_WORD_SIZE }; \
        type a; \
        type b; \
        op1 = _IP_WORD(1); \
        _READ_REG(op1, a, type); \
        if (register_rhs) { \
            op2 = _IP_WORD(2); \
            _READ_REG(op2, b, type); \
        } else \
            memcpy(&b, &_IP_WORD(2), sizeof(b)); \
        if (a cmp b) { \
            uint32_t target = _IP_WORD(words - 1u); \
            _JUMP_TO(target); \
        } else \
            t.current_instruction += words * VM_WORD_SIZE; \
    })

static uint8_t *_reg_buffer(const vm_task_t *task, uint32_t reg, bool write)
{
    return _memory(task, task->locals[reg], task->locals[reg + 1u], write);
}

static bool _copy_guest(vm_task_t *task, uint32_t dst, uint32_t src, uint32_t size)
{
    uint8_t *destination = _memory(task, dst, size, true);
    const uint8_t *source = _memory(task, src, size, false);
    if (destination == NULL || source == NULL)
        return false;
    memmove(destination, source, size);
    return true;
}

VM_INLINE bool _scalar_access(
    const vm_task_t *task, uint32_t address, uint32_t *reg, uint32_t width, bool load)
{
    uint8_t *bytes;
    if (address >= VM_HEAP_BASE) {
        uint32_t offset = address - VM_HEAP_BASE;
        if (VM_UNLIKELY(offset >= task->heap_size || width > task->heap_size - offset))
            return false;
        bytes = task->heap + offset;
    } else {
        bytes = _memory(task, address, width, !load);
        if (bytes == NULL)
            return false;
    }
    if (load && width == 1u)
        *reg = bytes[0];
    else if (!load && width == 1u)
        *bytes = (uint8_t) *reg;
    else if (load)
        memmove(reg, bytes, width);
    else
        memmove(bytes, reg, width);
    return true;
}

#define _MEMORY_ACCESS(op, width, load) \
    _INSTRUCTION_CASE(op, 4, { \
        op1 = _IP_WORD(1); \
        op2 = _IP_WORD(2); \
        op3 = _IP_WORD(3); \
        if (!_scalar_access(&t, t.locals[op1] + t.locals[op2], &t.locals[op3], (width), (load))) \
            goto _vm_done; \
    })

static _heap_block_t *_heap_block(const vm_task_t *task, uint32_t offset)
{
    if (offset % _HEAP_HEADER != 0u || task->heap_size < _HEAP_HEADER
        || offset > task->heap_size - _HEAP_HEADER)
        return NULL;
    return (_heap_block_t *) (task->heap + offset);
}

static uint32_t _heap_block_size_flags(const vm_task_t *task, uint32_t offset)
{
    _heap_block_t *block = _heap_block(task, offset);
    uint32_t flags, size;
    if (block == NULL)
        return 0u;
    flags = block->size;
    size = flags & ~_HEAP_USED;
    if (size < _HEAP_MIN || size % _HEAP_HEADER != 0u
        || size > task->heap_size - _HEAP_HEADER - offset)
        return 0u;
    return flags;
}

static uint32_t _heap_extent(const vm_task_t *task, uint32_t offset)
{
    return _heap_block_size_flags(task, offset) & ~_HEAP_USED;
}

static uint32_t _heap_free_extent(const vm_task_t *task, uint32_t offset)
{
    uint32_t size = _heap_block_size_flags(task, offset);
    return size & _HEAP_USED ? 0u : size;
}

static uint32_t *_heap_links(const vm_task_t *task, uint32_t offset)
{
    if (_heap_extent(task, offset) == 0u)
        return NULL;
    return (uint32_t *) (task->heap + offset + _HEAP_HEADER);
}

static uint32_t _heap_bin(uint32_t size)
{
    uint32_t bin;
    if (size <= _HEAP_EXACT_MAX)
        return size / _HEAP_HEADER - _HEAP_MIN / _HEAP_HEADER;
    bin = _HEAP_EXACT_BINS + 23u - (uint32_t) __builtin_clz(size);
    return bin < VM_HEAP_BINS ? bin : VM_HEAP_BINS - 1u;
}

static void _heap_unlink(vm_task_t *task, uint32_t offset)
{
    uint32_t *links = _heap_links(task, offset), *other;
    if (links == NULL)
        return;
    if (links[1] == _HEAP_NONE) {
        uint32_t bin = _heap_bin(_heap_extent(task, offset));
        task->heap_free[bin] = links[0];
        if (links[0] == _HEAP_NONE)
            task->heap_bins &= ~((uint64_t) 1u << bin);
    } else if ((other = _heap_links(task, links[1])) != NULL)
        other[0] = links[0];
    if ((other = _heap_links(task, links[0])) != NULL)
        other[1] = links[1];
}

static void _heap_release(vm_task_t *task, uint32_t offset)
{
    _heap_block_t *block = _heap_block(task, offset), *next;
    uint32_t size = block->size, neighbour, bin, *links, *head;

    neighbour = _heap_free_extent(task, offset + size);
    if (neighbour != 0u) {
        _heap_unlink(task, offset + size);
        size += neighbour;
    }
    if (block->previous != 0u && block->previous <= offset
        && _heap_free_extent(task, offset - block->previous) == block->previous) {
        neighbour = block->previous;
        offset -= neighbour;
        _heap_unlink(task, offset);
        size += neighbour;
        block = _heap_block(task, offset);
    }
    block->size = size;
    next = _heap_block(task, offset + size);
    if (next != NULL)
        next->previous = size;
    bin = _heap_bin(size);
    links = _heap_links(task, offset);
    head = _heap_links(task, task->heap_free[bin]);
    links[0] = task->heap_free[bin];
    links[1] = _HEAP_NONE;
    if (head != NULL)
        head[1] = offset;
    task->heap_free[bin] = offset;
    task->heap_bins |= (uint64_t) 1u << bin;
}

static void _heap_split(vm_task_t *task, uint32_t offset, uint32_t need)
{
    _heap_block_t *block = _heap_block(task, offset), *rest;
    uint32_t size = _heap_extent(task, offset);
    if (size < need || size - need < _HEAP_MIN)
        return;
    block->size = need | _HEAP_USED;
    rest = _heap_block(task, offset + need);
    rest->size = size - need;
    rest->previous = need;
    _heap_release(task, offset + need);
}

static bool _heap_reserve(vm_task_t *task, uint32_t size)
{
    mem_allocator_t allocator = task->core->allocator;
    uint32_t capacity = task->heap_capacity != 0u ? task->heap_capacity : MEM_PAGE_SIZE;
    uint8_t *heap;
    if (size <= task->heap_capacity)
        return true;
    while (capacity < size)
        capacity = capacity > _MAX_HEAP_SIZE / 2u ? size : capacity * 2u;
    heap = task->heap != NULL ? mem_resize(allocator, task->heap, task->heap_capacity, capacity)
                              : mem_alloc(allocator, capacity);
    if (heap == NULL)
        return false;
    task->heap = heap;
    task->heap_capacity = capacity;
    return true;
}
static bool _heap_grow(vm_task_t *task, uint32_t need)
{
    uint32_t offset = task->heap_size == 0u ? 0u : task->heap_size - _HEAP_HEADER;
    uint64_t required = (uint64_t) offset + need + _HEAP_HEADER;
    _heap_block_t *block, *end;
    uint32_t pages;

    if (required > _MAX_HEAP_SIZE)
        return false;
    pages = (uint32_t) ((required + MEM_PAGE_SIZE - 1u) / MEM_PAGE_SIZE);
    if (!_heap_reserve(task, pages * MEM_PAGE_SIZE))
        return false;
    task->heap_size = pages * MEM_PAGE_SIZE;
    block = _heap_block(task, offset);
    if (offset == 0u)
        block->previous = 0u;
    block->size = task->heap_size - _HEAP_HEADER - offset;
    end = _heap_block(task, task->heap_size - _HEAP_HEADER);
    end->size = _HEAP_USED;
    end->previous = block->size;
    _heap_release(task, offset);
    return true;
}

static uint32_t _heap_find(const vm_task_t *task, uint32_t need)
{
    uint32_t bin = _heap_bin(need), offset, steps, size;
    uint64_t bins;
    if (bin >= _HEAP_EXACT_BINS && (task->heap_bins >> bin & 1u) != 0u) {
        offset = task->heap_free[bin];
        steps = task->heap_size / _HEAP_MIN;
        while (steps-- != 0u && (size = _heap_block_size_flags(task, offset)) != 0u) {
            if (!(size & _HEAP_USED) && size >= need)
                return offset;
            offset = _heap_links(task, offset)[0];
        }
        bin++;
    }
    bins = bin < VM_HEAP_BINS ? task->heap_bins >> bin << bin : 0u;
    if (bins == 0u)
        return _HEAP_NONE;
    offset = task->heap_free[__builtin_ctzll(bins)];
    size = _heap_block_size_flags(task, offset);
    return size != 0u && !(size & _HEAP_USED) && size >= need ? offset : _HEAP_NONE;
}
static uint32_t _heap_need(uint32_t size)
{
    uint32_t need = (size + 2u * _HEAP_HEADER - 1u) & ~(_HEAP_HEADER - 1u);
    return need < _HEAP_MIN ? _HEAP_MIN : need;
}

static uint32_t _heap_alloc(vm_task_t *task, uint32_t size)
{
    uint32_t need, offset;
    if (size > _MAX_HEAP_SIZE - 2u * _HEAP_MIN)
        return 0u;
    need = _heap_need(size);
    offset = _heap_find(task, need);
    if (offset == _HEAP_NONE && _heap_grow(task, need))
        offset = _heap_find(task, need);
    if (offset == _HEAP_NONE)
        return 0u;
    _heap_unlink(task, offset);
    _heap_block(task, offset)->size |= _HEAP_USED;
    _heap_split(task, offset, need);
    uint32_t extent = _heap_extent(task, offset);
    if (extent < need)
        return 0u;
    memset(task->heap + offset + _HEAP_HEADER, 0, extent - _HEAP_HEADER);
    return VM_HEAP_BASE + offset + _HEAP_HEADER;
}

static uint32_t _heap_used(const vm_task_t *task, uint32_t address)
{
    uint32_t offset;
    if (address < VM_HEAP_BASE + _HEAP_HEADER)
        return _HEAP_NONE;
    offset = address - VM_HEAP_BASE - _HEAP_HEADER;
    if (!(_heap_block_size_flags(task, offset) & _HEAP_USED))
        return _HEAP_NONE;
    return offset;
}

static bool _heap_free(vm_task_t *task, uint32_t address)
{
    uint32_t offset;
    if (address == 0u)
        return true;
    offset = _heap_used(task, address);
    if (offset == _HEAP_NONE)
        return false;
    _heap_block(task, offset)->size &= ~_HEAP_USED;
    _heap_release(task, offset);
    return true;
}

static bool _heap_resize(vm_task_t *task, uint32_t reg, uint32_t size)
{
    uint32_t offset = _heap_used(task, task->locals[reg]), extent, need, moved, neighbour;
    if (offset == _HEAP_NONE)
        return false;
    if (size > _MAX_HEAP_SIZE - 2u * _HEAP_MIN) {
        task->locals[reg] = 0u;
        return true;
    }
    need = _heap_need(size);
    extent = _heap_extent(task, offset);
    if (need > extent && (neighbour = _heap_free_extent(task, offset + extent)) >= need - extent) {
        extent += neighbour;
        _heap_unlink(task, offset + (_heap_block(task, offset)->size & ~_HEAP_USED));
        _heap_block(task, offset)->size = extent | _HEAP_USED;
        _heap_block(task, offset + extent)->previous = extent;
    }
    if (need <= extent) {
        _heap_split(task, offset, need);
        return true;
    }
    moved = _heap_alloc(task, size);
    if (moved == 0u) {
        task->locals[reg] = 0u;
        return true;
    }
    if (!_copy_guest(task, moved, VM_HEAP_BASE + offset + _HEAP_HEADER, extent - _HEAP_HEADER))
        return false;
    _heap_block(task, offset)->size &= ~_HEAP_USED;
    _heap_release(task, offset);
    task->locals[reg] = moved;
    return true;
}

static bool _rsrc_op(vm_task_t *task, core_rsrc_op_t kind, bool sync)
{
    const uint32_t *instruction = (const uint32_t *) ((const uint8_t *) task->program
                                                      + task->current_instruction);
    const uint32_t *args = instruction + 1;
    core_rsrc_request_t request = {.op = kind};
    core_rsrc_sub_t sub = CORE_RSRC_INVALID;
    core_status_t status = CORE_OK;
    mem_arena_t *scratch = core_rsrc_task_scratch(task);
    mem_arena_temp_t temp = mem_arena_temp_begin(scratch);
    const uint8_t *input;
    uint8_t *output = NULL;
    char *path = NULL;
    uint32_t count = _instruction_words[*instruction] - 1u;
    uint32_t output_arg = kind == CORE_RSRC_DESCRIBE ? 1u : kind == CORE_RSRC_LIST ? 2u : 3u;
    bool has_output = sync
                      && (kind == CORE_RSRC_DESCRIBE || kind == CORE_RSRC_LIST
                          || kind == CORE_RSRC_CONTROL);
    if (has_output) {
        output = _reg_buffer(task, args[output_arg], true);
        if (output == NULL)
            status = CORE_ERROR_INVALID_ARGUMENT;
        else
            request.max_bytes = task->locals[args[output_arg] + 1u];
    }
    switch (kind) {
    case CORE_RSRC_REQUEST:
    case CORE_RSRC_OPEN:
    case CORE_RSRC_DESCRIBE:
        input = _reg_buffer(task, args[0], false);
        if (input == NULL)
            status = CORE_ERROR_INVALID_ARGUMENT;
        else if ((path = mem_arena_alloc(scratch, (size_t) task->locals[args[0] + 1u] + 1u)) == NULL)
            status = CORE_ERROR_NO_MEMORY;
        else {
            memcpy(path, input, task->locals[args[0] + 1u]);
            path[task->locals[args[0] + 1u]] = '\0';
            request.path = path;
            if (kind != CORE_RSRC_DESCRIBE)
                request.rights = task->locals[args[1]];
            if (kind == CORE_RSRC_REQUEST)
                request.recursive = task->locals[args[2]] != 0;
        }
        break;
    case CORE_RSRC_LIST:
        request.handle = task->locals[args[0]];
        memcpy(&request.cursor, &task->locals[args[1]], sizeof(uint64_t));
        if (!sync)
            request.max_bytes = task->locals[args[2]];
        break;
    case CORE_RSRC_CONTROL:
        request.handle = task->locals[args[0]];
        request.command = task->locals[args[1]];
        input = _reg_buffer(task, args[2], false);
        if (input == NULL)
            status = CORE_ERROR_INVALID_ARGUMENT;
        else if (status == CORE_OK) {
            request.byte_count = task->locals[args[2] + 1u];
            request.bytes = input;
        }
        break;
    case CORE_RSRC_CLOSE:
        request.handle = task->locals[args[0]];
        break;
    }
    if (sync) {
        core_rsrc_result_t result = {.handle = CORE_RSRC_INVALID};
        if (status == CORE_OK)
            status = core_rsrc_call(task, &request, &result, scratch);
        if (status == CORE_OK && has_output) {
            if (result.byte_count != 0u)
                memcpy(output, result.bytes, result.byte_count);
            task->locals[args[output_arg] + 1u] = result.byte_count;
        }
        if (kind == CORE_RSRC_OPEN)
            task->locals[args[count - 2u]] = result.handle;
    } else {
        if (status == CORE_OK)
            status = core_rsrc_submit(task, &request, &sub);
        task->locals[args[count - 2u]] = status == CORE_OK ? sub : CORE_RSRC_INVALID;
    }
    mem_arena_temp_end(temp);
    task->locals[args[count - 1u]] = (uint32_t) status;
    return true;
}

static bool _spawn_instruction(vm_task_t *task, const uint32_t *args)
{
    core_rsrc_handle_t task_handle = CORE_RSRC_INVALID;
    core_status_t status = CORE_ERROR_INVALID_ARGUMENT;
    const uint8_t *request = _reg_buffer(task, args[0], false);
    if (request != NULL)
        status = core_task_spawn_request(task, request, task->locals[args[0] + 1u], &task_handle);
    task->locals[args[1]] = status == CORE_OK ? task_handle : 0;
    task->locals[args[2]] = (uint32_t) status;
    return true;
}

static bool _rsrc_op_wait(vm_task_t *task, const uint32_t *args)
{
    uint32_t count = task->locals[args[1]];
    uint32_t wait_all = task->locals[args[2]];
    uint32_t subs_address = task->locals[args[0]], statuses_address = task->locals[args[3]];
    const core_rsrc_sub_t *subs;
    core_status_t *statuses;
    core_status_t st = CORE_ERROR_INVALID_ARGUMENT;
    uint32_t subs_size, statuses_size;

    if (count == 0 || count > UINT32_MAX / sizeof(core_rsrc_sub_t)
        || count > UINT32_MAX / sizeof(core_status_t))
        goto done;
    subs_size = count * (uint32_t) sizeof(core_rsrc_sub_t);
    statuses_size = count * (uint32_t) sizeof(core_status_t);
    if (subs_address % sizeof(core_rsrc_sub_t) != 0 || statuses_address % sizeof(core_status_t) != 0
        || ((uint64_t) subs_address + subs_size > statuses_address
            && (uint64_t) statuses_address + statuses_size > subs_address)
        || (subs = (const core_rsrc_sub_t *) _memory(task, subs_address, subs_size, false)) == NULL
        || (statuses = (core_status_t *) _memory(task, statuses_address, statuses_size, true))
               == NULL)
        goto done;
    st = core_rsrc_wait(
        task, subs, count, CORE_WAIT_BLOCK | (wait_all ? CORE_WAIT_ALL : 0u), statuses);
done:
    task->locals[args[4]] = (uint32_t) st;
    return true;
}

static bool _rsrc_op_poll(vm_task_t *task, const uint32_t *args)
{
    core_status_t st, status;
    uint32_t sub;
    sub = task->locals[args[0]];
    st = core_rsrc_wait(task, &sub, 1u, 0u, &status);
    if (st == CORE_OK)
        st = status;
    task->locals[args[1]] = (uint32_t) st;
    return true;
}

static bool _rsrc_op_result(vm_task_t *task, const uint32_t *args)
{
    core_rsrc_result_t result;
    core_status_t st = CORE_ERROR_INVALID_ARGUMENT;
    mem_arena_t *scratch = core_rsrc_task_scratch(task);
    mem_arena_temp_t temp = mem_arena_temp_begin(scratch);
    uint8_t *output = _reg_buffer(task, args[1], true);
    if (output != NULL) {
        st = core_rsrc_take(task, task->locals[args[0]], task->locals[args[1] + 1u], &result, scratch);
        if (st == CORE_OK) {
            if (result.handle != CORE_RSRC_INVALID) {
                memcpy(output, &result.handle, sizeof(result.handle));
                task->locals[args[1] + 1u] = sizeof(result.handle);
            } else {
                if (result.byte_count != 0u)
                    memcpy(output, result.bytes, result.byte_count);
                task->locals[args[1] + 1u] = result.byte_count;
            }
        }
    }
    mem_arena_temp_end(temp);
    task->locals[args[2]] = (uint32_t) st;
    return true;
}

/*
 * GCC versions older than 16 use SLP vectorization vm_task_t fields,
 * which makes the interpreter loop slower.
 */
VM_NO_SLP void vm_run(vm_task_t *task)
{
    vm_task_t t = *task;
    vm_header_t *header;
    uint32_t op1, op2, op3;

    static const void *const _vm_dispatch[VM_OPCODE_COUNT] = {
#define VM_OPCODE(name, value, words, operands) _ENTRY(VM_OPCODE_##name),
        VM_FOR_EACH_OPCODE(VM_OPCODE)
#undef VM_OPCODE
    };

    header = (vm_header_t *) t.program;

    t.frame_pointer = 0;
    t.current_function = VM_NO_FRAME;
    t.stack_top = 0;
    if (!_call_function(&t, header->entry_point, 0, 0))
        goto _vm_done;
    t.frame_top = t.frames;

    _NEXT_INSTRUCTION();

_op_VM_OPCODE_EXIT:
    goto _vm_done;

    _INSTRUCTION_CASE(VM_OPCODE_MOVIR, 3, {
        op1 = _IP_WORD(1);
        op2 = _IP_WORD(2);
        t.locals[op2] = op1;
    });
    _INSTRUCTION_CASE(VM_OPCODE_MOVIRL, 4, {
        op1 = _IP_WORD(3);
        t.locals[op1] = _IP_WORD(1);
        t.locals[op1 + 1] = _IP_WORD(2);
    });
    _INSTRUCTION_CASE(VM_OPCODE_MOVIG, 3, {
        op1 = _IP_WORD(1);
        op2 = _IP_WORD(2);
        t.globals[op2] = op1;
    });
    _INSTRUCTION_CASE(VM_OPCODE_MOVIGL, 4, {
        op1 = _IP_WORD(3);
        t.globals[op1] = _IP_WORD(1);
        t.globals[op1 + 1] = _IP_WORD(2);
    });
    _INSTRUCTION_CASE(VM_OPCODE_MOVRR, 3, {
        op1 = _IP_WORD(1);
        op2 = _IP_WORD(2);
        t.locals[op2] = t.locals[op1];
    });
    _INSTRUCTION_CASE(VM_OPCODE_MOVRRL, 3, {
        op1 = _IP_WORD(1);
        op2 = _IP_WORD(2);
        memmove(&t.locals[op2], &t.locals[op1], 2 * sizeof(uint32_t));
    });
    _INSTRUCTION_CASE(VM_OPCODE_MOVGG, 3, {
        op1 = _IP_WORD(1);
        op2 = _IP_WORD(2);
        t.globals[op2] = t.globals[op1];
    });
    _INSTRUCTION_CASE(VM_OPCODE_MOVGR, 3, {
        op1 = _IP_WORD(1);
        op2 = _IP_WORD(2);
        t.locals[op2] = t.globals[op1];
    });
    _INSTRUCTION_CASE(VM_OPCODE_MOVRG, 3, {
        op1 = _IP_WORD(1);
        op2 = _IP_WORD(2);
        t.globals[op2] = t.locals[op1];
    });
    _INSTRUCTION_CASE(VM_OPCODE_MOVGRL, 3, {
        op1 = _IP_WORD(1);
        op2 = _IP_WORD(2);
        t.locals[op2] = t.globals[op1];
        t.locals[op2 + 1] = t.globals[op1 + 1];
    });
    _INSTRUCTION_CASE(VM_OPCODE_MOVRGL, 3, {
        op1 = _IP_WORD(1);
        op2 = _IP_WORD(2);
        t.globals[op2] = t.locals[op1];
        t.globals[op2 + 1] = t.locals[op1 + 1];
    });
    _CONVERT_OP(VM_OPCODE_ITOL, int32_t, int64_t, true);
    _CONVERT_OP(VM_OPCODE_UTOUL, uint32_t, uint64_t, true);
    _CONVERT_OP(VM_OPCODE_ULTOU, uint64_t, uint32_t, true);
    _CONVERT_OP(VM_OPCODE_ITOF, int32_t, float, true);
    _CONVERT_OP(VM_OPCODE_ITOD, int32_t, double, true);
    _CONVERT_OP(VM_OPCODE_UTOF, uint32_t, float, true);
    _CONVERT_OP(VM_OPCODE_UTOD, uint32_t, double, true);
    _CONVERT_OP(VM_OPCODE_LTOF, int64_t, float, true);
    _CONVERT_OP(VM_OPCODE_LTOD, int64_t, double, true);
    _CONVERT_OP(VM_OPCODE_ULTOF, uint64_t, float, true);
    _CONVERT_OP(VM_OPCODE_ULTOD, uint64_t, double, true);
    _CONVERT_OP(VM_OPCODE_FTOI, float, int32_t, _FITS_I32(source));
    _CONVERT_OP(VM_OPCODE_FTOU, float, uint32_t, _FITS_U32(source));
    _CONVERT_OP(VM_OPCODE_FTOL, float, int64_t, _FITS_I64(source));
    _CONVERT_OP(VM_OPCODE_FTOUL, float, uint64_t, _FITS_U64(source));
    _CONVERT_OP(VM_OPCODE_DTOI, double, int32_t, _FITS_I32(source));
    _CONVERT_OP(VM_OPCODE_DTOU, double, uint32_t, _FITS_U32(source));
    _CONVERT_OP(VM_OPCODE_DTOL, double, int64_t, _FITS_I64(source));
    _CONVERT_OP(VM_OPCODE_DTOUL, double, uint64_t, _FITS_U64(source));
    _UNARY_OP(VM_OPCODE_INC, uint32_t, 1, a + 1u);
    _UNARY_OP(VM_OPCODE_INCL, uint64_t, 2, a + 1u);
    _UNARY_OP(VM_OPCODE_DEC, uint32_t, 1, a - 1u);
    _UNARY_OP(VM_OPCODE_DECL, uint64_t, 2, a - 1u);
    _BINARY_OP(VM_OPCODE_ADD, uint32_t, 1, a + b);
    _BINARY_OP(VM_OPCODE_ADDF, float, 1, a + b);
    _BINARY_OP(VM_OPCODE_ADDL, uint64_t, 2, a + b);
    _BINARY_OP(VM_OPCODE_ADDD, double, 2, a + b);
    _BINARY_OP(VM_OPCODE_SUB, uint32_t, 1, a - b);
    _BINARY_OP(VM_OPCODE_SUBF, float, 1, a - b);
    _BINARY_OP(VM_OPCODE_SUBL, uint64_t, 2, a - b);
    _BINARY_OP(VM_OPCODE_SUBD, double, 2, a - b);
    _BINARY_OP(VM_OPCODE_MUL, uint32_t, 1, a *b);
    _BINARY_OP(VM_OPCODE_MULF, float, 1, a *b);
    _BINARY_OP(VM_OPCODE_MULL, uint64_t, 2, a *b);
    _BINARY_OP(VM_OPCODE_MULD, double, 2, a *b);
    _DIVIDE_OP(VM_OPCODE_DIVU, uint32_t, 1, a / b, false);
    _DIVIDE_OP(VM_OPCODE_DIVI, int32_t, 1, a / b, a == INT32_MIN && b == -1);
    _BINARY_OP(VM_OPCODE_DIVF, float, 1, a / b);
    _DIVIDE_OP(VM_OPCODE_DIVL, int64_t, 2, a / b, a == INT64_MIN && b == -1);
    _DIVIDE_OP(VM_OPCODE_DIVUL, uint64_t, 2, a / b, false);
    _BINARY_OP(VM_OPCODE_DIVD, double, 2, a / b);
    _DIVIDE_OP(VM_OPCODE_MODU, uint32_t, 1, a % b, false);
    _DIVIDE_OP(VM_OPCODE_MODI, int32_t, 1, a % b, a == INT32_MIN && b == -1);
    _DIVIDE_OP(VM_OPCODE_MODL, int64_t, 2, a % b, a == INT64_MIN && b == -1);
    _DIVIDE_OP(VM_OPCODE_MODUL, uint64_t, 2, a % b, false);
    _SHIFT_OP(VM_OPCODE_SHR, uint32_t, 1, 1, 31u);
    _SHIFT_OP(VM_OPCODE_SHRL, uint64_t, 2, 1, 63u);
    _SHIFT_OP(VM_OPCODE_SHL, uint32_t, 1, 0, 31u);
    _SHIFT_OP(VM_OPCODE_SHLL, uint64_t, 2, 0, 63u);
    _BINARY_OP(VM_OPCODE_AND, uint32_t, 1, a &b);
    _BINARY_OP(VM_OPCODE_ANDL, uint64_t, 2, a &b);
    _BINARY_OP(VM_OPCODE_OR, uint32_t, 1, a | b);
    _BINARY_OP(VM_OPCODE_ORL, uint64_t, 2, a | b);
    _NOT_OP(VM_OPCODE_NOT, uint32_t, 1);
    _NOT_OP(VM_OPCODE_NOTL, uint64_t, 2);
    _BINARY_OP(VM_OPCODE_XOR, uint32_t, 1, a ^ b);
    _BINARY_OP(VM_OPCODE_XORL, uint64_t, 2, a ^ b);
    _COMPARE_OP(VM_OPCODE_EQ, uint32_t, ==);
    _COMPARE_OP(VM_OPCODE_NE, uint32_t, !=);
    _COMPARE_OP(VM_OPCODE_GTI, int32_t, >);
    _COMPARE_OP(VM_OPCODE_GTU, uint32_t, >);
    _COMPARE_OP(VM_OPCODE_GTF, float, >);
    _COMPARE_OP(VM_OPCODE_GTL, int64_t, >);
    _COMPARE_OP(VM_OPCODE_GTUL, uint64_t, >);
    _COMPARE_OP(VM_OPCODE_GTD, double, >);
    _COMPARE_OP(VM_OPCODE_LTI, int32_t, <);
    _COMPARE_OP(VM_OPCODE_LTU, uint32_t, <);
    _COMPARE_OP(VM_OPCODE_LTF, float, <);
    _COMPARE_OP(VM_OPCODE_LTL, int64_t, <);
    _COMPARE_OP(VM_OPCODE_LTUL, uint64_t, <);
    _COMPARE_OP(VM_OPCODE_LTD, double, <);
    _COMPARE_OP(VM_OPCODE_GTEI, int32_t, >=);
    _COMPARE_OP(VM_OPCODE_GTEU, uint32_t, >=);
    _COMPARE_OP(VM_OPCODE_GTEF, float, >=);
    _COMPARE_OP(VM_OPCODE_GTEL, int64_t, >=);
    _COMPARE_OP(VM_OPCODE_GTEUL, uint64_t, >=);
    _COMPARE_OP(VM_OPCODE_GTED, double, >=);
    _COMPARE_OP(VM_OPCODE_LTEI, int32_t, <=);
    _COMPARE_OP(VM_OPCODE_LTEU, uint32_t, <=);
    _COMPARE_OP(VM_OPCODE_LTEF, float, <=);
    _COMPARE_OP(VM_OPCODE_LTEL, int64_t, <=);
    _COMPARE_OP(VM_OPCODE_LTEUL, uint64_t, <=);
    _COMPARE_OP(VM_OPCODE_LTED, double, <=);
    _JUMP_OP(VM_OPCODE_JERI, uint32_t, ==, 0);
    _JUMP_OP(VM_OPCODE_JNERI, uint32_t, !=, 0);
    _JUMP_OP(VM_OPCODE_JGTRI, int32_t, >, 0);
    _JUMP_OP(VM_OPCODE_JLTRI, int32_t, <, 0);
    _JUMP_OP(VM_OPCODE_JGERI, int32_t, >=, 0);
    _JUMP_OP(VM_OPCODE_JLERI, int32_t, <=, 0);
    _JUMP_OP(VM_OPCODE_JGTURI, uint32_t, >, 0);
    _JUMP_OP(VM_OPCODE_JLTURI, uint32_t, <, 0);
    _JUMP_OP(VM_OPCODE_JGEURI, uint32_t, >=, 0);
    _JUMP_OP(VM_OPCODE_JLEURI, uint32_t, <=, 0);
    _JUMP_OP(VM_OPCODE_JERR, uint32_t, ==, 1);
    _JUMP_OP(VM_OPCODE_JNERR, uint32_t, !=, 1);
    _JUMP_OP(VM_OPCODE_JLTRR, int32_t, <, 1);
    _JUMP_OP(VM_OPCODE_JLERR, int32_t, <=, 1);
    _JUMP_OP(VM_OPCODE_JLTURR, uint32_t, <, 1);
    _JUMP_OP(VM_OPCODE_JLEURR, uint32_t, <=, 1);
    _JUMP_OP(VM_OPCODE_JELRI, int64_t, ==, 0);
    _JUMP_OP(VM_OPCODE_JNELRI, int64_t, !=, 0);
    _JUMP_OP(VM_OPCODE_JGTLRI, int64_t, >, 0);
    _JUMP_OP(VM_OPCODE_JLTLRI, int64_t, <, 0);
    _JUMP_OP(VM_OPCODE_JGELRI, int64_t, >=, 0);
    _JUMP_OP(VM_OPCODE_JLELRI, int64_t, <=, 0);
    _JUMP_OP(VM_OPCODE_JELRR, int64_t, ==, 1);
    _JUMP_OP(VM_OPCODE_JNELRR, int64_t, !=, 1);
    _JUMP_OP(VM_OPCODE_JLTLRR, int64_t, <, 1);
    _JUMP_OP(VM_OPCODE_JLELRR, int64_t, <=, 1);
    _JUMP_OP(VM_OPCODE_JGTULRI, uint64_t, >, 0);
    _JUMP_OP(VM_OPCODE_JLTULRI, uint64_t, <, 0);
    _JUMP_OP(VM_OPCODE_JGEULRI, uint64_t, >=, 0);
    _JUMP_OP(VM_OPCODE_JLEULRI, uint64_t, <=, 0);
    _JUMP_OP(VM_OPCODE_JLTULRR, uint64_t, <, 1);
    _JUMP_OP(VM_OPCODE_JLEULRR, uint64_t, <=, 1);
    _JUMP_OP(VM_OPCODE_JEFRI, float, ==, 0);
    _JUMP_OP(VM_OPCODE_JNEFRI, float, !=, 0);
    _JUMP_OP(VM_OPCODE_JGTFRI, float, >, 0);
    _JUMP_OP(VM_OPCODE_JLTFRI, float, <, 0);
    _JUMP_OP(VM_OPCODE_JGEFRI, float, >=, 0);
    _JUMP_OP(VM_OPCODE_JLEFRI, float, <=, 0);
    _JUMP_OP(VM_OPCODE_JEFRR, float, ==, 1);
    _JUMP_OP(VM_OPCODE_JNEFRR, float, !=, 1);
    _JUMP_OP(VM_OPCODE_JLTFRR, float, <, 1);
    _JUMP_OP(VM_OPCODE_JLEFRR, float, <=, 1);
    _JUMP_OP(VM_OPCODE_JEDRI, double, ==, 0);
    _JUMP_OP(VM_OPCODE_JNEDRI, double, !=, 0);
    _JUMP_OP(VM_OPCODE_JGTDRI, double, >, 0);
    _JUMP_OP(VM_OPCODE_JLTDRI, double, <, 0);
    _JUMP_OP(VM_OPCODE_JGEDRI, double, >=, 0);
    _JUMP_OP(VM_OPCODE_JLEDRI, double, <=, 0);
    _JUMP_OP(VM_OPCODE_JEDRR, double, ==, 1);
    _JUMP_OP(VM_OPCODE_JNEDRR, double, !=, 1);
    _JUMP_OP(VM_OPCODE_JLTDRR, double, <, 1);
    _JUMP_OP(VM_OPCODE_JLEDRR, double, <=, 1);
    _INSTRUCTION_CASE(VM_OPCODE_JUMPR, 0, {
        op1 = _IP_WORD(1);
        _READ_REG(op1, op2, uint32_t);
        if (!_code_target(&t, op2))
            goto _vm_done;
        _JUMP_TO(op2);
    });
    _INSTRUCTION_CASE(VM_OPCODE_JUMP, 0, {
        op2 = _IP_WORD(1);
        _JUMP_TO(op2);
    });
    _INSTRUCTION_CASE(VM_OPCODE_JITR, 0, {
        op1 = _IP_WORD(1);
        op2 = _IP_WORD(2);
        _READ_REG(op2, op2, uint32_t);
        if (t.locals[op1] != 0u) {
            if (!_code_target(&t, op2))
                goto _vm_done;
            _JUMP_TO(op2);
        } else {
            t.current_instruction += 3u * VM_WORD_SIZE;
        }
    });
    _INSTRUCTION_CASE(VM_OPCODE_JIT, 0, {
        op1 = _IP_WORD(1);
        op2 = _IP_WORD(2);
        if (t.locals[op1] != 0u) {
            _JUMP_TO(op2);
        } else {
            t.current_instruction += 3u * VM_WORD_SIZE;
        }
    });
    _INSTRUCTION_CASE(VM_OPCODE_CALLR, 0, {
        op1 = _IP_WORD(1);
        _READ_REG(op1, op2, uint32_t);
        op3 = _IP_WORD(2);
        if (!_function_target(&t, op2) || !_call_fits(&t, t.function, op2, op3))
            goto _vm_done;
        goto _vm_call;
    });
    _INSTRUCTION_CASE(VM_OPCODE_CALL, 0, {
        op2 = _IP_WORD(1);
        op3 = _IP_WORD(2);
    _vm_call:
        if (!_call_function(&t, op2, op3, t.current_instruction + 3u * VM_WORD_SIZE))
            goto _vm_done;
    });
    _INSTRUCTION_CASE(VM_OPCODE_RET, 0, {
        if (!_ret_function(&t))
            goto _vm_done;
    });
    _INSTRUCTION_CASE(VM_OPCODE_REQUEST, 6, {
        _RSRC_CALL(_rsrc_op(task, CORE_RSRC_REQUEST, false));
    });
    _INSTRUCTION_CASE(VM_OPCODE_OPEN, 5, { _RSRC_CALL(_rsrc_op(task, CORE_RSRC_OPEN, false)); });
    _INSTRUCTION_CASE(VM_OPCODE_CONTROL, 6, {
        _RSRC_CALL(_rsrc_op(task, CORE_RSRC_CONTROL, false));
    });
    _INSTRUCTION_CASE(VM_OPCODE_CLOSE, 4, { _RSRC_CALL(_rsrc_op(task, CORE_RSRC_CLOSE, false)); });
    _INSTRUCTION_CASE(VM_OPCODE_WAIT, 6, { _RSRC_CALL(_rsrc_op_wait(task, &_IP_WORD(1))); });
    _INSTRUCTION_CASE(VM_OPCODE_DESCRIBE, 4, {
        _RSRC_CALL(_rsrc_op(task, CORE_RSRC_DESCRIBE, false));
    });
    _INSTRUCTION_CASE(VM_OPCODE_LIST, 6, { _RSRC_CALL(_rsrc_op(task, CORE_RSRC_LIST, false)); });
    _INSTRUCTION_CASE(VM_OPCODE_POLL, 3, { _RSRC_CALL(_rsrc_op_poll(task, &_IP_WORD(1))); });
    _INSTRUCTION_CASE(VM_OPCODE_RESULT, 4, { _RSRC_CALL(_rsrc_op_result(task, &_IP_WORD(1))); });
    _INSTRUCTION_CASE(VM_OPCODE_REQUESTS, 5, {
        _RSRC_CALL(_rsrc_op(task, CORE_RSRC_REQUEST, true));
    });
    _INSTRUCTION_CASE(VM_OPCODE_OPENS, 5, { _RSRC_CALL(_rsrc_op(task, CORE_RSRC_OPEN, true)); });
    _INSTRUCTION_CASE(VM_OPCODE_DESCRIBES, 4, {
        _RSRC_CALL(_rsrc_op(task, CORE_RSRC_DESCRIBE, true));
    });
    _INSTRUCTION_CASE(VM_OPCODE_LISTS, 5, { _RSRC_CALL(_rsrc_op(task, CORE_RSRC_LIST, true)); });
    _INSTRUCTION_CASE(VM_OPCODE_CONTROLS, 6, {
        _RSRC_CALL(_rsrc_op(task, CORE_RSRC_CONTROL, true));
    });
    _INSTRUCTION_CASE(VM_OPCODE_CLOSES, 3, { _RSRC_CALL(_rsrc_op(task, CORE_RSRC_CLOSE, true)); });
    _INSTRUCTION_CASE(VM_OPCODE_SPAWN, 4, { _RSRC_CALL(_spawn_instruction(task, &_IP_WORD(1))); });
    _INSTRUCTION_CASE(VM_OPCODE_ADDR, 3, {
        op1 = _IP_WORD(1);
        op2 = _IP_WORD(2);
        t.locals[op2] = VM_STACK_BASE + (t.frame_pointer + op1) * VM_WORD_SIZE;
    });
    _INSTRUCTION_CASE(VM_OPCODE_ALLOCR, 3, {
        op1 = _IP_WORD(1);
        op2 = _IP_WORD(2);
        op3 = _heap_alloc(&t, t.locals[op1]);
        t.locals[op2] = op3;
    });
    _INSTRUCTION_CASE(VM_OPCODE_ALLOCI, 3, {
        op1 = _IP_WORD(1);
        op2 = _IP_WORD(2);
        op3 = _heap_alloc(&t, op1);
        t.locals[op2] = op3;
    });
    _INSTRUCTION_CASE(VM_OPCODE_REALLOCR, 3, {
        op1 = _IP_WORD(1);
        op2 = _IP_WORD(2);
        if (!_heap_resize(&t, op1, t.locals[op2]))
            goto _vm_done;
    });
    _INSTRUCTION_CASE(VM_OPCODE_REALLOCI, 3, {
        op1 = _IP_WORD(1);
        if (!_heap_resize(&t, op1, _IP_WORD(2)))
            goto _vm_done;
    });
    _INSTRUCTION_CASE(VM_OPCODE_FREE, 2, {
        op1 = _IP_WORD(1);
        if (!_heap_free(&t, t.locals[op1]))
            goto _vm_done;
    });
    _MEMORY_ACCESS(VM_OPCODE_ORAT, 4, true);
    _MEMORY_ACCESS(VM_OPCODE_ORATL, 8, true);
    _MEMORY_ACCESS(VM_OPCODE_ORATB, 1, true);
    _MEMORY_ACCESS(VM_OPCODE_OWAT, 4, false);
    _MEMORY_ACCESS(VM_OPCODE_OWATL, 8, false);
    _MEMORY_ACCESS(VM_OPCODE_OWATB, 1, false);
    _INSTRUCTION_CASE(VM_OPCODE_COPY, 4, {
        op1 = _IP_WORD(1);
        op2 = _IP_WORD(2);
        op3 = _IP_WORD(3);
        if (!_copy_guest(&t, t.locals[op1], t.locals[op2], t.locals[op3]))
            goto _vm_done;
    });

_vm_done:
    t.current_function = t.function == NULL
                             ? VM_NO_FRAME
                             : (uint32_t) ((uint8_t *) t.function - (uint8_t *) t.program);
    *task = t;
    core_task_complete(task);
    return;
}
