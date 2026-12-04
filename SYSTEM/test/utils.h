#include <CORE/core.h>
#include <CORE/hal.h>
#include <CORE/rsmgr.h>
#include <VM/vm.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <ucontext.h>

#include "../src/CORE/internal.h"

#define BYTE_OFFSET(words) ((uint32_t) (words) * (uint32_t) sizeof(uint32_t))
#define PROGRAM_HEADER(entry) VM_MAGIC, BYTE_OFFSET(entry), 0, 0, 1, 0, 0, 0, 0
#define PROGRAM_HEADER_GREGS(entry, gregs) VM_MAGIC, BYTE_OFFSET(entry), 0, 0, 1, 0, gregs, 0, 0
#define PROGRAM_HEADER_CONSTANTS(entry, constants) \
    VM_MAGIC, BYTE_OFFSET(entry), 0, 0, 1, 0, 0, constants, 0
#define PROGRAM_HEADER_STACK(entry, stack_size) \
    VM_MAGIC, BYTE_OFFSET(entry), 0, 0, 1, 0, 0, 0, stack_size
#define FUNCTION_HEADER(args, regs, code, returns) 0, args, regs, BYTE_OFFSET(code), returns
#define INSTRUCTION0(opcode) opcode
#define INSTRUCTION1(opcode, op1) opcode, op1
#define INSTRUCTION2(opcode, op1, op2) opcode, op1, op2
#define INSTRUCTION3(opcode, op1, op2, op3) opcode, op1, op2, op3
#define INSTRUCTION4(opcode, op1, op2, op3, op4) opcode, op1, op2, op3, op4
#define INSTRUCTION5(opcode, op1, op2, op3, op4, op5) opcode, op1, op2, op3, op4, op5
#define INSTRUCTION6(opcode, op1, op2, op3, op4, op5, op6) opcode, op1, op2, op3, op4, op5, op6

#define TEST_REGION_SIZE (64u * 1024u * 1024u)

void hal_lock_acquire(hal_lock_t *lock)
{
    while (__sync_lock_test_and_set(lock, 1))
        ;
}

void hal_lock_release(hal_lock_t *lock)
{
    __sync_lock_release(lock);
}

static mem_buddy_t _buddy;

mem_allocator_t _root(void)
{
    if (_buddy.regions == NULL) {
        void *region = aligned_alloc(MEM_PAGE_SIZE, TEST_REGION_SIZE);
        assert(region != NULL);
        assert(mem_buddy_add_region(&_buddy, region, TEST_REGION_SIZE));
    }
    return mem_buddy_allocator(&_buddy);
}

mem_arena_t *_scratch(void)
{
    static mem_arena_t arena;
    if (arena.parent.proc == NULL)
        mem_arena_init(&arena, _root());
    return &arena;
}

struct _hal_signal
{
    bool pending;
};

static void (*_wait_hook)(void);
static unsigned _blocked_waits;
static uint64_t _monotonic_ms;

uint64_t hal_monotonic_ms(void)
{
    return _monotonic_ms;
}

hal_signal_t *hal_signal_create(void)
{
    hal_signal_t *signal = mem_alloc(_root(), sizeof(*signal));
    if (signal != NULL)
        signal->pending = false;
    return signal;
}

void hal_signal_destroy(hal_signal_t *signal)
{
    mem_free(_root(), signal, sizeof(*signal));
}

void hal_signal_raise(hal_signal_t *signal)
{
    signal->pending = true;
}

void hal_signal_wait(hal_signal_t *signal, uint64_t deadline_ms)
{
    if (!signal->pending) {
        ++_blocked_waits;
        if (_wait_hook != NULL)
            _wait_hook();
        if (!signal->pending && deadline_ms != UINT64_MAX && _monotonic_ms < deadline_ms)
            _monotonic_ms = deadline_ms;
    }
    signal->pending = false;
}

#define TEST_CONTEXT_STACK_SIZE (64u * 1024u)
#define TEST_MAX_PENDING_WORKERS 8u

struct _hal_context
{
    ucontext_t state;
    void (*entry)(void *);
    void *argument;
    unsigned char stack[];
};

static hal_context_t *_entering_context;

static void _context_bootstrap(void)
{
    hal_context_t *context = _entering_context;
    context->entry(context->argument);
    abort();
}

static void _prepare_context(hal_context_t *context)
{
    assert(getcontext(&context->state) == 0);
    context->state.uc_stack.ss_sp = context->stack;
    context->state.uc_stack.ss_size = TEST_CONTEXT_STACK_SIZE;
    context->state.uc_link = NULL;
    makecontext(&context->state, _context_bootstrap, 0);
}

hal_context_t *hal_context_create(void (*entry)(void *), void *argument)
{
    hal_context_t *context = mem_alloc(_root(), sizeof(*context) + TEST_CONTEXT_STACK_SIZE);
    assert(context != NULL);
    context->entry = entry;
    context->argument = argument;
    if (entry != NULL)
        _prepare_context(context);
    return context;
}

void hal_context_destroy(hal_context_t *context)
{
    mem_free(_root(), context, sizeof(*context) + TEST_CONTEXT_STACK_SIZE);
}

void hal_context_switch(hal_context_t *from, hal_context_t *to)
{
    _entering_context = to;
    assert(swapcontext(&from->state, &to->state) == 0);
}

static void (*_worker_start)(void *context);
static bool _defer_workers;
static struct
{
    void (*run)(void *);
    void *context;
} _pending_workers[TEST_MAX_PENDING_WORKERS];
static uint32_t _pending_worker_count;

void _run_pending_workers(void)
{
    while (_pending_worker_count != 0) {
        _pending_worker_count--;
        _pending_workers[_pending_worker_count].run(_pending_workers[_pending_worker_count].context);
    }
}

core_status_t hal_worker_start(void (*run)(void *), void *context)
{
    if (_defer_workers) {
        assert(_pending_worker_count < TEST_MAX_PENDING_WORKERS);
        _pending_workers[_pending_worker_count].run = run;
        _pending_workers[_pending_worker_count++].context = context;
        return CORE_OK;
    }
    if (_worker_start != NULL)
        _worker_start(context);
    run(context);
    return CORE_OK;
}

bool _blocks(vm_task_t *task)
{
    unsigned previous = _blocked_waits;
    core_rsrc_task_wait(task, UINT64_MAX);
    return previous != _blocked_waits;
}

void _init_task(const uint32_t *program, uint32_t size, vm_task_t *task)
{
    core_t *core;

    core = calloc(1, sizeof(*core));
    assert(core != NULL);
    assert(core_init(core, _root()));
    assert(vm_init_task_from_memory(core, program, size, task));
}

bool _loads(const uint32_t *program, uint32_t size)
{
    core_t core;
    vm_task_t task;
    bool loaded;

    assert(core_init(&core, _root()));
    loaded = vm_init_task_from_memory(&core, program, size, &task);
    if (loaded)
        vm_destroy_task(&task);
    core_deinit(&core);
    return loaded;
}

void _run(const uint32_t *program, uint32_t size, vm_task_t *task)
{
    _init_task(program, size, task);
    vm_run(task);
}

void _destroy(vm_task_t *task)
{
    core_t *core = task->core;
    vm_destroy_task(task);
    core_deinit(core);
    free(core);
}
