# FNV-Mac-Extension

A native script extension for the Apple Silicon Mac port of Fallout: New Vegas
([fnv-mac](https://github.com/bmbowdish/fnv-mac)). FME for short.

Windows mods that need a script extender call into `nvse_1_4.dll` and its plugin DLLs, which cannot be loaded in the
Mac port. This project provides those script commands as native code, so that plugins compiled for the script
extender load as they are. Mods are never modified.

- **Work in progress.** Not every command exists yet.
- **It is not xNVSE, JIP LN NVSE, JohnnyGuitar NVSE or kNVSE**, and contains none of their files. Get those, and every
  mod, from their authors' own download pages.
- **It does nothing on its own.** It is built into the port, which needs your own copy of the game.

## What it covers

- Script commands of xNVSE, JIP LN NVSE and JohnnyGuitar NVSE, written again as native code.
- kNVSE's animation overrides and commands (`fme_knvse.c`): KF files under `Data\Meshes\AnimGroupOverride`
  (plugin, form ID and conditional `_male` / `_female` / `_1stperson` / `_mod1`..`_mod3` folders), its JSON files
  (`folder`, `mod`, `form`, `condition`, `pollCondition`, `priority`, `matchBaseAnimGroup`),
  `kNVSE_overrides.json`, random, `_order_` and up/down variants, the `Script:`, `scriptLine:` and `SoundPath:` text
  keys, the `kNVSE:` movement events, its `kNVSE:InterceptPlayAnimGroup` / `kNVSE:InterceptStopSequence` / `kNVSE:OnActorUpdate` events (a handler's `SetFunctionValue` swaps the group or keeps a sequence; for actors updated on worker threads `OnActorUpdate` comes a little later, on the game's thread), `kNVSE.ini` settings, and its 60 script commands under its own opcodes, so
  mods that check for kNVSE find it (version 46). Seventeen of its engine fixes, each on while its setting is:
  `bFixIdleStrafing`, `bFixBlendAnimMultipliers`, `bFixLoopingReloads`, `bFixReloadStartAllowReloadTweak`,
  `bFixAimUpDownVariants`, `bFixWrongAnimName`, `bFixShortGaitBlend`, `bFixModReloadAnims`,
  `bFixBlendSamePriority`, `bFixEndKeyTimeShorterThanStopTime`, `bFixRootMotionAfterMovement`,
  `bFixAccumRootBlend`, `bFixGaitSwitch`, `bFixMovementMorphKeys`, `bFixNPCLoopingReloads`, and for the player `bFixWeaponStance` and `bFixAttackISTransition`; and its
  blend smoothing (`bBlendSmoothing`, `fBlendSmoothness`, the `noBlendSmoothing` / `noBlend` text keys) with
  `bFixBlendFromPose`, `bFixSpineBlendBug`, `bFixOverlappingBlends` and `bMovementTransitions` (the player's walk and
  run `_start` / `_stop` clips, in the third person view; not NPCs' path arrivals) and `bAimTransitions` (the player's
  `aimis_start` / `aimis_stop` clips), `bFixWeaponParentSwitch` and `bEaseWeaponHolster`; and the `respectEndKey` /
  `respectTextKeys` text keys of first person KFs with `bFixWrongAKeyInRespectEndKeyAnim`, `bFixMissingPrnKey` and
  `bFixWrongPrnKey`; and `bJamAfterShot` (off by default, as in kNVSE); and `bFixWeaponHandBlend` in part (in a blend where an animation holds the weapon with the left hand only, it is blended relative to the left hand or the body instead of the right hand; the `weaponSpace:` text keys), and `bKeepLeftHandOnWeapon` (two-bone IK keeps the left hand on a two-handed weapon during blends). Additive animations (`SetAnimAdditive`,
  `IsAnimAdditive`, `SetAnimAdditiveInterpsWeightMult`). Override KFs and JSON files may also be packed in BSA archives the game opens. Its log levels work as in kNVSE.ini (`iConsoleLogLevel`, `iErrorLogLevel`: 0 off, 1 `kNVSE.log` in the game's folder, 2 that and the console; `bWeaponHandBlendDebugLog` logs which hand holds the weapon in each animation). Its exports for other plugins (`PluginOverrideFormAnimation`, `CopyAnimationsToForm`, `ClearFormAnimations`) are C functions in `fme_knvse.h`, for the plugins reimplemented here: native plugin DLLs don't run. `SetAnimTextKeys` (NVSE array arguments), the bone
  priority commands (`GetAnimInterpPriority`, `SetAnimInterpPriority`, `CopyAnimPriorities`) and its idle and weapon commands (`ForcePlayIdle`, `ForceStopIdle`, `CreateIdleAnimForm`, `EjectWeapon`,
  `ForceFireWeapon`, `CanFireWeapon`, `EraseCurrentAnimAction`) work.
- NVSE's script language: expressions (`let`, arrays, strings, `ForEach`), user-defined functions and lambdas, with
  its own compiler (`fme_compile.c`, `fme_script.c`).
- A co-save next to each save game (`<save>.fme`) for strings, arrays and saved variables.
- A report of which extender commands a plugin's scripts use and which are missing (`fme_compat.c`), shown in the
  port's mod manager.
- An API for native plugins: arm64 dylibs in `<game>/Data/FME/Plugins/`, written against `fme.h` (`sample/` is an
  example).

## Where the behaviour comes from

Each command is written here from its name, opcode, parameter types and its documented and observed behaviour. The
extenders' published sources are read to learn what a command does. **No extender code is copied into this
project.**

- `nvse_cmds.inc` and `plugin_names.txt` hold interface facts only: command names, opcodes and parameter types.
- `fme_nvse_math.c` follows the formulas of Algohol (MIT), in code written here, and carries Algohol's notice.
- `CREDITS.md` lists the sources.

## Building

This repository is a submodule of the port and is built by the port's Makefile through `fme.mk`. The host calls
`fme_reserve`, `fme_init` and `fme_frame` (`fme_host.h`) and adds `hooks.txt` to its own hook list.

| Setting | |
|---|---|
| `FME=0` | Turn the extension off |
| `FME_AUTORUN="step;step"`, `FME_AUTORUN_FILE=file` | Steps run once the game is loaded: `@wait N`, `@t <console line>`, `@script <file>`, `@compare <plugin.esp>`, `@shot`, `@keydown` / `@keyup`, or a plain console line |
| `FME_SHOW_COMPILE`, `FME_SHOW_TRANSLATION`, `FME_ECHO_LOG`, `FME_TRACE_SCRIPT` | Compiler and script tracing |
| `FME_TRACE_KNVSE` | Log which animation each actor gets and how kNVSE's KF files attach |

## Layout

| Path | What it holds |
|---|---|
| `fme.h`, `fme.c`, `fme_host.h` | The plugin API, the core, and what the host port calls |
| `fme_nvse*.c`, `fme_expr.c`, `fme_compile.c`, `fme_script.c` | NVSE's commands, expressions and compiler |
| `fme_jip.c` | JIP LN NVSE and JohnnyGuitar NVSE commands |
| `fme_knvse.c` | kNVSE's animation overrides, commands and events |
| `fme_cosave.c`, `fme_compat.c` | The co-save; which extender commands a mod uses |
| `nvse_cmds.inc`, `plugin_names.txt`, `nvse_table.py`, `tools/` | Command names, opcodes and parameter types, and the tools that list them |
| `hooks.txt`, `cmdtable_patch.txt`, `cmdtable_patch.py`, `fme.mk` | Hooks into the translated game, the bigger script command table, the build fragment |

## License

GPL-3.0-or-later, Copyright (C) 2026 Braden Bowdish. The text is in `LICENSE`. `fme_nvse_math.c` also carries the
MIT notice of Algohol.

This license grants no right in Fallout: New Vegas, its code, data, assets or trademarks. No game file, and no code
generated from the game's executable, is part of this repository.

Fallout, Fallout: New Vegas, Bethesda, Bethesda Softworks and ZeniMax are trademarks or registered trademarks of
ZeniMax Media Inc., a Microsoft company, in the U.S. and/or other countries. The game was developed by Obsidian
Entertainment and published by Bethesda Softworks. GOG is a trademark of GOG sp. z o.o. All other trademarks belong
to their respective holders. This project is not affiliated with or endorsed by any of them.
