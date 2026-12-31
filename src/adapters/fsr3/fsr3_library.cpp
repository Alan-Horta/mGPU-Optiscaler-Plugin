#include "adapters/fsr3/fsr3_library.h"

#include "common/errors.h"
#include "common/log.h"

#include <filesystem>
#include <format>
#include <mutex>

namespace fs = std::filesystem;

namespace {

constexpr wchar_t kOriginal[] = L"amd_fidelityfx_framegeneration_dx12.dll";
// OptiScaler intercepta las funciones de la original, porque es la que usan los juegos: lo que le pidiéramos volvería a él y de ahí
// al plugin (FfxApi_Proxy.h, InitFfxDx12_FG). A esta no, porque busca el nombre completo. El principio se queda igual: por él decide a
// quién no ocultarle que la GPU es de AMD (Dxgi_Spoofing.cpp).
constexpr wchar_t kOurs[] = L"amd_fidelityfx_framegeneration_dx12_mgpu.dll";

std::string shown(const fs::path& path) {
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

fs::path moduleFolder(HMODULE module) {
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size())));
    return fs::path(path).parent_path();
}

fs::path pluginFolder() {
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&loadFsr3), &self);
    return moduleFolder(self);
}

bool isSameFile(const fs::path& a, const fs::path& b) {
    std::error_code e1, e2, e3, e4;
    const bool same = fs::file_size(a, e1) == fs::file_size(b, e2) && fs::last_write_time(a, e3) == fs::last_write_time(b, e4);
    return same && !e1 && !e2 && !e3 && !e4;
}

// <OptiScaler>\custom\mgpu-xefg\ffx_fg\mgpu-xefg.dll -> <OptiScaler>\custom\mgpu-xefg\fsr3\<kOurs>.
// Se copia la primera vez que se usa y cuando OptiScaler trae otra. No va junto al plugin: OptiScaler tomaría esa DLL como el plugin.
fs::path copyOfOurs() {
    const fs::path folder = pluginFolder().parent_path();
    fs::path original = folder.parent_path().parent_path() / kOriginal;
    const std::string expected = shown(original);
    std::error_code error;
    if (!fs::exists(original, error)) original = moduleFolder(nullptr) / kOriginal;  // junto al juego
    const fs::path copy = folder / L"fsr3" / kOurs;
    const bool have = fs::exists(copy, error);
    if (!fs::exists(original, error)) {
        if (have) return copy;
        throw HrError(HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND), "FSR 3's file is missing. It comes with OptiScaler and should be at " + expected);
    }
    if (have && isSameFile(original, copy)) return copy;
    fs::create_directories(copy.parent_path(), error);
    if (!CopyFileW(original.c_str(), copy.c_str(), FALSE)) {
        const DWORD code = GetLastError();
        if (!have) throw HrError(HRESULT_FROM_WIN32(code), std::format("couldn't copy FSR 3's file to {} (error {})", shown(copy), code));
        logLine("FSR 3: couldn't update %s (error %lu); using the one that was there", shown(copy).c_str(), code);
    }
    return copy;
}

template <class F>
F find(HMODULE dll, const char* name) {
    const auto found = reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(dll, name)));
    if (!found) throw HrError(HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND), std::string("FSR 3's file has no ") + name);
    return found;
}

}  // namespace

const Fsr3Library& loadFsr3() {
    static std::mutex mutex;
    static Fsr3Library library;
    std::lock_guard lock(mutex);
    if (library.dispatch) return library;
    const fs::path path = copyOfOurs();
    const HMODULE dll = LoadLibraryExW(path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!dll) {
        const DWORD code = GetLastError();
        throw HrError(HRESULT_FROM_WIN32(code), std::format("{} doesn't load (error {})", shown(path), code));
    }
    Fsr3Library l;
    l.create = find<PfnFfxCreateContext>(dll, "ffxCreateContext");
    l.destroy = find<PfnFfxDestroyContext>(dll, "ffxDestroyContext");
    l.configure = find<PfnFfxConfigure>(dll, "ffxConfigure");
    l.query = find<PfnFfxQuery>(dll, "ffxQuery");
    l.dispatch = find<PfnFfxDispatch>(dll, "ffxDispatch");
    return library = l;
}
