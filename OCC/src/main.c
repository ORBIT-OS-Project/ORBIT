/*
 * Copyright (c) 2026, Rui Ueyama <rui314@gmail.com>
 * SPDX-License-Identifier: MIT
 */

#include "object.h"

typedef enum {
    FILE_NONE,
    FILE_C,
} file_type_t;

string_array_t include_paths;

static file_type_t _opt_x;
static string_array_t _opt_include;
static bool _opt_e;
static bool _opt_m;
static bool _opt_md;
static bool _opt_mmd;
static bool _opt_mp;
static bool _opt_c;
static bool _opt_cc1;
static bool _opt_hash_hash_hash;
static char *_opt_mf;
static char *_opt_mt;
static char *_opt_o;
static package_metadata_t _package = {.name = "app", .author = ""};

static string_array_t _std_include_paths;

char *base_file;
static char *_output_file;
static int _object_fd = -1;
static char *_dependency_target;

static string_array_t _input_paths;

static void _usage(int status)
{
    fprintf(stderr, "occ [-c | -E | -M] [-o path] input...\n");
    fprintf(
        stderr,
        "    [--package-name name] [--package-author author] [--package-version major.minor]\n"
        "    [--stack-size bytes]\n");
    exit(status);
}

static bool _take_arg(char *arg)
{
    char *x[] = {
        "-o",
        "--package-name",
        "--package-author",
        "--package-version",
        "--stack-size",
        "-I",
        "-idirafter",
        "-include",
        "-x",
        "-MF",
        "-MT",
        "-MQ",
        "-cc1-input",
        "-cc1-output",
        "-cc1-object-fd",
        "-cc1-dep-target",
    };

    for (int i = 0; i < sizeof(x) / sizeof(*x); i++)
        if (!strcmp(arg, x[i]))
            return true;
    return false;
}

static void _add_default_include_paths(char *argv0)
{
    strarray_push(&include_paths, format("%s/include", dirname(strdup(argv0))));

    strarray_push(&include_paths, "/usr/local/include");
    strarray_push(&include_paths, "/usr/include/x86_64-linux-gnu");
    strarray_push(&include_paths, "/usr/include");

    for (int i = 0; i < include_paths.len; i++)
        strarray_push(&_std_include_paths, include_paths.data[i]);
}

static void _define(char *str)
{
    char *eq = strchr(str, '=');
    if (eq)
        define_macro(strndup(str, eq - str), eq + 1);
    else
        define_macro(str, "1");
}

static file_type_t _parse_opt_x(char *s)
{
    if (!strcmp(s, "c"))
        return FILE_C;
    if (!strcmp(s, "none"))
        return FILE_NONE;
    error("<command line>: unknown argument for -x: %s", s);
}

static char *_quote_makefile(char *s)
{
    char *buf = calloc(1, strlen(s) * 2 + 1);

    for (int i = 0, j = 0; s[i]; i++) {
        switch (s[i]) {
        case '$':
            buf[j++] = '$';
            buf[j++] = '$';
            break;
        case '#':
            buf[j++] = '\\';
            buf[j++] = '#';
            break;
        case ' ':
        case '\t':
            for (int k = i - 1; k >= 0 && s[k] == '\\'; k--)
                buf[j++] = '\\';
            buf[j++] = '\\';
            buf[j++] = s[i];
            break;
        default:
            buf[j++] = s[i];
            break;
        }
    }
    return buf;
}

static uint32_t _version_number(char *text, char **end)
{
    if (*text < '0' || *text > '9')
        error("expected package version as MAJOR.MINOR");
    errno = 0;
    unsigned long number = strtoul(text, end, 10);
    if (errno || number > UINT32_MAX)
        error("package version component is out of range");
    return (uint32_t) number;
}

static void _parse_version(char *version)
{
    char *end;
    _package.major = _version_number(version, &end);
    if (*end != '.')
        error("expected package version as MAJOR.MINOR");
    _package.minor = _version_number(end + 1, &end);
    if (*end)
        error("expected package version as MAJOR.MINOR");
}

