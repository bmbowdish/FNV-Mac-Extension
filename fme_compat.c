// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Braden Bowdish
// Extender sources (xNVSE, JIP LN NVSE, JohnnyGuitar NVSE) are read to learn what commands do; none of their code is
// copied or translated into this file. See CREDITS.md.
// FME mod compatibility: what a plugin's scripts call, and whether this port can run it.
// The launcher's mod manager uses fme_compat_scan (no game running): every compiled script (SCDA) in the file is
// walked for the script-extender commands it uses, each looked up in the command registry: NVSE's own table
// (nvse_cmds.inc), the known extender plugins' tables (plugin_names.txt: JIP LN NVSE, JohnnyGuitar NVSE) and which of
// them FME implements. At run time fme_nvse.c writes the other half, fme_missing.tsv: the unimplemented commands
// scripts actually called, by mod (fme_compat_last_run reads it).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>
#include <zlib.h>
#include "fme.h"
#include "fme_compat.h"
#include "nvse_cmds.inc"

FMEExecute nvse_native_lookup(const char *name, uint16_t op, int kind);   // fme_nvse.c
static const char plugin_names[] =
#include "plugin_names.inc"
    ;

// ---- the registry: opcode -> name, owner, implemented ----
typedef struct {
    const char *name;
    const char *owner;
    uint8_t known, native, lang;
} Reg;
static Reg reg[0x8000];
static int reg_ready;
static char *names_copy;
int fme_plugin_has(const char *name);   // fme_jip.c: its table also holds some of NVSE's own commands
static void registry(void) {
    if (reg_ready) return;
    reg_ready = 1;
    for (int i = 0; i < NVSE_NCMDS; i++) {
        Reg *r = &reg[nvse_cmds[i].op];
        r->name = nvse_cmds[i].name;
        r->owner = "NVSE";
        r->known = 1;
        r->lang = nvse_cmds[i].kind == 1 || nvse_cmds[i].kind == 3;   // compiled by NVSE's expression compiler
        r->native = nvse_cmds[i].kind == 2 ||
                    nvse_native_lookup(nvse_cmds[i].name, nvse_cmds[i].op, nvse_cmds[i].kind) != NULL ||
                    fme_plugin_has(nvse_cmds[i].name);
    }
    for (unsigned op = 0x7f00; op < 0x8000; op++) {
        reg[op].name = "FME command";
        reg[op].owner = "FME";
        reg[op].known = reg[op].native = 1;
    }   // the port's own
    names_copy = strdup(plugin_names);
    const char *owner = "?";
    unsigned op = 0;
    for (char *save = NULL, *l = strtok_r(names_copy, "\n", &save); l; l = strtok_r(NULL, "\n", &save)) {
        if (*l == '#') {
            char *tab = strchr(l, '\t');
            if (tab) {
                *tab = 0;
                op = (unsigned)strtoul(tab + 1, NULL, 16);
            }
            owner = l + 1;
            continue;
        }
        if (*l == '@') {
            op = (unsigned)strtoul(l + 1, NULL, 16);
            continue;
        }
        if (op < 0x8000) {
            int fme_plugin_has(const char *);
            reg[op].name = l;
            reg[op].owner = owner;
            reg[op].known = 1;
            reg[op].native = (uint8_t)fme_plugin_has(l);
        }
        op++;
    }
}
const char *fme_registry_name(uint16_t op, const char **owner) {
    registry();
    if (op >= 0x8000 || !reg[op].known) return NULL;
    if (owner) *owner = reg[op].owner;
    return reg[op].name;
}
// every known extender-plugin command: for fme_nvse.c to register as reporting stubs
void fme_registry_each_plugin(void (*f)(uint16_t op, const char *name, const char *owner)) {
    registry();
    for (unsigned op = 0x1700; op < 0x8000; op++)
        if (reg[op].known && strcmp(reg[op].owner, "NVSE") && reg[op].name[0])
            f((uint16_t)op, reg[op].name, reg[op].owner);
}

// ---- scanning a plugin ----
typedef struct {
    uint32_t calls[0x8000];
    int scripts;
    long bytes;
} Scan;
static uint16_t u16(const uint8_t *p) {
    return (uint16_t)(p[0] | p[1] << 8);
}
static uint32_t u32(const uint8_t *p) {
    return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}
