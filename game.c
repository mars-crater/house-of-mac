#include "game.h"
#include "rt.h"
#include <string.h>
#include <dlfcn.h>
#include <execinfo.h>
#include <sys/stat.h>

int house_cloth_cancelled(uint64_t token, uint64_t sp) {
    uint64_t source = rd64(token);
    if (!source || __atomic_load_n((int32_t *)PTR(source + 0x20), __ATOMIC_ACQUIRE) < 2)
        return 0;
    uint64_t process = rd64(sp + 0x30);
    if (!process) {
        rt_log("[cloth] invalid null process during async cancellation\n");
        abort();
    }
    // Same fenced write as ResultCode.SetCancel, before the original
    // RuntimeBuildAsync cleanup. Its catch does not use the exception object.
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    wr32(process + 0x58, 3);
    rt_log("[cloth] canceled async build\n");
    return 1;
}

void house_scene_loaded(CPU *c) {
    if (!getenv("HOUSEPARTY_TRACE_SCENES")) return;
    CPU saved = *c;
    uint64_t handle = (uint32_t)c->rcx;
    // Pinned UnityEngine.SceneManagement.Scene.GetPathInternal(int).
    uint64_t string = guest_call(c, 0x166ce39c0ull, 1, &handle);
    *c = saved;
    char *path = string ? w16_to_utf8(PTR(string + 20)) : NULL;
    rt_log("[scene] loaded %s (handle %u)\n", path ? path : "(unknown)", (unsigned)handle);
    free(path);
}

// Use the Steam client's native restart decision for the port. The other
// SteamAPI entry points continue through the framework's Steam bridge.
static void *steam_export(const char *name) {
    const char *path = rt_game_env("STEAM_API");
    static void *lib;
    if (!lib && path) lib = dlopen(path, RTLD_LOCAL | RTLD_NOW);
    return lib ? dlsym(lib, name) : NULL;
}

void I_steam_api64_dll_SteamAPI_RestartAppIfNecessary(CPU *c) {
    bool (*restart)(uint32_t) = steam_export("SteamAPI_RestartAppIfNecessary");
    if (!restart) { rt_log("[steam] native restart API unavailable\n"); RET(1); return; }
    RET(restart((uint32_t)A0));
}

void I_steam_api64_dll_SteamAPI_ManualDispatch_Init(CPU *c) {
    void (*init)(void) = steam_export("SteamAPI_ManualDispatch_Init");
    if (init) init();
}

void I_steam_api64_dll_SteamAPI_ManualDispatch_RunFrame(CPU *c) {
    void (*frame)(int) = steam_export("SteamAPI_ManualDispatch_RunFrame");
    if (frame) frame(A0);
}

typedef struct {
    int user, id;
    const uint8_t *data;
    int size;
} SteamCallback;
int to_windows(int, const uint8_t *, int, uint8_t *, int);
static _Thread_local uint8_t *callback_data;
void I_steam_api64_dll_SteamAPI_ManualDispatch_GetNextCallback(CPU *c) {
    bool (*next)(int, SteamCallback *) = steam_export("SteamAPI_ManualDispatch_GetNextCallback");
    SteamCallback msg;
    if (!A1 || !next || !next(A0, &msg)) { RET(0); return; }
    if (msg.size < 0 || msg.size > INT32_MAX - 128) abort();
    int capacity = msg.size + 128;
    callback_data = realloc(callback_data, capacity);
    if (!callback_data) abort();
    int size = to_windows(msg.id, msg.data, msg.size, callback_data, capacity);
    wr32(A1, msg.user); wr32(A1 + 4, msg.id);
    wr64(A1 + 8, G(callback_data)); wr32(A1 + 16, size);
    RET(1);
}
void I_steam_api64_dll_SteamAPI_ManualDispatch_FreeLastCallback(CPU *c) {
    void (*release)(int) = steam_export("SteamAPI_ManualDispatch_FreeLastCallback");
    if (release) release(A0);
    free(callback_data);
    callback_data = NULL;
}

