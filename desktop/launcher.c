#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>

#define APP_RESOURCE 101
#define PATH_CAPACITY 32760

static void show_error(const wchar_t *message) {
    MessageBoxW(0, message, L"SIDD PSX", MB_OK | MB_ICONERROR);
}

void WINAPI wWinMainCRTStartup(void) {
    HRSRC resource = FindResourceW(0, MAKEINTRESOURCEW(APP_RESOURCE), RT_RCDATA);
    if (!resource) {
        show_error(L"The built-in emulator files are missing. Re-download SIDD PSX.");
        ExitProcess(1);
    }

    HGLOBAL loaded = LoadResource(0, resource);
    const void *bytes = loaded ? LockResource(loaded) : 0;
    DWORD size = SizeofResource(0, resource);
    if (!bytes || !size) {
        show_error(L"The built-in emulator files could not be read.");
        ExitProcess(1);
    }

    wchar_t folder[PATH_CAPACITY];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", folder, PATH_CAPACITY - 32);
    if (!n || n >= PATH_CAPACITY - 32) {
        show_error(L"Windows did not provide a local application-data folder.");
        ExitProcess(1);
    }
    lstrcatW(folder, L"\\SIDD-PSX");
    CreateDirectoryW(folder, 0);

    wchar_t html_path[PATH_CAPACITY];
    lstrcpyW(html_path, folder);
    lstrcatW(html_path, L"\\SIDD-PSX.html");

    HANDLE file = CreateFileW(html_path, GENERIC_WRITE, FILE_SHARE_READ, 0,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (file == INVALID_HANDLE_VALUE) {
        show_error(L"SIDD PSX could not write its temporary local game interface.");
        ExitProcess(1);
    }

    DWORD written = 0;
    BOOL ok = WriteFile(file, bytes, size, &written, 0);
    CloseHandle(file);
    if (!ok || written != size) {
        show_error(L"SIDD PSX could not unpack its built-in game interface.");
        ExitProcess(1);
    }

    HINSTANCE result = ShellExecuteW(0, L"open", html_path, 0, folder, SW_SHOWNORMAL);
    if ((INT_PTR)result <= 32) {
        show_error(L"Could not open the built-in emulator. SIDD PSX uses your installed web browser for PlayStation graphics; no .NET or WebView2 installer is needed.");
        ExitProcess(1);
    }

    ExitProcess(0);
}
