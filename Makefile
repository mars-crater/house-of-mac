FW = vendor/Recomp-Framework
GAME_EXE = input/HouseParty.exe
APP_NAME = HouseParty
APP_DISPLAY = House Party
BUNDLE_ID = com.mars-crater.house-of-mac
GAME_SRC = game.c virtual_query.c gc_threads.c dxvk_crt.c directory.c raw_input.c preferences.c launch.c host_memory.c graphics_defaults.c processor_groups.c
EXTRA_LIBS_FORCE = $(BUILD)/libunityplayer.a $(BUILD)/libgameassembly.a $(BUILD)/libbaselib.a
EXTRA_LIBS_FORCE += $(BUILD)/libdxgi.a $(BUILD)/libd3d11.a
EXTRA_LIBS_FORCE += $(BUILD)/libvuplexwebviewwindows.a
DXVK_DIR = build/dxvk/apple/x64
.DEFAULT_GOAL := boot
include $(FW)/recomp.mk
APP_FLAGS += --resource $(DXVK_DIR)/dxgi.dll --resource $(DXVK_DIR)/d3d11.dll \
             --resource $(dir $(GAME_EXE))HouseParty_Data/Plugins/x86_64/VuplexWebViewWindows.dll=vuplexwebviewwindows.dll
$(BUILD)/fw/boot.o: CFLAGS += -Dmain=framework_main
$(BUILD)/fw/boot.o: Makefile

$(BUILD)/fw/cocoa.o: $(FW)/runtime/cocoa.m $(FW_HDR) tools/native-fullscreen.patch
	@mkdir -p $(@D)
	cp $< $(@D)/cocoa.m
	patch -s $(@D)/cocoa.m < tools/native-fullscreen.patch
	$(CC) $(CFLAGS) -fobjc-arc -c $(@D)/cocoa.m -o $@

$(BUILD)/fw/vulkan.o: $(FW)/runtime/vulkan.c $(FW_HDR) tools/vulkan-instance-lifetime.patch
	@mkdir -p $(@D)
	cp $< $(@D)/vulkan.c
	patch -s $(@D)/vulkan.c < tools/vulkan-instance-lifetime.patch
	$(CC) $(CFLAGS) -c $(@D)/vulkan.c -o $@

$(BUILD)/fw/display.o: $(FW)/runtime/display.c $(FW_HDR) tools/software-display.patch
	@mkdir -p $(@D)
	cp $< $(@D)/display.c
	patch -s $(@D)/display.c < tools/software-display.patch
	$(CC) $(CFLAGS) -c $(@D)/display.c -o $@

$(BUILD)/fw/files.o: $(FW)/runtime/files.c $(FW_HDR) tools/system-fonts.patch
	@mkdir -p $(@D)
	cp $< $(@D)/files.c
	patch -s $(@D)/files.c < tools/system-fonts.patch
	$(CC) $(CFLAGS) -c $(@D)/files.c -o $@

$(BUILD)/fw/kernel32.o: CFLAGS += -DI_kernel32_dll_VirtualQuery=framework_virtual_query
$(BUILD)/fw/kernel32.o: CFLAGS += -DI_kernel32_dll_GlobalMemoryStatusEx=framework_memory_ex -DI_kernel32_dll_GlobalMemoryStatus=framework_memory
$(BUILD)/fw/kernel32.o: $(FW)/runtime/kernel32.c $(FW_HDR) Makefile tools/guest-decommit.patch
	@mkdir -p $(@D)
	cp $< $(@D)/kernel32.c
	patch -s $(@D)/kernel32.c < tools/guest-decommit.patch
	$(CC) $(CFLAGS) -c $(@D)/kernel32.c -o $@
$(BUILD)/fw/kernel32.o: CFLAGS += -DI_kernel32_dll_RaiseException=framework_raise_exception
$(BUILD)/fw/teb.o: CFLAGS += -Dteb_init=framework_teb_init
$(BUILD)/fw/teb.o: Makefile
$(BUILD)/fw/system.o: CFLAGS += $(foreach fn,RegOpenKeyExW RegCloseKey RegSetValueExA RegQueryValueExA RegQueryValueExW,-DI_advapi32_dll_$(fn)=framework_$(fn))
$(BUILD)/fw/system.o: Makefile
$(BUILD)/fw/window.o: $(FW)/runtime/window.c $(FW_HDR) Makefile tools/startup-window.patch
	@mkdir -p $(@D)
	awk '/^void win_from_cocoa\(/ { sub("win_from_cocoa","framework_win_from_cocoa") } \
	    /post\(w->tid, h, down \? \(sys \? WM_SYSKEYDOWN/ { hook=$$0; sub("post\\(w->tid, ", "raw_key(", hook); \
	    print "extern void raw_key(uint64_t, uint32_t, uint64_t, uint64_t);"; print hook } { print }' $< > $(@D)/window.c
	patch -s $(@D)/window.c < tools/startup-window.patch
	$(CC) $(CFLAGS) -c $(@D)/window.c -o $@
