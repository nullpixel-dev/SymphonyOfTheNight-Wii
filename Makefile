# SPDX-License-Identifier: GPL-3.0-only
# Symphony of the Night for the Wii.  Run:  sh setup.sh "/path/to/the disc.bin"  once, then  make
# Needs devkitPPC (DEVKITPPC, DEVKITPRO) with libogc and libfat, and Python 3. The output is two files that belong together: build/boot.dol, the
# program, and build/sotn.code, the castle's areas, each built apart and loaded as the game loads it
ifeq ($(strip $(DEVKITPPC)),)
$(error DEVKITPPC is not set)
endif
GEN     := work/gen
ifeq ($(wildcard $(GEN)/native_id.cpp),)
$(error The game is not here yet: run  sh setup.sh "/path/to/the disc.bin"  first)
endif
OUT     := build
P       := $(DEVKITPPC)/bin/powerpc-eabi-
CXX     := $(P)g++
MACHDEP := -DGEKKO -mrvl -mcpu=750 -meabi -mhard-float
INC     := -I. -Imachine -Iruntime -Iwii -I$(DEVKITPRO)/libogc/include -I$(DEVKITPRO)/portlibs/ppc/include
FLAGS   := -std=gnu++20 -g1 -fsigned-char -w $(MACHDEP) -fno-math-errno -fno-trapping-math -fno-stack-protector -fno-strict-aliasing -DNDEBUG -ffunction-sections -fdata-sections $(INC)
LDFLAGS := $(MACHDEP) -Wl,--gc-sections -L$(DEVKITPRO)/libogc/lib/wii -L$(DEVKITPRO)/portlibs/ppc/lib
LIBS    := -lfat -lwiiuse -lbte -logc -lm
ROOM    := 1228800
SRC     := $(wildcard machine/*.cpp) wii/main_psx.cpp wii/gx_psx.cpp wii/mem2.cpp
MAIN    := $(filter-out $(GEN)/apart_%.cpp,$(wildcard $(GEN)/*.cpp))
APART   := $(wildcard $(GEN)/apart_*.cpp)
OBJS    := $(patsubst $(GEN)/%.cpp,$(OUT)/gen/%.o,$(MAIN)) $(patsubst %.cpp,$(OUT)/%.o,$(SRC))
PIECES  := $(patsubst $(GEN)/apart_%.cpp,$(OUT)/piece/%.bin,$(APART))
GCCLIB   = $(shell $(CXX) $(MACHDEP) -print-libgcc-file-name)

all: $(OUT)/sotn.code $(OUT)/boot.dol
# The translated program is made small: the processor's cache is
$(OUT)/gen/%.o: $(GEN)/%.cpp runtime/mips.h
	@mkdir -p $(dir $@) && echo CXX $(notdir $<) && $(CXX) -Os $(FLAGS) -I$(GEN) -c $< -o $@
$(OUT)/piece/%.o: $(GEN)/apart_%.cpp runtime/mips.h
	@mkdir -p $(dir $@) && echo CXX $(notdir $<) && $(CXX) -Os $(FLAGS) -g0 -msdata=none -I$(GEN) -c $< -o $@
$(OUT)/%.o: %.cpp
	@mkdir -p $(dir $@) && echo CXX $(notdir $<) && $(CXX) -O2 $(FLAGS) -MMD -c $< -o $@
$(OUT)/sotn.elf: $(OBJS)
	@echo LINK && $(CXX) $(LDFLAGS) $(OBJS) $(LIBS) -o $@
$(OUT)/room: $(OUT)/sotn.elf
	@$(P)nm $< | awk '$$3 == "g_pieceRoom" {print "0x" $$1}' > $@ && test -s $@
$(OUT)/piece/%.bin: $(OUT)/piece/%.o $(OUT)/room wii/piece.ld
	@$(P)ld -static --defsym=ROOM=$$(cat $(OUT)/room) -T wii/piece.ld --just-symbols=$(OUT)/sotn.elf $< $(GCCLIB) -o $(basename $@).elf && $(P)objcopy -O binary $(basename $@).elf $@
$(OUT)/sotn.code: $(PIECES) $(OUT)/room tools/pack.py
	@python3 tools/pack.py $@ $(GEN) $$(cat $(OUT)/room) $(ROOM) $(PIECES)
$(OUT)/boot.dol: $(OUT)/sotn.elf
	@$(DEVKITPRO)/tools/bin/elf2dol $< $@ && ls -l $@
clean:
	rm -rf $(OUT)
.PHONY: all clean
.PRECIOUS: $(OUT)/piece/%.o
-include $(shell find $(OUT) -name '*.d' 2>/dev/null)