static void _parse_stack_size(char *text)
{
    char *end;
    if (*text < '0' || *text > '9')
        error("expected stack size in bytes");
    errno = 0;
    unsigned long long size = strtoull(text, &end, 0);
    if (errno || *end || size > VM_HEAP_BASE - VM_STACK_BASE || size % sizeof(uint32_t))
        error("stack size must be a multiple of 4 that fits below the VM heap");
    _package.stack_size = (uint32_t) size;
}

static void _parse_args(int argc, char **argv)
{
    for (int i = 1; i < argc; i++)
        if (_take_arg(argv[i]))
            if (!argv[++i])
                _usage(1);

    string_array_t idirafter = {};

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-###")) {
            _opt_hash_hash_hash = true;
            continue;
        }

        if (!strcmp(argv[i], "-cc1")) {
            _opt_cc1 = true;
            continue;
        }

        if (!strcmp(argv[i], "--help"))
            _usage(0);

        if (!strcmp(argv[i], "--package-name")) {
            _package.name = argv[++i];
            continue;
        }

        if (!strcmp(argv[i], "--package-author")) {
            _package.author = argv[++i];
            continue;
        }

        if (!strcmp(argv[i], "--package-version")) {
            _parse_version(argv[++i]);
            continue;
        }

        if (!strcmp(argv[i], "--stack-size")) {
            _parse_stack_size(argv[++i]);
            continue;
        }

        if (!strcmp(argv[i], "-o")) {
            _opt_o = argv[++i];
            continue;
        }

        if (!strncmp(argv[i], "-o", 2)) {
            _opt_o = argv[i] + 2;
            continue;
        }

        if (!strcmp(argv[i], "-c")) {
            _opt_c = true;
            continue;
        }

        if (!strcmp(argv[i], "-E")) {
            _opt_e = true;
            continue;
        }

        if (!strcmp(argv[i], "-I")) {
            strarray_push(&include_paths, argv[++i]);
            continue;
        }

        if (!strncmp(argv[i], "-I", 2)) {
            strarray_push(&include_paths, argv[i] + 2);
            continue;
        }

        if (!strcmp(argv[i], "-D")) {
            _define(argv[++i]);
            continue;
        }

        if (!strncmp(argv[i], "-D", 2)) {
            _define(argv[i] + 2);
            continue;
        }

        if (!strcmp(argv[i], "-U")) {
            undef_macro(argv[++i]);
            continue;
        }

        if (!strncmp(argv[i], "-U", 2)) {
            undef_macro(argv[i] + 2);
            continue;
        }

        if (!strcmp(argv[i], "-include")) {
            strarray_push(&_opt_include, argv[++i]);
            continue;
        }

        if (!strcmp(argv[i], "-x")) {
            _opt_x = _parse_opt_x(argv[++i]);
            continue;
        }

        if (!strncmp(argv[i], "-x", 2)) {
            _opt_x = _parse_opt_x(argv[i] + 2);
            continue;
        }

        if (!strncmp(argv[i], "-l", 2) || !strncmp(argv[i], "-Wl,", 4)
            || !strcmp(argv[i], "-Xlinker"))
            error("linking is not supported for ORBIT packages");

        if (!strcmp(argv[i], "-M")) {
            _opt_m = true;
            continue;
        }

        if (!strcmp(argv[i], "-MF")) {
            _opt_mf = argv[++i];
            continue;
        }

        if (!strcmp(argv[i], "-MP")) {
            _opt_mp = true;
            continue;
        }

        if (!strcmp(argv[i], "-MT")) {
            if (_opt_mt == NULL)
                _opt_mt = argv[++i];
            else
                _opt_mt = format("%s %s", _opt_mt, argv[++i]);
            continue;
        }

        if (!strcmp(argv[i], "-MD")) {
            _opt_md = true;
            continue;
        }

        if (!strcmp(argv[i], "-MQ")) {
            if (_opt_mt == NULL)
                _opt_mt = _quote_makefile(argv[++i]);
            else
                _opt_mt = format("%s %s", _opt_mt, _quote_makefile(argv[++i]));
            continue;
        }

        if (!strcmp(argv[i], "-MMD")) {
            _opt_md = _opt_mmd = true;
            continue;
        }

        if (!strcmp(argv[i], "-cc1-input")) {
            base_file = argv[++i];
            continue;
        }

        if (!strcmp(argv[i], "-cc1-output")) {
            _output_file = argv[++i];
            continue;
        }

        if (!strcmp(argv[i], "-cc1-object-fd")) {
            _object_fd = atoi(argv[++i]);
            continue;
        }

        if (!strcmp(argv[i], "-cc1-dep-target")) {
            _dependency_target = argv[++i];
            continue;
        }

        if (!strcmp(argv[i], "-idirafter")) {
            strarray_push(&idirafter, argv[++i]);
            continue;
        }

        if (!strcmp(argv[i], "-static") || !strcmp(argv[i], "-shared") || !strncmp(argv[i], "-L", 2))
            error("linking is not supported for ORBIT packages");

        if (!strcmp(argv[i], "-hashmap-test")) {
            hashmap_test();
            exit(0);
        }

        if (!strncmp(argv[i], "-O", 2) || !strncmp(argv[i], "-W", 2) || !strncmp(argv[i], "-g", 2)
            || !strncmp(argv[i], "-std=", 5) || !strcmp(argv[i], "-ffreestanding")
            || !strcmp(argv[i], "-fno-builtin") || !strcmp(argv[i], "-fno-omit-frame-pointer")
            || !strcmp(argv[i], "-fno-stack-protector") || !strcmp(argv[i], "-fno-strict-aliasing")
            || !strcmp(argv[i], "-m64") || !strcmp(argv[i], "-mno-red-zone")
            || !strcmp(argv[i], "-w"))
            continue;

        if (argv[i][0] == '-' && argv[i][1] != '\0')
            error("unknown argument: %s", argv[i]);

        strarray_push(&_input_paths, argv[i]);
    }

    for (int i = 0; i < idirafter.len; i++)
        strarray_push(&include_paths, idirafter.data[i]);

    if (_input_paths.len == 0)
        error("no input files");

    if (_opt_e)
        _opt_x = FILE_C;
}

