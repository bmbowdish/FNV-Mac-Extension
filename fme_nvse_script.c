// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Braden Bowdish
// Extender sources (xNVSE, JIP LN NVSE, JohnnyGuitar NVSE) are read to learn what commands do; none of their code is
// copied or translated into this file. See CREDITS.md.
// NVSE's commands on scripts and their variables: Get/Set/Has...Variable by name, CompareScripts, ResetAllVariables,
// the explicit-reference counters, GetCurrentScript, GetCallingScript, GetCommandOpcode.
// What each does follows xNVSE's source (Commands_Script.cpp); the code is written here.
// Layouts: Script: compiled length +0x20, compiled data +0x30, reference list +0x44 (entries: form +8, variable
// index +0xc, 0 for a reference written out in the script), variable list +0x4c (entries: index +0, name +0x18).
// A set of script variables ("event list"): list at +0xc of {index +0, value +8 (double)}.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "rt32.h"
#include "fme.h"

const FMEInterface *fme_api(void);
uint32_t fme_component(uint32_t form, const char *cls);   // fme_nvse_forms.c
const char *fme_form_name(uint32_t form);
const char *fme_str_get(uint32_t id);
void fme_str_set(uint32_t id, const char *s);
uint32_t fme_str_new(const char *s, uint8_t mod);
uint32_t fme_invoking_script(uint32_t fn_script);   // fme_expr.c
static const FMEInterface *fx;
#define FORM_TYPE(f) rds8((f) + 4)
#define FORM_ID(f) rds32((f) + 0xc)
enum { FT_SCPT = 17, FT_REFR = 58, FT_LAST_REF = 64, FT_QUST = 71 };
#define GET(n)                                                                                                         \
    FMEArg a[4];                                                                                                       \
    memset(a, 0, sizeof a);                                                                                            \
    *r = 0;                                                                                                            \
    if (!fx->extract_args(c, a, n)) return 1
static void ret_id(double *r, uint32_t id) {
    *r = 0;
    memcpy(r, &id, 4);
}

