#include <limits.h>
#include <mach-o/dyld.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int framework_main(int argc, char **argv);

int main(int argc, char **argv) {
    char image[PATH_MAX], path[PATH_MAX], resources[PATH_MAX];
    uint32_t size = sizeof(image);
    if (_NSGetExecutablePath(image, &size) || !realpath(image, path))
        return framework_main(argc, argv);
    char *contents = strstr(path, ".app/Contents/MacOS/");
    if (!contents) return framework_main(argc, argv);
    // Keep the installed Steam library and the user's original depot untouched.
    *contents = '\0';
    snprintf(resources, sizeof(resources), "%s.app/Contents/Resources", path);
    setenv("RT_MODULE_DIR", resources, 0);
    setenv("RT_VULKAN_LIB", "/opt/homebrew/opt/vulkan-loader/lib/libvulkan.1.dylib", 0);
    setenv("VK_DRIVER_FILES", "/opt/homebrew/opt/molten-vk/etc/vulkan/icd.d/MoltenVK_icd.json", 0);
    setenv("SteamAppId", "611790", 0);
    setenv("SteamGameId", "611790", 0);
    const char *home = getenv("HOME");
    if (home) {
        char steam[PATH_MAX];
        snprintf(steam, sizeof(steam), "%s/Library/Application Support/Steam/Steam.AppBundle/Steam/Contents/MacOS/Frameworks/Steam Helper.app/Contents/MacOS/libsteam_api.dylib", home);
        setenv("HOUSEPARTY_STEAM_API", steam, 0);
    }
    if (argc >= 3 && argv[1][0] != '-' && argv[1][0] != '+')
        return framework_main(argc, argv);
    char *slash = strrchr(path, '/');
    *slash = '\0';
    char depot[PATH_MAX], exe[PATH_MAX];
    snprintf(depot, sizeof(depot), "%s/depot", path);
    snprintf(exe, sizeof(exe), "%s/HouseParty.exe", depot);
    char **args = calloc(argc + 12, sizeof(*args));
    if (!args) return 1;
    args[0] = argv[0]; args[1] = exe; args[2] = depot;
    memcpy(args + 3, argv + 1, (argc - 1) * sizeof(*args));
    int n = argc + 2;
    if (argc == 1) {
        args[n++] = "-screen-fullscreen"; args[n++] = "0";
        args[n++] = "-screen-width"; args[n++] = "1920";
        args[n++] = "-screen-height"; args[n++] = "1080";
        args[n++] = "-job-worker-count"; args[n++] = "3";
        args[n++] = "-force-gfx-direct";
        setenv("MVK_CONFIG_USE_METAL_ARGUMENT_BUFFERS", "0", 0);
    }
    // Keep an explicitly selected pixel size independent of the host window.
    for (int i = 3; i + 1 < n; ++i) {
        if (!strcmp(args[i], "-screen-width")) setenv("HOUSEPARTY_RENDER_WIDTH", args[i+1], 1);
        if (!strcmp(args[i], "-screen-height")) setenv("HOUSEPARTY_RENDER_HEIGHT", args[i+1], 1);
    }
    int result = framework_main(n, args);
    free(args);
    return result;
}
