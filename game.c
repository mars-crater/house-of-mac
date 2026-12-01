#include "game.h"
#include "rt.h"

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
