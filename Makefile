# FiiO Echo Nano custom firmware: patches the official V3.0.0 image you supply.
#
#   make                 build out/NANOV300.IMG from NANOV300.IMG (stock) + patches/ + src/
#   make FW=path/to/NANOV300.IMG   stock image somewhere else
#   make DATE=20261205   build date (default 20261201, one day after stock V3.0.0)
#   make NANOFI_DISPLAY_PREVIEW=1   opt-in timeout and brightness settings
#   make NANOFI_SIGNATURE=1        opt-in Signature startup resources
#   make REFRESH_LOG=0    omit media-library diagnostic logging
#   make GAPLOG=1        gapless diagnostics: write CFWGAP.TXT (make clean first when switching)
#   make NANOFI_BRAND=1 OUT=out/nanoFi.IMG   opt-in nanoFi About label
#   make recovery        unmodified stock code dated 20261202 -> out/recovery/NANOV300.IMG
#   make check           is the input the expected stock image?
#   make info / verify / diff / clean

FW      ?= NANOV300.IMG
OUT     ?= out/NANOV300.IMG
DATE    ?= 20261201
PY      := python3
FWTOOL  := $(PY) tools/rknano_fw.py

PATCHES := $(sort $(wildcard patches/*.patch))
ifeq ($(NANOFI_BRAND),1)
ABOUT_PATCH := branding/about.patch
ifeq ($(NANOFI_VISUALIZERS),1)
ABOUT_PATCH := branding/about-visualizers.patch out/gen/about-rows.patch branding/essential12-labels.patch out/gen/about-build.patch
endif
PATCHES := $(filter-out patches/about_version.patch,$(PATCHES)) $(ABOUT_PATCH)
endif
ifeq ($(NANOFI_DISPLAY_PREVIEW),1)
PATCHES += display/timeout.patch display/contrast-init.patch
ifeq ($(NANOFI_PEQ_PREVIEW),1)
DISPLAY_TAIL := display/peq-menu-tail.patch
endif
DISPLAY_GEN := $(patsubst display/%.S,out/gen/display-%.patch,$(sort $(wildcard display/*.S)))
endif
ifeq ($(NANOFI_SIGNATURE),1)
SIGNATURE_GEN := out/gen/signature-sequence.patch $(patsubst branding/%.S,out/gen/%.patch,$(wildcard branding/signature-poweroff-*.S)) \
	branding/startup-theme-menu.patch $(patsubst branding/%.S,out/gen/%.patch,$(wildcard branding/startup-theme-*.S))
endif
ifeq ($(NANOFI_CONTROLS_PREVIEW),1)
PATCHES += controls/play-select.patch
CONTROLS_GEN := out/gen/power-back.patch out/gen/power-home.patch out/gen/power-home-hook.patch
endif
ifeq ($(NANOFI_MD_PREVIEW),1)
MD_GEN := out/gen/md-stock-peaks.patch out/gen/md-render-route.patch out/gen/md-visible.patch out/gen/md-visible-call.patch
ifeq ($(NANOFI_VISUALIZERS),1)
MD_GEN += out/gen/md-render-viz.patch out/gen/md-next-hook.patch out/gen/visualizer-route.patch out/gen/visualizer-branch.patch
else ifeq ($(NANOFI_CONTROLS_PREVIEW),1)
MD_GEN += out/gen/md-render-controls.patch out/gen/md-next-hook.patch
else
MD_GEN += out/gen/md-render.patch
endif
endif
ASM     := $(sort $(wildcard patches/*.S))
GEN     := $(ASM:patches/%.S=out/gen/%.patch)
SRC     := $(wildcard src/*.c src/*.S src/*.h src/*.ld)
BLOB    := out/gen/cfw_blob.patch out/gen/cfw_hooks.patch
PLAYSRC := $(wildcard play/*.c play/*.S play/*.h play/*.ld play/*.txt) src/fw.h src/libc.c
PLAY    := out/gen/play_blob.patch out/gen/play_hooks.patch
REFRESH_LOG ?= 1
GAPLOG  ?= 0
NANOFI_VISUALIZERS ?= 0
ifeq ($(NANOFI_VISUALIZERS),1)
ifneq ($(NANOFI_MD_PREVIEW) $(NANOFI_PRESET_OVERLAY) $(GAPLOG),1 1 0)
$(error NANOFI_VISUALIZERS=1 requires MD and named PEQ enabled with GAPLOG=0)
endif
endif
NANOPEQ_MODE ?= 0
NANOFI_PEQ_TRACE ?= 0
# Third startup slot. The Walkman label needs the personal-use Retro Boot Duo package.
STARTUP_CUSTOM ?= nanoFi_Retro_Boot_Duo.zip
NANOFI_PEQ_PREVIEW ?= 0
NANOFI_PRESET_OVERLAY ?= 0
ifeq ($(NANOFI_PRESET_OVERLAY),1)
ifneq ($(NANOFI_PEQ_PREVIEW),1)
$(error NANOFI_PRESET_OVERLAY=1 requires NANOFI_PEQ_PREVIEW=1)
endif
PRESET_OVERLAY := out/gen/eq-overlay.patch
PRESET_HEADER := out/gen/eq-overlay.h
PRESET_MENU := $(patsubst preset/%.S,out/gen/%.patch,$(wildcard preset/graphic-*.S)) preset/slot-menu.patch preset/keep-selection-on-update.patch out/gen/identity-restore.patch $(patsubst preset/%.S,out/gen/%.patch,$(wildcard preset/catalog-*.S)) out/gen/text-swap.patch
ifeq ($(NANOFI_DISPLAY_PREVIEW),1)
PRESET_MENU += out/gen/preset-confirm-display.patch
DISPLAY_TAIL :=
else
PRESET_MENU += out/gen/preset-confirm.patch
endif
endif
ifeq ($(NANOFI_PEQ_PREVIEW),1)
ifneq ($(NANOPEQ_MODE),4)
$(error NANOFI_PEQ_PREVIEW=1 requires NANOPEQ_MODE=4)
endif
PATCHES += preset/preview-label.patch
NANOPEQ_PROFILE ?= preset/preview-profile.json
else
NANOPEQ_PROFILE ?= tools/peq_profile.json
endif

# Settings backup/restore sources are retained while the preview is isolated.
ifeq ($(NANOFI_SETTINGS_PREVIEW),1)
$(info Settings backup/restore preview is temporarily disabled)
endif

ifeq ($(filter grouped-target,$(.FEATURES)),)
$(error GNU make 4.3 or newer needed (on macOS: brew install make, then run gmake))
endif
ifeq ($(shell command -v arm-none-eabi-gcc),)
$(warning arm-none-eabi-gcc not found - see docs/nanitecfw-reference.md "Build")
endif

.PHONY: all build recovery check verify info diff help clean
.PHONY: playback-settings about-build-version

all: build

out/gen/about-rows.patch: branding/about-rows.S tools/asm2patch.sh patches/fw.inc
	@mkdir -p out/gen
	tools/asm2patch.sh $< $@

out/gen/about-build.patch: about-build-version
	@mkdir -p out/gen
	@revision=$$(git rev-parse --short=7 HEAD) && printf '32:0307e5c4:u"Build: %s"\n' "$$revision" > "$@"

help:
	@sed -n 's/^#   //p' Makefile

check:
	$(FWTOOL) check $(FW)

build: check $(filter out/gen/about-build.patch out/gen/about-rows.patch,$(ABOUT_PATCH)) $(GEN) $(BLOB) $(PLAY) $(DISPLAY_GEN) $(PRESET_OVERLAY) $(PRESET_MENU) $(CONTROLS_GEN) $(SIGNATURE_GEN) $(MD_GEN)
	@mkdir -p $(dir $(OUT))
ifeq ($(NANOFI_SIGNATURE),1)
	@set -eu; tmp=$$(mktemp -d "$(dir $(OUT)).signature.XXXXXX"); \
	  trap 'rm -rf -- "$$tmp"' EXIT; \
	  $(FWTOOL) patch "$(FW)" "$$tmp/base.IMG" --date "$(DATE)" $(addprefix @,$(PATCHES) $(GEN) $(BLOB) $(PLAY) $(DISPLAY_GEN) $(DISPLAY_TAIL) $(PRESET_OVERLAY) $(PRESET_MENU) $(CONTROLS_GEN) $(SIGNATURE_GEN) $(MD_GEN)); \
	  PYTHONDONTWRITEBYTECODE=1 $(PY) tools/boot_resources.py "$$tmp/base.IMG" branding/oled/signature-source.zip "$$tmp/signature.IMG" --sequence --classic "$(FW)" --custom "$(STARTUP_CUSTOM)"; \
	  mv "$$tmp/signature.IMG" "$(OUT)"
else
	$(FWTOOL) patch $(FW) $(OUT) --date $(DATE) $(addprefix @,$(PATCHES) $(GEN) $(BLOB) $(PLAY) $(DISPLAY_GEN) $(DISPLAY_TAIL) $(PRESET_OVERLAY) $(PRESET_MENU) $(CONTROLS_GEN) $(SIGNATURE_GEN) $(MD_GEN))
endif
	$(FWTOOL) crc $(OUT)

# C code run from RAM during the library refresh; syms.inc exports its symbols to patches/*.S
out/gen/refresh-settings: playback-settings
	@mkdir -p out/gen
	@printf '%s\n' '$(REFRESH_LOG)' | cmp -s - $@ || printf '%s\n' '$(REFRESH_LOG)' > $@

$(BLOB) out/gen/syms.inc &: $(SRC) src/hooks.txt tools/build_blob.sh tools/hooks.py out/gen/refresh-settings
	REFRESH_LOG=$(REFRESH_LOG) tools/build_blob.sh out/gen $(FW)

# resident playback module (gapless), firmware module 35; play_syms.inc for patches/*.S
out/gen/play-settings: playback-settings
	@mkdir -p out/gen
	@printf '%s\n' '$(NANOFI_VISUALIZERS) $(GAPLOG) $(NANOPEQ_MODE) $(NANOPEQ_PROFILE) $(NANOFI_PEQ_PREVIEW) $(NANOFI_PRESET_OVERLAY) $(NANOFI_PEQ_TRACE)' | cmp -s - $@ || printf '%s\n' '$(NANOFI_VISUALIZERS) $(GAPLOG) $(NANOPEQ_MODE) $(NANOPEQ_PROFILE) $(NANOFI_PEQ_PREVIEW) $(NANOFI_PRESET_OVERLAY)' > $@

$(PLAY) out/gen/play_syms.inc &: $(PLAYSRC) play/hooks.txt tools/build_play.sh tools/hooks.py tools/peq_profile.py $(NANOPEQ_PROFILE) out/gen/play-settings $(PRESET_HEADER) $(if $(filter 1,$(NANOFI_VISUALIZERS)),out/gen/visualizer_faces.h)
	NANOFI_PEQ_TRACE=$(NANOFI_PEQ_TRACE) NANOFI_VISUALIZERS=$(NANOFI_VISUALIZERS) GAPLOG=$(GAPLOG) NANOPEQ_MODE=$(NANOPEQ_MODE) NANOPEQ_PROFILE="$(NANOPEQ_PROFILE)" NANOFI_PEQ_PREVIEW=$(NANOFI_PEQ_PREVIEW) NANOFI_PRESET_OVERLAY=$(NANOFI_PRESET_OVERLAY) tools/build_play.sh out/gen $(FW)

out/gen/eq-overlay.patch out/gen/eq-overlay.h &: $(wildcard preset/*.c preset/*.h) preset/overlay.ld src/libc.c src/fw.h play/gl.h tools/build_preset_overlay.sh $(FW)
	tools/build_preset_overlay.sh out/gen "$(FW)"

# stock code, new date: the loader boots the newest valid copy, so the original
# image would not replace a newer custom build
ifeq ($(origin DATE),file)
recovery: DATE := 20261202
endif
recovery: check
	@mkdir -p out/recovery
	$(FWTOOL) patch $(FW) out/recovery/NANOV300.IMG --date $(DATE)
	$(FWTOOL) crc out/recovery/NANOV300.IMG

out/gen/md-visible.patch out/gen/md-visible-call.patch: out/gen/%.patch: studio/%.S patches/fw.inc tools/asm2patch.sh
	tools/asm2patch.sh $< $@

out/gen/md-render-route.patch: studio/md-render-route.S patches/fw.inc tools/asm2patch.sh
	tools/asm2patch.sh $< $@

out/gen/md-next-hook.patch: controls/md-next-hook.S patches/fw.inc tools/asm2patch.sh
	tools/asm2patch.sh $< $@

out/gen/md-render-viz.patch: studio/md_render.c src/fw.h tools/build_md_render.sh
	bash tools/build_md_render.sh $@ 0 1

out/gen/visualizer-route.patch out/gen/visualizer-branch.patch: out/gen/%.patch: studio/%.S out/gen/play_syms.inc patches/fw.inc tools/asm2patch.sh
	tools/asm2patch.sh $< $@ -Iout/gen

out/gen/md-render-controls.patch: studio/md_render.c src/fw.h tools/build_md_render.sh
	bash tools/build_md_render.sh $@ 1

out/gen/md-render.patch: studio/md_render.c src/fw.h tools/build_md_render.sh
	bash tools/build_md_render.sh $@

out/gen/md-stock-peaks.patch: studio/md_stock_peaks.S patches/fw.inc tools/asm2patch.sh
	tools/asm2patch.sh $< $@

out/gen/text-swap.patch: preset/text-swap.S patches/fw.inc tools/asm2patch.sh
	tools/asm2patch.sh $< $@

out/gen/graphic-%.patch: preset/graphic-%.S patches/fw.inc tools/asm2patch.sh
	tools/asm2patch.sh $< $@

out/gen/catalog-%.patch: preset/catalog-%.S $(PRESET_HEADER) patches/fw.inc tools/asm2patch.sh
	tools/asm2patch.sh $< $@

out/gen/preset-confirm.patch: preset/menu-confirm.S $(PRESET_HEADER) patches/fw.inc tools/asm2patch.sh
	tools/asm2patch.sh $< $@

out/gen/preset-confirm-display.patch: preset/menu-confirm.S $(PRESET_HEADER) patches/fw.inc tools/asm2patch.sh
	EQ_DISPLAY_PREVIEW=1 tools/asm2patch.sh $< $@

out/gen/identity-restore.patch: preset/identity-restore.S patches/fw.inc tools/asm2patch.sh
	tools/asm2patch.sh $< $@

out/gen/signature-sequence.patch $(patsubst branding/%.S,out/gen/%.patch,$(wildcard branding/signature-poweroff-*.S)) out/gen/startup-theme-restore.patch out/gen/startup-theme-get.patch out/gen/startup-theme-set.patch out/gen/startup-theme-boot.patch: out/gen/%.patch: branding/%.S patches/fw.inc tools/asm2patch.sh
	tools/asm2patch.sh $< $@

out/gen/power-home.patch out/gen/power-home-hook.patch: out/gen/%.patch: controls/%.S patches/fw.inc tools/asm2patch.sh
	tools/asm2patch.sh $< $@

out/gen/power-back.patch: controls/power_back.S patches/fw.inc tools/asm2patch.sh
	tools/asm2patch.sh $< $@

out/gen/settings-overlay.patch: settings/backup.c play/gl.h src/fw.h tools/build_settings_overlay.sh tools/rknano_fw.py $(FW)
	bash tools/build_settings_overlay.sh $@ $(FW)

out/gen/backup-menu-action.patch out/gen/backup-menu-guard.patch out/gen/backup-menu-route.patch: out/gen/%.patch: settings/%.S patches/fw.inc tools/asm2patch.sh
	tools/asm2patch.sh $< $@

out/gen/display-%.patch: display/%.S patches/fw.inc tools/asm2patch.sh
	tools/asm2patch.sh $< $@

out/gen/%.patch: patches/%.S patches/fw.inc out/gen/syms.inc out/gen/play_syms.inc $(PRESET_HEADER) tools/asm2patch.sh
	NANOFI_PEQ_PREVIEW=$(NANOFI_PEQ_PREVIEW) NANOFI_PRESET_OVERLAY=$(NANOFI_PRESET_OVERLAY) tools/asm2patch.sh $< $@

verify:
	$(FWTOOL) crc $(OUT)

info:
	$(FWTOOL) info $(FW)

# byte ranges that differ from stock
diff:
	@cmp -l $(FW) $(OUT) | awk 'NR==1||$$1!=p+1{if(NR>1)printf "-0x%x\n",p-1;printf "0x%x",$$1-1}{p=$$1}END{if(NR)printf "-0x%x\n",p-1}'

clean:
	rm -rf out

out/gen/visualizer_faces.h: tools/visualizer_faces.py branding/oled/nanofi_needle_vu_r7.h
	@mkdir -p out/gen
	$(PY) $^ $@
