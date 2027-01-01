// Query only when opening settings or explicitly changing sign-in startup.
// The shortcut is per-user. Never change Windows' approval settings.
typedef enum {
    START_OFF,
    START_LINK,
    START_LEGACY,
    START_MOVED,
    START_BLOCKED,
    START_CONFLICT,
    START_ERROR
} StartupState;

static const WCHAR runKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const WCHAR linkName[] = L"MouseCell.lnk";
static const WCHAR linkTag[] = L"MouseCell - Start at sign-in";
static const WCHAR linkArgs[] = L"--startup";

typedef struct {
    WCHAR exe[MAX_PATH], link[MAX_PATH];
    BOOL legacy;
    StartupState shortcut;
} StartupInfo;

static BOOL startup_enabled(StartupState state) {
    return state == START_LINK || state == START_LEGACY;
}

static const WCHAR *startup_hint(StartupState state) {
    switch (state) {
        case START_LINK:
            return L"登录时启动";
        case START_LEGACY:
            return L"旧版注册项";
        case START_MOVED:
            return L"路径失效，点击修复";
        case START_BLOCKED:
            return L"Windows 已禁用";
        case START_CONFLICT:
            return L"同名启动项冲突";
        case START_ERROR:
            return L"无法读取启动项";
        default:
            return L"";
    }
}

static const WCHAR *startup_error(StartupState state) {
    if (state == START_BLOCKED)
        return L"请在 Windows 设置 → 应用 → 启动中检查 MouseCell 是否已启用。";
    if (state == START_CONFLICT)
        return L"已存在其他位置的 MouseCell 或同名启动项。请先检查原来的启动项。";
    return L"未能更新并验证开机启动。请检查当前用户的启动文件夹及写入权限。";
}

// Read the path without resolving or launching it. An unrelated shortcut with
// the same name must survive both an enable and a disable request.
static StartupState shell_link(const StartupInfo *info, BOOL write) {
    HRESULT init = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (FAILED(init))
        return START_ERROR;
    StartupState result = START_ERROR;
    IShellLinkW *link = NULL;
    IPersistFile *file = NULL;
    if (FAILED(
            CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&link)))
        goto done;
    if (FAILED(link->lpVtbl->QueryInterface(link, &IID_IPersistFile, (void **)&file)))
        goto done;
    if (write) {
        if (SUCCEEDED(link->lpVtbl->SetPath(link, info->exe)) &&
            SUCCEEDED(link->lpVtbl->SetArguments(link, linkArgs)) &&
            SUCCEEDED(link->lpVtbl->SetDescription(link, linkTag)) &&
            SUCCEEDED(file->lpVtbl->Save(file, info->link, TRUE)))
            result = START_LINK;
    } else {
        WCHAR path[MAX_PATH], args[MAX_PATH], desc[MAX_PATH];
        if (FAILED(file->lpVtbl->Load(file, info->link, STGM_READ)) ||
            link->lpVtbl->GetPath(link, path, ARRAYSIZE(path), NULL, SLGP_RAWPATH) != S_OK ||
            FAILED(link->lpVtbl->GetArguments(link, args, ARRAYSIZE(args))) ||
            FAILED(link->lpVtbl->GetDescription(link, desc, ARRAYSIZE(desc))))
            goto done;
        result = START_CONFLICT;
        if (!wcscmp(args, linkArgs) && !wcscmp(desc, linkTag)) {
            if (!lstrcmpiW(info->exe, path))
                result = START_LINK;
            else if (path[0] && path[1] == L':' && GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) {
                DWORD err = GetLastError();
                if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND)
                    result = START_MOVED;
            }
        }
    }
done:
    if (file)
        file->lpVtbl->Release(file);
    if (link)
        link->lpVtbl->Release(link);
    CoUninitialize();
    return result;
}

static StartupState read_link(const StartupInfo *info) {
    DWORD attr = GetFileAttributesW(info->link);
    if (attr == INVALID_FILE_ATTRIBUTES)
        return GetLastError() == ERROR_FILE_NOT_FOUND ? START_OFF : START_ERROR;
    if (attr & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))
        return START_CONFLICT;
    return shell_link(info, FALSE);
}

// Explorer's commonly used disabled markers are advisory, never written here.
static BOOL startup_blocked(BOOL folder) {
    const WCHAR *key =
        folder ? L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\StartupFolder"
               : L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
    DWORD data[3], size = sizeof data;
    return RegGetValueW(HKEY_CURRENT_USER, key, folder ? linkName : L"MouseCell", RRF_RT_REG_BINARY, NULL,
                        data, &size) == ERROR_SUCCESS &&
           size == sizeof data && (data[0] == 3 || data[0] == 7);
}

static StartupState inspect_startup(StartupInfo *info) {
    DWORD n = GetModuleFileNameW(NULL, info->exe, ARRAYSIZE(info->exe));
    if (!n || n >= ARRAYSIZE(info->exe) ||
        SHGetFolderPathW(NULL, CSIDL_STARTUP, NULL, SHGFP_TYPE_CURRENT, info->link) != S_OK ||
        !info->link[0] || wcslen(info->link) + 1 + ARRAYSIZE(linkName) > ARRAYSIZE(info->link))
        return START_ERROR;
    wcscat(info->link, L"\\");
    wcscat(info->link, linkName);

    WCHAR value[MAX_PATH + 4], expected[MAX_PATH + 4];
    DWORD size = sizeof value;
    LONG rc = RegGetValueW(HKEY_CURRENT_USER, runKey, L"MouseCell", RRF_RT_REG_SZ, NULL, value, &size);
    info->legacy = rc == ERROR_SUCCESS;
    if (info->legacy) {
        swprintf(expected, ARRAYSIZE(expected), L"\"%ls\"", info->exe);
        if (lstrcmpiW(value, expected))
            return START_CONFLICT;
    } else if (rc != ERROR_FILE_NOT_FOUND && rc != ERROR_PATH_NOT_FOUND)
        return START_ERROR;
    info->shortcut = read_link(info);
    if (info->shortcut == START_CONFLICT || info->shortcut == START_ERROR)
        return info->shortcut;
    if ((info->legacy && startup_blocked(FALSE)) || startup_blocked(TRUE))
        return START_BLOCKED;
    if (info->shortcut == START_LINK)
        return START_LINK;
    return info->legacy ? START_LEGACY : info->shortcut;
}

static StartupState startup_state(void) {
    StartupInfo info;
    return inspect_startup(&info);
}

static BOOL set_startup(BOOL enable) {
    StartupInfo info;
    StartupState state = inspect_startup(&info);
    if (state == START_CONFLICT || state == START_ERROR || (enable && state == START_BLOCKED))
        return FALSE;
    // A failed migration must not delete the only existing registration.
    if (enable && info.shortcut != START_LINK) {
        if (shell_link(&info, TRUE) != START_LINK || read_link(&info) != START_LINK)
            return FALSE;
    }
    if (info.legacy && RegDeleteKeyValueW(HKEY_CURRENT_USER, runKey, L"MouseCell") != ERROR_SUCCESS) {
        if (enable && info.shortcut == START_OFF && read_link(&info) == START_LINK)
            DeleteFileW(info.link);
        return FALSE;
    }
    if (!enable && info.shortcut != START_OFF && !DeleteFileW(info.link))
        return FALSE;
    if (!enable)
        return read_link(&info) == START_OFF;
    return startup_state() == START_LINK;
}
