#include "rt.h"
#include "handles.h"
#include <CoreFoundation/CoreFoundation.h>

// Keep Unity's HKCU values in the app's preferences domain. A key handle
// owns its normalized path; registry data retains its type and byte count.
static CFStringRef prefs_domain(void) {
    // Benchmark profiles must not write Unity settings into the Finder app.
    return getenv("HOUSEPARTY_BENCHMARK_PREFS") ? CFSTR("com.mars-crater.house-of-mac.benchmark")
                                               : CFSTR("com.mars-crater.house-of-mac");
}
int house_default_mode(uint64_t list, int index) {
    static int checked;
    const char *width = getenv("HOUSEPARTY_RENDER_WIDTH");
    const char *height = getenv("HOUSEPARTY_RENDER_HEIGHT");
    if (checked || !width || !height || strcmp(width, "1920") || strcmp(height, "1080")) return index;
    checked = 1;
    CFStringRef key = CFSTR("HousePartyFHDDefaultApplied");
    if (CFPreferencesGetAppBooleanValue(key, prefs_domain(), NULL)) return index;
    // On the pinned game the old startup preference was index 1. Leave
    // other selections alone. Each Unity Resolution is four 32-bit fields.
    if (index == 1 || index == 0) {
        uint64_t items = rd64(list + 0x10);
        for (int i = 0; items && i < (int)rd32(list + 0x18); i++) {
            uint64_t mode = items + 0x20 + (uint64_t)i * 16;
            if (rd32(mode) == 1920 && rd32(mode + 4) == 1080) {
                index = i;
                rt_log("[graphics] selected Full HD mode %d\n", i);
                break;
            }
        }
    }
    CFPreferencesSetAppValue(key, kCFBooleanTrue, prefs_domain());
    CFPreferencesAppSynchronize(prefs_domain());
    return index;
}
static void release_key(HObj *h) { CFRelease(h->data); }
static CFStringRef path_of(uint64_t handle) {
    if ((uint32_t)handle == 0x80000001) return CFRetain(CFSTR("HKCU"));
    h_lock();
    HObj *h = h_get(handle);
    CFStringRef path = h && h->close == release_key ? CFRetain(h->data) : NULL;
    h_unlock();
    return path;
}
static CFStringRef child(uint64_t handle, uint64_t name, int wide, char separator) {
    CFStringRef parent = path_of(handle);
    if (!parent) return NULL;
    char *utf8 = wide && name ? w16_to_utf8(PTR(name)) : NULL;
    CFStringRef part = CFStringCreateWithCString(NULL, utf8 ? utf8 : name ? PTR(name) : "", kCFStringEncodingUTF8);
    free(utf8);
    CFMutableStringRef path = CFStringCreateMutableCopy(NULL, 0, parent);
    CFRelease(parent);
    if (!part) { CFRelease(path); return NULL; }
    CFStringAppendFormat(path, NULL, CFSTR("%c%@"), separator, part);
    CFStringLowercase(path, NULL);
    CFRelease(part);
    return path;
}
static void open_key(CPU *c, uint64_t output, int create, uint64_t disposition) {
    if (!output) { RET(87); return; }
    wr64(output, 0);
    CFStringRef path = child(A0, A1, 1, '\\');
    if (!path) { RET(2); return; }
    CFPropertyListRef exists = CFPreferencesCopyAppValue(path, prefs_domain());
    if (!exists && !create) { CFRelease(path); RET(2); return; }
    if (disposition) wr32(disposition, exists ? 2 : 1);
    if (exists) CFRelease(exists);
    else CFPreferencesSetAppValue(path, kCFBooleanTrue, prefs_domain());
    HObj *h = h_alloc(HT_OTHER);
    h->data = (void *)path;
    h->close = release_key;
    wr64(output, h_new(h)); RET(0);
}
void I_advapi32_dll_RegCreateKeyW(CPU *c) { open_key(c, A2, 1, 0); }
void I_advapi32_dll_RegCreateKeyExW(CPU *c) { open_key(c, AN(7), 1, AN(8)); }
void I_advapi32_dll_RegOpenKeyExW(CPU *c) { open_key(c, AN(4), 0, 0); }
void I_kernel32_dll_CloseHandle(CPU *);
void I_advapi32_dll_RegCloseKey(CPU *c) {
    CFStringRef p = path_of(A0);
    if (p) {
        CFRelease(p);
        if ((uint32_t)A0 != 0x80000001) I_kernel32_dll_CloseHandle(c);
    }
    RET(0);
}
static void set_value(CPU *c, int wide) {
    CFStringRef key = child(A0, A1, wide, '|');
    if (!key) { RET(6); return; }
    uint32_t type = A3, n = AN(5);
    CFMutableDataRef d = CFDataCreateMutable(NULL, 0);
    CFDataAppendBytes(d, (const uint8_t *)&type, 4);
    if (n) CFDataAppendBytes(d, PTR(AN(4)), n);
    CFPreferencesSetAppValue(key, d, prefs_domain());
    bool ok = CFPreferencesAppSynchronize(prefs_domain());
    CFRelease(d); CFRelease(key); RET(ok ? 0 : 5);
}
static void query_value(CPU *c, int wide) {
    CFStringRef key = child(A0, A1, wide, '|');
    CFDataRef d = key ? CFPreferencesCopyAppValue(key, prefs_domain()) : NULL;
    if (key) CFRelease(key);
    if (!d) { RET(2); return; }
    if (CFGetTypeID(d) != CFDataGetTypeID() || CFDataGetLength(d) < 4) {
        CFRelease(d); RET(13); return;
    }
    const uint8_t *p = CFDataGetBytePtr(d);
    uint32_t n = CFDataGetLength(d)-4;
    if (A3) memcpy(PTR(A3), p, 4);
    uint64_t out = AN(4), len = AN(5);
    uint32_t cap = len ? rd32(len) : 0;
    if (len) wr32(len, n);
    if (out && cap >= n) memcpy(PTR(out), p+4, n);
    CFRelease(d); RET(out && cap < n ? 234 : 0);
}
void I_advapi32_dll_RegSetValueExA(CPU *c) { set_value(c, 0); }
void I_advapi32_dll_RegSetValueExW(CPU *c) { set_value(c, 1); }
void I_advapi32_dll_RegQueryValueExA(CPU *c) { query_value(c, 0); }
void I_advapi32_dll_RegQueryValueExW(CPU *c) { query_value(c, 1); }