static void count(Scan *s, unsigned op) {
    if (op >= 0x1280 && op < 0x8000) s->calls[op]++;
}
// NVSE expression tokens (the compiled form of Let, eval, while...): commands inside them
static void expr_tokens(Scan *s, const uint8_t *b, size_t n) {
    for (size_t i = 0; i < n;) {
        uint8_t t = b[i++];
        switch (t) {
        case 'B':
        case 'b': i += 1; break;
        case 'I':
        case 'i':
        case 'R':
        case 'G': i += 2; break;
        case 'L':
        case 'l': i += 4; break;
        case 'Z': i += 8; break;
        case 'S':
            if (i + 2 > n) return;
            i += 2u + u16(b + i);
            break;
        case 'V': i += 5; break;
        case 'F':
            if (i + 4 > n) return;
            i += 4u + u32(b + i);
            break;
        case 'X':
        case 'x':
            if (i + 6 > n) return;
            count(s, u16(b + i + 2));
            i += 4u + u16(b + i + 4);
            break;
        default: break;   // operators, 'K'
        }
    }
}
static void expr_args(Scan *s, const uint8_t *b, size_t n) {
    if (!n) return;
    unsigned na = b[0];
    size_t i = 1;
    for (unsigned k = 0; k < na && i + 2 <= n; k++) {
        unsigned l = u16(b + i);
        if (l < 2 || i + l > n) return;
        expr_tokens(s, b + i + 2, l - 2);
        i += l;
    }
}
// the game's own expressions and argument lists: function calls are 'X', opcode, argument length; only opcodes the
// registry knows count (the bytes are not self-describing)
static void loose(Scan *s, const uint8_t *b, size_t n) {
    for (size_t i = 0; i + 5 <= n; i++)
        if (b[i] == 'X') {
            unsigned op = u16(b + i + 1), l = u16(b + i + 3);
            if (op >= 0x1400 && op < 0x8000 && reg[op].known && i + 5 + l <= n) {
                count(s, op);
                if (reg[op].lang) {
                    expr_args(s, b + i + 5, l);
                    i += 4 + l;
                } else
                    i += 4;
            }
        }
}
static void script(Scan *s, const uint8_t *v, size_t n) {
    s->scripts++;
    s->bytes += (long)n;
    for (size_t j = 0; j + 4 <= n;) {
        unsigned op = u16(v + j), ln = u16(v + j + 2);
        if (op == 0x1c) {
            j += 4;
            if (j + 4 > n) break;
            op = u16(v + j);
            ln = u16(v + j + 2);
        }   // reference.function
        const uint8_t *body = v + j + 4;
        if (j + 4 + ln > n) break;
        if (op >= 0x1280) count(s, op);
        if (op < 0x8000 && reg[op].known && reg[op].lang) {
            size_t skip =
                (op == 0x153b || op == 0x153d || op == 0x1670) ? 4 : 0;   // loops: the offset to their end first
            if (ln > skip) expr_args(s, body + skip, ln - skip);
        } else
            loose(s, body, ln);
        j += 4 + ln;
    }
}
static void subrecords(Scan *s, const uint8_t *d, size_t n) {
    for (size_t j = 0; j + 6 <= n;) {
        unsigned l = u16(d + j + 4);
        if (j + 6 + l > n) break;
        if (!memcmp(d + j, "SCDA", 4)) script(s, d + j + 6, l);
        j += 6 + l;
    }
}
static void records(Scan *s, const uint8_t *d, size_t n) {
    for (size_t i = 0; i + 24 <= n;) {
        if (!memcmp(d + i, "GRUP", 4)) {
            i += 24;
            continue;
        }
        uint32_t size = u32(d + i + 4), flags = u32(d + i + 8);
        if (i + 24 + size > n) break;
        if (flags & 0x40000 && size > 4) {
            uLongf ul = u32(d + i + 24);
            uint8_t *buf = ul < (64u << 20) ? malloc(ul ? ul : 1) : NULL;
            if (buf && uncompress(buf, &ul, d + i + 28, size - 4) == Z_OK) subrecords(s, buf, ul);
            free(buf);
        } else
            subrecords(s, d + i + 24, size);
        i += 24 + size;
    }
}

