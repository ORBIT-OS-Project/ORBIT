/*
 * Copyright (c) 2026, Ibrahim KAIKAA <ibrahimkaikaa@gmail.com>
 * SPDX-License-Identifier: GPL-3.0
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <oasm.h>

static char *_default_output(const char *input)
{
    const char *name = strrchr(input, '/');
    const char *extension;
    size_t length;
    char *output;

    name = name == NULL ? input : name + 1;
    extension = strrchr(name, '.');
    length = extension == NULL ? strlen(input) : (size_t) (extension - input);
    output = malloc(length + sizeof(".exe"));
    if (output == NULL)
        return NULL;
    memcpy(output, input, length);
    memcpy(output + length, ".exe", sizeof(".exe"));
    return output;
}

static int _write_app(const char *path, vm_emitter_t *app)
{
    unsigned char buffer[4096];
    FILE *file = fopen(path, "wb");
    int success = file != NULL;

    if (!success)
        return 0;
    while (!app->is_done) {
        size_t written;
        if (!emit_vm_bytecode(app, buffer, sizeof(buffer), &written)
            || fwrite(buffer, 1, written, file) != written) {
            success = 0;
            break;
        }
    }
    if (fclose(file) != 0)
        success = 0;
    return success;
}

int main(int argc, char **argv)
{
    const char *input = NULL, *output = NULL;
    char *default_output = NULL;
    FILE *source;
    oasm_context_t context;
    oasm_status_t status;
    vm_emitter_t app;
    int result = EXIT_FAILURE;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            output = argv[++i];
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            printf("Usage: %s [-o output.exe] input.oasm\n", argv[0]);
            return EXIT_SUCCESS;
        } else if (argv[i][0] == '-' || input != NULL) {
            fprintf(stderr, "Usage: %s [-o output.exe] input.oasm\n", argv[0]);
            return EXIT_FAILURE;
        } else {
            input = argv[i];
        }
    }
    if (input == NULL) {
        fprintf(stderr, "Usage: %s [-o output.exe] input.oasm\n", argv[0]);
        return EXIT_FAILURE;
    }
    if (output == NULL) {
        default_output = _default_output(input);
        if (default_output == NULL) {
            fprintf(stderr, "oasm: out of memory\n");
            return EXIT_FAILURE;
        }
        output = default_output;
    }
    if (strcmp(input, output) == 0) {
        fprintf(stderr, "oasm: input and output paths must differ\n");
        goto done;
    }
    source = fopen(input, "rb");
    if (source == NULL) {
        perror(input);
        goto done;
    }
    context = oasm_context_init_from_file(source);
    status = oasm_parse(&context);
    fclose(source);
    if (status.status != OASM_OK) {
        fprintf(
            stderr,
            "%s:%lu:%lu: %s\n",
            input,
            (unsigned long) status.line,
            (unsigned long) status.column,
            status.message);
        oasm_context_deinit(&context);
        goto done;
    }
    status = assembler_build(&context, &app);
    if (status.status != OASM_OK) {
        fprintf(
            stderr,
            "%s:%lu:%lu: %s\n",
            input,
            (unsigned long) status.line,
            (unsigned long) status.column,
            status.message);
        oasm_context_deinit(&context);
        goto done;
    }
    if (!_write_app(output, &app))
        perror(output);
    else
        result = EXIT_SUCCESS;
    free_vm_emitter(&app);
    oasm_context_deinit(&context);
done:
    free(default_output);
    return result;
}