static FILE *_open_file(char *path)
{
    if (!path || strcmp(path, "-") == 0)
        return stdout;

    FILE *out = fopen(path, "wb");
    if (!out)
        error("cannot open output file: %s: %s", path, strerror(errno));
    return out;
}

static bool _endswith(char *p, char *q)
{
    int len1 = strlen(p);
    int len2 = strlen(q);
    return (len1 >= len2) && !strcmp(p + len1 - len2, q);
}

static char *_replace_extn(char *tmpl, char *extn)
{
    char *filename = basename(strdup(tmpl));
    char *dot = strrchr(filename, '.');
    if (dot)
        *dot = '\0';
    return format("%s%s", filename, extn);
}

static pid_t _start_subprocess(char **argv, const int *output_pipe)
{
    if (_opt_hash_hash_hash) {
        fprintf(stderr, "%s", argv[0]);
        for (int i = 1; argv[i]; i++)
            fprintf(stderr, " %s", argv[i]);
        fprintf(stderr, "\n");
    }

    pid_t child = fork();
    if (child == -1)
        error("fork failed: %s", strerror(errno));
    if (child == 0) {
        if (output_pipe)
            close(output_pipe[0]);
        execvp(argv[0], argv);
        fprintf(stderr, "exec failed: %s: %s\n", argv[0], strerror(errno));
        _exit(1);
    }

    return child;
}

static void _wait_subprocess(pid_t child)
{
    int status;
    pid_t waited;
    do {
        waited = waitpid(child, &status, 0);
    } while (waited == -1 && errno == EINTR);
    if (waited == -1)
        error("waitpid failed: %s", strerror(errno));
    if (!WIFEXITED(status) || WEXITSTATUS(status))
        exit(1);
}

static pid_t _start_cc1(
    int argc, char **argv, char *input, char *output, char *dependency_target, const int *output_pipe)
{
    char **args = calloc(argc + 10, sizeof(char *));
    memcpy(args, argv, argc * sizeof(char *));
    args[argc++] = "-cc1";

    if (input) {
        args[argc++] = "-cc1-input";
        args[argc++] = input;
    }

    if (output) {
        args[argc++] = "-cc1-output";
        args[argc++] = output;
    }

    if (dependency_target) {
        args[argc++] = "-cc1-dep-target";
        args[argc++] = dependency_target;
    }
    if (output_pipe) {
        args[argc++] = "-cc1-object-fd";
        args[argc++] = format("%d", output_pipe[1]);
    }
    pid_t child = _start_subprocess(args, output_pipe);
    if (output_pipe)
        free(args[argc - 1]);
    free(args);
    return child;
}

