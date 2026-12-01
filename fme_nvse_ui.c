// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Braden Bowdish
// Extender sources (xNVSE, JIP LN NVSE, JohnnyGuitar NVSE) are read to learn what commands do; none of their code is
// copied or translated into this file. See CREDITS.md.
// NVSE-compatible commands on the interface: menu tile values by path ("HUDMainMenu/child/trait"), the crosshair
// and console selections, and a few player queries. InterfaceManager at *0x011d8a80: menu root tile +0x9c, debug
// selection +0xf0, crosshair reference +0xfc. Tile::Value {id, tile, float, ...}. Game functions from the fnv_decomp.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "rt32.h"
#include "fme.h"

const FMEInterface *fme_api(void);
int nvse_param_count(uint16_t op);
int fme_format(char *out, size_t n, const char *fmt, const FMEArg *args, int nargs);
static const FMEInterface *fx;

#define FNV_INTERFACE 0x011d8a80u
#define FNV_PLAYER 0x011dea3cu
#define FNV_TILE_CHILD 0x00a03da0u       // Tile::GetChildByName(name) (thiscall)
#define FNV_TILE_TRAIT 0x00a01860u       // Tile::TextToTrait(name) (cdecl)
#define FNV_TILE_VALUE 0x00a00f30u       // Tile::GetValue(trait) (thiscall)
#define FNV_TILE_GETCREATE 0x00a01000u   // Tile::GetOrCreateValue(trait) (thiscall)
#define FNV_VALUE_SETFLOAT                                                                                             \
    0x00a0a270u   // Tile::Value::SetFloat(float, clear actions) (thiscall); 0xa09410 is its refresh step
#define FNV_VALUE_SETSTRING 0x00a0a300u   // Tile::Value::SetString(text, bool) (thiscall)

#define FORM_ID(f) rds32((f) + 0xc)
static void ret_form(double *r, uint32_t form) {
    uint32_t id = form ? FORM_ID(form) : 0;
    *r = 0;
    memcpy(r, &id, 4);
}
static double num(const FMEArg *a) {
    return a->type == FME_PARAM_FLOAT ? a->f : (double)(int32_t)a->u;
}
#define A(n)                                                                                                           \
    FMEArg a[n];                                                                                                       \
    memset(a, 0, sizeof a);                                                                                            \
    *r = 0;                                                                                                            \
    {                                                                                                                  \
        int k_ = nvse_param_count(c->opcode);                                                                          \
        if (k_ > n) k_ = n;                                                                                            \
        if (k_ && !fx->extract_args(c, a, k_)) return 1;                                                               \
    }

