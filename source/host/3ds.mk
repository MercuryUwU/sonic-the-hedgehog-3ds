DEVKITPRO ?= /opt/devkitpro
MAKEROM ?= makerom
BANNERTOOL ?= bannertool
P3 := $(DEVKITPRO)/devkitARM/bin/arm-none-eabi-
CC := $(P3)gcc
CXX := $(P3)g++
CF := -O2 -g -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft -mword-relocations -ffunction-sections -fdata-sections \
 -fno-strict-aliasing -D__3DS__ -DGSTAGE_FINE_PERIOD=64u -DGENESIS_FIXED_FIBER_MAP=0x120000 -DGAME_FIBER_STACK_SIZE=0x100000u
INC += -I$(DEVKITPRO)/libctru/include -I$(DEVKITPRO)/portlibs/3ds/include
CSRC += host/main_3ds.c
GENOPT ?= -O2 -g0
LIBS := -specs=3dsx.specs -L$(DEVKITPRO)/libctru/lib -L$(DEVKITPRO)/portlibs/3ds/lib -lcitro2d -lcitro3d -lctru -lm -Wl,--gc-sections
NAME := $(B)/$(PORT_NAME)
OUT := $(NAME).elf
all: $(NAME).cia $(NAME).3dsx
$(NAME).smdh: $(GAME)/meta/icon.png
	$(BANNERTOOL) makesmdh -s "$(PORT_TITLE)" -l "$(PORT_TITLE) for 3DS $(VERSION) - native port" -p "$(VERSION)" -i $< -f visible,allow3d,recordusage -o $@
$(NAME).bnr: $(GAME)/meta/banner.png $(GAME)/meta/banner.wav
	$(BANNERTOOL) makebanner -i $(GAME)/meta/banner.png -a $(GAME)/meta/banner.wav -o $@
$(NAME).rsf: host/app.rsf.in
	sed 's/@TITLE@/$(PORT_TITLE)/;s/@CODE@/$(PORT_CODE)/;s/@UID@/$(PORT_UID)/' $< > $@
$(NAME).cia: $(OUT) $(NAME).smdh $(NAME).bnr $(NAME).rsf
	$(MAKEROM) -f cia -o $@ -elf $(OUT) -rsf $(NAME).rsf -icon $(NAME).smdh -banner $(NAME).bnr -exefslogo -target t
$(NAME).3dsx: $(OUT) $(NAME).smdh
	$(DEVKITPRO)/tools/bin/3dsxtool $< $@ --smdh=$(NAME).smdh
