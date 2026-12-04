#define _POSIX_C_SOURCE 200809L

#include <CORE/tasks.h>
#include <errno.h>
#include <sys/wait.h>

#include "libtest.h"
#include "utils.h"

static int _run_occ(char *args[], bool capture_diagnostics, char **output, size_t *output_size)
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
    size_t size;
    FILE *capture = open_memstream(output, &size);
    assert(capture);
    unsigned char buffer[4096];
    size_t count;
    while ((count = fread(buffer, 1, sizeof(buffer), stream)) != 0)
        assert(fwrite(buffer, 1, count, capture) == count);
    bool read_failed = ferror(stream);
    assert(fclose(stream) == 0);
    assert(fclose(capture) == 0);
    if (output_size)
        *output_size = size;

    int status;
    pid_t waited;
    do {
        waited = waitpid(child, &status, 0);
    } while (waited == -1 && errno == EINTR);
    assert(waited == child && WIFEXITED(status));
    assert(!read_failed);
    return WEXITSTATUS(status);
}

static void _check_package_with_args(
    const char *source,
    const char *program,
    size_t size,
    uint32_t expected,
    const core_task_arg_t *args,
    uint32_t count)
{
    assert(size <= UINT32_MAX);
    vm_task_t task;
    _init_task((const uint32_t *) program, (uint32_t) size, &task);
    if (args)
        assert(core_task_set_args(&task, args, count) == CORE_OK);
    vm_run(&task);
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

static void _check_package(const char *source, const char *program, size_t size, uint32_t expected)
{
    _check_package_with_args(source, program, size, expected, NULL, 0);
}

static void _check_return(char *source, uint32_t expected)
{
    char *program;
    size_t size;
    char *args[]
        = {NULL,
           "--stack-size",
           "0x10000",
           "-o",
           "-",
           "-Iinclude",
           "-Itest/codegen/language",
           source,
           NULL};
    assert(_run_occ(args, false, &program, &size) == 0);
    _check_package(source, program, size, expected);
    free(program);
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
    int status = _run_occ(args, true, &output, NULL);
    if (status)
        fputs(output, stderr);
    free(output);
    assert(status == 0);
}

TEST("Diagnostic for unsupported floating-point expressions")
{
    char *output;
    size_t size;
    char *args[] = {NULL, "-o", "-", "test/codegen/unsupported.c", NULL};
    assert(_run_occ(args, false, &output, &size) == 1);
    free(output);
    assert(size == 0);

    int status = _run_occ(args, true, &output, NULL);
    bool diagnosed = strstr(output, "unsupported expression type") != NULL;
    if (status != 1 || !diagnosed)
        fputs(output, stderr);
    free(output);
    assert(status == 1 && diagnosed);
}

#define LANGUAGE_TEST(description, entry) \
    TEST(description) \
    { \
        _check_return("test/codegen/language/" #entry ".c", 0); \
    }

LANGUAGE_TEST("Alignment", alignment)
LANGUAGE_TEST("Inline assembly, local labels, and register isolation", inline_asm)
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
    int status = _run_occ(args, true, &output, NULL);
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
    _expect_occ_output((char *[]){NULL, "--help", NULL}, 0, "occ [-c | -E | -M]");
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

TEST("Bytecode output and transitive inline function emission")
{
    char *args[]
        = {NULL,
           "-o-",
           "-x",
           "none",
           "-O",
           "-Wall",
           "-std=c11",
           "-ffreestanding",
           DRIVER_DIR "inline.c",
           NULL};
    char *program;
    size_t size;
    assert(_run_occ(args, false, &program, &size) == 0);
    _check_package(DRIVER_DIR "inline.c", program, size, 42);

    vm_header_t header;
    memcpy(&header, program, sizeof(header));
    unsigned int function_count = 0;
    for (size_t offset = sizeof(header) + header.constants_size; offset < size;) {
        vm_func_header_t function;
        memcpy(&function, program + offset, sizeof(function));
        offset += sizeof(function) + function.code_size;
        function_count++;
    }
    free(program);
    assert(function_count == 3);
}

TEST("Assembly generation is unavailable")
{
    _expect_occ_output((char *[]){NULL, "-S", DRIVER_DIR "inline.c", NULL}, 1, "unknown argument: -S");
}

TEST("Diagnose an undefined function before writing bytecode")
{
    _expect_occ_output(
        (char *[]){NULL, "-o", "-", DRIVER_DIR "unresolved.c", NULL},
        1,
        "undefined function: missing");
}

#define LINK_DIR "test/codegen/link/"
#define LINK_MAIN LINK_DIR "main.c"
#define LINK_HELPER LINK_DIR "helper.c"

static uint32_t _package_word(const char *bytes)
{
    const uint8_t *word = (const uint8_t *) bytes;
    return (uint32_t) word[0] | (uint32_t) word[1] << 8u | (uint32_t) word[2] << 16u
           | (uint32_t) word[3] << 24u;
}

static bool _has_constant(const char *program, const char *value, size_t length)
{
    const char *constant = program + sizeof(vm_header_t);
    uint32_t encoded_size = _package_word(program + offsetof(vm_header_t, constants_size));
    size_t remaining = encoded_size & ~VM_CONSTANT_FLAGS;
    if (encoded_size & VM_CONSTANT_VARIANTS_FLAG) {
        uint32_t trailer_size = _package_word(constant + remaining - sizeof(uint32_t));
        remaining -= sizeof(trailer_size) + trailer_size;
    }
    while (remaining >= sizeof(uint32_t)) {
        uint32_t size = _package_word(constant);
        remaining -= sizeof(size);
        constant += sizeof(size);
        assert(size <= remaining);
        if (length == size && !memcmp(constant, value, size))
            return true;
        remaining -= size;
        constant += size;
    }
    return false;
}

static void _check_linked_code(char *args[])
{
    char *program;
    size_t size;
    assert(_run_occ(args, false, &program, &size) == 0);
    _check_package("linked package", program, size, 42);
    assert(_has_constant(program, "bounce", sizeof("bounce") - 1));
    assert(_has_constant(program, "back", sizeof("back") - 1));
    assert(!_has_constant(program, "unused_export", sizeof("unused_export") - 1));
    assert(!_has_constant(program, "_unused_helper", sizeof("_unused_helper") - 1));
    assert(!_has_constant(program, "missing", sizeof("missing") - 1));
    free(program);
}

TEST("Link multiple C inputs and strip unreachable functions")
{
    _check_linked_code((char *[]){NULL, "-o", "-", LINK_MAIN, LINK_HELPER, NULL});
}

TEST("Compile independently and link ORBIT objects")
{
    char directory[] = "/tmp/occ-link-test.XXXXXX";
    assert(mkdtemp(directory));
    char main_object[sizeof(directory) + sizeof("/main.o")];
    char helper_object[sizeof(directory) + sizeof("/helper.o")];
    snprintf(main_object, sizeof(main_object), "%s/main.o", directory);
    snprintf(helper_object, sizeof(helper_object), "%s/helper.o", directory);

    char *output;
    assert(
        _run_occ((char *[]){NULL, "-c", LINK_MAIN, "-o", main_object, NULL}, false, &output, NULL)
        == 0);
    free(output);
    assert(
        _run_occ((char *[]){NULL, "-c", LINK_HELPER, "-o", helper_object, NULL}, false, &output, NULL)
        == 0);
    free(output);

    _check_linked_code((char *[]){NULL, "-o", "-", helper_object, main_object, NULL});
    _check_linked_code((char *[]){NULL, "-o", "-", main_object, LINK_HELPER, NULL});

    FILE *truncated = fopen(helper_object, "wb");
    assert(truncated);
    assert(fputs("OCCO", truncated) >= 0);
    assert(fclose(truncated) == 0);
    _expect_occ_output(
        (char *[]){NULL, "-o", "-", helper_object, main_object, NULL}, 1, "invalid ORBIT object");
    assert(unlink(main_object) == 0);
    assert(unlink(helper_object) == 0);
    assert(rmdir(directory) == 0);
}

TEST("Reject duplicate external definitions")
{
    _expect_occ_output(
        (char *[]){NULL, "-o", "-", LINK_MAIN, LINK_HELPER, LINK_DIR "mismatch.c", NULL},
        1,
        "duplicate definition of bounce");
}

TEST("Reject incompatible cross-file calls")
{
    _expect_occ_output(
        (char *[]){NULL, "-o", "-", LINK_MAIN, LINK_DIR "mismatch.c", NULL},
        1,
        "incompatible call to bounce");
}

TEST("Link writable data and initializer relocations across translation units")
{
    char directory[] = "/tmp/occ-data-test.XXXXXX";
    assert(mkdtemp(directory));
    char object[sizeof(directory) + sizeof("/data.o")];
    snprintf(object, sizeof(object), "%s/data.o", directory);

    char *program;
    size_t size;
    char *compile[] = {NULL, "-c", LINK_DIR "data.c", "-o", object, NULL};
    assert(_run_occ(compile, false, &program, &size) == 0);
    free(program);

    char *args[] = {NULL, "-o", "-", LINK_DIR "data_main.c", object, NULL};
    assert(_run_occ(args, false, &program, &size) == 0);
    assert(
        (_package_word(program + offsetof(vm_header_t, constants_size)) & VM_CONSTANT_FLAGS)
        == VM_CONSTANT_VARIANTS_FLAG);
    _check_package("linked data", program, size, 0);
    assert(unlink(object) == 0);
    assert(rmdir(directory) == 0);
    assert(_has_constant(program, "kept ORBIT literal", sizeof("kept ORBIT literal")));
    assert(!_has_constant(
        program, "unreachable initialized data", sizeof("unreachable initialized data")));
    assert(
        !_has_constant(program, "unreachable string literal", sizeof("unreachable string literal")));
    free(program);
}

TEST("Link read-only literals without writable globals")
{
    char *args[] = {NULL, "-o", "-", LINK_DIR "literals.c", NULL};
    char *program;
    size_t size;
    assert(_run_occ(args, false, &program, &size) == 0);
    _check_package("linked literals", program, size, 0);
    vm_header_t header;
    memcpy(&header, program, sizeof(header));
    assert(header.global_regs == 0);
    free(program);
}

TEST("Read main arguments from task resources")
{
    const char *source = DRIVER_DIR "main_args.c";
    char *args[] = {NULL, "-o", "-", DRIVER_DIR "main_args.c", NULL};
    char *program;
    size_t size;
    assert(_run_occ(args, false, &program, &size) == 0);
    _check_package(source, program, size, 0);

    core_task_arg_t supplied[101];
    char long_arg[1025];
    memset(long_arg, 'x', sizeof(long_arg));
    long_arg[0] = 'L';
    long_arg[sizeof(long_arg) - 1] = 'Z';
    for (size_t i = 0; i < sizeof(supplied) / sizeof(*supplied); i++)
        supplied[i] = (core_task_arg_t){.bytes = "x", .size = 1};
    supplied[0] = (core_task_arg_t){.bytes = "program", .size = sizeof("program") - 1};
    supplied[1] = (core_task_arg_t){.bytes = "a space", .size = sizeof("a space") - 1};
    supplied[2] = (core_task_arg_t){.bytes = "", .size = 0};
    supplied[9] = (core_task_arg_t){.bytes = "9", .size = 1};
    supplied[10] = (core_task_arg_t){.bytes = "A", .size = 1};
    supplied[99] = (core_task_arg_t){.bytes = "B", .size = 1};
    supplied[100] = (core_task_arg_t){.bytes = long_arg, .size = sizeof(long_arg)};
    _check_package_with_args(source, program, size, 0, supplied, 101);
    _check_package_with_args(source, program, size, 0, supplied, 0);
    free(program);

    char *plain[] = {NULL, "-o", "-", "-DPLAIN_MAIN", DRIVER_DIR "main_args.c", NULL};
    assert(_run_occ(plain, false, &program, &size) == 0);
    _check_package_with_args(source, program, size, 0, supplied, 101);
    free(program);
}

TEST("Reject incompatible main parameter types")
{
    _expect_occ_output(
        (char *[]){NULL, "-o", "-", DRIVER_DIR "bad_main_args.c", NULL},
        1,
        "ORBIT main must take no arguments or (int argc, char **argv)");
}

TEST("Diagnose unsupported inline assembly operands and targets")
{
    char *args[] = {NULL, "-o", "-", "-DBAD_JUMP", DRIVER_DIR "bad_asm.c", NULL};
    _expect_occ_output(args, 1, "inline assembly jumps require a local label");
    args[3] = "-DBAD_LABEL";
    _expect_occ_output(args, 1, "undefined local label");
    args[3] = "-DBAD_REGISTER";
    _expect_occ_output(args, 1, "register index is out of range");
    args[3] = "-DBAD_CONSTRAINT";
    _expect_occ_output(args, 1, "extended inline assembly operands are unsupported");
    args[3] = "-DBAD_OPCODE";
    _expect_occ_output(args, 1, "unknown instruction");
}
