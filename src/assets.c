#include "assets.h"
#include "platform.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif

/* Follows links, such as ~/.local/bin/mika, to the installed file. */
static char *executable_path(void)
{
#ifdef _WIN32
    enum { LONGEST_PATH = 32768 };
    wchar_t *wide = malloc(LONGEST_PATH * sizeof(*wide));
    DWORD length = wide ? GetModuleFileNameW(NULL, wide, LONGEST_PATH) : 0;
    char *path = length && length < LONGEST_PATH ? mika_utf8_path(wide) : NULL;
    free(wide);
    return path;
#elif defined(__APPLE__)
    char path[PATH_MAX];
    uint32_t size = sizeof(path);
    return _NSGetExecutablePath(path, &size) == 0 ? realpath(path, NULL) : NULL;
#else
    return realpath("/proc/self/exe", NULL);
#endif
}

char *mika_asset_path(const char *name)
{
    char *directory = executable_path();
    if (!directory) { return NULL; }
#ifdef _WIN32
    char *separator = strrchr(directory, '\\');
#else
    char *separator = strrchr(directory, '/');
#endif
    char *path = NULL;
    if (separator) {
        separator[1] = '\0';
        path = mika_path_join(directory, name);
    }
    free(directory);
    return path;
}
