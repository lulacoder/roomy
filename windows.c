// The few things Roomy asks Windows for that Blood has no call for yet. Used by windows.blood only.
// Text going in and out is UTF-8, and paths use forward slashes.
#include <windows.h>
#include <psapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <winternl.h>
#include <winver.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PATH_MAX_W 32768

// "C:/a" as "\\?\C:\a", which also works past 260 characters. Free the result.
static wchar_t *wide_path(const char *path, uint64_t len, bool raw) {
    if (len == 0 || len > PATH_MAX_W) return NULL;
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, (int)len, NULL, 0);
    if (n <= 0) return NULL;
    wchar_t *out = malloc(((size_t)n + 8) * sizeof(wchar_t));
    if (!out) return NULL;
    size_t at = 0;
    if (raw && path[0] != '/' && path[0] != '\\') { memcpy(out, L"\\\\?\\", 4 * sizeof(wchar_t)); at = 4; }
    MultiByteToWideChar(CP_UTF8, 0, path, (int)len, out + at, n);
    out[at + (size_t)n] = 0;
    for (wchar_t *c = out + at; *c; c++) if (*c == L'/') *c = L'\\';
    return out;
}

// ---- Folders ----

typedef struct { HANDLE dir; DWORD at; bool more; _Alignas(8) uint8_t buf[65536]; } Lister;

// A handle, or 0 with `*denied` set when Windows said no.
uint64_t roomy_win_dir_open(const char *path, uint64_t len, int32_t *denied) {
    *denied = 0;
    wchar_t *w = wide_path(path, len, true);
    if (!w) return 0;
    HANDLE dir = CreateFileW(w, FILE_LIST_DIRECTORY, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
                             FILE_FLAG_BACKUP_SEMANTICS, NULL);
    DWORD why = GetLastError();
    free(w);
    if (dir == INVALID_HANDLE_VALUE) { *denied = why == ERROR_ACCESS_DENIED; return 0; }
    Lister *l = malloc(sizeof(Lister));
    if (!l) { CloseHandle(dir); return 0; }
    l->dir = dir; l->at = 0; l->more = false;
    return (uint64_t)(uintptr_t)l;
}

void roomy_win_dir_close(uint64_t h) {
    Lister *l = (Lister *)(uintptr_t)h;
    if (l) { CloseHandle(l->dir); free(l); }
}

