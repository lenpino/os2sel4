/* Directed checks of H10SH's C logic with DOSCALLS test doubles. It needs the
 * source of 0.1: git show d54e256:guest/h10sh/h10sh.c. The tests of 0.2 are in
 * test/h10sh/. */
#include <stdio.h>

extern char **environ;

#define __syscall
#define main h10sh_main
#include "../../guest/h10sh/h10sh.c"
#undef main

static ULONG opened;
static ULONG closed;
static APIRET seek_result;
static char diagnostic[256];
static size_t diagnostic_len;

APIRET DosOpen(const char *name, ULONG *handle, ULONG *action, ULONG size,
              ULONG attr, ULONG flags, ULONG mode, void *ea)
{
    (void)name;
    (void)size;
    (void)attr;
    (void)flags;
    (void)mode;
    (void)ea;
    *handle = 9;
    *action = 1;
    opened++;
    return 0;
}

APIRET DosSetFilePtr(ULONG handle, long offset, ULONG method, ULONG *position)
{
    if (handle != 9 || offset != 0 || method != FILE_END)
        abort();
    *position = 64;
    return seek_result;
}

APIRET DosClose(ULONG handle)
{
    if (handle != 9 && handle != 10)
        abort();
    closed++;
    return 0;
}

APIRET DosDupHandle(ULONG source, ULONG *target)
{
    if (source == 1 && *target == NEW_HANDLE)
        *target = 10;
    else if (*target != 1 || (source != 9 && source != 10))
        abort();
    return 0;
}

APIRET DosSetFHState(ULONG handle, ULONG mode)
{
    if (handle != 10 || mode != OPEN_FLAGS_NOINHERIT)
        abort();
    return 0;
}

APIRET DosWrite(ULONG handle, const void *buf, ULONG len, ULONG *actual)
{
    if (handle != 2 || len >= sizeof diagnostic - diagnostic_len)
        abort();
    memcpy(diagnostic + diagnostic_len, buf, len);
    diagnostic_len += len;
    diagnostic[diagnostic_len] = 0;
    *actual = len;
    return 0;
}

static int check_append(void)
{
    SEGMENT g;
    SAVED in, out;
    int rc;

    if (parse_segment("ECHO hola >> E:\\SAL.TXT", &g) != 0)
        abort();

    /* Control: open, redirect, close the original and restore stdout. */
    rc = apply(&g, &in, &out);
    if (rc != 0)
        abort();
    restore(&out);
    if (opened != 1 || closed != 2 || diagnostic_len != 0)
        abort();

    opened = closed = 0;
    seek_result = 25;
    rc = apply(&g, &in, &out);
    printf("BUG-025: apply=%d aperturas=%lu cierres=%lu stderr=%s",
           rc, opened, closed, diagnostic);
    return rc != -1 || opened != 1 || closed != 1 ||
           strstr(diagnostic, "error 25") == NULL;
}

static int check_set(void)
{
    char path[] = "PATH=E:\\";
    char relleno[MAX_ENV - 12];
    char cmd[] = "PATH=D:\\;E:\\";
    char *initial[] = {path, relleno, NULL};
    char **previous = environ;
    const char *after;

    memset(relleno, 'a', sizeof relleno - 1);
    relleno[0] = 'X';
    relleno[1] = '=';
    relleno[sizeof relleno - 1] = 0;
    environ = initial;
    env_init();
    environ = previous;
    if (env_get("PATH") == NULL || strcmp(env_get("PATH"), "E:\\") != 0)
        abort();
    if (env_set("PATH", 4, "C:\\") != 0 || strcmp(env_get("PATH"), "C:\\") != 0)
        abort();

    diagnostic_len = 0;
    diagnostic[0] = 0;
    cmd_set(cmd);
    after = env_get("PATH");
    printf("BUG-026: PATH=%s stderr=%s", after != NULL ? after : "(ausente)", diagnostic);
    return after == NULL || strcmp(after, "C:\\") != 0 ||
           strstr(diagnostic, "error 8") == NULL;
}

int main(void)
{
    int append_failed = check_append();
    int set_failed = check_set();

    return append_failed || set_failed;
}
