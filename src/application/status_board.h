// Lo último que se sabe de la salida, para el menú. El hilo que presenta escribe una vez por segundo y el que
// dibuja el menú copia. No se le pregunta a la swapchain: el menú se dibuja dentro de su Present.
#pragma once

#include "application/pipeline_stats.h"

#include <mutex>
#include <string>

struct OutputStatus {
    std::string gameGpu, outputGpu;  // de la última salida; vacíos si no hubo
    std::string problem;             // por qué no se pudo crear; vacío si se pudo
    unsigned refreshHz = 0;          // de su monitor; 0 si no se sabe
    PipelineSummary summary;
    double summaryAt = 0;  // nowMs(); 0 si aún no hay
};

class StatusBoard {
public:
    void opened(std::string gameGpu, std::string outputGpu, unsigned refreshHz) {
        std::lock_guard lock(mutex_);
        status_ = {std::move(gameGpu), std::move(outputGpu), {}, refreshHz, {}, 0};
    }
    void failed(std::string why) {
        std::lock_guard lock(mutex_);
        status_.problem = std::move(why);
    }
    void update(const PipelineSummary& summary, double now) {
        std::lock_guard lock(mutex_);
        status_.summary = summary;
        status_.problem.clear();  // hay una salida que sí funciona
        status_.summaryAt = now;
    }
    OutputStatus read() const {
        std::lock_guard lock(mutex_);
        return status_;
    }

private:
    mutable std::mutex mutex_;
    OutputStatus status_;
};
