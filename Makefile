FW = vendor/Recomp-Framework
GAME_EXE = input/HouseParty.exe
APP_NAME = HouseParty
APP_DISPLAY = House Party
BUNDLE_ID = com.mars-crater.house-of-mac
GAME_SRC = game.c
EXTRA_LIBS_FORCE = $(BUILD)/libunityplayer.a
.DEFAULT_GOAL := boot
include $(FW)/recomp.mk

$(eval $(call MODULE_RULES,unityplayer,input/UnityPlayer.dll,gen_unityplayer,--rebase 160000000,))
