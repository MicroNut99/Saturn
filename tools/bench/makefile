# The timing build (docs/07): Jo Engine's makefile; the translated code (gen_sat.c from xlat.py --funcs-only) and
# rt_run.c are compiled apart (no LTO) by build.sh and linked in. JO_ENGINE_SRC_DIR / COMPILER_DIR: a Jo Engine copy.
JO_COMPILE_WITH_VIDEO_MODULE = 0
JO_COMPILE_WITH_TGA_MODULE = 0
JO_COMPILE_WITH_AUDIO_MODULE = 0
JO_COMPILE_WITH_3D_MODULE = 0
JO_COMPILE_WITH_EFFECTS_MODULE = 0
JO_COMPILE_WITH_STORYBOARD_MODULE = 0
JO_COMPILE_WITH_DUAL_CPU_MODULE = 0
JO_COMPILE_WITH_RAM_CARD_MODULE = 0
JO_DEBUG = 0
JO_GAME_TITLE = RTYPE LEO SATURN TIMING
JO_GAME_VERSION = V0.001
SRCS = main.c bench_glue.c
CCFLAGS += -ffreestanding $(EXTRA) -I$(V33_DIR) -DV33_SAT $(if $(findstring BENCH_GAME,$(EXTRA)),,-DV33_ICOUNT) -DV33_SS_CONST=0xe000 -Wno-error
include $(COMPILER_DIR)/COMMON/jo_engine_makefile
LIBS := gen_sat.o rt_run.o $(LIBS)
comma := ,
LDFLAGS += -Wl,--defsym,_v33_mem=$(if $(V33_AT),$(V33_AT),0x026f0000) $(if $(SHGEN),-Wl$(comma)--defsym$(comma)_v33_icount=_v33+100 -Wl$(comma)--defsym$(comma)_v33_stop_at=_v33+104 -Wl$(comma)--defsym$(comma)_v33_irq_at=_v33+108 -Wl$(comma)--defsym$(comma)_v33_icount2=_v33+112 -Wl$(comma)--defsym$(comma)_v33_stop_at2=_v33+116 -Wl$(comma)--defsym$(comma)_v33_irq_flag=_v33+81 -Wl$(comma)--defsym$(comma)_gen_ssb=$(if $(findstring V33_EPAGE,$(EXTRA)),_v33_e,_v33_mem+0xe0000) -Wl$(comma)--defsym$(comma)_gen_sbk=$(if $(findstring V33_EPAGE,$(EXTRA)),_v33_mem-_v33_e,-0xe0000)) $(if $(V33_E_AT),-Wl$(comma)--defsym$(comma)_v33_e=$(V33_E_AT))
