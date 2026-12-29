#---------------------------------------------------------------------------------
# FirmSync — based on the devkitPro 3DS application template
# (/opt/devkitpro/examples/3ds/templates/application/Makefile, 3ds-examples 20240917).
# Changes: project settings, -std=c99 -Wextra -Werror, version define, optional romfs,
# CFLAGS_EXTRA (e.g. -DFIRMSYNC_UI_DEMO_SCREEN=1 for UI screenshots), gfx/*.t3s textures (tex3ds),
# and the `cia` target (makerom + bannertool from tools/setup-cia-tools.sh).
# Host goals (tests, coverage, mutation, tools) live in tests/host.mk and need no devkitPro.
#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------

HOST_GOALS	:=	test test-% coverage mutation firmcheck venv host-clean check-writers check-writers-selftest audit-strings
ifneq ($(strip $(MAKECMDGOALS)),)
ifeq ($(filter-out $(HOST_GOALS),$(MAKECMDGOALS)),)
FIRMSYNC_HOST_ONLY := 1
else ifneq ($(filter $(HOST_GOALS),$(MAKECMDGOALS)),)
$(error Host goals ($(HOST_GOALS)) and 3DS goals cannot be mixed in one make call)
endif
endif

ifdef FIRMSYNC_HOST_ONLY
include tests/host.mk
else
#---------------------------------------------------------------------------------

ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITARM)/3ds_rules

#---------------------------------------------------------------------------------
# TARGET is the name of the output
# BUILD is the directory where object files & intermediate files will be placed
# SOURCES is a list of directories containing source code
# DATA is a list of directories containing data files
# INCLUDES is a list of directories containing header files
# GRAPHICS is a list of directories containing graphics files
# GFXBUILD is the directory where converted graphics files will be placed
#   If set to $(BUILD), it will statically link in the converted
#   files as if they were data files.
#
# NO_SMDH: if set to anything, no SMDH file is generated.
# ROMFS is the directory which contains the RomFS, relative to the Makefile (Optional)
# APP_TITLE is the name of the app stored in the SMDH file (Optional)
# APP_DESCRIPTION is the description of the app stored in the SMDH file (Optional)
# APP_AUTHOR is the author of the app stored in the SMDH file (Optional)
# ICON is the filename of the icon (.png), relative to the project folder.
#   If not set, it attempts to use one of the following (in this order):
#     - <Project name>.png
#     - icon.png
#     - <libctru folder>/default_icon.png
#---------------------------------------------------------------------------------
TARGET		:=	FirmSync
BUILD		:=	build
# Basenames must be unique across these directories (the template flattens objects into build/).
SOURCES		:=	src src/core lib/cJSON lib/lzma-sdk
DATA		:=	data
INCLUDES	:=	include lib/cJSON lib/lzma-sdk
GRAPHICS	:=	gfx
GFXBUILD	:=	$(BUILD)
ifneq ($(wildcard $(CURDIR)/romfs),)
ROMFS		:=	romfs
endif

# UI fonts: lib/noto-sans/*.ttf -> romfs/fonts/{regular,bold}-<px>.bcfnt (mkbcfnt, built here, never committed), one file per
# pixel size. Keep this list equal to the two size tables in src/core/ui_font.c (tests/test_ui_font.c checks it). mkbcfnt's -s is in points
# at 96 dpi, so a size of N px is -s N*0.75 (docs/FACTS.md). The glyph list comes from tools/gen-font-chars.py.
# 16 and up (16 aside, used by both) are the doubled sizes of the 800 px top screen. tools/crop-fonts.py then cuts the empty part of
# each 1024x1024 sheet.
FONT_PX		:=	8 9 10 11 12 13 14 16 18 20 22 24 28
FONT_DIR	:=	romfs/fonts
FONT_FILES	:=	$(foreach px,$(FONT_PX),$(FONT_DIR)/regular-$(px).bcfnt $(FONT_DIR)/bold-$(px).bcfnt)
FONT_OFL	:=	romfs/OFL-NotoSans.txt
FONT_CHARS	:=	$(BUILD)/font-chars.txt

APP_TITLE	:=	FirmSync
APP_DESCRIPTION	:=	Actualiza Luma3DS y GodMode9
APP_AUTHOR	:=	amt911
ICON		:=	resources/icon.png

