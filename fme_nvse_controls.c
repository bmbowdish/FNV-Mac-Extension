// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Braden Bowdish
// Extender sources (xNVSE) are read to learn what commands do; none of their code is copied or translated into this
// file. See CREDITS.md.
// NVSE's per-mod player controls: DisablePlayerControlsAlt(Ex), EnablePlayerControlsAlt(Ex) and
// GetPlayerControlsDisabledAlt(Ex). Each mod has its own set of disabled controls; a control is off while any mod has
// it off, so one mod enabling its controls again does not undo another's.
// The seven controls the game's own DisablePlayerControls knows are added to the game's check of the player's flags
// (PlayerCharacter::GetControlFlag, 0x5a03f0: hooks.txt). The nine NVSE adds each have a place in the game where the
// control is looked at (hooks.txt): attacking, entering VATS, jumping, aiming or blocking, running, sleeping,
// waiting, fast travel and reloading.
// Mods are told apart by their load order index (NVSE: by file name). Cleared when a save loads.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "rt32.h"
#include "fme.h"

const FMEInterface *fme_api(void);
static const FMEInterface *fx;

enum {
    PC_MOVEMENT = 1 << 0,   // the game's own seven, in the order of the player's flag byte (+0x680)
    PC_LOOKING = 1 << 1,
    PC_PIPBOY = 1 << 2,
    PC_FIGHTING = 1 << 3,
    PC_POV = 1 << 4,
    PC_ROLLOVER = 1 << 5,
    PC_SNEAKING = 1 << 6,
    PC_VANILLA = 0x7f,
    PC_DEFAULT_OFF = PC_MOVEMENT | PC_PIPBOY | PC_FIGHTING | PC_POV,   // what a bare DisablePlayerControls turns off
    PC_ATTACKING = 1 << 7,                                             // NVSE's
    PC_VATS = 1 << 8,
    PC_JUMPING = 1 << 9,
    PC_AIMING = 1 << 10,   // aiming, blocking and zooming
    PC_RUNNING = 1 << 11,
    PC_SLEEP = 1 << 12,
    PC_WAIT = 1 << 13,
    PC_FASTTRAVEL = 1 << 14,
    PC_RELOAD = 1 << 15,
    PC_ALL = 0xffff,
};
enum { HOW_CALLING_MOD, HOW_ANY_MOD, HOW_ANY_MOD_OR_GAME, HOW_GAME_ONLY };

#define FNV_PLAYER 0x011dea3cu
#define PLAYER_PROCESS(p) rds32((p) + 0x68)      // Actor::baseProcess
#define PLAYER_MOVER(p) rds32((p) + 0x190)       // Actor::actorMover
#define PLAYER_THIRD_PERSON(p) ((p) + 0x64c)     // bool
#define PLAYER_GAME_FLAGS(p) rds8((p) + 0x680)   // what the game's DisablePlayerControls set
#define PLAYER_NODE(p) rds32((p) + 0x694)
#define FNV_HUD_VISIBILITY 0x00771700u     // HUDMainMenu::UpdateVisibilityState(state) (cdecl)
#define FNV_WANTS_WEAPON_OUT 0x008a6840u   // Actor::SetWantsWeaponOut(bool) (thiscall)
#define FNV_UPDATE_CAMERA 0x0094ae40u      // PlayerCharacter::UpdateCamera(bool, bool) (thiscall)
#define FNV_ZOOM_HEIGHT 0x011e0768u        // float: third person zoom height
#define FNV_MOVER_SET_FLAGS 0x009ea3e0u    // ActorMover::SetMovementFlags(flags) (thiscall)
#define FNV_AIM_WEAPON 0x008bb650u         // Actor::AimWeapon(bool, bool, bool) (thiscall)
#define FNV_SET_BLOCKING 0x00894cc0u       // Actor::SetBlocking(bool) (thiscall)
enum { HUD_RECALCULATE = 1, HUD_CONTROLS_DISABLED = 0xc };
enum { VT_MOVER_FLAGS = 8, VT_PROCESS_WEAPON_OUT = 0x115 };   // virtual function indices
enum { MOVE_SNEAKING = 0x400 };

