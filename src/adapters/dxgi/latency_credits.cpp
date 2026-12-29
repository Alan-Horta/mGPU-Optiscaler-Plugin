#include "adapters/dxgi/latency_credits.h"

#include "common/errors.h"

#include <algorithm>

LatencyCredits::LatencyCredits(UINT frames) : semaphore_(CreateSemaphoreW(nullptr, static_cast<LONG>(frames), DXGI_MAX_SWAP_CHAIN_BUFFERS, nullptr)), limit_(frames) {
    if (!semaphore_) throw HrError(HRESULT_FROM_WIN32(GetLastError()), "CreateSemaphore");
}

void LatencyCredits::setLimit(UINT frames) {
    unsigned added = 0;
    {
        std::lock_guard lock(mutex_);
        if (frames > limit_) added = frames - limit_;
        limit_ = frames;
    }
    release(added);
}

void LatencyCredits::release(unsigned frames) {
    std::lock_guard lock(mutex_);
    unsigned free = 0;
    while (WaitForSingleObject(semaphore_.get(), 0) == WAIT_OBJECT_0) ++free;
    if (const unsigned total = std::min(free + frames, limit_)) ReleaseSemaphore(semaphore_.get(), static_cast<LONG>(total), nullptr);
}

HANDLE LatencyCredits::duplicate() const {
    HANDLE copy = nullptr;
    const HANDLE self = GetCurrentProcess();
    return DuplicateHandle(self, semaphore_.get(), self, &copy, 0, FALSE, DUPLICATE_SAME_ACCESS) ? copy : nullptr;
}