static uint32_t script_of_form(uint32_t f) {   // the script attached to a quest, or to a reference's base form
    if (!f) return 0;
    if (FORM_TYPE(f) >= FT_REFR && FORM_TYPE(f) <= FT_LAST_REF) f = rds32(f + 0x20);
    uint32_t sf = f ? fme_component(f, "TESScriptableForm") : 0;
    return sf ? rds32(sf + 4) : 0;
}
// the script and variables a ...Variable command works on: the quest's when one is given, else the calling reference's
static int target(const FMECall *c, uint32_t quest, uint32_t *script, uint32_t *locals) {
    *script = *locals = 0;
    if (quest) {
        *script = script_of_form(quest);
        *locals = FORM_TYPE(quest) == FT_QUST ? rds32(quest + 0x5c) : 0;
    } else if (c->this_obj) {
        *script = script_of_form(c->this_obj);
        if (*script) *locals = fx->call_this(0x005673e0u, c->this_obj, 0, NULL);
    }
    return *script && *locals;
}
static uint32_t var_info(uint32_t script, const char *name) {
    for (uint32_t n = script + 0x4c; n; n = rds32(n + 4)) {
        uint32_t vi = rds32(n), nm = vi ? rds32(vi + 0x18) : 0;
        if (nm && !strcasecmp((const char *)gp(nm), name)) return vi;
    }
    return 0;
}
static uint32_t local_var(uint32_t locals, uint32_t idx) {
    for (uint32_t m = rds32(locals + 0xc); m; m = rds32(m + 4)) {
        uint32_t v = rds32(m);
        if (v && rds32(v) == idx) return v;
    }
    return 0;
}
static uint32_t named_var(const FMECall *c, const char *name, uint32_t quest, int *have_target, int *have_info) {
    uint32_t s, l;
    *have_target = target(c, quest, &s, &l);
    *have_info = 0;
    if (!*have_target) return 0;
    uint32_t vi = var_info(s, name);
    *have_info = vi != 0;
    return vi ? local_var(l, rds32(vi)) : 0;
}
enum { V_GET, V_HAS, V_REF, V_STR };
static int getvar(const FMECall *c, double *r, int what) {
    GET(2);
    int tgt, info;
    uint32_t v = named_var(c, a[0].s, a[1].u, &tgt, &info);
    if (!tgt) return 1;
    if (what == V_HAS) {
        *r = info;
        return 1;
    }
    if (what == V_STR) {
        const char *s = v ? fme_str_get((uint32_t)rdsd(v + 8)) : NULL;
        *r = fme_str_new(s ? s : "", c->script ? (uint8_t)(FORM_ID(c->script) >> 24) : 0xff);
        return 1;
    }
    if (!v) return 1;
    if (what == V_REF)
        ret_id(r, rds32(v + 8));
    else
        *r = rdsd(v + 8);
    return 1;
}
static int c_getvariable(const FMECall *c, double *r) {
    return getvar(c, r, V_GET);
}
static int c_hasvariable(const FMECall *c, double *r) {
    return getvar(c, r, V_HAS);
}
static int c_getrefvariable(const FMECall *c, double *r) {
    return getvar(c, r, V_REF);
}
static int c_getstringvariable(const FMECall *c, double *r) {
    return getvar(c, r, V_STR);
}
static int c_setvariable(const FMECall *c, double *r) {
    GET(3);
    int t, i;
    uint32_t v = named_var(c, a[0].s, a[2].u, &t, &i);
    if (v) wrsd(v + 8, (double)(a[1].type == FME_PARAM_FLOAT ? a[1].f : (float)(int32_t)a[1].u));
    return 1;
}
static int c_setrefvariable(const FMECall *c, double *r) {
    GET(3);
    int t, i;
    uint32_t v = named_var(c, a[0].s, a[2].u, &t, &i);
    if (v) wrs64(v + 8, a[1].u ? FORM_ID(a[1].u) : 0);
    return 1;
}
static int c_setstringvariable(const FMECall *c, double *r) {
    GET(3);
    int t, i;
    uint32_t v = named_var(c, a[0].s, a[2].u, &t, &i);
    if (v) {
        uint32_t id = (uint32_t)rdsd(v + 8);
        if (fme_str_get(id)) fme_str_set(id, a[1].s);
    }
    return 1;
}
// CompareScripts a b: 1 when both are scripts whose compiled code is the same length and bytes. Its parameters are
// object-typed and the arguments are read strictly: on Windows two script-holding variables give 0 (the read fails),
// and so they do here.
static int c_comparescripts(const FMECall *c, double *r) {
    GET(2);
    uint32_t p = a[0].u, q = a[1].u;
    if (getenv("FME_TRACE_CS"))
        fx->log("CompareScripts %08X %08X types %u %u len %u %u", p, q, p ? FORM_TYPE(p) : 0, q ? FORM_TYPE(q) : 0,
                p ? rds32(p + 0x20) : 0, q ? rds32(q + 0x20) : 0);
    if (!p || !q || FORM_TYPE(p) != FT_SCPT || FORM_TYPE(q) != FT_SCPT) return 1;
    uint32_t n = rds32(p + 0x20);
    if (n != rds32(q + 0x20)) return 1;
    *r = p == q || !n || !memcmp(gp(rds32(p + 0x30)), gp(rds32(q + 0x30)), n);
    return 1;
}
// ResetAllVariables: every variable of the calling script, or of the calling reference's script, set to 0; returns
// how many. (NVSE also releases the strings and arrays those variables held; here they stay until their mod's are
// cleaned up.)
static int c_resetallvariables(const FMECall *c, double *r) {
    *r = 0;
    uint32_t l = c->this_obj ? fx->call_this(0x005673e0u, c->this_obj, 0, NULL) : c->locals;
    if (!l) return 1;
    int n = 0;
    for (uint32_t m = rds32(l + 0xc); m; m = rds32(m + 4)) {
        uint32_t v = rds32(m);
        if (v) {
            wrsd(v + 8, 0);
            n++;
        }
    }
    *r = n;
    return 1;
}
static uint32_t script_arg(const FMECall *c, uint32_t form) {
    return form ? (FORM_TYPE(form) == FT_SCPT ? form : 0) : c->this_obj ? script_of_form(c->this_obj) : 0;
}
static uint32_t explicit_refs(uint32_t script, int *count) {   // the first one; the count of them
    uint32_t first = 0;
    *count = 0;
    for (uint32_t n = script + 0x44; n; n = rds32(n + 4)) {
        uint32_t e = rds32(n);
        if (e && rds32(e + 0xc) == 0) {
            if (!first) first = e;
            (*count)++;
        }
    }
    return first;
}
static int c_numexplicitrefs(const FMECall *c, double *r) {
    FMEArg a[4];
    memset(a, 0, sizeof a);
    *r = 0;
    if (fx->extract_args(c, a, 1)) {
        uint32_t s = script_arg(c, a[0].u);
        int n = 0;
        if (s) explicit_refs(s, &n);
        *r = n;
    }
    if (fx->is_console()) fx->console_print("GetNumExplicitRefs >> %.0f", *r);
    return 1;
}
// GetNthExplicitRef n [script]: as NVSE's code runs, the form of the script's first written-out reference whatever n
// is (its search starts over on every step), or nothing when the script has none.
static int c_nthexplicitref(const FMECall *c, double *r) {
    GET(2);
    uint32_t s = script_arg(c, a[1].u);
    int n;
    uint32_t e = s ? explicit_refs(s, &n) : 0, f = e ? rds32(e + 8) : 0;
    if (!f) return 1;
    ret_id(r, FORM_ID(f));
    if (fx->is_console()) fx->console_print("GetNthExplicitRef >> %s (%08x)", fme_form_name(f), FORM_ID(f));
    return 1;
}
static int c_currentscript(const FMECall *c, double *r) {
    ret_id(r, c->script ? FORM_ID(c->script) : 0);
    return 1;
}
// GetCallingScript: in a user-defined function, the script that called it
static int c_callingscript(const FMECall *c, double *r) {
    uint32_t s = c->script ? fme_invoking_script(c->script) : 0;
    ret_id(r, s ? FORM_ID(s) : 0);
    return 1;
}
// GetCommandOpcode name: a script command's opcode by its name or short name, 0 when there is none. The game's command
// table as FME rebuilt it (0x21000000, 40-byte entries from opcode 0x1000: name +0, short name +4, opcode +8).
static int c_commandopcode(const FMECall *c, double *r) {
    GET(1);
    if (!a[0].s[0]) return 1;
    for (uint32_t op = 0x1000; op < 0x8000; op++) {
        uint32_t e = 0x21000000u + (op - 0x1000) * 40, nm = rds32(e), sh = rds32(e + 4);
        if ((nm && !strcasecmp((const char *)gp(nm), a[0].s)) ||
            (sh && rds8(sh) && !strcasecmp((const char *)gp(sh), a[0].s))) {
            *r = rds32(e + 8);
            return 1;
        }
    }
    return 1;
}

FMEExecute nvse_script_lookup(const char *name) {
    fx = fme_api();
    static const struct {
        const char *n;
        FMEExecute f;
    } t[] = {
        {"GetVariable", c_getvariable},
        {"HasVariable", c_hasvariable},
        {"GetRefVariable", c_getrefvariable},
        {"GetArrayVariable", c_getvariable},
        {"GetStringVariable", c_getstringvariable},
        {"SetVariable", c_setvariable},
        {"SetRefVariable", c_setrefvariable},
        {"SetStringVariable", c_setstringvariable},
        {"CompareScripts", c_comparescripts},
        {"ResetAllVariables", c_resetallvariables},
        {"GetNumExplicitRefs", c_numexplicitrefs},
        {"GetNthExplicitRef", c_nthexplicitref},
        {"GetCurrentScript", c_currentscript},
        {"GetCallingScript", c_callingscript},
        {"GetCommandOpcode", c_commandopcode},
    };
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++)
        if (!strcasecmp(t[i].n, name)) return t[i].f;
    return NULL;
}
