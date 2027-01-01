#include <windows.h>
#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

// --- Native API Definitions ---
typedef enum _SYSTEM_MEMORY_LIST_COMMAND {
    MemoryFlushWorkingSets = 2,
    MemoryFlushModifiedList = 3,
    MemoryFlushStandbyList = 4,
    MemoryPurgeLowPriorityStandbyList = 5,
    MemoryPurgeStandbyList = 6
} SYSTEM_MEMORY_LIST_COMMAND;

typedef LONG (WINAPI *NtSetSystemInformation)(
    INT SystemInformationClass,
    PVOID SystemInformation,
    ULONG SystemInformationLength
);

// --- Exact Argument Matching ---
bool HasExactFlag(const wchar_t* flag) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return false;

    bool found = false;
    for (int i = 1; i < argc; ++i) {
        if (_wcsicmp(argv[i], flag) == 0) {
            found = true;
            break;
        }
    }

    LocalFree(argv);
    return found;
}

// --- 1. RAM Cleaning Logic ---
void EmptyStandbyList() {
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
    HMODULE ntdll = GetModuleHandleA("ntdll.dll");
    if (ntdll) {
        auto setInfo = (NtSetSystemInformation)GetProcAddress(ntdll, "NtSetSystemInformation");
        if (setInfo) {
            SYSTEM_MEMORY_LIST_COMMAND command;
            command = MemoryFlushStandbyList;
            setInfo(80, &command, sizeof(command));
            command = MemoryPurgeLowPriorityStandbyList;
            setInfo(80, &command, sizeof(command));
        }
    }
}

// --- 2. Safe File Cleaning ---
void CleanDirectory(const std::wstring& path) {
    std::error_code ec;
    if (!fs::exists(path, ec)) return;
    auto options = fs::directory_options::skip_permission_denied;
    for (auto it = fs::directory_iterator(path, options, ec); it != fs::end(it); it.increment(ec)) {
        if (ec) break;
        try {
            fs::remove_all(it->path(), ec);
        } catch (...) {}
    }
}

// --- 3. Registry Cleanup ---
void CleanRegistry(HKEY hKeyRoot, const std::wstring& subKey) {
    RegDeleteTreeW(hKeyRoot, subKey.c_str());
}

// --- Main Entry ---
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    (void)hInstance;
    (void)hPrevInstance;
    (void)lpCmdLine;
    (void)nCmdShow;

// Single-instance Mutex guard
    HANDLE hMutex = CreateMutexW(nullptr, FALSE, L"Global\\SilentClean_SingleInstance_Mutex");
    if (!hMutex) {
        return 1;
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(hMutex);
        return 0;
    }
    
    if (HasExactFlag(L"--et")) {
        EmptyStandbyList();
        return 0;
    }

    EmptyStandbyList();
    
DWORD bufferSize = GetTempPathW(0, NULL);
if (bufferSize > 0) {
    std::wstring tempPath(bufferSize, L'\0');
    DWORD len = GetTempPathW(bufferSize, &tempPath[0]);
    if (len > 0 && len < bufferSize) {
        tempPath.resize(len);
        std::vector<std::wstring> targets = {
            tempPath,
            L"C:\\Windows\\Temp",
            L"C:\\Windows\\Prefetch",
        };
        for (const auto& path : targets) {
            CleanDirectory(path);
        }
    }
}
    CleanRegistry(HKEY_CLASSES_ROOT, L"Local Settings\\Software\\Microsoft\\Windows\\Shell\\MuiCache");
    CleanRegistry(HKEY_CURRENT_USER, L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\Shell\\MuiCache");

    CloseHandle(hMutex);
    return 0;
}