# CIA identity (resources/app.rsf). Unique ID picked at random in the homebrew range.
APP_PRODUCT_CODE	:=	CTR-H-FSYN
APP_UNIQUE_ID		:=	0xF5D17

# Version: tools/dkp.sh and CI pass VERSION (git tag without the leading "v"). One leading v or V is stripped here too,
# so a local build at an exact tag (`git describe` -> v1.2.3) is the release build CI makes. A tag part above 65535 is
# not a version (src/core/version.c): the build is then a development build, and a release with such a tag is refused.
VERSION		?=	0.0.0-dev
override VERSION := $(if $(filter v%,$(VERSION)),$(patsubst v%,%,$(VERSION)),$(patsubst V%,%,$(VERSION)))
# FirmSync's own releases (the self-update asks only this repository; never a config.ini key). Forks pass their own.
SELF_REPO	?=	amt911/firmsync

# Checks written with make functions only: no value is ever put inside a quoted shell string, so a quote in it cannot
# break out. fs_strip_chars(text, chars) deletes each listed character from the text; what is left is not allowed.
fs_lower	:=	a b c d e f g h i j k l m n o p q r s t u v w x y z
fs_upper	:=	A B C D E F G H I J K L M N O P Q R S T U V W X Y Z
fs_digits	:=	0 1 2 3 4 5 6 7 8 9
define fs_strip_chars
$(if $(2),$(call fs_strip_chars,$(subst $(firstword $(2)),,$(1)),$(wordlist 2,$(words $(2)),$(2))),$(1))
endef
fs_repo_owner	:=	$(word 1,$(subst /, ,$(SELF_REPO)))
fs_repo_name	:=	$(word 2,$(subst /, ,$(SELF_REPO)))
fs_repo_bad	:=	$(strip \
	$(call fs_strip_chars,$(SELF_REPO),$(fs_lower) $(fs_upper) $(fs_digits) . - _ /) \
	$(if $(filter-out 2,$(words $(subst /, ,$(SELF_REPO)))),count) \
	$(findstring //,$(SELF_REPO)) $(findstring ..,$(SELF_REPO)) $(filter /% %/,$(SELF_REPO)) \
	$(call fs_strip_chars,$(fs_repo_owner),$(fs_lower) $(fs_upper) $(fs_digits) -) \
	$(filter . ..,$(fs_repo_name)))
fs_version_bad	:=	$(strip $(if $(VERSION),,empty) $(if $(word 2,$(VERSION)),blank) $(call fs_strip_chars,$(VERSION),$(fs_lower) $(fs_upper) $(fs_digits) . - _ +))
# The numeric parts for the CIA (0.0.0 when the version is not three plain numbers before any -suffix or +metadata)
fs_vcore	:=	$(subst ., ,$(firstword $(subst -, ,$(firstword $(subst +, ,$(VERSION))))))
fs_vnum_ok1	=	$(call fs_vnum,1)
fs_vnum_ok2	=	$(call fs_vnum,2)
fs_vnum_ok3	=	$(call fs_vnum,3)
fs_vnum		=	$(and $(word $(1),$(fs_vcore)),$(if $(call fs_strip_chars,$(word $(1),$(fs_vcore)),$(fs_digits)),,x))
VERSION_PARTS	:=	$(if $(and $(fs_vnum_ok1),$(fs_vnum_ok2),$(fs_vnum_ok3),$(if $(fs_version_bad),,x)),$(wordlist 1,3,$(fs_vcore)),0 0 0)
VERSION_MAJOR	:=	$(word 1,$(VERSION_PARTS))
VERSION_MINOR	:=	$(word 2,$(VERSION_PARTS))
VERSION_MICRO	:=	$(word 3,$(VERSION_PARTS))

MAKEROM		?=	$(CURDIR)/tools/bin/makerom
BANNERTOOL	?=	$(CURDIR)/tools/bin/bannertool

#---------------------------------------------------------------------------------
# options for code generation
#---------------------------------------------------------------------------------
ARCH	:=	-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft

CFLAGS	:=	-g -std=c99 -Wall -Wextra -Werror -O2 -mword-relocations \
			-ffunction-sections \
			$(ARCH)

# CFLAGS_EXTRA (e.g. -DFIRMSYNC_AUTORUN for emulator smoke runs) only from the make command line:
# an exported shell variable must never change what a normal build produces.
ifeq ($(origin CFLAGS_EXTRA),environment)
$(error CFLAGS_EXTRA comes from the environment; pass it on the make command line instead)
endif
CFLAGS	+=	$(INCLUDE) -D__3DS__ -DZ7_PPMD_SUPPORT -DZ7_EXTRACT_ONLY -DCJSON_NESTING_LIMIT=64 -DFS_SELF_UNIQUE_ID=$(APP_UNIQUE_ID) $(CFLAGS_EXTRA)

CXXFLAGS	:= $(CFLAGS) -fno-rtti -fno-exceptions -std=gnu++11

ASFLAGS	:=	-g $(ARCH)
LDFLAGS	=	-specs=3dsx.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)