typedef struct {
    const char *owner;
    int cmds, calls, missing_cmds, missing_calls;
} Owner;
static int by_calls(const void *a, const void *b) {
    const uint32_t *x = a, *y = b;
    return x[1] < y[1] ? 1 : x[1] > y[1] ? -1 : 0;
}
int fme_compat_scan(const char *path, FMECompat *out) {
    registry();
    memset(out, 0, sizeof *out);
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    uint8_t *d = malloc((size_t)n + 1);
    if (!d || fread(d, 1, (size_t)n, f) != (size_t)n) {
        fclose(f);
        free(d);
        return 0;
    }
    fclose(f);
    Scan *s = calloc(1, sizeof *s);
    if (n >= 24 && !memcmp(d, "TES4", 4)) {
        size_t h = 24 + u32(d + 4);
        if (h <= (size_t)n) records(s, d + h, (size_t)n - h);
    }
    free(d);
    Owner own[16] = {{0}};
    int nown = 0;
    static uint32_t miss[0x8000][2];
    int nmiss = 0;
    for (unsigned op = 0x1280; op < 0x8000; op++) {
        uint32_t c = s->calls[op];
        if (!c) continue;
        const char *o =
            reg[op].known ? (reg[op].lang ? "NVSE script language" : reg[op].owner) : "other extender plugins";
        int k = 0;
        while (k < nown && strcmp(own[k].owner, o))
            k++;
        if (k == nown) {
            if (nown == 16) continue;
            own[nown++].owner = o;
        }
        own[k].cmds++;
        own[k].calls += (int)c;
        if (!reg[op].native) {
            own[k].missing_cmds++;
            own[k].missing_calls += (int)c;
            miss[nmiss][0] = op;
            miss[nmiss++][1] = c;
        }
        out->commands++;
        out->calls += (int)c;
    }
    out->scripts = s->scripts;
    out->missing = nmiss;
    for (int k = 0; k < nown; k++)
        out->missing_calls += own[k].missing_calls;
    out->status = !out->commands                        ? FME_COMPAT_PLAIN
                  : !nmiss                              ? FME_COMPAT_OK
                  : out->missing_calls * 4 < out->calls ? FME_COMPAT_PARTIAL
                                                        : FME_COMPAT_NO;
    size_t o = 0;
    char *r = out->report;
    size_t cap = sizeof out->report;
#define P(...)                                                                                                         \
    do {                                                                                                               \
        if (o < cap) o += (size_t)snprintf(r + o, cap - o, __VA_ARGS__);                                               \
        if (o > cap) o = cap;                                                                                          \
    } while (0)
    if (!out->commands)
        P("%d scripts, no script-extender commands: runs as on any game.\n", out->scripts);
    else {
        P("%d scripts call %d script-extender commands (%d calls); %d not available yet (%d calls).\n\n", out->scripts,
          out->commands, out->calls, nmiss, out->missing_calls);
        for (int k = 0; k < nown; k++) {
            P("%s: %d commands, %d calls", own[k].owner, own[k].cmds, own[k].calls);
            if (own[k].missing_cmds)
                P("  (%d commands missing, %d calls)\n", own[k].missing_cmds, own[k].missing_calls);
            else
                P("  (all available)\n");
        }
        if (nmiss) {
            qsort(miss, (size_t)nmiss, sizeof miss[0], by_calls);
            P("\nMost used missing commands:\n");
            int most = getenv("FME_COMPAT_ALL") ? nmiss : 14;   // the whole list for whoever is writing them
            for (int i = 0; i < nmiss && i < most; i++) {
                unsigned op = miss[i][0];
                if (reg[op].known)
                    P("  %s (%s) x%u\n", reg[op].name[0] ? reg[op].name : "(unnamed)", reg[op].owner, miss[i][1]);
                else
                    P("  opcode 0x%04X (unknown plugin) x%u\n", op, miss[i][1]);
            }
        }
    }
    free(s);
    return 1;
}

// what scripts called last run that isn't implemented: "opcode<TAB>name<TAB>owner<TAB>count<TAB>mod" lines for mod (NULL: all)
int fme_compat_last_run(const char *tsv_path, const char *mod, char *report, size_t cap) {
    FILE *f = fopen(tsv_path, "r");
    if (!f) {
        if (cap) *report = 0;
        return 0;
    }
    char line[512];
    size_t o = 0;
    int n = 0;
    report[0] = 0;
    while (fgets(line, sizeof line, f)) {
        char name[128], owner[64], m[256];
        unsigned op, cnt;
        if (sscanf(line, "%x\t%127[^\t]\t%63[^\t]\t%u\t%255[^\n]", &op, name, owner, &cnt, m) != 5) continue;
        if (mod && strcasecmp(mod, m)) continue;
        if (o < cap) o += (size_t)snprintf(report + o, cap - o, "  %s (%s) x%u\n", name, owner, cnt);
        n++;
    }
    fclose(f);
    return n;
}
