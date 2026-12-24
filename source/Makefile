# make GAME=s1 PLAT=pc|arm|3ds
GAME ?= s1
PLAT ?= pc
VERSION ?= v1.0
E := engine
R := $(E)/runner
B := build/$(GAME)-$(PLAT)
include $(GAME)/game.mk
DEFS := -DNDEBUG -DENABLE_RECOMPILED_CODE=1 -DOWN_BACKEND=1 -DINCLUDE_GENERATED_CODE=1 -DGENESIS_BATCHED_PLANES=1 \
 -DGENESIS_CONFIGURED_Z80_STEP=genesis_z80_program_step -DGENESIS_Z80_RECOMP=1 -DSMS_RUNTIME_NO_CALL_BY_ADDRESS=1 \
 -DGENESIS_FAST_RB_DIGEST=1 -DGENESIS_FM_BLOCK_SAMPLES=1 -DGENESIS_HD_JOBS=0 -DGENESIS_FINAL_PIXEL_PIPELINE=1 \
 -DGENESIS_LLE_BUILD=0 -DGENESIS_QA_STOP=0 -DGENESIS_BUILD_PROFILE=\"3ds\" -DGENESIS_EXECUTION_PROFILE=\"native\" \
 -DGENESIS_EXTERNAL_AUDIO=1 -DGENESIS_FAST_SCANLINE=1 $(XDEF) -DPORT_VERSION=\"$(VERSION)\"
INC := -Ihost -I$(GAME)/gen -I$(R) -I$(R)/include -I$(R)/video -I$(R)/audio -I$(R)/external/ymfm/src -I$(R)/external/superzazu \
 -I$(R)/external/clowncommon -I$(E)/recompiler/src -I$(E)/external/m68k-recomp-core/common -I$(E)/external/z80-recomp-core/include \
 -I$(E)/external/shared-cores/sega-psg-core/include -I$(E)/external/shared-cores/recomp-presentation-core/include -I$(E)/components
CSRC := host/host.c host/services.c $(GAME)/spec.c $(GAME_SRC) $(addprefix $(R)/,sim_step.c glue.c fiber_compat.c rb_state.c genesis_stage.c \
 chip_trace.c z80_recomp.c m68k_interp.c audio/event_queue.c audio/mixer.c audio/sn76489.c video/genesis_vdp.c video/genesis_bus.c \
 video/genesis_machine.c external/superzazu/z80.c) $(E)/recompiler/src/m68k_decoder.c $(E)/recompiler/src/rom_parser.c \
 $(wildcard $(E)/external/shared-cores/sega-psg-core/src/*.c)
CXXSRC := $(R)/audio/ym2612_ymfm.cpp $(addprefix $(R)/external/ymfm/src/,ymfm_opn.cpp ymfm_ssg.cpp ymfm_adpcm.cpp ymfm_pcm.cpp)
GEN := $(wildcard $(GAME)/gen/*.c)
GENZ := $(wildcard $(GAME)/genz80/*.c)
ifeq ($(PLAT),pc)
CC := gcc
CXX := g++
CF := -O2 -g
LIBS := -lm -lpthread
OUT := $(B)/game
CSRC += host/main_pc.c
GENOPT := -O1
endif
ifeq ($(PLAT),arm)
CC := arm-linux-gnueabihf-gcc
CXX := arm-linux-gnueabihf-g++
CF := -O2 -g -marm -march=armv6k -mtune=mpcore -mfpu=vfp -mfloat-abi=hard -DGENESIS_FIXED_FIBER_MAP=0x120000 -DGAME_FIBER_STACK_SIZE=0x100000u
LIBS := -lm -static
OUT := $(B)/game
CSRC += host/main_pc.c
GENOPT := -O2
endif
ifeq ($(PLAT),3ds)
include host/3ds.mk
endif
CFLAGS = $(CF) $(DEFS) $(INC) -w
O := $(patsubst %.c,$(B)/%.o,$(CSRC) $(GEN) $(GENZ)) $(patsubst %.cpp,$(B)/%.o,$(CXXSRC))
$(OUT): $(O)
	$(CXX) $(CF) -o $@ $^ $(LIBS) $(LDX)
$(B)/$(GAME)/gen/%.o: $(GAME)/gen/%.c
	@mkdir -p $(@D); $(CC) -std=gnu11 $(CFLAGS) $(GENOPT) -c $< -o $@
$(B)/$(GAME)/genz80/%.o: $(GAME)/genz80/%.c
	@mkdir -p $(@D); $(CC) -std=gnu11 $(CFLAGS) $(GENOPT) -DGENESIS_Z80_DIRECT_RAM=1 -c $< -o $@
$(B)/$(R)/audio/mixer.o: CFLAGS += -Daudio_event_pop=host_mix_pop -Daudio_event_requeue=host_mix_requeue
$(B)/%.o: %.c
	@mkdir -p $(@D); $(CC) -std=gnu11 $(CFLAGS) -MMD -c $< -o $@
$(B)/%.o: %.cpp
	@mkdir -p $(@D); $(CXX) -std=gnu++17 $(CFLAGS) -O3 -c $< -o $@
# the build's date and time name its save states, so this one is always compiled last
$(B)/$(GAME)/spec.o: $(filter-out $(B)/$(GAME)/spec.o,$(O))
$(B)/host/host.o $(B)/host/main_pc.o: host/host.h
-include $(patsubst %.c,$(B)/%.d,$(CSRC))
