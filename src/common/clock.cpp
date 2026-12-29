#include "common/clock.h"

#include "common/errors.h"

double nowMs() {
    static const double perMs = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return static_cast<double>(f.QuadPart) / 1000.0;
    }();
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return static_cast<double>(t.QuadPart) / perMs;
}

PreciseTimer::PreciseTimer() : timer_(CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS)) {
    if (!timer_) HR(HRESULT_FROM_WIN32(GetLastError()));
}

bool PreciseTimer::waitUntil(double when, HANDLE stop) const {
    constexpr double kSpin = 0.7;  // lo último se espera girando
    if (const double left = when - nowMs() - kSpin; left > 0) {
        LARGE_INTEGER due;
        due.QuadPart = -static_cast<LONGLONG>(left * 10'000);
        HR(SetWaitableTimer(timer_.get(), &due, 0, nullptr, nullptr, FALSE) ? S_OK : HRESULT_FROM_WIN32(GetLastError()));
        const HANDLE handles[] = {timer_.get(), stop};
        const DWORD result = WaitForMultipleObjects(stop ? 2 : 1, handles, FALSE, INFINITE);
        if (result == WAIT_OBJECT_0 + 1) return false;
        // Sin esto, un error aquí solo se nota en que la espera gasta un núcleo.
        if (result != WAIT_OBJECT_0) HR(HRESULT_FROM_WIN32(GetLastError()));
    }
    while (nowMs() < when) YieldProcessor();
    return true;
}
