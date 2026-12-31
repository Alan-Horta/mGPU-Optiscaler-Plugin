#include "adapters/ngx/helix_library.h"

#include "common/errors.h"
#include "common/log.h"
#include "common/paths.h"

#include <format>
#include <mutex>

namespace fs = std::filesystem;

namespace {

// Donde la pone el paquete de su autor dentro de OptiScaler (custom/<nombre>/dlssg, CustomProviders.h).
// <OptiScaler>\custom\mgpu-xefg\ffx_fg\mgpu-xefg.dll -> <OptiScaler>\custom\HelixSR-FG\dlssg\nvngx_dlssg.dll
fs::path expected() { return pluginFolder().parent_path().parent_path() / L"HelixSR-FG" / L"dlssg" / L"nvngx_dlssg.dll"; }

// Sus ajustes son del usuario: solo se leen, para avisar del que estorba aquí.
void checkSettings(const fs::path& dll) {
    const fs::path ini = dll.parent_path() / L"helixsr.ini";
    wchar_t pacing[16]{};
    GetPrivateProfileStringW(L"DlssFrameGeneration", L"LatencyPacing", L"on", pacing, static_cast<DWORD>(std::size(pacing)), ini.c_str());
    if (_wcsicmp(pacing, L"off") == 0) return;
    logLine("HelixSR: set LatencyPacing = off in %s. This plugin does its own pacing and the two can get in each other's way", shown(ini).c_str());
}

template <class F>
void find(HMODULE dll, const char* name, F& to) {
    to = reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(dll, name)));
    if (!to) throw HrError(HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND), std::string("this HelixSR file isn't one the plugin can use: it has no ") + name);
}

}  // namespace

const HelixLibrary& loadHelix() {
    static std::mutex mutex;
    static HelixLibrary library;
    std::lock_guard lock(mutex);
    if (library.shutdown) return library;
    const fs::path path = expected();
    std::error_code error;
    if (!fs::exists(path, error))
        throw HrError(HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND), "HelixSR isn't installed. It isn't included: download it from its author's page and copy its "
                                                                "HelixSR-FG folder into OptiScaler's custom folder. The file should be at " + shown(path));
    // Guarda un solo dispositivo para todo el proceso (supuesto): si ya genera para el juego, sería el de la otra GPU.
    if (GetModuleHandleW(path.c_str()))
        throw HrError(HRESULT_FROM_WIN32(ERROR_BUSY), "OptiScaler is already using HelixSR on the game's GPU. Pick another FG Nvngx in OptiScaler and restart the game");
    const HMODULE dll = LoadLibraryExW(path.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!dll) {
        const DWORD code = GetLastError();
        throw HrError(HRESULT_FROM_WIN32(code), std::format("{} doesn't load (error {})", shown(path), code));
    }
    HelixLibrary l;
    try {
        find(dll, "NVSDK_NGX_D3D12_Init_Ext", l.init);
        find(dll, "NVSDK_NGX_D3D12_PopulateParameters_Impl", l.populate);
        find(dll, "NVSDK_NGX_D3D12_CreateFeature", l.create);
        find(dll, "NVSDK_NGX_D3D12_EvaluateFeature", l.evaluate);
        find(dll, "NVSDK_NGX_D3D12_ReleaseFeature", l.release);
        find(dll, "NVSDK_NGX_D3D12_Shutdown1", l.shutdown);
    } catch (...) {
        FreeLibrary(dll);  // si no, el siguiente intento diría que ya la usa OptiScaler
        throw;
    }
    checkSettings(path);
    return library = l;
}
