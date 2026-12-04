/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#ifndef VM_H
#define VM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <CORE/core.h>

#define VM_MAGIC 0xfdfd0000
#define VM_CONSTANT_FIELDS_FLAG 0x80000000u
#define VM_CONSTANT_VARIANTS_FLAG 0x40000000u
#define VM_CONSTANT_FLAGS (VM_CONSTANT_FIELDS_FLAG | VM_CONSTANT_VARIANTS_FLAG)

#define VM_FOR_EACH_OPCODE(X) \
    X(EXIT, 0x00, 1, "") \
    X(MOVIR, 0x01, 3, "ir") \
    X(MOVIRL, 0x02, 4, "qR") \
    X(MOVIG, 0x03, 3, "ig") \
    X(MOVIGL, 0x04, 4, "qG") \
    X(MOVRR, 0x05, 3, "rr") \
    X(MOVRRL, 0x06, 3, "RR") \
    X(MOVGG, 0x07, 3, "gg") \
    X(MOVGR, 0x08, 3, "gr") \
    X(MOVRG, 0x09, 3, "rg") \
    X(MOVGRL, 0x0A, 3, "GR") \
    X(MOVRGL, 0x0B, 3, "RG") \
    X(ITOF, 0x0C, 3, "rr") \
    X(ITOD, 0x0D, 3, "rR") \
    X(UTOF, 0x0E, 3, "rr") \
    X(UTOD, 0x0F, 3, "rR") \
    X(LTOF, 0x10, 3, "Rr") \
    X(LTOD, 0x11, 3, "RR") \
    X(ULTOF, 0x12, 3, "Rr") \
    X(ULTOD, 0x13, 3, "RR") \
    X(FTOI, 0x14, 3, "rr") \
    X(FTOU, 0x15, 3, "rr") \
    X(FTOL, 0x16, 3, "rR") \
    X(FTOUL, 0x17, 3, "rR") \
    X(DTOI, 0x18, 3, "Rr") \
    X(DTOU, 0x19, 3, "Rr") \
    X(DTOL, 0x1A, 3, "RR") \
    X(DTOUL, 0x1B, 3, "RR") \
    X(INC, 0x1C, 2, "r") \
    X(INCL, 0x1D, 2, "R") \
    X(DEC, 0x1E, 2, "r") \
    X(DECL, 0x1F, 2, "R") \
    X(ADD, 0x20, 4, "rrr") \
    X(ADDF, 0x21, 4, "rrr") \
    X(ADDL, 0x22, 4, "RRR") \
    X(ADDD, 0x23, 4, "RRR") \
    X(SUB, 0x24, 4, "rrr") \
    X(SUBF, 0x25, 4, "rrr") \
    X(SUBL, 0x26, 4, "RRR") \
    X(SUBD, 0x27, 4, "RRR") \
    X(MUL, 0x28, 4, "rrr") \
    X(MULF, 0x29, 4, "rrr") \
    X(MULL, 0x2A, 4, "RRR") \
    X(MULD, 0x2B, 4, "RRR") \
    X(DIVU, 0x2C, 4, "rrr") \
    X(DIVI, 0x2D, 4, "rrr") \
    X(DIVF, 0x2E, 4, "rrr") \
    X(DIVL, 0x2F, 4, "RRR") \
    X(DIVUL, 0x30, 4, "RRR") \
    X(DIVD, 0x31, 4, "RRR") \
    X(MODU, 0x32, 4, "rrr") \
    X(MODI, 0x33, 4, "rrr") \
    X(MODL, 0x34, 4, "RRR") \
    X(MODUL, 0x35, 4, "RRR") \
    X(SHR, 0x36, 4, "rrr") \
    X(SHRL, 0x37, 4, "RrR") \
    X(SHL, 0x38, 4, "rrr") \
    X(SHLL, 0x39, 4, "RrR") \
    X(AND, 0x3A, 4, "rrr") \
    X(ANDL, 0x3B, 4, "RRR") \
    X(OR, 0x3C, 4, "rrr") \
    X(ORL, 0x3D, 4, "RRR") \
    X(NOT, 0x3E, 3, "rr") \
    X(NOTL, 0x3F, 3, "RR") \
    X(XOR, 0x40, 4, "rrr") \
    X(XORL, 0x41, 4, "RRR") \
    X(EQ, 0x42, 4, "rrr") \
    X(NE, 0x43, 4, "rrr") \
    X(GTI, 0x44, 4, "rrr") \
    X(GTU, 0x45, 4, "rrr") \
    X(GTF, 0x46, 4, "rrr") \
    X(GTL, 0x47, 4, "RRr") \
    X(GTUL, 0x48, 4, "RRr") \
    X(GTD, 0x49, 4, "RRr") \
    X(LTI, 0x4A, 4, "rrr") \
    X(LTU, 0x4B, 4, "rrr") \
    X(LTF, 0x4C, 4, "rrr") \
    X(LTL, 0x4D, 4, "RRr") \
    X(LTUL, 0x4E, 4, "RRr") \
    X(LTD, 0x4F, 4, "RRr") \
    X(GTEI, 0x50, 4, "rrr") \
    X(GTEU, 0x51, 4, "rrr") \
    X(GTEF, 0x52, 4, "rrr") \
    X(GTEL, 0x53, 4, "RRr") \
    X(GTEUL, 0x54, 4, "RRr") \
    X(GTED, 0x55, 4, "RRr") \
    X(LTEI, 0x56, 4, "rrr") \
    X(LTEU, 0x57, 4, "rrr") \
    X(LTEF, 0x58, 4, "rrr") \
    X(LTEL, 0x59, 4, "RRr") \
    X(LTEUL, 0x5A, 4, "RRr") \
    X(LTED, 0x5B, 4, "RRr") \
    X(JUMP, 0x5C, 2, "a") \
    X(JUMPR, 0x5D, 2, "r") \
    X(JIT, 0x5E, 3, "ra") \
    X(JITR, 0x5F, 3, "rr") \
    X(JERI, 0x60, 4, "ria") \
    X(JNERI, 0x61, 4, "ria") \
    X(JGTRI, 0x62, 4, "ria") \
    X(JLTRI, 0x63, 4, "ria") \
    X(JGERI, 0x64, 4, "ria") \
    X(JLERI, 0x65, 4, "ria") \
    X(JGTURI, 0x66, 4, "ria") \
    X(JLTURI, 0x67, 4, "ria") \
    X(JGEURI, 0x68, 4, "ria") \
    X(JLEURI, 0x69, 4, "ria") \
    X(JERR, 0x6A, 4, "rra") \
    X(JNERR, 0x6B, 4, "rra") \
    X(JLTRR, 0x6C, 4, "rra") \
    X(JLERR, 0x6D, 4, "rra") \
    X(JLTURR, 0x6E, 4, "rra") \
    X(JLEURR, 0x6F, 4, "rra") \
    X(JELRI, 0x70, 5, "Rqa") \
    X(JNELRI, 0x71, 5, "Rqa") \
    X(JGTLRI, 0x72, 5, "Rqa") \
    X(JLTLRI, 0x73, 5, "Rqa") \
    X(JGELRI, 0x74, 5, "Rqa") \
    X(JLELRI, 0x75, 5, "Rqa") \
    X(JELRR, 0x76, 4, "RRa") \
    X(JNELRR, 0x77, 4, "RRa") \
    X(JLTLRR, 0x78, 4, "RRa") \
    X(JLELRR, 0x79, 4, "RRa") \
    X(JGTULRI, 0x7A, 5, "Rqa") \
    X(JLTULRI, 0x7B, 5, "Rqa") \
    X(JGEULRI, 0x7C, 5, "Rqa") \
    X(JLEULRI, 0x7D, 5, "Rqa") \
    X(JLTULRR, 0x7E, 4, "RRa") \
    X(JLEULRR, 0x7F, 4, "RRa") \
    X(JEFRI, 0x80, 4, "ria") \
    X(JNEFRI, 0x81, 4, "ria") \
    X(JGTFRI, 0x82, 4, "ria") \
    X(JLTFRI, 0x83, 4, "ria") \
    X(JGEFRI, 0x84, 4, "ria") \
    X(JLEFRI, 0x85, 4, "ria") \
    X(JEFRR, 0x86, 4, "rra") \
    X(JNEFRR, 0x87, 4, "rra") \
    X(JLTFRR, 0x88, 4, "rra") \
    X(JLEFRR, 0x89, 4, "rra") \
    X(JEDRI, 0x8A, 5, "Rqa") \
    X(JNEDRI, 0x8B, 5, "Rqa") \
    X(JGTDRI, 0x8C, 5, "Rqa") \
    X(JLTDRI, 0x8D, 5, "Rqa") \
    X(JGEDRI, 0x8E, 5, "Rqa") \
    X(JLEDRI, 0x8F, 5, "Rqa") \
    X(JEDRR, 0x90, 4, "RRa") \
    X(JNEDRR, 0x91, 4, "RRa") \
    X(JLTDRR, 0x92, 4, "RRa") \
    X(JLEDRR, 0x93, 4, "RRa") \
    X(CALL, 0x94, 3, "fr") \
    X(CALLR, 0x95, 3, "rr") \
    X(RET, 0x96, 1, "") \
    X(ADDR, 0x97, 3, "rr") \
    X(ALLOCR, 0x98, 3, "rr") \
    X(ALLOCI, 0x99, 3, "ir") \
    X(REALLOCR, 0x9A, 3, "rr") \
    X(REALLOCI, 0x9B, 3, "ri") \
    X(FREE, 0x9C, 2, "r") \
    X(ORAT, 0x9D, 4, "rrr") \
    X(ORATL, 0x9E, 4, "rrR") \
    X(ORATB, 0x9F, 4, "rrr") \
    X(OWAT, 0xA0, 4, "rrr") \
    X(OWATL, 0xA1, 4, "rrR") \
    X(OWATB, 0xA2, 4, "rrr") \
    X(COPY, 0xA3, 4, "rrr") \
    X(REQUEST, 0xA4, 6, "Rrrrr") \
    X(OPEN, 0xA5, 5, "Rrrr") \
    X(CONTROL, 0xA6, 6, "rrRrr") \
    X(CLOSE, 0xA7, 4, "rrr") \
    X(WAIT, 0xA8, 6, "rrrrr") \
    X(DESCRIBE, 0xA9, 4, "Rrr") \
    X(LIST, 0xAA, 6, "rRrrr") \
    X(POLL, 0xAB, 3, "rr") \
    X(RESULT, 0xAC, 4, "rRr") \
    X(REQUESTS, 0xAD, 5, "Rrrr") \
    X(OPENS, 0xAE, 5, "Rrrr") \
    X(DESCRIBES, 0xAF, 4, "RRr") \
    X(LISTS, 0xB0, 5, "rRRr") \
    X(CONTROLS, 0xB1, 6, "rrRRr") \
    X(CLOSES, 0xB2, 3, "rr") \
    X(SPAWN, 0xB3, 4, "Rrr") \
    X(ITOL, 0xB4, 3, "rR") \
    X(UTOUL, 0xB5, 3, "rR") \
    X(ULTOU, 0xB6, 3, "Rr")

