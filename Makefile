
# ============================================================
# PULSE - Native PS4 Music Player
# OpenOrbis PS4 Toolchain
# ============================================================

# Application metadata
TITLE       := Pulse
VERSION     := 1.00
TITLE_ID    := BREW00083
CONTENT_ID  := IV0000-BREW00083_00-HELLOWORLD000000

# Toolchain
TOOLCHAIN   := $(OO_PS4_TOOLCHAIN)

# Project directories
PROJDIR     := src
COMMONDIR   := $(TOOLCHAIN)/samples/_common
BUILDDIR    := build
INTDIR      := $(BUILDDIR)/obj

# Source files
CFILES      := $(shell find $(PROJDIR) -type f -name '*.c' 2>/dev/null)
CPPFILES    := $(shell find $(PROJDIR) -type f -name '*.cpp' 2>/dev/null)

OBJS        := $(patsubst $(PROJDIR)/%.c,$(INTDIR)/%.o,$(CFILES)) \
               $(patsubst $(PROJDIR)/%.cpp,$(INTDIR)/%.o,$(CPPFILES))

# Assets and modules
ASSETS      := $(wildcard assets/**/*)
LIBMODULES  := $(wildcard sce_module/*)

# Libraries
LIBS        := -lc -lkernel -lc++ -lSceUserService -lSceVideoOut -lSceAudioOut -lScePad -lSceSysmodule -lSceAvPlayer -lSceFreeType -lSDL2 -lSDL2_image

# Compiler flags
TARGET      := --target=x86_64-pc-freebsd12-elf

CFLAGS      := $(TARGET) -fPIC -funwind-tables -c \
               $(EXTRAFLAGS) \
               -I$(COMMONDIR) \
               -isysroot $(TOOLCHAIN) \
               -isystem $(TOOLCHAIN)/include \
                -Iinclude \
                -Ithird_party/minimp3 \
                -I$(TOOLCHAIN)/include/freetype
CXXFLAGS    := $(CFLAGS) \
               -isystem $(TOOLCHAIN)/include/c++/v1

# Linker flags
LDFLAGS     := -m elf_x86_64 -pie \
               --script $(TOOLCHAIN)/link.x \
               --eh-frame-hdr \
               -L$(TOOLCHAIN)/lib \
               $(LIBS) \
               $(TOOLCHAIN)/lib/crt1.o

# Output files
ELF         := $(BUILDDIR)/pulse.elf
OELF        := $(BUILDDIR)/pulse.oelf

# Desktop preview
DESKTOP_BUILDDIR := $(BUILDDIR)/desktop
DESKTOP_INTDIR   := $(DESKTOP_BUILDDIR)/obj
DESKTOP_ELF      := $(DESKTOP_BUILDDIR)/pulse
DESKTOP_CC       ?= cc
DESKTOP_CXX      ?= c++
DESKTOP_CFLAGS   ?= -O2
DESKTOP_CXXFLAGS ?= -O2 -std=c++17
DESKTOP_CPPFLAGS := -DPULSE_DESKTOP -Iinclude -Ithird_party/minimp3 $(shell pkg-config --cflags sdl2 SDL2_image freetype2)
DESKTOP_LDLIBS   := $(shell pkg-config --libs sdl2 SDL2_image freetype2)
DESKTOP_OBJS     := $(patsubst $(PROJDIR)/%.c,$(DESKTOP_INTDIR)/%.o,$(CFILES)) \
                    $(patsubst $(PROJDIR)/%.cpp,$(DESKTOP_INTDIR)/%.o,$(CPPFILES))

# Platform detection
UNAME_S     := $(shell uname -s)

ifeq ($(UNAME_S),Linux)
    CC      := clang
    CCX     := clang++
    LD      := ld.lld
    CDIR    := linux
endif

ifeq ($(UNAME_S),Darwin)
    CC      := /usr/local/opt/llvm/bin/clang
    CCX     := /usr/local/opt/llvm/bin/clang++
    LD      := /usr/local/opt/llvm/bin/ld.lld
    CDIR    := macos
endif

# Create build directories
$(shell mkdir -p $(INTDIR))

# ============================================================
# Build targets
# ============================================================

.PHONY: all clean dirs desktop run-desktop

all: $(CONTENT_ID).pkg

dirs:
	mkdir -p $(INTDIR)

desktop: $(DESKTOP_ELF)

run-desktop: $(DESKTOP_ELF)
	./$(DESKTOP_ELF)

# Compile C
$(INTDIR)/%.o: $(PROJDIR)/%.c | dirs
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -o $@ $<

# Compile C++
$(INTDIR)/%.o: $(PROJDIR)/%.cpp | dirs
	@mkdir -p $(dir $@)
	$(CCX) $(CXXFLAGS) -o $@ $<

# Compile desktop preview
$(DESKTOP_INTDIR)/%.o: $(PROJDIR)/%.c
	@mkdir -p $(dir $@)
	$(DESKTOP_CC) $(DESKTOP_CPPFLAGS) $(DESKTOP_CFLAGS) -c -o $@ $<

$(DESKTOP_INTDIR)/%.o: $(PROJDIR)/%.cpp
	@mkdir -p $(dir $@)
	$(DESKTOP_CXX) $(DESKTOP_CPPFLAGS) $(DESKTOP_CXXFLAGS) -c -o $@ $<

$(DESKTOP_ELF): $(DESKTOP_OBJS)
	$(DESKTOP_CXX) $(DESKTOP_CXXFLAGS) -o $@ $^ $(DESKTOP_LDLIBS)

# Link ELF
$(ELF): $(OBJS)
	$(LD) $(OBJS) -o $@ $(LDFLAGS)

# Generate PS4 executable
$(OELF): $(ELF)
	$(TOOLCHAIN)/bin/$(CDIR)/create-fself \
		-in=$< \
		-out=$@ \
		--eboot "eboot.bin" \
		--paid 0x3800000000000011

# Generate eboot.bin
eboot.bin: $(OELF)
	@echo "Pulse eboot.bin generated."

# Build package metadata
sce_sys/param.sfo: Makefile
	$(TOOLCHAIN)/bin/$(CDIR)/PkgTool.Core sfo_new $@
	$(TOOLCHAIN)/bin/$(CDIR)/PkgTool.Core sfo_setentry $@ APP_TYPE --type Integer --maxsize 4 --value 1
	$(TOOLCHAIN)/bin/$(CDIR)/PkgTool.Core sfo_setentry $@ APP_VER --type Utf8 --maxsize 8 --value '$(VERSION)'
	$(TOOLCHAIN)/bin/$(CDIR)/PkgTool.Core sfo_setentry $@ ATTRIBUTE --type Integer --maxsize 4 --value 0
	$(TOOLCHAIN)/bin/$(CDIR)/PkgTool.Core sfo_setentry $@ CATEGORY --type Utf8 --maxsize 4 --value 'gd'
	$(TOOLCHAIN)/bin/$(CDIR)/PkgTool.Core sfo_setentry $@ CONTENT_ID --type Utf8 --maxsize 48 --value '$(CONTENT_ID)'
	$(TOOLCHAIN)/bin/$(CDIR)/PkgTool.Core sfo_setentry $@ DOWNLOAD_DATA_SIZE --type Integer --maxsize 4 --value 0
	$(TOOLCHAIN)/bin/$(CDIR)/PkgTool.Core sfo_setentry $@ SYSTEM_VER --type Integer --maxsize 4 --value 0
	$(TOOLCHAIN)/bin/$(CDIR)/PkgTool.Core sfo_setentry $@ TITLE --type Utf8 --maxsize 128 --value '$(TITLE)'
	$(TOOLCHAIN)/bin/$(CDIR)/PkgTool.Core sfo_setentry $@ TITLE_ID --type Utf8 --maxsize 12 --value '$(TITLE_ID)'
	$(TOOLCHAIN)/bin/$(CDIR)/PkgTool.Core sfo_setentry $@ VERSION --type Utf8 --maxsize 8 --value '$(VERSION)'

# Generate GP4
pkg.gp4: eboot.bin sce_sys/about/right.sprx sce_sys/param.sfo sce_sys/icon0.png $(LIBMODULES) $(ASSETS)
	$(TOOLCHAIN)/bin/$(CDIR)/create-gp4 \
		-out $@ \
		--content-id=$(CONTENT_ID) \
		--files "$^"

# Build PKG
$(CONTENT_ID).pkg: pkg.gp4
	$(TOOLCHAIN)/bin/$(CDIR)/PkgTool.Core pkg_build $< .

# ============================================================
# Cleanup
# ============================================================

clean:
	rm -rf $(BUILDDIR)
	rm -f $(CONTENT_ID).pkg pkg.gp4 eboot.bin