// every control any mod has off: the hooks read this
uint32_t fme_pc_off;
static uint32_t off_by_mod[256];

static uint32_t virtual_fn(uint32_t obj, int index) {
    return rds32(rds32(obj) + 4u * (uint32_t)index);
}
static void hud_state(uint32_t state) {
    fx->call(FNV_HUD_VISIBILITY, 1, &state);
}

// What turning controls off does at once, for the ones that were on until now (neither a mod nor the game had them
// off): the HUD follows, a drawn weapon is put away, the camera goes to first person, sneaking, aiming and blocking end.
static void turned_off(uint32_t flags) {
    uint32_t player = rds32(FNV_PLAYER);
    if (!player) return;
    uint32_t now = flags & ~(fme_pc_off | PLAYER_GAME_FLAGS(player));
    if (!now) return;
    hud_state(now & PC_MOVEMENT ? HUD_CONTROLS_DISABLED : HUD_RECALCULATE);
    if (now & PC_FIGHTING) {
        uint32_t a[1] = {0};
        fx->call_this(FNV_WANTS_WEAPON_OUT, player, 1, a);
    }
    if (now & PC_POV) {
        wrs8(PLAYER_THIRD_PERSON(player), 0);
        if (PLAYER_NODE(player)) {
            uint32_t a[2] = {0, 0};
            fx->call_this(FNV_UPDATE_CAMERA, player, 2, a);
        } else {
            wrsf(FNV_ZOOM_HEIGHT, 0);
        }
    }
    if ((now & PC_SNEAKING) && PLAYER_MOVER(player)) {
        uint32_t mover = PLAYER_MOVER(player);
        uint32_t a[1] = {fx->call_this(virtual_fn(mover, VT_MOVER_FLAGS), mover, 0, NULL) & ~(uint32_t)MOVE_SNEAKING};
        fx->call_this(FNV_MOVER_SET_FLAGS, mover, 1, a);
    }
    if (now & PC_AIMING) {
        uint32_t a[3] = {0, 0, 0};
        fx->call_this(FNV_AIM_WEAPON, player, 3, a);
        fx->call_this(FNV_SET_BLOCKING, player, 1, a);
    }
}
// and turning them on again: the HUD comes back when movement does, unless the game itself still has it off
static void turned_on(uint32_t flags) {
    uint32_t player = rds32(FNV_PLAYER);
    if (!player) return;
    uint32_t now = flags & fme_pc_off & ~(uint32_t)PLAYER_GAME_FLAGS(player);
    if (now & PC_MOVEMENT) hud_state(HUD_RECALCULATE);
}

static void disable_for(unsigned mod, uint32_t flags) {
    turned_off(flags & ~off_by_mod[mod]);
    off_by_mod[mod] |= flags;
    fme_pc_off |= flags;
}
static void enable_for(unsigned mod, uint32_t flags) {
    if (!off_by_mod[mod]) return;
    turned_on(off_by_mod[mod]);   // NVSE passes everything the mod had off here, not only what is being enabled
    off_by_mod[mod] &= ~flags;
    fme_pc_off = 0;
    for (unsigned i = 0; i < 256; i++)
        fme_pc_off |= off_by_mod[i];
}
static int is_off(int how, unsigned mod, uint32_t flags) {
    uint32_t player = rds32(FNV_PLAYER), game = player ? PLAYER_GAME_FLAGS(player) : 0;
    switch (how) {
    case HOW_CALLING_MOD: return (off_by_mod[mod] & flags) != 0;
    case HOW_ANY_MOD: return (fme_pc_off & flags) != 0;
    case HOW_ANY_MOD_OR_GAME: return ((fme_pc_off | game) & flags) != 0;
    case HOW_GAME_ONLY: return (game & flags) != 0;
    }
    return 0;
}
// a save loads (fme_nvse_game.c): nobody has anything off
void fme_pc_reset(void) {
    memset(off_by_mod, 0, sizeof off_by_mod);
    fme_pc_off = 0;
}
// hooks.txt, where an attack input is taken: swallowed while attacking is off, but not when the weapon is holstered
// (the same input draws it)
int fme_pc_swallow_attack(void) {
    if (!(fme_pc_off & PC_ATTACKING)) return 0;
    if (!fx) fx = fme_api();
    uint32_t player = rds32(FNV_PLAYER), process = player ? PLAYER_PROCESS(player) : 0;
    return process && (fx->call_this(virtual_fn(process, VT_PROCESS_WEAPON_OUT), process, 0, NULL) & 0xff);
}