typedef uint32_t vm_opcode_t;
enum {
#define VM_OPCODE(name, value, words, operands) VM_OPCODE_##name = value,
    VM_FOR_EACH_OPCODE(VM_OPCODE)
#undef VM_OPCODE
        VM_OPCODE_COUNT
};

#define VM_FUNC_HEADER_SIZE ((uint32_t) sizeof(vm_func_header_t))

typedef struct
{
    uint32_t offset;
    uint32_t width;
} vm_const_field_t;

typedef struct
{
    uint32_t magic;          /* Magic number (0xfdfd0000) */
    uint32_t entry_point;    /* Entry point of the program (offset in bytes) */
    uint32_t name;           /* Name of the program (from constants table) */
    uint32_t author;         /* Author of the program (from constants table) */
    uint32_t version_major;  /* Major version of the program */
    uint32_t version_minor;  /* Minor version of the program */
    uint32_t global_regs;    /* Number of global registers */
    uint32_t constants_size; /* Size of the constants table (in bytes) */
    uint32_t stack_size;
} vm_header_t;

typedef struct
{
    uint32_t name;        /* Name of the function (from constants table) */
    uint32_t args;        /* Number of arguments */
    uint32_t regs;        /* Number of local registers */
    uint32_t code_size;   /* Size of the bytecode for the function (in bytes) */
    uint32_t return_size; /* Number of words returned in the first local registers */
} vm_func_header_t;

