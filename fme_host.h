// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Braden Bowdish
// FNV-Mac-Extension: what the host port calls. (fme.h is the other side: the API for native plugins.)
#pragma once
#include "cpu32.h"
void fme_reserve(void);                 // before rt_init, after the renderer's own setup: reserves the command table
void fme_init(void);                    // after rt_init: registers the commands and loads native plugins
void fme_frame(CPU *c);                 // once per frame, from the host's hook on Main::OnIdle_PollControls (0x86f390)
extern void (*fme_on_autoload)(void);   // optional: called when the autorun's "@latest" starts loading a save
