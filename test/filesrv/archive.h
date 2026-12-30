/* A small archive for the volume bootfs. */

#pragma once

#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint8_t test_bootfs[1024];
static size_t test_bootfs_size;

static void bootfs_entry(const char *name, const char *data, uint32_t n)
{
    uint32_t len = (uint32_t)strlen(name) + 1u;
    char h[111];

    snprintf(h, sizeof h, "070701%08X%08X%08X%08X%08X%08X%08X%08X%08X%08X%08X%08X%08X", 1u, 0x81A4u, 0u, 0u, 1u, 0u, n,
             0u, 0u, 0u, 0u, len, 0u);
    memcpy(test_bootfs + test_bootfs_size, h, 110);
    memcpy(test_bootfs + test_bootfs_size + 110, name, len);
    test_bootfs_size += (110 + len + 3) & ~3u;
    memcpy(test_bootfs + test_bootfs_size, data, n);
    test_bootfs_size += (n + 3) & ~3u;
}

static void bootfs_build(void)
{
    bootfs_entry("hello.exe", "MZ hello from the bootfs", 24);
    bootfs_entry("TRAILER!!!", "", 0);
}