# Order matters for static libraries: users first (libcurl.pc, libarchive.pc in the portlibs).
LIBS	:= -lcitro2d -lcitro3d -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -larchive -lbz2 -llzma -llz4 -lzstd -lz -lctru -lm

#---------------------------------------------------------------------------------
# list of directories containing libraries, this must be the top level containing
# include and lib
#---------------------------------------------------------------------------------
LIBDIRS	:= $(PORTLIBS) $(CTRULIB)


#---------------------------------------------------------------------------------
# no real need to edit anything past this point unless you need to add additional
# rules for different file extensions
#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------

export OUTPUT	:=	$(CURDIR)/$(TARGET)
export TOPDIR	:=	$(CURDIR)

export VPATH	:=	$(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) \
			$(foreach dir,$(GRAPHICS),$(CURDIR)/$(dir)) \
			$(foreach dir,$(DATA),$(CURDIR)/$(dir))

export DEPSDIR	:=	$(CURDIR)/$(BUILD)

CFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES		:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
PICAFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.v.pica)))
SHLISTFILES	:=	$(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.shlist)))
GFXFILES	:=	$(foreach dir,$(GRAPHICS),$(notdir $(wildcard $(dir)/*.t3s)))
BINFILES	:=	$(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*)))

#---------------------------------------------------------------------------------
# use CXX for linking C++ projects, CC for standard C
#---------------------------------------------------------------------------------
ifeq ($(strip $(CPPFILES)),)
#---------------------------------------------------------------------------------
	export LD	:=	$(CC)
#---------------------------------------------------------------------------------
else
#---------------------------------------------------------------------------------
	export LD	:=	$(CXX)
#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------

#---------------------------------------------------------------------------------
ifeq ($(GFXBUILD),$(BUILD))
#---------------------------------------------------------------------------------
export T3XFILES :=  $(GFXFILES:.t3s=.t3x)
#---------------------------------------------------------------------------------
else
#---------------------------------------------------------------------------------
export ROMFS_T3XFILES	:=	$(patsubst %.t3s, $(GFXBUILD)/%.t3x, $(GFXFILES))
export T3XHFILES		:=	$(patsubst %.t3s, $(BUILD)/%.h, $(GFXFILES))
#---------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------

export OFILES_SOURCES 	:=	$(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)

export OFILES_BIN	:=	$(addsuffix .o,$(BINFILES)) \
			$(PICAFILES:.v.pica=.shbin.o) $(SHLISTFILES:.shlist=.shbin.o) \
			$(addsuffix .o,$(T3XFILES))

export OFILES := $(OFILES_BIN) $(OFILES_SOURCES)

export HFILES	:=	$(PICAFILES:.v.pica=_shbin.h) $(SHLISTFILES:.shlist=_shbin.h) \
			$(addsuffix .h,$(subst .,_,$(BINFILES))) \
			$(GFXFILES:.t3s=.h)

export INCLUDE	:=	$(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
			$(foreach dir,$(LIBDIRS),-I$(dir)/include) \
			-I$(CURDIR)/$(BUILD)

export LIBPATHS	:=	$(foreach dir,$(LIBDIRS),-L$(dir)/lib)

export _3DSXDEPS	:=	$(if $(NO_SMDH),,$(OUTPUT).smdh)

ifeq ($(strip $(ICON)),)
	icons := $(wildcard *.png)
	ifneq (,$(findstring $(TARGET).png,$(icons)))
		export APP_ICON := $(TOPDIR)/$(TARGET).png
	else
		ifneq (,$(findstring icon.png,$(icons)))
			export APP_ICON := $(TOPDIR)/icon.png
		endif
	endif
else
	export APP_ICON := $(TOPDIR)/$(ICON)
endif

ifeq ($(strip $(NO_SMDH)),)
	export _3DSXFLAGS += --smdh=$(CURDIR)/$(TARGET).smdh
endif

ifneq ($(ROMFS),)
	export _3DSXFLAGS += --romfs=$(CURDIR)/$(ROMFS)
endif

.PHONY: all clean cia

#---------------------------------------------------------------------------------
all: $(BUILD) $(GFXBUILD) $(DEPSDIR) $(ROMFS_T3XFILES) $(T3XHFILES) version-header $(FONT_FILES) $(FONT_OFL)
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

# build/version.h holds FIRMSYNC_VERSION and is rewritten only when VERSION changes, so the
# dependency files rebuild exactly what uses it (a -D define in CFLAGS never triggered a rebuild).
.PHONY: version-header
version-header: export FS_VERSION_VALUE := $(VERSION)
version-header: export FS_SELF_REPO_VALUE := $(SELF_REPO)
version-header: $(BUILD)
	@$(if $(fs_repo_bad),$(error SELF_REPO '$(SELF_REPO)' is not a valid owner/name))
	@$(if $(fs_version_bad),$(error VERSION '$(VERSION)' has characters a version never has))
	@printf '#define FIRMSYNC_VERSION "%s"\n#define FIRMSYNC_SELF_REPO "%s"\n' "$$FS_VERSION_VALUE" "$$FS_SELF_REPO_VALUE" > $(BUILD)/version.h.new
	@cmp -s $(BUILD)/version.h.new $(BUILD)/version.h 2>/dev/null && rm -f $(BUILD)/version.h.new \
		|| mv $(BUILD)/version.h.new $(BUILD)/version.h

$(BUILD):
	@mkdir -p $@

# The glyph list is rewritten only when its content changes, so the fonts rebuild exactly when a new character appears.
.PHONY: FORCE
FORCE:
$(FONT_CHARS): FORCE | $(BUILD)
	@python3 -I -B tools/gen-font-chars.py -o $@.new
	@cmp -s $@.new $@ 2>/dev/null && rm -f $@.new || mv $@.new $@

$(FONT_DIR):
	@mkdir -p $@

# A font is made only from its own TTF and the glyph list; a failed or empty conversion, or one that tools/check-fonts.py
# refuses (a character of the list not baked, the alternate glyph not '?'), leaves no file behind.
$(FONT_DIR)/regular-%.bcfnt: lib/noto-sans/NotoSans-Regular.ttf $(FONT_CHARS) | $(FONT_DIR)
	@echo regular-$*.bcfnt
	@mkbcfnt -s "$$(awk 'BEGIN{printf "%g", $* * 0.75}')" -w $(FONT_CHARS) -o $@ $< >$@.log 2>&1 \
		&& grep -q 'Generated font with [1-9]' $@.log && python3 -I -B tools/crop-fonts.py $@ && python3 -I -B tools/check-fonts.py $(FONT_CHARS) $@ && rm -f $@.log || { cat $@.log >&2; rm -f $@ $@.log; exit 1; }
$(FONT_DIR)/bold-%.bcfnt: lib/noto-sans/NotoSans-Bold.ttf $(FONT_CHARS) | $(FONT_DIR)
	@echo bold-$*.bcfnt
	@mkbcfnt -s "$$(awk 'BEGIN{printf "%g", $* * 0.75}')" -w $(FONT_CHARS) -o $@ $< >$@.log 2>&1 \
		&& grep -q 'Generated font with [1-9]' $@.log && python3 -I -B tools/crop-fonts.py $@ && python3 -I -B tools/check-fonts.py $(FONT_CHARS) $@ && rm -f $@.log || { cat $@.log >&2; rm -f $@ $@.log; exit 1; }

# The font licence travels inside the app, next to the fonts.
$(FONT_OFL): lib/noto-sans/OFL.txt
	@cp $< $@

ifneq ($(GFXBUILD),$(BUILD))
$(GFXBUILD):
	@mkdir -p $@
endif

ifneq ($(DEPSDIR),$(BUILD))
$(DEPSDIR):
	@mkdir -p $@
endif

#---------------------------------------------------------------------------------
clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).3dsx $(OUTPUT).smdh $(TARGET).elf $(TARGET).cia $(GFXBUILD) $(FONT_DIR) $(FONT_OFL)

#---------------------------------------------------------------------------------
# CIA: same ELF as the 3dsx, packed by makerom with a banner and an icon.
#---------------------------------------------------------------------------------
cia: all
	@case "$(CFLAGS_EXTRA)" in *FIRMSYNC_FAKE_AM_REFUSAL*|*FIRMSYNC_AUTORUN*|*FIRMSYNC_TEST_QUERY*|*FIRMSYNC_FAKE_SELF_RELEASE*|*FIRMSYNC_FAKE_LUMA_RELEASE*|*FIRMSYNC_FAKE_CTRNAND_ENV*) \
		echo "make cia: refusing to package a test build (CFLAGS_EXTRA has FIRMSYNC_FAKE_AM_REFUSAL, FIRMSYNC_AUTORUN, FIRMSYNC_TEST_QUERY, FIRMSYNC_FAKE_SELF_RELEASE, FIRMSYNC_FAKE_LUMA_RELEASE or FIRMSYNC_FAKE_CTRNAND_ENV)"; rm -f $(TARGET).cia; exit 1;; esac
	@$(CURDIR)/tools/setup-cia-tools.sh
	@mkdir -p $(BUILD)/romfs-empty
	@$(BANNERTOOL) makebanner -i resources/banner.png -a resources/audio.wav -o $(BUILD)/banner.bnr >/dev/null
	@$(BANNERTOOL) makesmdh -s "$(APP_TITLE)" -l "$(APP_DESCRIPTION)" -p "$(APP_AUTHOR)" \
		-i $(ICON) -o $(BUILD)/icon.icn >/dev/null
	@$(MAKEROM) -f cia -o $(TARGET).cia -elf $(TARGET).elf -rsf resources/app.rsf \
		-icon $(BUILD)/icon.icn -banner $(BUILD)/banner.bnr -exefslogo -target t \
		-major $(VERSION_MAJOR) -minor $(VERSION_MINOR) -micro $(VERSION_MICRO) \
		-DAPP_TITLE="$(APP_TITLE)" -DAPP_PRODUCT_CODE="$(APP_PRODUCT_CODE)" \
		-DAPP_UNIQUE_ID="$(APP_UNIQUE_ID)" \
		-DAPP_ROMFS="$(if $(ROMFS),$(CURDIR)/$(ROMFS),$(CURDIR)/$(BUILD)/romfs-empty)"
	@python3 -I -B tools/check-cia-version.py $(TARGET).cia $(VERSION_MAJOR) $(VERSION_MINOR) $(VERSION_MICRO) \
		|| { rm -f $(TARGET).cia; exit 1; }
	@echo built ... $(TARGET).cia

#---------------------------------------------------------------------------------
$(GFXBUILD)/%.t3x	$(BUILD)/%.h	:	%.t3s
#---------------------------------------------------------------------------------
	@echo $(notdir $<)
	@tex3ds -i $< -H $(BUILD)/$*.h -d $(DEPSDIR)/$*.d -o $(GFXBUILD)/$*.t3x

#---------------------------------------------------------------------------------
else

#---------------------------------------------------------------------------------
# main targets
#---------------------------------------------------------------------------------
$(OUTPUT).3dsx	:	$(OUTPUT).elf $(_3DSXDEPS)

$(OFILES_SOURCES) : $(HFILES)

$(OUTPUT).elf	:	$(OFILES)

#---------------------------------------------------------------------------------
# you need a rule like this for each extension you use as binary data
#---------------------------------------------------------------------------------
%.bin.o	%_bin.h :	%.bin
#---------------------------------------------------------------------------------
	@echo $(notdir $<)
	@$(bin2o)

#---------------------------------------------------------------------------------
# the menu sounds (tools/gen-sounds.py)
%.pcm.o	%_pcm.h :	%.pcm
#---------------------------------------------------------------------------------
	@echo $(notdir $<)
	@$(bin2o)

#---------------------------------------------------------------------------------
.PRECIOUS	:	%.t3x %.shbin
#---------------------------------------------------------------------------------
%.t3x.o	%_t3x.h :	%.t3x
#---------------------------------------------------------------------------------
	$(SILENTMSG) $(notdir $<)
	$(bin2o)

#---------------------------------------------------------------------------------
%.shbin.o %_shbin.h : %.shbin
#---------------------------------------------------------------------------------
	$(SILENTMSG) $(notdir $<)
	$(bin2o)

-include $(DEPSDIR)/*.d

#---------------------------------------------------------------------------------------
endif
#---------------------------------------------------------------------------------------

endif # FIRMSYNC_HOST_ONLY
