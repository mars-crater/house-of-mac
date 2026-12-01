// Windows x64 probe for the same translated DLLs as Unity, without Unity startup.
#define COBJMACROS
#include <d3d11.h>
#include <dxgi.h>

int probe_entry(void) {
    HMODULE dxgi = LoadLibraryA("dxgi.dll");
    HMODULE d3d11 = LoadLibraryA("d3d11.dll");
    if (!dxgi || !d3d11) {
        OutputDebugStringA("[probe] DLL load failed");
        return 1;
    }
    typedef HRESULT (WINAPI *CreateFactory)(REFIID, void **);
    CreateFactory factory_fn = (CreateFactory)GetProcAddress(dxgi, "CreateDXGIFactory1");
    PFN_D3D11_CREATE_DEVICE device_fn =
        (PFN_D3D11_CREATE_DEVICE)GetProcAddress(d3d11, "D3D11CreateDevice");
    if (!factory_fn || !device_fn) return 2;
    static const GUID iid = {0x770aae78,0xf26f,0x4dba,{0xa8,0x29,0x25,0x3c,0x83,0xd1,0xb3,0x87}};
    IDXGIFactory1 *factory = NULL;
    if (FAILED(factory_fn(&iid, (void **)&factory))) return 3;
    IDXGIAdapter1 *adapter = NULL;
    if (FAILED(IDXGIFactory1_EnumAdapters1(factory, 0, &adapter))) return 4;
    OutputDebugStringA("[probe] DXGI adapter 0 enumerated");
    ID3D11Device *device = NULL;
    D3D_FEATURE_LEVEL selected;
    D3D_FEATURE_LEVEL requested = D3D_FEATURE_LEVEL_11_0;
    HRESULT hr = device_fn((IDXGIAdapter *)adapter, D3D_DRIVER_TYPE_UNKNOWN, NULL,
        0, &requested, 1, D3D11_SDK_VERSION, &device, &selected, NULL);
    if (FAILED(hr) || !device || selected != requested) return 5;
    OutputDebugStringA("[probe] D3D11 feature level 11_0 device created");
    ID3D11Device_Release(device);
    IDXGIAdapter1_Release(adapter);
    IDXGIFactory1_Release(factory);
    return 0;
}