static uint64_t steam_warning_fn;
static void steam_warning(int severity, const char *text) {
    CPU *c = rt_cur();
    if (c && steam_warning_fn) {
        uint64_t args[] = { (uint32_t)severity, G(text) };
        guest_call(c, steam_warning_fn, 2, args);
    } else {
        rt_log("[steam] warning %d: %s\n", severity, text);
    }
}

void I_steam_api64_dll_SteamAPI_ISteamClient_SetWarningMessageHook(CPU *c) {
    void *(*client)(const char *) = steam_export("SteamInternal_CreateInterface");
    void (*set_hook)(void *, void (*)(int, const char *)) =
        steam_export("SteamAPI_ISteamClient_SetWarningMessageHook");
    void *native = client ? client("SteamClient020") : NULL;
    steam_warning_fn = A1;
    if (native && set_hook) set_hook(native, A1 ? steam_warning : NULL);
}

// Steamworks.NET uses the flat SDK getters instead of invoking ISteamClient's
// vtable. Route the explicit version string through the same interface table.
void I_steam_api64_dll_SteamInternal_FindOrCreateUserInterface(CPU *);
#define CLIENT_GETTER(name, version) \
    void I_steam_api64_dll_SteamAPI_ISteamClient_GetISteam##name(CPU *c) { \
        uint64_t v = version; A0 = A1; A1 = v; \
        I_steam_api64_dll_SteamInternal_FindOrCreateUserInterface(c); \
    }
CLIENT_GETTER(User, A3)
CLIENT_GETTER(Friends, A3)
CLIENT_GETTER(Utils, A2)
CLIENT_GETTER(Matchmaking, A3)
CLIENT_GETTER(MatchmakingServers, A3)
CLIENT_GETTER(UserStats, A3)
CLIENT_GETTER(Apps, A3)
CLIENT_GETTER(Networking, A3)
CLIENT_GETTER(RemoteStorage, A3)
CLIENT_GETTER(Screenshots, A3)
CLIENT_GETTER(HTTP, A3)
CLIENT_GETTER(Controller, A3)
CLIENT_GETTER(UGC, A3)
CLIENT_GETTER(AppList, A3)
CLIENT_GETTER(Music, A3)
CLIENT_GETTER(MusicRemote, A3)
CLIENT_GETTER(HTMLSurface, A3)
CLIENT_GETTER(Inventory, A3)
CLIENT_GETTER(Video, A3)
CLIENT_GETTER(ParentalSettings, A3)
CLIENT_GETTER(Input, A3)
CLIENT_GETTER(Parties, A3)
CLIENT_GETTER(RemotePlay, A3)
CLIENT_GETTER(GameSearch, A3)
CLIENT_GETTER(GenericInterface, A3)

// These scalar-returning flat calls have the same guest ABI as the
// corresponding slot in the runtime's versioned Steam interface.
static void steam_slot(CPU *c, unsigned slot, int nargs) {
    uint64_t args[] = { A0, A1, A2, A3 };
    uint64_t method = rd64(rd64(A0) + slot * 8);
    RET(guest_call(c, method, nargs, args));
}
#define STEAM_SLOT(name, slot, count) \
    void I_steam_api64_dll_SteamAPI_##name(CPU *c) { steam_slot(c, slot, count); }
