#include "common/log.h"

#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <string>

namespace {

std::wstring logPath() {
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&logPath), &self);
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(self, path.data(), static_cast<DWORD>(path.size())));
    return path.substr(0, path.find_last_of(L"\\/") + 1) + L"mgpu-xefg.log";
}

FILE* openLog() {
    const std::wstring path = logPath();
    const std::wstring previous = path.substr(0, path.size() - 4) + L".previous.log";
    MoveFileExW(path.c_str(), previous.c_str(), MOVEFILE_REPLACE_EXISTING);  // la primera vez no hay
    return _wfsopen(path.c_str(), L"w", _SH_DENYWR);
}

}  // namespace

void logLine(const char* format, ...) {
    static std::mutex mutex;
    static FILE* file = nullptr;  // sin destructor: el sistema lo cierra al terminar el proceso
    std::lock_guard lock(mutex);
    if (!file) file = openLog();
    if (!file) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    std::fprintf(file, "%02u:%02u:%02u.%03u  ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list args;
    va_start(args, format);
    std::vfprintf(file, format, args);
    va_end(args);
    std::fputc('\n', file);
    std::fflush(file);
}
