#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <oasm.h>
#include <sys/wait.h>

#include "libtest.h"
#include "utils.h"

static int _run_occ(char *args[], bool capture_diagnostics, char **output)
{
    char *occ = getenv("OCC_TEST_BIN");
    assert(occ);
    args[0] = occ;

    int fds[2];
    assert(pipe(fds) == 0);
    pid_t child = fork();
    assert(child >= 0);
    if (child == 0) {
        close(fds[0]);
        if (dup2(fds[1], STDOUT_FILENO) == -1
            || (capture_diagnostics && dup2(fds[1], STDERR_FILENO) == -1))
            _exit(127);
        close(fds[1]);
        execv(occ, args);
        perror(occ);
        _exit(127);
    }
    close(fds[1]);

    FILE *stream = fdopen(fds[0], "r");
    assert(stream);
    *output = NULL;
    size_t capacity = 0;
    ssize_t length = getdelim(output, &capacity, '\0', stream);
    bool read_failed = ferror(stream);
    assert(fclose(stream) == 0);

    int status;
    pid_t waited;
    do {
        waited = waitpid(child, &status, 0);
    } while (waited == -1 && errno == EINTR);
    assert(waited == child && WIFEXITED(status));
    assert(!read_failed);
    if (length == -1) {
        free(*output);
        *output = strdup("");
        assert(*output);
    }
    return WEXITSTATUS(status);
}

static void _check_oasm(const char *source, oasm_status_t status)
{
    if (status.status != OASM_OK)
        fprintf(stderr, "%s:%zu:%zu: %s\n", source, status.line, status.column, status.message);
    assert(status.status == OASM_OK);
}

static void _check_return(char *source, uint32_t expected)
{
    char *assembly;
    char *args[] = {NULL, "-S", "-o", "-", "-Iinclude", "-Itest/codegen/language", source, NULL};
    assert(_run_occ(args, false, &assembly) == 0);

    oasm_context_t context = oasm_context_init_from_string(assembly);
    _check_oasm(source, oasm_parse(&context));
    vm_emitter_t app;
    _check_oasm(source, assembler_build(&context, &app));

    size_t capacity = 4096;
    unsigned char *program = malloc(capacity);
    assert(program);
    while (!app.is_done) {
        size_t offset = app.offset;
        if (offset == capacity) {
            assert(capacity <= UINT32_MAX / 2);
            capacity *= 2;
            unsigned char *larger = realloc(program, capacity);
            assert(larger);
            program = larger;
        }
        size_t written;
        assert(emit_vm_bytecode(&app, program + offset, capacity - offset, &written));
        assert(written > 0);
    }

    size_t size = app.offset;
    free_vm_emitter(&app);
    oasm_context_deinit(&context);
    free(assembly);

    vm_task_t task;
    _run((const uint32_t *) program, (uint32_t) size, &task);
    free(program);
    assert(task.current_instruction < task.program_size);
    uint32_t opcode = task.program[task.current_instruction / sizeof(uint32_t)];
    uint32_t result = task.locals[0];
    _destroy(&task);

    if (opcode == VM_OPCODE_RET && expected == 0 && result != 0)
        fprintf(stderr, "%s:%u: CHECK failed\n", source, result);
    else if (opcode != VM_OPCODE_RET || result != expected)
        fprintf(
            stderr,
            "%s: expected return value %u, got %u at opcode 0x%x\n",
            source,
            expected,
            result,
            opcode);
    assert(opcode == VM_OPCODE_RET && result == expected);
}

TEST("Integer arithmetic and control flow")
{
    _check_return("test/codegen/control.c", 42);
}

TEST("Direct calls, recursion, and 64-bit integers")
{
    _check_return("test/codegen/calls.c", 42);
}

TEST("Stack pointers and local arrays")
{
    _check_return("test/codegen/pointers.c", 42);
}

