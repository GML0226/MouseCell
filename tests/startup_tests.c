// Exercise real Shell links in a private scratch folder, never the user's Startup folder.
#define UNICODE
#define _UNICODE
#define _WIN32_WINNT 0x0601
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <assert.h>
#include <stdio.h>
#include <wchar.h>

static WCHAR scratch[MAX_PATH], oldRun[MAX_PATH + 4];
static BOOL denyDelete, noFolder, blockRun, blockFolder;

static HRESULT test_folder(WCHAR *dir) {
    if (noFolder)
        return E_ACCESSDENIED;
    wcscpy(dir, scratch);
    return S_OK;
}

static LONG test_registry(const WCHAR *name, DWORD flags, void *out, DWORD *size) {
    if (flags == RRF_RT_REG_SZ) {
        if (!oldRun[0])
            return ERROR_FILE_NOT_FOUND;
        assert(*size >= (wcslen(oldRun) + 1) * sizeof(WCHAR));
        wcscpy(out, oldRun);
    } else {
        assert(flags == RRF_RT_REG_BINARY);
        if (!(wcscmp(name, L"MouseCell") ? blockFolder : blockRun))
            return ERROR_FILE_NOT_FOUND;
        ((DWORD *)out)[0] = 3;
    }
    return ERROR_SUCCESS;
}

static LONG test_delete(const WCHAR *key) {
    assert(!wcscmp(key, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"));
    if (denyDelete)
        return ERROR_ACCESS_DENIED;
    oldRun[0] = 0;
    return ERROR_SUCCESS;
}

#define SHGetFolderPathW(a, b, c, d, dest) test_folder(dest)
#define RegGetValueW(h, key, name, flags, type, out, size)                                                   \
    ((void)(key), test_registry(name, flags, out, size))
#define RegDeleteKeyValueW(h, key, name) test_delete(key)
#include "startup.h"

int main(void) {
    DWORD n = GetModuleFileNameW(NULL, scratch, ARRAYSIZE(scratch));
    assert(n && n < ARRAYSIZE(scratch));
    WCHAR *slash = wcsrchr(scratch, L'\\');
    assert(slash && (size_t)(slash - scratch) + 60 < ARRAYSIZE(scratch));
    swprintf(slash, ARRAYSIZE(scratch) - (slash - scratch), L"\\启动 test %lu", GetCurrentProcessId());
    assert(CreateDirectoryW(scratch, NULL));
    StartupInfo info;
    assert(inspect_startup(&info) == START_OFF && !startup_enabled(START_OFF));
    assert(!*startup_hint(START_OFF) && *startup_error(START_ERROR));

    assert(set_startup(TRUE) && set_startup(TRUE));
    assert(startup_state() == START_LINK && startup_enabled(START_LINK));
    blockFolder = TRUE;
    assert(startup_state() == START_BLOCKED && !startup_enabled(START_BLOCKED));
    assert(!set_startup(TRUE));
    assert(set_startup(FALSE) && !set_startup(TRUE));
    blockFolder = FALSE;
    assert(set_startup(FALSE) && set_startup(FALSE));
    assert(startup_state() == START_OFF);

    swprintf(oldRun, ARRAYSIZE(oldRun), L"\"%ls\"", info.exe);
    assert(startup_state() == START_LEGACY);
    blockRun = TRUE;
    assert(startup_state() == START_BLOCKED && !set_startup(TRUE));
    blockRun = FALSE;
    denyDelete = TRUE;
    assert(!set_startup(TRUE) && oldRun[0] && read_link(&info) == START_OFF);
    denyDelete = FALSE;
    assert(set_startup(TRUE) && !oldRun[0] && startup_state() == START_LINK);
    assert(set_startup(FALSE) && startup_state() == START_OFF);

    wcscpy(oldRun, L"\"D:\\another app.exe\"");
    assert(!set_startup(TRUE) && !set_startup(FALSE) && oldRun[0]);
    oldRun[0] = 0;
    noFolder = TRUE;
    assert(!set_startup(TRUE) && startup_state() == START_ERROR);
    noFolder = FALSE;
    assert(CreateDirectoryW(info.link, NULL));
    assert(startup_state() == START_CONFLICT && !set_startup(TRUE) && !set_startup(FALSE));
    assert(RemoveDirectoryW(info.link));

    // A shortcut pointing to an existing second copy must not be replaced.
    StartupInfo other = info;
    assert(GetTempFileNameW(scratch, L"old", 0, other.exe));
    assert(shell_link(&other, TRUE) == START_LINK);
    assert(startup_state() == START_CONFLICT && !set_startup(TRUE) && !set_startup(FALSE));
    assert(read_link(&other) == START_LINK);
    assert(DeleteFileW(other.exe));
    assert(startup_state() == START_MOVED);
    assert(set_startup(TRUE) && read_link(&info) == START_LINK);
    assert(set_startup(FALSE) && RemoveDirectoryW(scratch));
    puts("PASS: per-user sign-in shortcut, migration, rollback, disabled state, conflict and relocation");
    return 0;
}
