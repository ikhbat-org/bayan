/* Windows half of spec 029 T6 (decisions 2026-12-03-016 item 6 and -017 item 5): a timed child runs in a Job object closed
 * with its parent, so a grandchild it starts ends when the parent ends, and the child sees BAYAN_INTERRUPT_DEPTH as
 * min(depth + 1, 6). The driver starts this program as a "parent" (byn_io_run_with with a timeout) whose child is this program
 * as a "child": it starts this program as a "grandchild" with CreateProcessW (not through the runtime), writes its depth and
 * the grandchild's pid, and sleeps. The driver ends the parent with TerminateProcess and waits up to 2 s for the grandchild.
 * BAYAN_INTERRUPT_DEPTH is removed first, so the child sees 1. One line per check. Windows only. */
#include "bayan-rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <shellapi.h>

#define S(x) ((byn_str){(const uint8_t*)(x), (int64_t)strlen(x)})

static wchar_t self[32768];

static void put(const wchar_t* path, const char* text) {
    wchar_t tmp[32800];
    swprintf(tmp, sizeof tmp / sizeof tmp[0], L"%ls.tmp", path);
    FILE* f = _wfopen(tmp, L"w");
    if (!f) ExitProcess(90);
    fputs(text, f);
    fclose(f);
    MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING);
}

static void await(const wchar_t* path, char* out, size_t n, DWORD ms) {
    out[0] = 0;
    ULONGLONG end = GetTickCount64() + ms;
    while (GetTickCount64() < end) {
        FILE* f = _wfopen(path, L"r");
        if (f) {
            bool got = fgets(out, (int)n, f) != NULL;
            fclose(f);
            if (got) {
                out[strcspn(out, "\r\n")] = 0;
                return;
            }
        }
        Sleep(5);
    }
}

static HANDLE spawn(const wchar_t* mode, const wchar_t* file) {
    wchar_t line[65600];
    swprintf(line, sizeof line / sizeof line[0], L"\"%ls\" %ls \"%ls\"", self, mode, file);
    STARTUPINFOW si;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    PROCESS_INFORMATION pi;
    if (!CreateProcessW(self, line, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return NULL;
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

int main(void) {
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv || GetModuleFileNameW(NULL, self, 32768) == 0) return 2;
    if (argc == 3 && wcscmp(argv[1], L"grandchild") == 0) {
        Sleep(60000);
        return 0;
    }
    if (argc == 3 && wcscmp(argv[1], L"child") == 0) {
        wchar_t grand[32800];
        swprintf(grand, sizeof grand / sizeof grand[0], L"%ls.grand", argv[2]);
        HANDLE g = spawn(L"grandchild", grand);
        const char* depth = getenv("BAYAN_INTERRUPT_DEPTH");
        char text[128];
        snprintf(text, sizeof text, "%lu %s\n", g ? (unsigned long)GetProcessId(g) : 0UL, depth ? depth : "-");
        put(argv[2], text);
        Sleep(60000);
        return 0;
    }
    if (argc == 3 && wcscmp(argv[1], L"parent") == 0) {
        int n = WideCharToMultiByte(CP_UTF8, 0, self, -1, NULL, 0, NULL, NULL);
        int m = WideCharToMultiByte(CP_UTF8, 0, argv[2], -1, NULL, 0, NULL, NULL);
        char* exe = (char*)malloc((size_t)n);
        char* file = (char*)malloc((size_t)m);
        WideCharToMultiByte(CP_UTF8, 0, self, -1, exe, n, NULL, NULL);
        WideCharToMultiByte(CP_UTF8, 0, argv[2], -1, file, m, NULL, NULL);
        byn_str args[2] = {S("child"), S(file)};
        byn_process out = {0};
        byn_io_run_with(S(exe), args, 2, NULL, NULL, -1, NULL, NULL, NULL, 0, 60000, &out, NULL, &byn_general);
        return 0;
    }
    SetEnvironmentVariableW(L"BAYAN_INTERRUPT_DEPTH", NULL);
    _putenv("BAYAN_INTERRUPT_DEPTH=");
    wchar_t dir[MAX_PATH + 1];
    if (GetTempPathW(MAX_PATH + 1, dir) == 0) return 2;
    wchar_t file[32800];
    swprintf(file, sizeof file / sizeof file[0], L"%lsbyn-int-%lu", dir, (unsigned long)GetCurrentProcessId());
    DeleteFileW(file);
    HANDLE parent = spawn(L"parent", file);
    if (!parent) {
        printf("FAIL the parent did not start\n");
        return 1;
    }
    char line[128];
    await(file, line, sizeof line, 10000);
    unsigned long gpid = 0;
    char depth[32] = "";
    int fields = sscanf(line, "%lu %31s", &gpid, depth);
    int failures = 0;
    if (fields == 2 && strcmp(depth, "1") == 0) printf("ok child depth 1\n");
    else {
        printf("FAIL child depth 1: '%s'\n", line);
        failures++;
    }
    HANDLE g = gpid ? OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE, FALSE, (DWORD)gpid) : NULL;
    TerminateProcess(parent, 1);
    WaitForSingleObject(parent, INFINITE);
    CloseHandle(parent);
    if (!g) {
        printf("FAIL grandchild ends with the parent: no grandchild (line '%s')\n", line);
        failures++;
    } else if (WaitForSingleObject(g, 2000) == WAIT_OBJECT_0) printf("ok grandchild ends with the parent\n");
    else {
        printf("FAIL grandchild ends with the parent: it still runs after 2 s\n");
        TerminateProcess(g, 1);
        failures++;
    }
    if (g) CloseHandle(g);
    DeleteFileW(file);
    return failures == 0 ? 0 : 1;
}
