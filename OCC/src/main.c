/*
 * Copyright (c) 2026, Rui Ueyama <rui314@gmail.com>
 * SPDX-License-Identifier: MIT
 */

#include "occ.h"

typedef enum {
    FILE_NONE,
    FILE_C,
    FILE_ASM,
    FILE_OBJ,
    FILE_AR,
    FILE_DSO,
} file_type_t;

string_array_t include_paths;
bool opt_fcommon = true;
bool opt_fpic;

static file_type_t _opt_x;
static string_array_t _opt_include;
static bool _opt_e;
static bool _opt_m;
static bool _opt_md;
static bool _opt_mmd;
static bool _opt_mp;
static bool _opt_s;
static bool _opt_c;
static bool _opt_cc1;
static bool _opt_hash_hash_hash;
static bool _opt_static;
static bool _opt_shared;
static char *_opt_mf;
static char *_opt_mt;
static char *_opt_o;

static string_array_t _ld_extra_args;
static string_array_t _std_include_paths;

char *base_file;
static char *_output_file;

static string_array_t _input_paths;
static string_array_t _tmpfiles;

static void _usage(int status)
{
    fprintf(stderr, "occ [ -o <path> ] <file>\n");
    exit(status);
}

static bool _take_arg(char *arg)
{
    char *x[] = {
        "-o",
        "-I",
        "-idirafter",
        "-include",
        "-x",
        "-MF",
        "-MT",
        "-Xlinker",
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
    if (!strcmp(s, "assembler"))
        return FILE_ASM;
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

        if (!strcmp(argv[i], "-o")) {
            _opt_o = argv[++i];
            continue;
        }

        if (!strncmp(argv[i], "-o", 2)) {
            _opt_o = argv[i] + 2;
            continue;
        }

        if (!strcmp(argv[i], "-S")) {
            _opt_s = true;
            continue;
        }

        if (!strcmp(argv[i], "-fcommon")) {
            opt_fcommon = true;
            continue;
        }

        if (!strcmp(argv[i], "-fno-common")) {
            opt_fcommon = false;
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

        if (!strncmp(argv[i], "-l", 2) || !strncmp(argv[i], "-Wl,", 4)) {
            strarray_push(&_input_paths, argv[i]);
            continue;
        }

        if (!strcmp(argv[i], "-Xlinker")) {
            strarray_push(&_ld_extra_args, argv[++i]);
            continue;
        }

        if (!strcmp(argv[i], "-s")) {
            strarray_push(&_ld_extra_args, "-s");
            continue;
        }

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

        if (!strcmp(argv[i], "-fpic") || !strcmp(argv[i], "-fPIC")) {
            opt_fpic = true;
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

        if (!strcmp(argv[i], "-idirafter")) {
            strarray_push(&idirafter, argv[i++]);
            continue;
        }

        if (!strcmp(argv[i], "-static")) {
            _opt_static = true;
            strarray_push(&_ld_extra_args, "-static");
            continue;
        }

        if (!strcmp(argv[i], "-shared")) {
            _opt_shared = true;
            strarray_push(&_ld_extra_args, "-shared");
            continue;
        }

        if (!strcmp(argv[i], "-L")) {
            strarray_push(&_ld_extra_args, "-L");
            strarray_push(&_ld_extra_args, argv[++i]);
            continue;
        }

        if (!strncmp(argv[i], "-L", 2)) {
            strarray_push(&_ld_extra_args, "-L");
            strarray_push(&_ld_extra_args, argv[i] + 2);
            continue;
        }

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

    FILE *out = fopen(path, "w");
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

static void _cleanup(void)
{
    for (int i = 0; i < _tmpfiles.len; i++)
        unlink(_tmpfiles.data[i]);
}

static char *_create_tmpfile(void)
{
    char *path = strdup("/tmp/occ-XXXXXX");
    int fd = mkstemp(path);
    if (fd == -1)
        error("mkstemp failed: %s", strerror(errno));
    close(fd);

    strarray_push(&_tmpfiles, path);
    return path;
}

static void _run_subprocess(char **argv)
{
    if (_opt_hash_hash_hash) {
        fprintf(stderr, "%s", argv[0]);
        for (int i = 1; argv[i]; i++)
            fprintf(stderr, " %s", argv[i]);
        fprintf(stderr, "\n");
    }

    if (fork() == 0) {
        execvp(argv[0], argv);
        fprintf(stderr, "exec failed: %s: %s\n", argv[0], strerror(errno));
        _exit(1);
    }

    int status;
    while (wait(&status) > 0)
        ;
    if (status != 0)
        exit(1);
}

static void _run_cc1(int argc, char **argv, char *input, char *output)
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

    _run_subprocess(args);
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
        path = _replace_extn(_opt_o ? _opt_o : base_file, ".d");
    else if (_opt_o)
        path = _opt_o;
    else
        path = "-";

    FILE *out = _open_file(path);
    if (_opt_mt)
        fprintf(out, "%s:", _opt_mt);
    else
        fprintf(out, "%s:", _quote_makefile(_replace_extn(base_file, ".o")));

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

    obj_t *prog = parse(tok);

    char *buf;
    size_t buflen;
    FILE *output_buf = open_memstream(&buf, &buflen);

    codegen(prog, output_buf);
    fclose(output_buf);

    FILE *out = _open_file(_output_file);
    fwrite(buf, buflen, 1, out);
    fclose(out);
}

static void _assemble(char *input, char *output)
{
    char *cmd[] = {"as", "-c", input, "-o", output, NULL};
    _run_subprocess(cmd);
}

static char *_find_file(char *pattern)
{
    char *path = NULL;
    glob_t buf = {};
    glob(pattern, 0, NULL, &buf);
    if (buf.gl_pathc > 0)
        path = strdup(buf.gl_pathv[buf.gl_pathc - 1]);
    globfree(&buf);
    return path;
}

bool file_exists(char *path)
{
    struct stat st;
    return !stat(path, &st);
}

static char *_find_libpath(void)
{
    if (file_exists("/usr/lib/x86_64-linux-gnu/crti.o"))
        return "/usr/lib/x86_64-linux-gnu";
    if (file_exists("/usr/lib64/crti.o"))
        return "/usr/lib64";
    error("library path is not found");
}

static char *_find_gcc_libpath(void)
{
    char *paths[] = {
        "/usr/lib/gcc/x86_64-linux-gnu/*/crtbegin.o",
        "/usr/lib/gcc/x86_64-pc-linux-gnu/*/crtbegin.o",
        "/usr/lib/gcc/x86_64-redhat-linux/*/crtbegin.o",
    };

    for (int i = 0; i < sizeof(paths) / sizeof(*paths); i++) {
        char *path = _find_file(paths[i]);
        if (path)
            return dirname(path);
    }

    error("gcc library path is not found");
}

static void _run_linker(string_array_t *inputs, char *output)
{
    string_array_t arr = {};

    strarray_push(&arr, "ld");
    strarray_push(&arr, "-o");
    strarray_push(&arr, output);
    strarray_push(&arr, "-m");
    strarray_push(&arr, "elf_x86_64");

    char *libpath = _find_libpath();
    char *gcc_libpath = _find_gcc_libpath();

    if (_opt_shared) {
        strarray_push(&arr, format("%s/crti.o", libpath));
        strarray_push(&arr, format("%s/crtbeginS.o", gcc_libpath));
    } else {
        strarray_push(&arr, format("%s/crt1.o", libpath));
        strarray_push(&arr, format("%s/crti.o", libpath));
        strarray_push(&arr, format("%s/crtbegin.o", gcc_libpath));
    }

    strarray_push(&arr, format("-L%s", gcc_libpath));
    strarray_push(&arr, "-L/usr/lib/x86_64-linux-gnu");
    strarray_push(&arr, "-L/usr/lib64");
    strarray_push(&arr, "-L/lib64");
    strarray_push(&arr, "-L/usr/lib/x86_64-linux-gnu");
    strarray_push(&arr, "-L/usr/lib/x86_64-pc-linux-gnu");
    strarray_push(&arr, "-L/usr/lib/x86_64-redhat-linux");
    strarray_push(&arr, "-L/usr/lib");
    strarray_push(&arr, "-L/lib");

    if (!_opt_static) {
        strarray_push(&arr, "-dynamic-linker");
        strarray_push(&arr, "/lib64/ld-linux-x86-64.so.2");
    }

    for (int i = 0; i < _ld_extra_args.len; i++)
        strarray_push(&arr, _ld_extra_args.data[i]);

    for (int i = 0; i < inputs->len; i++)
        strarray_push(&arr, inputs->data[i]);

    if (_opt_static) {
        strarray_push(&arr, "--start-group");
        strarray_push(&arr, "-lgcc");
        strarray_push(&arr, "-lgcc_eh");
        strarray_push(&arr, "-lc");
        strarray_push(&arr, "--end-group");
    } else {
        strarray_push(&arr, "-lc");
        strarray_push(&arr, "-lgcc");
        strarray_push(&arr, "--as-needed");
        strarray_push(&arr, "-lgcc_s");
        strarray_push(&arr, "--no-as-needed");
    }

    if (_opt_shared)
        strarray_push(&arr, format("%s/crtendS.o", gcc_libpath));
    else
        strarray_push(&arr, format("%s/crtend.o", gcc_libpath));

    strarray_push(&arr, format("%s/crtn.o", libpath));
    strarray_push(&arr, NULL);

    _run_subprocess(arr.data);
}

static file_type_t _get_file_type(char *filename)
{
    if (_opt_x != FILE_NONE)
        return _opt_x;

    if (_endswith(filename, ".a"))
        return FILE_AR;
    if (_endswith(filename, ".so"))
        return FILE_DSO;
    if (_endswith(filename, ".o"))
        return FILE_OBJ;
    if (_endswith(filename, ".c"))
        return FILE_C;
    if (_endswith(filename, ".s"))
        return FILE_ASM;

    error("<command line>: unknown file extension: %s", filename);
}

int main(int argc, char **argv)
{
    atexit(_cleanup);
    init_macros();
    _parse_args(argc, argv);

    if (_opt_cc1) {
        _add_default_include_paths(argv[0]);
        _cc1();
        return 0;
    }

    if (_input_paths.len > 1 && _opt_o && (_opt_c || _opt_s | _opt_e))
        error("cannot specify '-o' with '-c,' '-S' or '-E' with multiple files");

    string_array_t ld_args = {};

    for (int i = 0; i < _input_paths.len; i++) {
        char *input = _input_paths.data[i];

        if (!strncmp(input, "-l", 2)) {
            strarray_push(&ld_args, input);
            continue;
        }

        if (!strncmp(input, "-Wl,", 4)) {
            char *s = strdup(input + 4);
            char *arg = strtok(s, ",");
            while (arg) {
                strarray_push(&ld_args, arg);
                arg = strtok(NULL, ",");
            }
            continue;
        }

        char *output;
        if (_opt_o)
            output = _opt_o;
        else if (_opt_s)
            output = _replace_extn(input, ".s");
        else
            output = _replace_extn(input, ".o");

        file_type_t type = _get_file_type(input);

        if (type == FILE_OBJ || type == FILE_AR || type == FILE_DSO) {
            strarray_push(&ld_args, input);
            continue;
        }

        if (type == FILE_ASM) {
            if (!_opt_s)
                _assemble(input, output);
            continue;
        }

        assert(type == FILE_C);

        if (_opt_e || _opt_m) {
            _run_cc1(argc, argv, input, NULL);
            continue;
        }

        if (_opt_s) {
            _run_cc1(argc, argv, input, output);
            continue;
        }

        if (_opt_c) {
            char *tmp = _create_tmpfile();
            _run_cc1(argc, argv, input, tmp);
            _assemble(tmp, output);
            continue;
        }

        char *tmp1 = _create_tmpfile();
        char *tmp2 = _create_tmpfile();
        _run_cc1(argc, argv, input, tmp1);
        _assemble(tmp1, tmp2);
        strarray_push(&ld_args, tmp2);
        continue;
    }

    if (ld_args.len > 0)
        _run_linker(&ld_args, _opt_o ? _opt_o : "a.out");
    return 0;
}