static void _print_tokens(token_t *tok)
{
    FILE *out = _open_file(_opt_o ? _opt_o : "-");

    int line = 1;
    for (; tok->kind != TOKEN_EOF; tok = tok->next) {
        if (line > 1 && tok->at_bol)
            fprintf(out, "\n");
        if (tok->has_space && !tok->at_bol)
            fprintf(out, " ");
        fprintf(out, "%.*s", tok->len, tok->loc);
        line++;
    }
    fprintf(out, "\n");
}

static bool _in_std_include_path(char *path)
{
    for (int i = 0; i < _std_include_paths.len; i++) {
        char *dir = _std_include_paths.data[i];
        int len = strlen(dir);
        if (strncmp(dir, path, len) == 0 && path[len] == '/')
            return true;
    }
    return false;
}

static void _print_dependencies(void)
{
    char *path;
    if (_opt_mf)
        path = _opt_mf;
    else if (_opt_md)
        path = _replace_extn(_dependency_target ? _dependency_target : base_file, ".d");
    else if (_opt_o)
        path = _opt_o;
    else
        path = "-";

    FILE *out = _open_file(path);
    if (_opt_mt)
        fprintf(out, "%s:", _opt_mt);
    else {
        char *target = _dependency_target ? _dependency_target : _replace_extn(base_file, ".exe");
        fprintf(out, "%s:", _quote_makefile(target));
    }

    file_t **files = get_input_files();

    for (int i = 0; files[i]; i++) {
        if (_opt_mmd && _in_std_include_path(files[i]->name))
            continue;
        fprintf(out, " \\\n  %s", files[i]->name);
    }

    fprintf(out, "\n\n");

    if (_opt_mp) {
        for (int i = 1; files[i]; i++) {
            if (_opt_mmd && _in_std_include_path(files[i]->name))
                continue;
            fprintf(out, "%s:\n\n", _quote_makefile(files[i]->name));
        }
    }
}

static token_t *_must_tokenize_file(char *path)
{
    token_t *tok = tokenize_file(path);
    if (!tok)
        error("%s: %s", path, strerror(errno));
    return tok;
}

static token_t *_append_tokens(token_t *tok1, token_t *tok2)
{
    if (!tok1 || tok1->kind == TOKEN_EOF)
        return tok2;

    token_t *t = tok1;
    while (t->next->kind != TOKEN_EOF)
        t = t->next;
    t->next = tok2;
    return tok1;
}

static void _cc1(void)
{
    token_t *tok = NULL;

    for (int i = 0; i < _opt_include.len; i++) {
        char *incl = _opt_include.data[i];

        char *path;
        if (file_exists(incl)) {
            path = incl;
        } else {
            path = search_include_paths(incl);
            if (!path)
                error("-include: %s: %s", incl, strerror(errno));
        }

        token_t *tok2 = _must_tokenize_file(path);
        tok = _append_tokens(tok, tok2);
    }

    token_t *tok2 = _must_tokenize_file(base_file);
    tok = _append_tokens(tok, tok2);
    tok = preprocess(tok);

    if (_opt_m || _opt_md) {
        _print_dependencies();
        if (_opt_m)
            return;
    }

    if (_opt_e) {
        _print_tokens(tok);
        return;
    }

    object_t object = {0};
    codegen(parse(tok), &object);
    FILE *out = _object_fd == -1 ? _open_file(_output_file) : fdopen(_object_fd, "wb");
    if (!out)
        error("cannot open ORBIT object stream: %s", strerror(errno));
    write_object(&object, out);
    if (fclose(out))
        error("cannot write ORBIT object: %s", strerror(errno));
}

