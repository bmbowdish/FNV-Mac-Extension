// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Braden Bowdish
// FME mod compatibility (fme_compat.c), for the launcher's mod manager.
#pragma once
#include <stddef.h>
#include <stdint.h>
enum { FME_COMPAT_PLAIN, FME_COMPAT_OK, FME_COMPAT_PARTIAL, FME_COMPAT_NO };
typedef struct {
    int status;                      // FME_COMPAT_*
    int scripts, commands, calls;    // compiled scripts; distinct extender commands used; their calls
    int missing, missing_calls;      // of those, not implemented by FME yet
    char report[4096];               // the details, as text
} FMECompat;
int fme_compat_scan(const char *plugin_path, FMECompat *out);
int fme_compat_last_run(const char *tsv_path, const char *mod, char *report, size_t cap);
const char *fme_registry_name(uint16_t op, const char **owner);
void fme_registry_each_plugin(void (*f)(uint16_t op, const char *name, const char *owner));