STEAM_SLOT(ISteamFriends_GetPersonaName, 0, 1)
STEAM_SLOT(ISteamFriends_SetRichPresence, 43, 3)
STEAM_SLOT(ISteamApps_GetCurrentGameLanguage, 4, 1)
// Steam does not mark a Windows depot installed in a macOS Steam library
// when download_depot placed it in the external content directory.
char *rt_host_path(const char *);
bool house_party_explicit_files_present(void) {
    static const struct { const char *path; off_t size; } files[] = {
        {"CutScenes/CutScenes", 1578}, {"CutScenes/CutScenes.manifest", 153},
        {"CutScenes/explicitcontent_cutscenes", 367376723},
        {"CutScenes/explicitcontent_cutscenes.manifest", 11295},
        {"Textures/Textures", 1579}, {"Textures/Textures.manifest", 151},
        {"Textures/explicitcontent_textures", 586530712},
        {"Textures/explicitcontent_textures.manifest", 8398},
        {"Textures/explicitcontent_textures_assets_all_c0a3e930391719610c902e45a3d3fe84.bundle", 294922039},
        {"Data/CutsceneData.json", 85002}, {"Data/AssetData.json", 10890},
    };
    for (size_t i = 0; i < sizeof(files)/sizeof(files[0]); ++i) {
        char guest[256];
        snprintf(guest, sizeof guest, "%s\\HouseParty_Data\\StreamingAssets\\Explicit Content\\%s", rt_game.win_dir, files[i].path);
        char *path = rt_host_path(guest);
        struct stat st;
        bool present = path && !stat(path, &st) && S_ISREG(st.st_mode) && st.st_size == files[i].size;
        free(path);
        if (!present) return false;
    }
    return true;
}
STEAM_SLOT(ISteamApps_BIsDlcInstalled, 7, 2)
STEAM_SLOT(ISteamApps_BIsSubscribedApp, 6, 2)
STEAM_SLOT(ISteamUtils_GetAppID, 9, 1)
void I_steam_api64_dll_SteamAPI_ISteamUtils_IsSteamRunningOnSteamDeck(CPU *c) {
    // This port runs on Apple silicon; the host cannot be a Steam Deck.
    RET(0);
}
STEAM_SLOT(ISteamUserStats_RequestCurrentStats, 0, 1)
STEAM_SLOT(ISteamUserStats_GetAchievement, 6, 3)
STEAM_SLOT(ISteamUserStats_SetAchievement, 7, 2)
STEAM_SLOT(ISteamUserStats_StoreStats, 10, 1)

// Flat Steam ID returns the 64-bit value in RAX, unlike the guest
// C++ vtable method which receives a hidden result pointer.
void I_steam_api64_dll_SteamAPI_ISteamUser_GetSteamID(CPU *c) {
    void *(*user)(void) = steam_export("SteamAPI_SteamUser_v023");
    if (!user) user = steam_export("SteamAPI_SteamUser_v024");
    uint64_t (*id)(void *) = steam_export("SteamAPI_ISteamUser_GetSteamID");
    void *native = user ? user() : NULL;
    RET(native && id ? id(native) : 0);
}

// GameAssembly statically links the MSVC throw helper and raises the
// four-argument x64 C++ exception directly instead of importing vcruntime.
void framework_raise_exception(CPU *);
void rt_cxx_throw(CPU *, uint64_t object, uint64_t throw_info);
void house_worker_abort(CPU *);
void I_kernel32_dll_RaiseException(CPU *c) {
    if (A0 == 0xe06d7363 && A2 == 4 && A3 && rd64(A3) == 0x19930520) {
        uint64_t base = rd64(A3 + 24), info = rd64(A3 + 16);
        if (base == 0x164000000ull && info) {
            uint64_t types = base + rd32(info + 12);
            if (rd32(types)) {
                uint64_t type = base + rd32(types + 4);
                const char *name = PTR(base + rd32(type + 4) + 16);
                if (!strcmp(name, ".?AUNativeThreadAbortException@Thread@vm@il2cpp@@"))
                    house_worker_abort(c);
                if (!strcmp(name, ".?AUIl2CppExceptionWrapper@@")) {
                    uint64_t exception = rd64(rd64(A3 + 8)), klass = rd64(exception);
                    rt_log("[il2cpp] exception %s.%s\n", (char *)PTR(rd64(klass + 24)), (char *)PTR(rd64(klass + 16)));
                    void *frames[32];
                    int count = backtrace(frames, 32);
                    for (int i = 0; i < count; ++i) {
                        Dl_info symbol;
                        if (dladdr(frames[i], &symbol) && symbol.dli_sname)
                            rt_log("[il2cpp] frame %s\n", symbol.dli_sname);
                    }
                    uint64_t message = rd64(exception + 24);
                    if (message) {
                        char *text = w16_to_utf8(PTR(message + 20));
                        rt_log("[il2cpp] %s\n", text);
                        free(text);
                    }
                }
            }
        }
        rt_cxx_throw(c, rd64(A3 + 8), rd64(A3 + 16));
        return;
    }
    framework_raise_exception(c);
}

