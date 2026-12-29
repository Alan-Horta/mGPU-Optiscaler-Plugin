#pragma once

#include "common/handle.h"

#include <dxgi1_6.h>

#include <mutex>

// Lo que el juego espera en GetFrameLatencyWaitableObject: un permiso por frame pendiente.
class LatencyCredits {
public:
    explicit LatencyCredits(UINT frames);
    void setLimit(UINT frames);
    // Nunca deja más permisos que el límite, aunque el juego no espere el objeto.
    void release(unsigned frames);
    void refill() { release(DXGI_MAX_SWAP_CHAIN_BUFFERS); }
    HANDLE duplicate() const;

private:
    Handle semaphore_;
    std::mutex mutex_;
    UINT limit_;
};