// A tile by path: "Menu/child/child" (/ or \ between names). A name may carry ":n" for the n-th child of that name
// (from 0), and "*" stands for any child. Children: a list at tile +4 of {next, previous, tile}; a tile's name at +0x20.
static uint32_t child_of(uint32_t tile, const char *part) {
    char name[128];
    snprintf(name, sizeof name, "%s", part);
    int idx = 0;
    char *colon = strchr(name, ':');
    if (colon) {
        *colon = 0;
        idx = atoi(colon + 1);
    }
    if (!colon && strcmp(name, "*")) {
        uint32_t g = gstrdup(name), t = fx->call_this(FNV_TILE_CHILD, tile, 1, &g);
        gfree(g);
        return t;
    }
    int any = !strcmp(name, "*");
    for (uint32_t node = rds32(tile + 4); node; node = rds32(node)) {
        uint32_t t = rds32(node + 8), nm = t ? rds32(t + 0x20) : 0;
        if (t && (any || (nm && !strcasecmp((const char *)gp(nm), name))) && idx-- == 0) return t;
    }
    return 0;
}
uint32_t fme_ui_tile(const char *path) {
    uint32_t im = rds32(FNV_INTERFACE), tile = im ? rds32(im + 0x9c) : 0;
    char buf[512];
    snprintf(buf, sizeof buf, "%s", path);
    for (char *save = NULL, *p = strtok_r(buf, "/\\", &save); p && tile; p = strtok_r(NULL, "/\\", &save))
        tile = child_of(tile, p);
    return tile;
}
// "Menu/child/.../trait" -> the tile value (created when make is set)
static uint32_t ui_value(const char *path, int make) {
    char buf[512];
    snprintf(buf, sizeof buf, "%s", path);
    char *last = strrchr(buf, '/'), *bs = strrchr(buf, '\\');
    if (bs > last) last = bs;
    if (!last) return 0;
    *last++ = 0;
    uint32_t tile = fme_ui_tile(buf);
    if (!tile) return 0;
    uint32_t g = gstrdup(last), trait = fx->call(FNV_TILE_TRAIT, 1, &g);
    gfree(g);
    if (trait == 0x80000000u) return 0;
    return fx->call_this(make ? FNV_TILE_GETCREATE : FNV_TILE_VALUE, tile, 1, &trait);
}
int fme_ui_loaded(const char *path) {
    if (!fx) fx = fme_api();
    return fme_ui_tile(path) != 0;
}
const char *fme_ui_string(const char *path) {   // a tile value's text ("" when there is none)
    if (!fx) fx = fme_api();
    uint32_t v = ui_value(path, 0), p = v ? rds32(v + 0xc) : 0;
    return p ? (const char *)gp(p) : "";
}
static void set_float(uint32_t v, float f) {
    uint32_t a[2];
    memcpy(&a[0], &f, 4);
    a[1] = 1;
    fx->call_this(FNV_VALUE_SETFLOAT, v, 2, a);
}
static int c_getuifloat(const FMECall *c, double *r) {
    A(1) uint32_t v = ui_value(a[0].s, 0);
    *r = v ? rdsf(v + 8) : -999; /* -999: no such value, as scripts test for */
    if (fx->is_console()) fx->console_print("GetUIFloat >> %g", *r);
    return 1;
}
static int c_setuifloat(const FMECall *c, double *r) {
    A(2) uint32_t v = ui_value(a[0].s, 1);
    if (v) set_float(v, (float)num(&a[1]));
    return 1;
}
static int c_moduifloat(const FMECall *c, double *r) {
    A(2) uint32_t v = ui_value(a[0].s, 1);
    if (v) set_float(v, rdsf(v + 8) + (float)num(&a[1]));
    return 1;
}
static void set_string(uint32_t v, const char *s) {
    uint32_t g = gstrdup(s), a[2] = {g, 1};
    fx->call_this(FNV_VALUE_SETSTRING, v, 2, a);
    gfree(g);
}
static int c_setuistring(const FMECall *c, double *r) {
    A(2) uint32_t v = ui_value(a[0].s, 1);
    if (v) set_string(v, a[1].s);
    return 1;
}
// for other files (MCM's commands in fme_jip.c): a UI value that exists, read or set; 0 when there is no such value
int fme_ui_get_float(const char *path, double *out) {
    if (!fx) fx = fme_api();
    uint32_t v = ui_value(path, 0);
    if (!v) return 0;
    *out = rdsf(v + 8);
    return 1;
}
int fme_ui_put_float(const char *path, float f) {
    if (!fx) fx = fme_api();
    uint32_t v = ui_value(path, 0);
    if (!v) return 0;
    set_float(v, f);
    return 1;
}
int fme_ui_put_string(const char *path, const char *t) {
    if (!fx) fx = fme_api();
    uint32_t v = ui_value(path, 0);
    if (!v) return 0;
    set_string(v, t);
    return 1;
}
static int c_setuistringex(const FMECall *c, double *r) {
    A(22) int given = 0;
    while (given < 22 && a[given].type != FME_PARAM_ABSENT)
        given++;
    char text[2048];
    fme_format(text, sizeof text, a[1].s, a + 2, given - 2);
    uint32_t v = ui_value(a[0].s, 1);
    if (v) set_string(v, text);
    return 1;
}

static int c_crosshair(const FMECall *c, double *r) {
    (void)c;
    uint32_t im = rds32(FNV_INTERFACE);
    ret_form(r, im ? rds32(im + 0xfc) : 0);
    if (fx->is_console())
        fx->console_print("GetCrosshairRef >> %08X", im && rds32(im + 0xfc) ? FORM_ID(rds32(im + 0xfc)) : 0);
    return 1;
}
static int c_debugsel(const FMECall *c, double *r) {
    (void)c;
    uint32_t im = rds32(FNV_INTERFACE);
    ret_form(r, im ? rds32(im + 0xf0) : 0);
    return 1;
}
static int c_swimming(const FMECall *c, double *r) {
    (void)c;
    uint32_t p = rds32(FNV_PLAYER);
    *r = p ? rds8(p + 0x14d) != 0 : 0;
    return 1;
}
static int c_pickoneof(const FMECall *c, double *r) {   // a random form from a form list
    A(1) uint32_t l = a[0].u;
    if (!l) return 1;
    int n = 0;
    for (uint32_t m = l + 0x18; m; m = rds32(m + 4))
        if (rds32(m)) n++;
    if (!n) return 1;
    int k = (int)(arc4random_uniform((uint32_t)n));
    for (uint32_t m = l + 0x18; m; m = rds32(m + 4))
        if (rds32(m) && k-- == 0) {
            ret_form(r, rds32(m));
            break;
        }
    return 1;
}

FMEExecute nvse_ui_lookup(const char *name) {
    fx = fme_api();
    static const struct {
        const char *n;
        FMEExecute f;
    } t[] = {
        {"GetUIFloat", c_getuifloat},      {"SetUIFloat", c_setuifloat},        {"ModUIFloat", c_moduifloat},
        {"SetUIString", c_setuistring},    {"SetUIStringEx", c_setuistringex},  {"GetUIFloatAlt", c_getuifloat},
        {"SetUIFloatAlt", c_setuifloat},   {"SetUIStringAlt", c_setuistringex}, {"GetCrosshairRef", c_crosshair},
        {"GetDebugSelection", c_debugsel}, {"IsPlayerSwimming", c_swimming},    {"PickOneOf", c_pickoneof},
    };
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++)
        if (!strcmp(t[i].n, name)) return t[i].f;
    return NULL;
}
