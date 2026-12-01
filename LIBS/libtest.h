/*
 * Copyright (c) 2026, Abdera7mane <djaker_abderahmane@yahoo.fr>
 * SPDX-License-Identifier: MIT
 */

#ifndef LIBTEST_H
#define LIBTEST_H

#include <asm/termbits.h>
#include <fcntl.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define _FSTRING(string) string, (sizeof(string) - 1)
#define _CONCAT_(a, b) a##b
#define _CONCAT(a, b) _CONCAT_(a, b)
#define TEST(description) \
    static void _CONCAT(test_line, __LINE__)(void); \
    __attribute__((constructor)) static void _CONCAT(init_test_line, __LINE__)(void) \
    { \
        if (!_last_test) \
            _last_test = &_tests; \
        static test_t test = { \
            .desc = description, \
            .func = &_CONCAT(test_line, __LINE__), \
            .read = -1, \
            .write = -1, \
            .failed = 0, \
            .next = NULL, \
        }; \
        *_last_test = &test; \
        _last_test = &test.next; \
    } \
    void _CONCAT(test_line, __LINE__)(void)

#define TEST_STATUS_FAILED 1
#define TEST_STATUS_SKIPPED 2

#define TEST_STATUS_PASS_COLOR "\x1B[1;92m"
#define TEST_STATUS_FAIL_COLOR "\x1B[1;91m"
#define TEST_STATUS_SKIP_COLOR "\x1B[1;90m"
#define _COLOR_RESET "\x1B[0m"

typedef struct test_t
{
    const char *desc;
    void (*func)(void);
    int read;
    int write;
    int failed;
    struct test_t *next;
} test_t;

static test_t *_tests = NULL;
static test_t **_last_test = NULL;
static jmp_buf _test_env;
static const char *_skip_reason;

static const char _newline = '\n';
static const char _space = ' ';

static void _on_test_failure(int signal_number)
{
    (void) signal_number;
    longjmp(_test_env, TEST_STATUS_FAILED);
}

__attribute__((noreturn, used)) static void skip(const char *reason)
{
    _skip_reason = reason;
    longjmp(_test_env, TEST_STATUS_SKIPPED);
}

void __assert_fail(const char *assertion, const char *file, unsigned int line, const char *function)
{
    (void) function;
    fprintf(stderr, "%s:%d Assertion '%s' failed", file, line, assertion);
    longjmp(_test_env, TEST_STATUS_FAILED);
}

int main(void)
{
    volatile int total = 0;
    volatile int longest = 0;
    test_t *volatile test = NULL;
    for (test = _tests; test != NULL; test = test->next) {
        const int length = strlen(test->desc);
        if (length > longest)
            longest = length;
        total++;
    }

    const volatile int outfd = dup(STDOUT_FILENO);
    const volatile int errfd = dup(STDERR_FILENO);

    const volatile int use_color = isatty(STDOUT_FILENO);
    volatile int i = 0;
    volatile int failed = 0;
    volatile int skipped = 0;
    for (test = _tests; test != NULL; test = test->next) {
        signal(SIGABRT, &_on_test_failure);
        signal(SIGSEGV, &_on_test_failure);

        int pipefd[2];
        if (pipe(pipefd) == -1) {
            write(errfd, _FSTRING("Failed to open pipe"));
            return EXIT_FAILURE;
        }
        close(STDOUT_FILENO);
        close(STDERR_FILENO);

        test->read = pipefd[0];
        test->write = pipefd[1];
        fcntl(test->read, F_SETFL, O_NONBLOCK);
        dup2(test->write, STDOUT_FILENO);
        dup2(test->write, STDERR_FILENO);

        const int desc_length = strlen(test->desc);
        const int spaces = longest - desc_length + 3;
        char message_buf[64 + desc_length];

        const int written = sprintf(message_buf, "[%d/%d] %s:", ++i, total, test->desc);
        write(outfd, message_buf, written);

        int j = 0;
        for (; j < spaces; j++)
            write(outfd, &_space, 1);

        char *color = "";
        char *text = "";
        const int status = setjmp(_test_env);
        switch (status) {
        case TEST_STATUS_FAILED:
            failed++;
            test->failed = 1;
            color = TEST_STATUS_FAIL_COLOR;
            text = "FAIL";
            break;
        case TEST_STATUS_SKIPPED:
            skipped++;
            color = TEST_STATUS_SKIP_COLOR;
            text = "SKIP";
            break;
        default:
            test->func();
            color = TEST_STATUS_PASS_COLOR;
            text = "PASS";
        }
        if (use_color)
            write(outfd, color, strlen(color));
        write(outfd, text, strlen(text));
        if (use_color)
            write(outfd, _FSTRING(_COLOR_RESET));

        if (status == TEST_STATUS_SKIPPED && _skip_reason) {
            char message_buf[strlen(_skip_reason) + sizeof(" ()")];
            const int written = sprintf(message_buf, " (%s)", _skip_reason);
            write(outfd, message_buf, written);
        };
        write(outfd, &_newline, 1);
    }

    for (test = _tests; test != NULL; test = test->next) {
        if (test->failed) {
            int available = 0;
            ioctl(test->read, FIONREAD, &available);
            if (available > 0) {
                char buf[BUFSIZ] = {0};
                char message_buf[64 + strlen(test->desc)];
                const int written = sprintf(message_buf, "\n\"%s\" output:\n", test->desc);
                write(errfd, message_buf, written);
                for (;;) {
                    int result = read(test->read, buf, BUFSIZ);
                    if (result <= 0)
                        break;
                    write(errfd, buf, result);
                }
                write(errfd, &_newline, 1);
            }
        }
        close(test->read);
        close(test->write);
    }

    char message_buf[64];
    write(outfd, &_newline, 1);
    if (use_color)
        write(outfd, _FSTRING(TEST_STATUS_PASS_COLOR));
    int written = sprintf(message_buf, "%d", total - failed - skipped);
    write(outfd, message_buf, written);
    if (use_color)
        write(outfd, _FSTRING(_COLOR_RESET));
    write(outfd, _FSTRING(" passed, "));

    if (use_color)
        write(outfd, _FSTRING(TEST_STATUS_FAIL_COLOR));
    written = sprintf(message_buf, "%d", failed);
    write(outfd, message_buf, written);
    if (use_color)
        write(outfd, _FSTRING(_COLOR_RESET));
    write(outfd, _FSTRING(" failed"));

    if (skipped > 0) {
        write(outfd, _FSTRING(", "));
        if (use_color)
            write(outfd, _FSTRING(TEST_STATUS_SKIP_COLOR));
        written = sprintf(message_buf, "%d", skipped);
        write(outfd, message_buf, written);
        if (use_color)
            write(outfd, _FSTRING(_COLOR_RESET));
        write(outfd, _FSTRING(" skipped"));
    }
    write(outfd, &_newline, 1);

    close(STDOUT_FILENO);
    close(STDERR_FILENO);
    dup2(outfd, STDOUT_FILENO);
    dup2(errfd, STDERR_FILENO);
    close(outfd);
    close(errfd);

    return failed > 0 ? EXIT_FAILURE : EXIT_SUCCESS;
}

#endif
