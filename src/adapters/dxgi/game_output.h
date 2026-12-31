// La salida del juego sin su API: qué pasa con cada frame desde que lo presenta hasta que sale por la segunda GPU.
// La usan las dos entradas, GameSwapChain (DXGI) y VulkanSwapchain; ellas son dueñas de los buffers donde dibuja el juego.
//
// Es dueña de la cola del juego, de las copias de sus datos, de la salida real y del recorrido entre las dos.
// Todo se puede llamar desde cualquier hilo. Quien necesite hacer varias cosas sin que otro hilo se meta, usa lock().
#pragma once

#include "adapters/d3d12/game_inputs.h"
#include "adapters/d3d12/game_queue.h"
#include "adapters/dxgi/second_gpu_output.h"
#include "application/frame_pipeline.h"
#include "common/errors.h"
#include "common/log.h"

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

// Arma el recorrido para esos buffers del juego. Lo decide quien arma el plugin, no la salida.
using PipelineFactory = std::function<std::unique_ptr<FramePipeline>(GameQueue& game, const std::vector<ID3D12Resource*>& buffers, const GameInputs& inputs,
                                                                     SecondGpuOutput& output, std::function<void(unsigned)> onConsumed)>;

// Ejecuta body; si lanza, lo escribe en el registro y devuelve su código.
template <class F>
HRESULT guarded(const char* where, F&& body) {
    try {
        return body();
    } catch (const std::exception& e) {
        logLine("ERROR in %s: %s", where, e.what());
        return codeOf(e);
    }
}

class GameOutput {
public:
    GameOutput(std::unique_ptr<GameQueue> game, std::unique_ptr<InputCopier> copier, std::unique_ptr<SecondGpuOutput> output, PipelineFactory makePipeline);
    ~GameOutput() { shutdown(); }

    std::unique_lock<std::recursive_mutex> lock() { return std::unique_lock(mutex_); }
    // Cierra la salida aunque alguien conserve una referencia, para poder crear otra en la misma ventana.
    void shutdown();
    bool isShutdown() const { return !output_; }

    ID3D12Device* gameDevice() const { return game_->device(); }
    // Tamaño y formato de ahora.
    DXGI_SWAP_CHAIN_DESC1 desc() const;

    // ---- Los buffers del juego: con lock()
    // Empieza a llevar frames de esos buffers, que deben vivir hasta detach(). onConsumed: cuántos frames dejaron de estar pendientes.
    void attach(const std::vector<ID3D12Resource*>& buffers, std::function<void(unsigned)> onConsumed);
    // Para los hilos y vacía las dos GPUs: después se pueden soltar los buffers.
    void detach();
    HRESULT resize(UINT width, UINT height, DXGI_FORMAT format, UINT flags) { return output_->resize(width, height, format, flags); }

    // ---- Cada frame: con lock()
    // false si no hay a dónde presentar: cerrada o sin buffers.
    bool ready() const { return output_ && pipeline_; }
    HRESULT failure() const { return pipeline_->failure(); }
    // El juego terminó de enviar el dibujo de ese buffer. Devuelve el número del frame, o 0 si se pierde: la segunda GPU
    // no alcanza o la pantalla está cambiando. Un buffer no se vuelve a escribir hasta que salga el último frame que lo usó.
    UINT64 show(std::size_t buffer, const PresentMode& mode);
    // Un Present que no se puede mostrar: el juego lo dibujó igual, y drain() también tiene que esperarlo.
    void discard() { game_->markDrawn(++frame_); }
    void holdGameUntilSent(UINT64 frame) { pipeline_->holdGameUntilSent(frame); }
    // El juego nunca se adelanta a su propia GPU más de lo que permitiría DXGI.
    void waitBehind(UINT frames);
    UINT64 frames() const { return frame_; }

    // Detiene al juego si la salida va más lenta. Sin lock(): otro hilo puede cerrar o cambiar el tamaño.
    // Va al final de su Present: así el frame siguiente empieza con el ratón más reciente.
    void pace();
    // Graba en la lista del juego la copia de los datos del frame que sigue. El juego la envía a su
    // cola antes del Present de ese frame. Entre las dos cosas nadie puede cambiar el tamaño ni cerrar:
    // OptiScaler lo asegura con su propio mutex (UseMutexForSwapchain, encendido por defecto).
    void captureInputs(const InputTextures& textures);

    // ---- La swapchain real
    template <class F>
    HRESULT forward(F&& call) {
        ComPtr<IDXGISwapChain4> real;
        {
            std::lock_guard lock(realMutex_);
            real = real_;
        }
        return real ? call(real.Get()) : DXGI_ERROR_INVALID_CALL;
    }
    // El juego la elige aparte del formato: la que presenta la aplica y al generador se le dice con cada frame.
    HRESULT setColorSpace(DXGI_COLOR_SPACE_TYPE space);
    // Un cambio de pantalla no puede cruzarse con un Present del otro hilo. Se hace sin el mutex:
    // Windows avisa a la ventana antes de volver, y ella puede llamar aquí a cambiar el tamaño.
    HRESULT changeMode(const char* name, const std::function<HRESULT(IDXGISwapChain4*)>& call);

private:
    void releaseInputs();
    ColorEncoding encoding() const;

    const std::unique_ptr<GameQueue> game_;
    const std::unique_ptr<InputCopier> copier_;
    const PipelineFactory makePipeline_;

    std::recursive_mutex mutex_;  // Present, cambios de tamaño y cierre no se cruzan
    GameInputs inputs_;
    UINT64 frame_ = 0;
    double nextPresent_ = 0;      // cuándo puede volver el juego de su Present
    UINT64 lastSent_ = 0;         // último que aceptó el recorrido actual
    DXGI_FORMAT format_ = DXGI_FORMAT_UNKNOWN;  // de los buffers de ahora
    std::atomic<DXGI_COLOR_SPACE_TYPE> colorSpace_ = DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709;
    unsigned modeChanges_ = 0;    // en curso: mientras, no se presenta
    std::function<void(unsigned)> onConsumed_;
    std::unique_ptr<SecondGpuOutput> output_;
    std::unique_ptr<FramePipeline> pipeline_;  // se destruye antes que output_ y que las imágenes

    std::mutex realMutex_;
    ComPtr<IDXGISwapChain4> real_;  // la misma de output_, para las llamadas que pasan directo
};
