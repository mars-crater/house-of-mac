FW = vendor/Recomp-Framework
GAME_EXE = input/HouseParty.exe
APP_NAME = HouseParty
APP_DISPLAY = House Party
BUNDLE_ID = com.mars-crater.house-of-mac
GAME_SRC = game.c
EXTRA_LIBS_FORCE = $(BUILD)/libunityplayer.a $(BUILD)/libgameassembly.a $(BUILD)/libbaselib.a
.DEFAULT_GOAL := boot
include $(FW)/recomp.mk

# GameAssembly's last page is at 0x168377fff. Keep the loader's bounds
# check and the Mach-O zero-fill reservation in agreement.
$(BUILD)/fw/rt.o: $(FW)/runtime/rt.c $(FW_HDR) Makefile
	@mkdir -p $(@D)
	sed -e '/^#define DLL_SEGMENT_SIZE /s/0x4000000/0x8400000/' \
	    -e '/^__asm__(".zerofill __GUESTDLL/s/0x4000000/0x8400000/' $< > $(@D)/rt.c
	$(CC) $(CFLAGS) -c $(@D)/rt.c -o $@

$(eval $(call MODULE_RULES,unityplayer,input/UnityPlayer.dll,gen_unityplayer,--rebase 160000000 --probes unityplayer.probes,))
$(eval $(call MODULE_RULES,baselib,input/baselib.dll,gen_baselib,--rebase 162000000,))
$(eval $(call MODULE_RULES,gameassembly,input/GameAssembly.dll,gen_gameassembly,--rebase 164000000 --probes gameassembly.probes,))