#ifdef __has_builtin
#if __has_builtin(__builtin_expect)
#define VM_LIKELY(x) __builtin_expect(!!(x), 1)
#define VM_UNLIKELY(x) __builtin_expect(!!(x), 0)
#endif
#elif defined(__GNUC__) || defined(__clang__)
#define VM_LIKELY(x) __builtin_expect(!!(x), 1)
#define VM_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define VM_LIKELY(x) (x)
#define VM_UNLIKELY(x) (x)
#endif

#define VM_INLINE static __inline__ __attribute__((always_inline))

#define VM_HEAP_BINS 64u

/*
 * https://gcc.gnu.org/projects/tree-ssa/vectorization.html
 */
#if defined(__GNUC__)
#define VM_NO_SLP __attribute__((optimize("no-tree-slp-vectorize")))
#else
#define VM_NO_SLP
#endif

typedef struct _vm_task vm_task_t;

#define VM_NO_FRAME UINT32_MAX
#define VM_DEFAULT_STACK_SIZE 0x1000u

#define VM_CONST_BASE 0x00001000u
#define VM_STACK_BASE 0x10000000u
#define VM_HEAP_BASE 0x40000000u

typedef struct
{
    uint32_t frame_pointer;
    uint32_t function;
    uint32_t return_ip;
    uint32_t stack_top;
} vm_frame_t;

struct _vm_task
{
    core_t *core;
    core_task_id_t id;
    mem_arena_t arena;
    uint32_t *program;
    uint32_t *stack;
    uint32_t *locals;
    uint32_t *globals;
    uint8_t *heap;
    uint32_t heap_capacity;
    uint8_t *marks;
    vm_frame_t *frames;
    vm_frame_t *frame_top;
    uint32_t program_size;
    uint32_t stack_size;
    uint32_t stack_top;
    uint32_t frame_pointer;
    uint32_t heap_size;
    uint32_t heap_free[VM_HEAP_BINS];
    uint64_t heap_bins;
    uint32_t current_function;
    uint32_t globals_size;
    uint32_t current_instruction;
    vm_func_header_t *function;
    core_rsrc_worker_t *rsrc_worker;
};

bool vm_init_task_from_memory(
    core_t *core, const uint32_t *program, uint32_t size, vm_task_t *out_task);
void vm_destroy_task(vm_task_t *task);

void vm_run(vm_task_t *task);

#endif
