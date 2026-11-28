#---------------------------------------------------------------------------------
# PS3 CHATGPT - Fase 1
#
# Native PSL1GHT (C) homebrew, cross-compiled for the PS3 PPU and packaged as an
# installable NPDRM .pkg.
#
# Required environment:
#   PS3DEV  - toolchain root (ppu-* compilers, host signing tools)
#   PSL1GHT - PSL1GHT root (usually the same directory)
#---------------------------------------------------------------------------------

ifneq ($(strip $(PSL1GHT)),)
else ifneq ($(strip $(PS3DEV)),)
export PSL1GHT := $(PS3DEV)
else
$(error "Set PSL1GHT (and PS3DEV) to your ps3dev installation")
endif

#---------------------------------------------------------------------------------
# Application / package identity
#---------------------------------------------------------------------------------
TARGET    := PS3-CHATGPT-TEST
TITLE     := PS3 CHATGPT - Fase 1
APPID     := CHATGPT01
CONTENTID := UP0001-$(APPID)_00-0000000000000000
ICON0     := data/ICON0.PNG
SFOXML    := data/sfo.xml
BUILDDIR  := build
PKGFILES  := package_files

#---------------------------------------------------------------------------------
# Sources
#---------------------------------------------------------------------------------
OFILES := source/main.o source/fb.o source/input.o

#---------------------------------------------------------------------------------
# Code generation
#---------------------------------------------------------------------------------
CFLAGS  = -O2 -g -Wall -Wextra -std=gnu99 -mcpu=cell $(MACHDEP) $(LIBPSL1GHT_INC) -I$(PS3DEV)/portlibs/ppu/include -I$(PS3DEV)/portlibs/ppu/include/freetype2
LDFLAGS = $(MACHDEP) $(LIBPSL1GHT_LIB) -L$(PS3DEV)/portlibs/ppu/lib -Wl,-Map,$(TARGET).map

LIBS := -lfreetype -lz -lgcm_sys -lrsx -lsysutil -lio -lrt -llv2 -lm

include $(PSL1GHT)/ppu_rules

# Link through the PPU gcc driver. Without this an `LD` inherited from the
# environment (e.g. the host linker) would be used and fail to link PPU objects.
export LD := $(CC)

.PHONY: all pkg dist clean

# `make` builds the installable package directly.
all: pkg

pkg: $(TARGET).pkg

#---------------------------------------------------------------------------------
# Collect the deliverables.
#
#   dist/PS3-CHATGPT-TEST.pkg         npdrm-finalised package (HEN / CFW)
#   dist/PS3-CHATGPT-TEST-debug.pkg   plain package (RPCS3 / debug installs)
#---------------------------------------------------------------------------------
dist: pkg
	@mkdir -p dist
	@cp -f $(TARGET).gnpdrm.pkg dist/PS3-CHATGPT-TEST.pkg
	@cp -f $(TARGET).pkg dist/PS3-CHATGPT-TEST-debug.pkg
	@cd dist && sha256sum *.pkg > SHA256SUMS.txt
	@ls -l dist

clean:
	@rm -rf $(BUILDDIR) dist $(TARGET).elf $(TARGET).self $(TARGET).fake.self \
	        $(TARGET).pkg $(TARGET).gnpdrm.pkg $(TARGET).map source/*.o source/*.d