// Fills `out` with as many entries as fit and returns the bytes used, 0 at the end.
// One entry: u32 length of the entry, u32 kind (0 file, 1 folder), u64 size on disk, then the name.
int64_t roomy_win_dir_read(uint64_t h, uint8_t *out, uint64_t cap) {
    Lister *l = (Lister *)(uintptr_t)h;
    uint64_t used = 0;
    for (;;) {
        if (!l->more) {
            if (!GetFileInformationByHandleEx(l->dir, FileFullDirectoryInfo, l->buf, sizeof(l->buf))) return (int64_t)used;
            l->at = 0; l->more = true;
        }
        const FILE_FULL_DIR_INFO *f = (const FILE_FULL_DIR_INFO *)(l->buf + l->at);
        int wide = (int)(f->FileNameLength / sizeof(wchar_t));
        // At worst one UTF-16 unit becomes three bytes.
        if (used + 16 + (uint64_t)wide * 3 + 8 > cap) return (int64_t)used;
        bool dot = wide == 1 && f->FileName[0] == L'.' || wide == 2 && f->FileName[0] == L'.' && f->FileName[1] == L'.';
        bool dir = (f->FileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        // For links this field holds the kind of link. A link to a folder is not followed, and
        // opening a folder that is only in the cloud would download its list.
        bool link = (f->FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && (f->EaSize == IO_REPARSE_TAG_MOUNT_POINT || f->EaSize == IO_REPARSE_TAG_SYMLINK);
        bool cloud = dir && (f->FileAttributes & FILE_ATTRIBUTE_RECALL_ON_OPEN);
        if (!dot && !link && !cloud) {
            int n = WideCharToMultiByte(CP_UTF8, 0, f->FileName, wide, (char *)out + used + 16, (int)(cap - used - 16), NULL, NULL);
            uint32_t len = (uint32_t)((16 + n + 7) & ~7);
            uint32_t kind = dir ? 1u : 0u, name = (uint32_t)n;
            uint64_t size = dir || f->AllocationSize.QuadPart < 0 ? 0u : (uint64_t)f->AllocationSize.QuadPart;
            kind |= name << 8;
            memcpy(out + used, &len, 4); memcpy(out + used + 4, &kind, 4); memcpy(out + used + 8, &size, 8);
            used += len;
        }
        if (f->NextEntryOffset) l->at += f->NextEntryOffset; else l->more = false;
    }
}

// ---- Memory ----

// The part of the kernel's process list that is needed here. The public header hides these fields.
typedef struct {
    ULONG next, threads; LARGE_INTEGER own; ULONG faults, peak; ULONGLONG cycles;
    LARGE_INTEGER created, user, kernel; UNICODE_STRING name; LONG priority; HANDLE pid, parent; ULONG handles, session;
} Proc;

// "Google Chrome" for chrome.exe: what the program says it is called. Falls back to its file name.
static void friendly(DWORD pid, ULONG session, const wchar_t *file, char *out, int cap, bool *windows) {
    typedef struct { wchar_t file[64]; char name[128]; bool windows; } Known;
    static Known known[512]; static int count = 0;
    for (int i = 0; i < count; i++) if (!wcscmp(known[i].file, file)) { snprintf(out, (size_t)cap, "%s", known[i].name); *windows = known[i].windows; return; }
    wchar_t path[1024] = L"", title[128] = L"";
    DWORD len = 1024;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    bool found = p && QueryFullProcessImageNameW(p, 0, path, &len);
    if (p) CloseHandle(p);
    wchar_t home[MAX_PATH] = L"";
    UINT hn = GetWindowsDirectoryW(home, MAX_PATH);
    // Protected programs keep their path to themselves. In session 0 those are Windows' own.
    *windows = found ? hn && !_wcsnicmp(path, home, hn) : session == 0;
    DWORD zero = 0, size = found ? GetFileVersionInfoSizeW(path, &zero) : 0;
    void *info = size ? malloc(size) : NULL;
    if (info && GetFileVersionInfoW(path, 0, size, info)) {
        struct { WORD lang, page; } *tr = NULL; UINT n = 0;
        if (VerQueryValueW(info, L"\\VarFileInfo\\Translation", (void **)&tr, &n) && n >= sizeof(*tr)) {
            wchar_t key[64]; wchar_t *text = NULL;
            swprintf(key, 64, L"\\StringFileInfo\\%04x%04x\\FileDescription", tr->lang, tr->page);
            if (VerQueryValueW(info, key, (void **)&text, &n) && n > 1) wcsncpy_s(title, 128, text, _TRUNCATE);
        }
    }
    free(info);
    for (wchar_t *c = title; *c; c++) if (*c == L'\t' || *c == L'\n' || *c == L'\r' || *c == L'/') *c = L' ';
    const wchar_t *best = title[0] && title[0] != L' ' ? title : file;
    if (!WideCharToMultiByte(CP_UTF8, 0, best, -1, out, cap, NULL, NULL)) snprintf(out, (size_t)cap, "Unnamed");
    size_t on = strlen(out);
    if (best == file && on > 4 && !_stricmp(out + on - 4, ".exe")) out[on - 4] = 0;
    // Only remember an answer that came from the program itself.
    if (found && count < 512) { Known *k = &known[count++]; wcsncpy_s(k->file, 64, file, _TRUNCATE); snprintf(k->name, sizeof(k->name), "%s", out); k->windows = *windows; }
}

// Writes "TOTAL used cached" and then one "pid bytes kind file<TAB>name" line per process.
// The file is "-" for the few that have none.
// Bytes are the private working set, the number Task Manager shows.
int64_t roomy_win_memory(uint8_t *out, uint64_t cap) {
    typedef NTSTATUS(NTAPI * Query)(ULONG, PVOID, ULONG, PULONG);
    Query query = (Query)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQuerySystemInformation");
    PERFORMANCE_INFORMATION all = {.cb = sizeof(all)};
    if (!query || !GetPerformanceInfo(&all, sizeof(all))) return 0;
    uint64_t page = all.PageSize, used = 0;
    used += (uint64_t)snprintf((char *)out, cap, "%llu %llu %llu\n", all.PhysicalTotal * page, (all.PhysicalTotal - all.PhysicalAvailable) * page, all.SystemCache * page);
    ULONG size = 1u << 20, need = 0;
    uint8_t *buf = NULL;
    NTSTATUS st = -1;
    for (int i = 0; i < 6; i++) {
        free(buf);
        buf = malloc(size);
        if (!buf) return (int64_t)used;
        st = query(5, buf, size, &need);
        if (st >= 0) break;
        size = (need > size ? need : size) + (1u << 18);
    }
    for (uint8_t *at = buf; st >= 0;) {
        const Proc *p = (const Proc *)at;
        DWORD pid = (DWORD)(uintptr_t)p->pid;
        if (pid != 0 && p->own.QuadPart > 0) {
            wchar_t file[64] = L"";
            size_t n = p->name.Length / sizeof(wchar_t);
            if (p->name.Buffer) { if (n > 63) n = 63; memcpy(file, p->name.Buffer, n * sizeof(wchar_t)); file[n] = 0; }
            char name[256], raw[256]; bool windows = false;
            friendly(pid, p->session, file, name, sizeof(name), &windows);
            if (!WideCharToMultiByte(CP_UTF8, 0, file, -1, raw, sizeof(raw), NULL, NULL) || !raw[0]) memcpy(raw, "-", 2);
            char row[640];
            int len = snprintf(row, sizeof(row), "%lu %llu %d %s\t%s\n", pid, (unsigned long long)p->own.QuadPart, windows ? 1 : 0, raw, name);
            if (len > 0 && (size_t)len < sizeof(row) && used + (uint64_t)len <= cap) { memcpy(out + used, row, (size_t)len); used += (uint64_t)len; }
        }
        if (!p->next) break;
        at += p->next;
    }
    free(buf);
    return (int64_t)used;
}

// ---- The Recycle Bin and Explorer ----

// Moves one folder to the Recycle Bin. 0 when it went there. If Windows can't put it in the bin,
// it asks before deleting anything for good, and saying no leaves the folder alone.
int32_t roomy_win_recycle(const char *path, uint64_t len) {
    wchar_t *w = wide_path(path, len, false);
    if (!w) return 1;
    int32_t code = 2;
    HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    IFileOperation *op = NULL;
    IShellItem *item = NULL;
    if (SUCCEEDED(CoCreateInstance(&CLSID_FileOperation, NULL, CLSCTX_ALL, &IID_IFileOperation, (void **)&op)) &&
        SUCCEEDED(SHCreateItemFromParsingName(w, NULL, &IID_IShellItem, (void **)&item))) {
        BOOL stopped = FALSE;
        DWORD flags = FOFX_RECYCLEONDELETE | FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_WANTNUKEWARNING | FOF_SILENT | FOF_NOERRORUI | FOFX_EARLYFAILURE;
        if (SUCCEEDED(IFileOperation_SetOperationFlags(op, flags)) && SUCCEEDED(IFileOperation_DeleteItem(op, item, NULL)) &&
            SUCCEEDED(IFileOperation_PerformOperations(op)) && SUCCEEDED(IFileOperation_GetAnyOperationsAborted(op, &stopped)) && !stopped) {
            // Believe the disk, not the answer.
            code = GetFileAttributesW(w) == INVALID_FILE_ATTRIBUTES ? 0 : 3;
        }
    }
    if (item) IShellItem_Release(item);
    if (op) IFileOperation_Release(op);
    if (SUCCEEDED(com)) CoUninitialize();
    free(w);
    return code;
}

// Writes where a path really leads, past links, short names and stand-in drives. 0 when nowhere.
int64_t roomy_win_real(const char *path, uint64_t len, uint8_t *out, uint64_t cap) {
    wchar_t *w = wide_path(path, len, true);
    if (!w) return 0;
    HANDLE h = CreateFileW(w, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    free(w);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int64_t used = 0;
    wchar_t *full = malloc(PATH_MAX_W * sizeof(wchar_t));
    DWORD n = full ? GetFinalPathNameByHandleW(h, full, PATH_MAX_W, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS) : 0;
    if (n >= PATH_MAX_W) n = 0;
    // The first four characters only mark it as a long path. A shared folder has "UNC\\server" after them.
    DWORD skip = 4;
    if (n > 8 && !wcsncmp(full + 4, L"UNC\\", 4)) { skip = 6; full[6] = L'\\'; }
    if (n > skip) used = WideCharToMultiByte(CP_UTF8, 0, full + skip, (int)(n - skip), (char *)out, cap > INT32_MAX ? INT32_MAX : (int)cap, NULL, NULL);
    free(full);
    CloseHandle(h);
    return used;
}

void roomy_win_reveal(const char *path, uint64_t len) {
    wchar_t *w = wide_path(path, len, false);
    if (!w) return;
    size_t n = wcslen(w) + 16;
    wchar_t *args = malloc(n * sizeof(wchar_t));
    if (args) {
        swprintf(args, n, L"/select,\"%ls\"", w);
        ShellExecuteW(NULL, L"open", L"explorer.exe", args, NULL, SW_SHOWNORMAL);
        free(args);
    }
    free(w);
}

// ---- The window ----

// 1 when animations are turned off in Settings.
int32_t roomy_win_still(void) {
    BOOL on = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &on, 0);
    return on ? 0 : 1;
}

static BOOL CALLBACK dress(HWND w, LPARAM done) {
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(w)) return TRUE;
    HMODULE me = GetModuleHandleW(NULL);
    HICON big = LoadImageW(me, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_SHARED);
    HICON tiny = LoadImageW(me, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED);
    if (big) PostMessageW(w, WM_SETICON, ICON_BIG, (LPARAM)big);
    if (tiny) PostMessageW(w, WM_SETICON, ICON_SMALL, (LPARAM)tiny);
    *(int32_t *)done = 1;
    return TRUE;
}

// Gives the open window Roomy's icon. 1 once there was a window.
int32_t roomy_win_icon(void) {
    int32_t done = 0;
    EnumWindows(dress, (LPARAM)&done);
    return done;
}
