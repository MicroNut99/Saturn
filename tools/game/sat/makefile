# The game build (docs/18): Jo Engine's makefile; the translated code (shgen.py's) and the runtime are built apart by
# build.sh and linked in; the link script is Jo's with the cart section added (build.sh writes game.linker).
JO_COMPILE_WITH_VIDEO_MODULE = 0
JO_COMPILE_WITH_TGA_MODULE = 0
JO_COMPILE_WITH_AUDIO_MODULE = 0
JO_COMPILE_WITH_3D_MODULE = 0
JO_COMPILE_WITH_EFFECTS_MODULE = 0
JO_COMPILE_WITH_STORYBOARD_MODULE = 0
JO_COMPILE_WITH_DUAL_CPU_MODULE = 1
JO_COMPILE_WITH_RAM_CARD_MODULE = 0
JO_DEBUG = 0
# (Jo's VDP1 command buffers are not used - the slave writes VDP1 itself: 64, not 1,000, gives RAM-H back, docs/22)
JO_VDP1_MAX_COMMANDS = 64
JO_GAME_TITLE = RTYPE LEO SATURN
JO_GAME_VERSION = V0.001
SRCS = main.c glue.c m92m.c satconv.c snd.c save.c menu.c pgs.c
CCFLAGS += -ffreestanding $(EXTRA) -I$(V33_DIR) -I$(PIC_DIR) -DV33_SAT -DV33_EPAGE -DV33_SS_CONST=0xe000 -DV33_HBITS=13 -DSC_NO_OWN_TABLES -DSC_PROF -DSC_NO_CRAM -DSC_VERIFY '-DSC_BUS_LOCK()=gm_abus_lock()' '-DSC_BUS_UNLOCK()=gm_abus_unlock()' -DSC_NAME_PUT=gm_name_put -DSC_YIELD=gm_yield -DSC_LAZY_LINES '-DSC_NC(p)=((uint32_t)(p)|0x20000000u)' -Wno-error '-DSC_PURGE(p,n)=SC_ROW_FRESH(p,n)' '-DSC_ROW_FRESH(p,n)=do{for(uint32_t a_=(uint32_t)(p)&0x1ffffff0u,e_=(uint32_t)(p)+(n);a_<e_;a_+=16)*(volatile uint32_t*)(0x40000000u|a_)=0;}while(0)'
include $(COMPILER_DIR)/COMMON/jo_engine_makefile
LIBS := gen_sat.o $(LIBS)
comma := ,
LDFLAGS += -Wl,--defsym,_v33_mem=0x00200000 -Wl,--defsym,_v33_irq_flag=_v33+81 -Wl,--defsym,_v33_unwind=_v33+82 -Wl,--defsym,_gen_ssb=_v33_e -Wl,--defsym,_gen_sbk=_v33_mem-_v33_e
LDFLAGS += $(filter -g,$(EXTRA))                 # (docs/46: -g in EXTRA reaches the LTO link too - the profile by source line)
