// kNVSE's exports for other plugins, reimplemented (fme_knvse.c). kNVSE.dll exports these three for NVSE plugins
// (GetProcAddress on kNVSE.dll); the plugins reimplemented in this extension call these instead. Forms and scripts are
// guest pointers (TESForm *, Script *), as in the DLL's.
#pragma once
#include <stdint.h>

// PluginOverrideFormAnimation: the KF file, or the KF files directly in a folder (a path under Data\Meshes), override
// the form's animations (an actor, a weapon, a race...), in first or third person. enable 0 turns that path off again.
// condition_script: a user function that returns whether the override applies (0: always); poll_condition: asked
// again while the animation plays, not only when it starts.
void fme_knvse_override_form_animation(uint32_t form, const char *path, int first_person, int enable, uint32_t condition_script,
                                       int poll_condition);
// CopyAnimationsToForm: every override on from_form also on to_form. 1 when there was one to copy.
int fme_knvse_copy_animations_to_form(uint32_t from_form, uint32_t to_form);
// ClearFormAnimations: every override on the form removed. 1 when it had one.
int fme_knvse_clear_form_animations(uint32_t form);
