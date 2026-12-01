// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Braden Bowdish
// An FME plugin: two script commands. Build: make fme-sample (from the port's folder), then copy
// build/fme_sample.dylib to <game>/Data/FME/Plugins/.
#include "../fme.h"

const char *fme_plugin_name = "FME sample";
static const FMEInterface *fx;

// AddNumbers 2 3.5 -> 5.5
static int add_numbers(const FMECall *call, double *result) {
    FMEArg a[2];
    if (!fx->extract_args(call, a, 2)) return 1;
    *result = a[0].f + a[1].f;
    if (fx->is_console()) fx->console_print("AddNumbers >> %g", *result);
    return 1;
}

// GetFormFromID 7 -> prints whether the player (form 0x7) exists
static int form_exists(const FMECall *call, double *result) {
    FMEArg a[1];
    if (!fx->extract_args(call, a, 1)) return 1;
    uint32_t form = fx->lookup_form(a[0].u);
    *result = form != 0;
    if (fx->is_console()) fx->console_print("FormExists %08x >> %s", a[0].u, form ? "yes" : "no");
    return 1;
}

int fme_plugin_load(const FMEInterface *api) {
    if (api->version < FME_VERSION) return 0;
    fx = api;
    api->set_opcode_base(0x7000);   // a real plugin picks its own range
    static const FMEParam two_floats[] = { { "a", FME_PARAM_FLOAT, 0 }, { "b", FME_PARAM_FLOAT, 0 } };
    static const FMEParam one_int[] = { { "formID", FME_PARAM_INT, 0 } };
    api->register_command(&(FMECommand){ "AddNumbers", "", "adds two numbers", 0, 2, two_floats, add_numbers, 0 });
    api->register_command(&(FMECommand){ "FormExists", "", "whether a form ID exists", 0, 1, one_int, form_exists, 0 });
    return 1;
}
