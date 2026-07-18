# ---------------------------------------------------------------------------
# TRACKATORICS — Nintendo DS port (BlocksDS)
#
# Build from an MSYS2 / Wonderful shell:   make -C platform/nds
# Shared game logic (src/core, src/ai) is pulled in through the shared/
# junctions — run setup_shared.bat once (or after moving the repo) to
# (re)create them. The BlocksDS default makefile finds sources via `find -L`,
# which follows the junctions, so all objects stay inside build/.
# ---------------------------------------------------------------------------

BLOCKSDS	?= /opt/wonderful/thirdparty/blocksds/core

NAME		:= Trackatorics
GAME_TITLE	:= TRACKATORICS
GAME_SUBTITLE	:= Tram network tactics
GAME_AUTHOR	:= Minse

ifeq ($(wildcard shared/core),)
$(error shared/ junctions missing — run platform/nds/setup_shared.bat once, then retry)
endif

SOURCEDIRS	:= source shared
INCLUDEDIRS	:= include shared

GFXDIRS		:=
# Tracker-module music (maxmod soundbank). Role-named so production swaps are
# a file replace + rebuild: music_menu.* / music_classic.* / music_economy.*
# (mmutil derives the MOD_MUSIC_* ids from the basename, extension-agnostic).
AUDIODIRS	:= audio
NITROFSDIR	:=

LIBDIRS		+= $(BLOCKSDS)/libs/maxmod
LIBS		:= -lmm9 -lnds9 -lm

# Shared core uses C++20 (defaulted comparisons etc.) — same as the desktop
# build. The BlocksDS default makefile appends its own flags after these.
CXXFLAGS	+= -std=gnu++20

include $(BLOCKSDS)/sys/default_makefiles/rom_arm9/Makefile