static unsigned calling_mod(const FMECall *c) {
    return c->script ? (uint8_t)(rds32(c->script + 0xc) >> 24) : 0xff;
}
// The arguments of the game's DisablePlayerControls, in its order (movement, Pip-Boy, fighting, POV, looking, rollover
// text, sneaking), to flags. As NVSE does it, each value is shifted to its control's bit as it is: 1 turns that control
// on, and a larger value reaches the bits above it.
static uint32_t flags_of(const FMEArg *a, const uint32_t *defaults) {
    static const uint8_t shift[7] = {0, 2, 3, 4, 1, 5, 6};
    uint32_t f = 0;
    for (int i = 0; i < 7; i++)
        f |= (a[i].type != FME_PARAM_ABSENT ? a[i].u : defaults[i]) << shift[i];
    return f;
}
#define ARGS(n)                                                                                                        \
    FMEArg a[8];                                                                                                       \
    memset(a, 0, sizeof a);                                                                                            \
    for (int i_ = 0; i_ < 8; i_++)                                                                                     \
        a[i_].type = FME_PARAM_ABSENT;                                                                                 \
    *r = 0;                                                                                                            \
    if (!fx->extract_args(c, a, n)) return 1

static int c_disable(const FMECall *c, double *r) {
    static const uint32_t defaults[7] = {1, 1, 1, 1, 0, 0, 0};
    ARGS(7);
    uint32_t flags = flags_of(a, defaults);
    if (flags) disable_for(calling_mod(c), flags);
    return 1;
}
static int c_enable(const FMECall *c, double *r) {
    static const uint32_t defaults[7] = {1, 1, 1, 1, 1, 1, 1};
    ARGS(7);
    uint32_t flags = flags_of(a, defaults);
    if (flags) enable_for(calling_mod(c), flags);
    return 1;
}
static int c_disable_ex(const FMECall *c, double *r) {
    ARGS(1);
    disable_for(calling_mod(c), a[0].type != FME_PARAM_ABSENT ? a[0].u : PC_DEFAULT_OFF);
    return 1;
}
static int c_enable_ex(const FMECall *c, double *r) {
    ARGS(1);
    enable_for(calling_mod(c), a[0].type != FME_PARAM_ABSENT ? a[0].u : PC_ALL);
    return 1;
}
static int c_get(const FMECall *c, double *r) {
    static const uint32_t defaults[7] = {1, 1, 1, 1, 1, 1, 1};
    ARGS(8);
    int how = a[0].type != FME_PARAM_ABSENT ? (int)a[0].u : HOW_CALLING_MOD;
    *r = is_off(how, calling_mod(c), flags_of(a + 1, defaults));
    return 1;
}
static int c_get_ex(const FMECall *c, double *r) {
    ARGS(2);
    int how = a[0].type != FME_PARAM_ABSENT ? (int)a[0].u : HOW_CALLING_MOD;
    *r = is_off(how, calling_mod(c), a[1].type != FME_PARAM_ABSENT ? a[1].u : PC_ALL);
    return 1;
}

FMEExecute nvse_controls_lookup(const char *name) {
    fx = fme_api();
    static const struct {
        const char *n;
        FMEExecute f;
    } t[] = {
        {"DisablePlayerControlsAlt", c_disable},    {"EnablePlayerControlsAlt", c_enable},
        {"GetPlayerControlsDisabledAlt", c_get},    {"DisablePlayerControlsAltEx", c_disable_ex},
        {"EnablePlayerControlsAltEx", c_enable_ex}, {"GetPlayerControlsDisabledAltEx", c_get_ex},
    };
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++)
        if (!strcasecmp(t[i].n, name)) return t[i].f;
    return NULL;
}