static void _write_package(vm_emitter_t *app, char *path)
{
    FILE *out = _open_file(path);
    unsigned char buffer[4096];
    while (!app->is_done) {
        size_t written;
        if (!emit_vm_bytecode(app, buffer, sizeof(buffer), &written))
            error("cannot emit ORBIT bytecode");
        if (fwrite(buffer, 1, written, out) != written)
            error("cannot write ORBIT package: %s", strerror(errno));
    }
    if (fclose(out))
        error("cannot write ORBIT package: %s", strerror(errno));
}

bool file_exists(char *path)
{
    struct stat st;
    return !stat(path, &st);
}

static char *_read_object_bytes(FILE *input, const char *path, size_t *size)
{
    char *bytes;
    FILE *buffer = open_memstream(&bytes, size);
    if (!buffer)
        error("cannot buffer ORBIT object: %s", strerror(errno));
    unsigned char chunk[4096];
    size_t count;
    while ((count = fread(chunk, 1, sizeof(chunk), input)) != 0)
        if (fwrite(chunk, 1, count, buffer) != count)
            error("cannot buffer ORBIT object: %s", strerror(errno));
    if (ferror(input) || fclose(input))
        error("cannot read %s: %s", path, strerror(errno));
    if (fclose(buffer))
        error("cannot buffer ORBIT object: %s", strerror(errno));
    return bytes;
}

static object_t *_load_object(char *input, int argc, char **argv, char *dependency_target)
{
    FILE *stream;
    pid_t child = 0;
    if (_opt_x == FILE_NONE && _endswith(input, ".o")) {
        stream = fopen(input, "rb");
    } else {
        int fds[2];
        if (pipe(fds))
            error("cannot open pipe: %s", strerror(errno));
        child = _start_cc1(argc, argv, input, NULL, dependency_target, fds);
        close(fds[1]);
        stream = fdopen(fds[0], "rb");
    }
    if (!stream)
        error("cannot open %s: %s", input, strerror(errno));

    size_t size;
    char *bytes = _read_object_bytes(stream, input, &size);
    if (child)
        _wait_subprocess(child);
    object_t *object = read_object(bytes, size, input);
    free(bytes);
    return object;
}

int main(int argc, char **argv)
{
    init_macros();
    _parse_args(argc, argv);
    if (_opt_cc1) {
        _add_default_include_paths(argv[0]);
        _cc1();
        return 0;
    }

    bool preprocess_only = _opt_e || _opt_m;
    bool link = !preprocess_only && !_opt_c;
    if (!link && _input_paths.len > 1 && _opt_o)
        error("this output mode requires a single input when using -o");

    int source_count = 0;
    for (int i = 0; i < _input_paths.len; i++) {
        char *input = _input_paths.data[i];
        if (_opt_x == FILE_C || _endswith(input, ".c"))
            source_count++;
        else if (!link || !_endswith(input, ".o"))
            error("<command line>: unknown file extension: %s", input);
    }
    if (!preprocess_only && _opt_md && _opt_mf) {
        if (source_count > 1)
            error("dependency output with -MF requires a single C input");
        if (!strcmp(_opt_mf, "-") && _opt_o && !strcmp(_opt_o, "-"))
            error("cannot write both ORBIT binary output and dependencies to standard output");
    }

    if (!link) {
        for (int i = 0; i < _input_paths.len; i++) {
            char *input = _input_paths.data[i];
            char *output = preprocess_only ? NULL : _opt_o ? _opt_o : _replace_extn(input, ".o");
            _wait_subprocess(_start_cc1(argc, argv, input, output, output, NULL));
        }
        return 0;
    }

    char *output = _opt_o;
    if (!output)
        output = _input_paths.len == 1 ? _replace_extn(_input_paths.data[0], ".exe") : "a.exe";
    object_t *objects = NULL;
    object_t **next = &objects;
    for (int i = 0; i < _input_paths.len; i++) {
        char *input = _input_paths.data[i];
        char *target = _input_paths.len == 1 ? output : _replace_extn(input, ".o");
        *next = _load_object(input, argc, argv, target);
        next = &(*next)->next;
    }
    vm_emitter_t app = {0};
    link_objects(objects, &app, &_package);
    _write_package(&app, output);
    free_vm_emitter(&app);
    return 0;
}
