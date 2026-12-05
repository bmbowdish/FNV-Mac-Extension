# SPDX-License-Identifier: GPL-3.0-or-later
# FNV-Mac-Extension: build fragment for the host port's Makefile.
#   -include extension/fme.mk      (before Recomp-Framework's win32.mk; FME_DIR defaults to "extension")
# The host then adds $(FME_SRC) to GAME_SRC, $(FME_HOOKS) to its hook list, $(FME_CODE_PATCH) as CODE_PATCH and
# $(FME_CFLAGS) to CFLAGS, and calls fme_reserve / fme_init / fme_frame (fme_host.h).
FME_DIR ?= extension
FME_SRC = $(addprefix $(FME_DIR)/,fme.c fme_nvse.c fme_nvse_forms.c fme_nvse_game.c fme_nvse_math.c fme_nvse_script.c fme_nvse_refs.c fme_nvse_input.c fme_nvse_strings.c fme_nvse_ui.c fme_nvse_arrays.c fme_nvse_controls.c fme_script.c fme_compat.c fme_expr.c fme_compile.c fme_jip.c fme_knvse.c fme_cosave.c)
FME_HOOKS = $(FME_DIR)/hooks.txt
# the script command table moved to a bigger one (fme.c); made by cmdtable_patch.py
FME_CODE_PATCH = $(FME_DIR)/cmdtable_patch.txt
FME_CFLAGS = -DWITH_FME -I$(FME_DIR)

# the known extender plugins' command names (plugin_names.txt) as a C string
$(FME_DIR)/plugin_names.inc: $(FME_DIR)/plugin_names.txt
	sed 's/\\/\\\\/g; s/"/\\"/g; s/.*/"&\\n"/' $< > $@
$(FME_SRC): $(FME_DIR)/plugin_names.inc
# the object that includes it (the host builds objects under build/game/): rebuilt when the names change
build/game/$(FME_DIR)/fme_compat.o: $(FME_DIR)/plugin_names.inc

# sample native plugin: build/fme_sample.dylib, for <game>/Data/FME/Plugins/
fme-sample: build/fme_sample.dylib
build/fme_sample.dylib: $(FME_DIR)/sample/sample.c $(FME_DIR)/fme.h
	mkdir -p build && cc -O2 -arch arm64 -mmacosx-version-min=14.0 -dynamiclib $< -o $@