TEST("Hash map")
{
    char *output;
    char *args[] = {NULL, "-hashmap-test", NULL};
    int status = _run_occ(args, true, &output);
    if (status)
        fputs(output, stderr);
    free(output);
    assert(status == 0);
}

TEST("Diagnostic for unsupported floating-point expressions")
{
    char *output;
    char *args[] = {NULL, "-S", "-o", "-", "test/codegen/unsupported.c", NULL};
    int status = _run_occ(args, true, &output);
    bool diagnosed = strstr(output, "unsupported expression type") != NULL;
    bool generated = strstr(output, ".entry ") || strstr(output, ".func ");
    if (status != 1 || !diagnosed || generated)
        fputs(output, stderr);
    free(output);
    assert(status == 1 && diagnosed && !generated);
}

#define LANGUAGE_TEST(description, entry) \
    TEST(description) \
    { \
        _check_return("test/codegen/language/" #entry ".c", 0); \
    }

LANGUAGE_TEST("Alignment", alignment)
LANGUAGE_TEST("Integer operators", arithmetic)
LANGUAGE_TEST("Packed and aligned type attributes", attributes)
LANGUAGE_TEST("Bitfield layout", bitfield_layout)
LANGUAGE_TEST("Type compatibility builtins", builtins)
LANGUAGE_TEST("Integer and pointer casts", casts)
LANGUAGE_TEST("Compound literals", compound_literals)
LANGUAGE_TEST("Type qualifiers", qualifiers)
LANGUAGE_TEST("Constant expressions", constant_expressions)
LANGUAGE_TEST("Statements, loops, and jumps", control_flow)
LANGUAGE_TEST("Declarations and boolean types", declarations)
LANGUAGE_TEST("Enumerations", enums)
LANGUAGE_TEST("Function parameters and return values", functions)
LANGUAGE_TEST("Generic selection", generic_selection)
LANGUAGE_TEST("Local initializers", initializers)
LANGUAGE_TEST("Integer and character literals", literals)
LANGUAGE_TEST("Structure member offsets", member_offsets)
LANGUAGE_TEST("Pointer arithmetic", pointer_arithmetic)
LANGUAGE_TEST("Sizeof and the ORBIT data model", sizes)
LANGUAGE_TEST("Freestanding standard headers", standard_headers)
LANGUAGE_TEST("Strings and escape sequences", strings)
LANGUAGE_TEST("Structure layout", struct_layout)
LANGUAGE_TEST("Typedefs", typedefs)
LANGUAGE_TEST("Typeof", type_inference)
LANGUAGE_TEST("Unicode literals and identifiers", unicode)
LANGUAGE_TEST("Union layout", union_layout)
LANGUAGE_TEST("Usual arithmetic conversions", arithmetic_conversions)
LANGUAGE_TEST("Variables and lexical scope", variables)
LANGUAGE_TEST("Macro expansion", macros)
LANGUAGE_TEST("Line directives", line_directives)
LANGUAGE_TEST("Pragma once", pragma_once)

#define DRIVER_DIR "test/codegen/driver/"
#define PREPROCESS_INPUT DRIVER_DIR "preprocess.c"
#define PRIMARY_HEADER DRIVER_DIR "primary/value.h"
#define SECONDARY_HEADER DRIVER_DIR "secondary/value.h"

static void _expect_occ_output(char *args[], int expected_status, const char *expected)
{
    char *output;
    int status = _run_occ(args, true, &output);
    bool found = strstr(output, expected) != NULL;
    if (status != expected_status || !found)
        fprintf(
            stderr,
            "OCC exited with %d, expected %d and '%s'\n%s",
            status,
            expected_status,
            expected,
            output);
    free(output);
    assert(status == expected_status && found);
}

TEST("Driver help")
{
    _expect_occ_output((char *[]){NULL, "--help", NULL}, 0, "occ [-S | -E | -M]");
}

TEST("Preprocessor include paths and include_next")
{
    char *args[]
        = {NULL,
           "-E",
           "-o",
           "-",
           "-I",
           DRIVER_DIR "primary",
           "-idirafter",
           DRIVER_DIR "secondary",
           PREPROCESS_INPUT,
           NULL};
    _expect_occ_output(args, 0, "secondary_marker\nprimary_marker\nCOMMAND_LINE\n");
}

TEST("Command-line macro definitions and undefinitions")
{
    char *args[]
        = {NULL,
           "-E",
           "-I" DRIVER_DIR "primary",
           "-I" DRIVER_DIR "secondary",
           "-DCOMMAND_LINE",
           PREPROCESS_INPUT,
           NULL};
    _expect_occ_output(args, 0, "primary_marker\n1\n");
    args[4] = "-DCOMMAND_LINE=defined_marker";
    _expect_occ_output(args, 0, "primary_marker\ndefined_marker\n");

    char *undef_args[]
        = {NULL,
           "-E",
           "-I" DRIVER_DIR "primary",
           "-I" DRIVER_DIR "secondary",
           "-DCOMMAND_LINE",
           "-UCOMMAND_LINE",
           PREPROCESS_INPUT,
           NULL};
    _expect_occ_output(undef_args, 0, "primary_marker\nCOMMAND_LINE\n");
}

TEST("Force inclusion before preprocessing")
{
    char *args[]
        = {NULL,
           "-E",
           "-I" DRIVER_DIR "primary",
           "-I" DRIVER_DIR "secondary",
           "-include",
           DRIVER_DIR "force.h",
           PREPROCESS_INPUT,
           NULL};
    _expect_occ_output(args, 0, "primary_marker\nforced_marker\n");
}

TEST("Preprocess UTF-8 byte order mark")
{
    _expect_occ_output((char *[]){NULL, "-E", "-o-", DRIVER_DIR "bom.c", NULL}, 0, "bom_marker\n");
}

TEST("Make dependencies and phony header targets")
{
    char *args[]
        = {NULL,
           "-M",
           "-I" DRIVER_DIR "primary",
           "-I" DRIVER_DIR "secondary",
           "-MF",
           "-",
           "-MP",
           PREPROCESS_INPUT,
           NULL};
    _expect_occ_output(
        args,
        0,
        "preprocess.exe: \\\n  " PREPROCESS_INPUT " \\\n  " PRIMARY_HEADER
        " \\\n  " SECONDARY_HEADER "\n\n" PRIMARY_HEADER ":\n\n" SECONDARY_HEADER ":");
}

TEST("Make dependency target overrides")
{
    char *targets[]
        = {NULL,
           "-M",
           "-I" DRIVER_DIR "primary",
           "-I" DRIVER_DIR "secondary",
           "-MT",
           "alpha",
           "-MT",
           "beta",
           PREPROCESS_INPUT,
           NULL};
    _expect_occ_output(targets, 0, "alpha beta:");

    char *quoted[]
        = {NULL,
           "-M",
           "-I" DRIVER_DIR "primary",
           "-I" DRIVER_DIR "secondary",
           "-MQ",
           "alpha beta",
           PREPROCESS_INPUT,
           NULL};
    _expect_occ_output(quoted, 0, "alpha\\ beta:");
}

TEST("Assembly output and transitive inline function emission")
{
    char *args[]
        = {NULL,
           "-S",
           "-o-",
           "-x",
           "assembler",
           "-x",
           "none",
           "-O",
           "-Wall",
           "-std=c11",
           "-ffreestanding",
           DRIVER_DIR "inline.c",
           NULL};
    char *output;
    assert(_run_occ(args, true, &output) == 0);
    assert(strstr(output, ".entry occ_main\n"));
    assert(strstr(output, ".func occ_live,"));
    assert(strstr(output, ".func occ_helper,"));
    assert(!strstr(output, ".func occ_dead,"));
    assert(!strstr(output, ".func occ_unused,"));
    free(output);
    _check_return(DRIVER_DIR "inline.c", 42);
}