# Explicit SteamInternal_* parameters are marshalled C strings in IL2CPP's
# heap. Keep version_string's image-only check for speculative vtable probes.
$(BUILD)/fw/steam.o: $(FW)/runtime/steam.c $(FW_HDR) Makefile tools/steam-dlc.patch
	@mkdir -p $(@D)
	sed -e 's/^static int to_windows(/int to_windows(/' \
	    -e '/^void I_steam_api64_dll_SteamInternal_CreateInterface(/,/^}/s/version_string(A0)/PTR(A0)/' \
	    -e '/^void I_steam_api64_dll_SteamInternal_FindOrCreateUserInterface(/,/^}/s/version_string(A1)/PTR(A1)/' $< > $(@D)/steam.c
	patch -s $(@D)/steam.c < tools/steam-dlc.patch
	$(CC) $(CFLAGS) -c $(@D)/steam.c -o $@
$(BUILD)/fw/handles.o: CFLAGS += -DI_kernel32_dll_WaitForSingleObjectEx=framework_wait_ex -DI_kernel32_dll_SuspendThread=framework_suspend -DI_kernel32_dll_ResumeThread=framework_resume
$(BUILD)/fw/handles.o: $(FW)/runtime/handles.c $(FW_HDR) Makefile tools/thread-completion.patch
	@mkdir -p $(@D)
	cp $< $(@D)/handles.c
	patch -s $(@D)/handles.c < tools/thread-completion.patch
	$(CC) $(CFLAGS) -c $(@D)/handles.c -o $@
$(BUILD)/fw/cxxeh.o: worker_abort.c $(FW)/runtime/cxxeh.c $(FW_HDR)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c worker_abort.c -o $@
$(BUILD)/fw/handles.o: CFLAGS += -DI_kernel32_dll_WaitForSingleObject=framework_wait_single -DI_kernel32_dll_WaitForMultipleObjects=framework_wait_multiple -DI_kernel32_dll_WaitForMultipleObjectsEx=framework_wait_multiple_ex
$(BUILD)/fw/kernel32.o: CFLAGS += -DI_kernel32_dll_Sleep=framework_sleep
$(BUILD)/fw/kernel32.o: CFLAGS += -DI_kernel32_dll_EnterCriticalSection=framework_enter_cs
$(BUILD)/fw/handles.o: CFLAGS += -DI_kernel32_dll_AcquireSRWLockShared=framework_lock_shared -DI_kernel32_dll_AcquireSRWLockExclusive=framework_lock_exclusive

# GameAssembly's last page is at 0x168377fff. Keep the loader's bounds
# check and the Mach-O zero-fill reservation in agreement.
$(BUILD)/fw/rt.o: $(FW)/runtime/rt.c $(FW_HDR) Makefile tools/module-lookup-cache.patch
	@mkdir -p $(@D)
	sed -e '/^#define DLL_SEGMENT_SIZE /s/0x4000000/0x8400000/' \
	    -e '/^__asm__(".zerofill __GUESTDLL/s/0x4000000/0x8400000/' $< > $(@D)/rt.c
	patch -s $(@D)/rt.c < tools/module-lookup-cache.patch
	$(CC) $(CFLAGS) -c $(@D)/rt.c -o $@

$(eval $(call MODULE_RULES,unityplayer,input/UnityPlayer.dll,gen_unityplayer,--rebase 160000000 --probes unityplayer.probes,))
gen-unityplayer: TRANSLATE = $(PYTHON) tools/recomp_unity.py
$(BUILD)/gen_unityplayer/code_0000.o: GEN_CFLAGS += -include tools/unity-video-neon.h
$(BUILD)/gen_unityplayer/code_0000.o: tools/unity-video-neon.h
$(BUILD)/gen_unityplayer/code_0149.o: GEN_CFLAGS += -include tools/unity-raster-jump.h
$(BUILD)/gen_unityplayer/code_0149.o: tools/unity-raster-jump.h
$(eval $(call MODULE_RULES,baselib,input/baselib.dll,gen_baselib,--rebase 162000000,))
$(eval $(call MODULE_RULES,gameassembly,input/GameAssembly.dll,gen_gameassembly,--rebase 164000000 --probes gameassembly.probes,))
$(eval $(call MODULE_RULES,dxgi,$(DXVK_DIR)/dxgi.dll,build/dxvk/apple/gen_dxgi,--rebase 162100000,))
$(eval $(call MODULE_RULES,d3d11,$(DXVK_DIR)/d3d11.dll,build/dxvk/apple/gen_d3d11,--rebase 162700000,))
$(eval $(call MODULE_RULES,vuplexwebviewwindows,input/HouseParty_Data/Plugins/x86_64/VuplexWebViewWindows.dll,gen_vuplex,--rebase 163000000,))

$(BUILD)/device-probe: build/dxvk/probe-gen/code_0000.c build/dxvk/probe-gen/tables.c $(RT_OBJ) $(GAME_OBJ) $(BUILD)/fw/boot.o $(BUILD)/libdxgi.a $(BUILD)/libd3d11.a
	$(CC) $(GEN_CFLAGS) $(LDFLAGS) -Wl,-sectcreate,__TEXT,__info_plist,$(FW)/runtime/boot-Info.plist \
	    $(filter-out %.a,$^) -Wl,-force_load,$(BUILD)/libdxgi.a -Wl,-force_load,$(BUILD)/libd3d11.a -o $@