// OLE Automation exports SysAllocString, SysFreeString, and SysStringLen
// by ordinal. BSTR points past a four-byte byte count to UTF-16 data.
void I_oleaut32_dll__2(CPU *c) {
    if (!A0) { RET(0); return; }
    const uint16_t *src = PTR(A0);
    size_t units = 0;
    while (src[units]) ++units;
    if (units > UINT32_MAX / 2) { RET(0); return; }
    size_t bytes = units * 2;
    uint32_t *buffer = malloc(4 + bytes + 2);
    if (!buffer) { RET(0); return; }
    *buffer = (uint32_t)bytes;
    memcpy(buffer + 1, src, bytes + 2);
    RET(G(buffer + 1));
}

void I_oleaut32_dll__6(CPU *c) {
    if (A0) free(PTR(A0 - 4));
}

void I_oleaut32_dll__8(CPU *c) { RET(A0 ? rd32(A0 - 4) / 2 : 0); }

// The runtime enumerates monitors through USER32 but has no CCD topology.
// Returning success here leaves Unity indexing uninitialized mode arrays.
void I_user32_dll_GetDisplayConfigBufferSizes(CPU *c) { RET(50); } // ERROR_NOT_SUPPORTED
void I_user32_dll_QueryDisplayConfig(CPU *c) { RET(50); }

// RTL_USER_PROCESS_PARAMETERS: the desktop CRT reads Flags through PEB+0x20.
// One process-wide, normalized parameters block is shared by every TEB.
void framework_teb_init(CPU *);
void teb_init(CPU *c) {
    static uint32_t parameters[256] = { sizeof(parameters), sizeof(parameters), 1 };
    framework_teb_init(c);
    uint64_t peb = rd64(c->gsbase + 0x60);
    __atomic_store_n((uint64_t *)PTR(peb + 0x20), G(parameters), __ATOMIC_RELEASE);
}

// The emulated process and its guest OS are both x64 (no WOW64).
void I_kernel32_dll_GetSystemInfo(CPU *c);
void I_kernel32_dll_GetNativeSystemInfo(CPU *c) {
    I_kernel32_dll_GetSystemInfo(c);
}

void I_kernel32_dll_CreateFileMappingA(CPU *c);
void I_kernel32_dll_CreateFileMappingW(CPU *c) {
    uint64_t name = AN(5);
    char *utf8 = name ? w16_to_utf8(PTR(name)) : NULL;
    wr64(c->rsp + 48, G(utf8));
    I_kernel32_dll_CreateFileMappingA(c);
    wr64(c->rsp + 48, name);
    free(utf8);
}

// The runtime has no COM context object. IL2CPP checks the HRESULT
// before dereferencing the token; the default import stub returns S_OK.
void I_ole32_dll_CoGetContextToken(CPU *c) {
    if (!A0) {
        RET(0x80070057u); // E_INVALIDARG
        return;
    }
    wr64(A0, 0);
    RET(0x80004001u); // E_NOTIMPL
}


const RtGame rt_game = {
    .extra_args = (const char *[]){ "-systemallocator", NULL },
    .name = "House Party",
    .exe = "HouseParty.exe",
    .win_dir = "C:\\Games\\House Party",
    .data_name = "house-party-recomp",
    .log_name = "house-party-recomp",
    .env_prefix = "HOUSEPARTY",
    .steam_folder = "House Party",
    .steam_app_id = 611790,
    .computer_name = "MAC",
};
