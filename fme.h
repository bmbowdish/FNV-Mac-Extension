// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Braden Bowdish
// Extender sources (xNVSE, JIP LN NVSE, JohnnyGuitar NVSE) are read to learn what commands do; none of their code is
// copied or translated into this file. See CREDITS.md.
// FME: the Mac port's extension API, a native replacement for NVSE. Plugins are arm64 dylibs in
// <game>/Data/FME/Plugins/. Each exports
//     int fme_plugin_load(const FMEInterface *api);   // nonzero: loaded; 0: the plugin declined
// and may export `const char *fme_plugin_name`. The game is not running yet when fme_plugin_load is called: register
// commands there. Script commands registered here work in scripts, the console and conditions like the game's own.
//
// The game is 32-bit x86 recompiled; its memory is a 4 GiB window. Game pointers are 32-bit guest addresses
// (uint32_t here): g2h turns one into a host pointer, h2g the other way. Game functions are called with call/call_this.
#pragma once
#include <stdint.h>

#define FME_VERSION 1

// parameter types (the game's own IDs, kParamType_* in NVSE terms)
enum {
    FME_PARAM_STRING = 0x00,
    FME_PARAM_INT = 0x01,
    FME_PARAM_FLOAT = 0x02,
    FME_PARAM_INVENTORY_OBJECT = 0x03,
    FME_PARAM_OBJECT_REF = 0x04,
    FME_PARAM_ACTOR_VALUE = 0x05,
    FME_PARAM_ACTOR = 0x06,
    FME_PARAM_AXIS = 0x08,
    FME_PARAM_CELL = 0x09,
    FME_PARAM_QUEST = 0x0E,
    FME_PARAM_FACTION = 0x11,
    FME_PARAM_GLOBAL = 0x13,
    FME_PARAM_TES_OBJECT = 0x15,
    FME_PARAM_ACTOR_BASE = 0x19,
    FME_PARAM_FORM_LIST = 0x25,
    FME_PARAM_ABSENT = 0xff,   // extract_args: an optional argument the script left out
};

typedef struct {
    const char *name;
    uint32_t type;
    int optional;
} FMEParam;

// a running command: the game's execute arguments (guest addresses)
typedef struct FMECall {
    uint32_t params, script_data, this_obj, containing_obj, script, locals, opcode_offset_ptr;
    uint16_t opcode;
    void *cpu;   // the calling thread's CPU (internal)
} FMECall;

// one extracted argument
typedef struct {
    uint32_t type;
    uint32_t u;    // integers, enums, forms (a guest TESForm*), actor values
    float f;       // FME_PARAM_FLOAT
    char s[512];   // FME_PARAM_STRING (and FME_PARAM_AXIS: "X", "Y" or "Z")
    double d;      // FME_PARAM_FLOAT again, at the precision the script holds it (a form id in a variable survives)
} FMEArg;

// return nonzero for success; *result is the command's return value
typedef int (*FMEExecute)(const FMECall *call, double *result);

typedef struct {
    const char *name, *short_name, *description;
    int needs_ref;   // must be called on a reference (ref.Command)
    int nparams;
    const FMEParam *params;   // copied; may be NULL when nparams is 0
    FMEExecute execute;
    uint16_t opcode;   // 0: the next free one in the plugin's range (set_opcode_base)
} FMECommand;

typedef struct FMEInterface {
    uint32_t version;        // FME_VERSION
    uint32_t game_version;   // 0x0104000C = 1.4.0.525
    // commands
    void (*set_opcode_base)(uint16_t base);                // a plugin's own opcode range (as NVSE plugins reserve one)
    uint16_t (*register_command)(const FMECommand *cmd);   // the opcode, 0 on failure
    // reading a command's arguments the way the game does (Script::ParseParameters); nonzero on success
    int (*extract_args)(const FMECall *call, FMEArg *out, int n);
    // the game
    void *(*g2h)(uint32_t guest);
    uint32_t (*h2g)(const void *host);
    uint32_t (*call)(uint32_t addr, int nargs, const uint32_t *args);                           // cdecl or stdcall
    uint32_t (*call_this)(uint32_t addr, uint32_t this_ptr, int nargs, const uint32_t *args);   // thiscall
    uint32_t (*alloc)(uint32_t size);   // game-heap memory (guest address)
    void (*free)(uint32_t p);
    uint32_t (*lookup_form)(uint32_t form_id);   // TESForm* or 0
    void (*console_print)(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
    void (*log)(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
    // nonzero while the running command was typed in the console: print the result then ("Command >> value"),
    // as the game's own commands do
    int (*is_console)(void);
} FMEInterface;
