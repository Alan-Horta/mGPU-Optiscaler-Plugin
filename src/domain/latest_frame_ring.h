// Reparto de los frames entre dos etapas que no se esperan. C++ puro: los fences entran como números.
//
// Dueño de un slot en cada estado:
//   Free    -> nadie.
//   Filling -> quien entrega, que graba y envía el trabajo.
//   Pending -> la GPU que lo hace, hasta que "ready" llega a seq; después, nadie: se entrega o se descarta.
//              Si se entrega antes de que termine (takeNewest con un ready más adelantado que el de acquire),
//              quien recibe tiene que esperarla.
//   Dropped -> la GPU que lo hacía: se perdió sin entregarse, pero no se reutiliza hasta que "ready" llega a seq.
//   Reading -> quien recibe y su GPU, hasta que "released" llega a releaseValue.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>

template <class Payload, std::size_t N>
class LatestFrameRing {
public:
    // onLost(payload), opcional, se llama con cada frame que se pierde. Corre con el mutex tomado: solo para contar.
    struct Ignore {
        void operator()(const Payload&) const {}
    };
    struct Acquired {
        std::optional<std::size_t> slot;  // vacío si las GPUs usan todos
        unsigned dropped = 0;
    };
    struct Taken {
        std::size_t slot = 0;
        std::uint64_t seq = 0;
        Payload payload{};
        unsigned dropped = 0;
    };

    // Pasa a Filling un slot libre o, si no hay, el listo más viejo, que se pierde.
    template <class F = Ignore>
    Acquired acquire(std::uint64_t ready, std::uint64_t released, F&& onLost = {}) {
        std::lock_guard lock(mutex_);
        for (std::size_t i = 0; i < N; ++i) {
            Slot& s = slots_[i];
            if (s.state == State::Reading && released >= s.releaseValue) s.state = State::Free;
            if (s.state == State::Dropped && ready >= s.seq) s.state = State::Free;
            if (s.state != State::Free) continue;
            s.state = State::Filling;
            return {i, 0};
        }
        std::optional<std::size_t> oldest;
        for (std::size_t i = 0; i < N; ++i) {
            if (!isReady(slots_[i], ready)) continue;
            if (!oldest || slots_[i].seq < slots_[*oldest].seq) oldest = i;
        }
        if (!oldest) return {};
        onLost(slots_[*oldest].payload);
        slots_[*oldest].state = State::Filling;
        return {oldest, 1};
    }

    // Devuelve sin usar lo que dio acquire().
    void cancel(std::size_t slot) {
        std::lock_guard lock(mutex_);
        slots_[slot].state = State::Free;
    }

    void publish(std::size_t slot, std::uint64_t seq, const Payload& payload) {
        std::lock_guard lock(mutex_);
        slots_[slot] = {State::Pending, seq, 0, payload};
    }

    // Pasa a Reading el listo más nuevo y descarta los anteriores.
    template <class F = Ignore>
    std::optional<Taken> takeNewest(std::uint64_t ready, std::uint64_t releaseValue, F&& onLost = {}) {
        std::lock_guard lock(mutex_);
        std::optional<std::size_t> newest;
        for (std::size_t i = 0; i < N; ++i) {
            if (isReady(slots_[i], ready) && (!newest || slots_[i].seq > slots_[*newest].seq)) newest = i;
        }
        if (!newest) return std::nullopt;
        Taken taken{*newest, slots_[*newest].seq, slots_[*newest].payload, 0};
        for (std::size_t i = 0; i < N; ++i) {
            if (i == *newest || !isReady(slots_[i], ready)) continue;
            onLost(slots_[i].payload);
            slots_[i].state = State::Dropped;  // el ready de aquí puede ir adelantado: lo libera acquire(), con el suyo
            ++taken.dropped;
        }
        slots_[*newest].state = State::Reading;
        slots_[*newest].releaseValue = releaseValue;
        return taken;
    }

    bool hasReady(std::uint64_t ready) const {
        std::lock_guard lock(mutex_);
        for (const Slot& s : slots_) {
            if (isReady(s, ready)) return true;
        }
        return false;
    }

    // El seq más bajo sin entregar: cuando "ready" llegue a él habrá algo que tomar. 0 si no hay.
    std::uint64_t nextPending() const {
        std::lock_guard lock(mutex_);
        std::uint64_t next = 0;
        for (const Slot& s : slots_) {
            if (s.state == State::Pending && (!next || s.seq < next)) next = s.seq;
        }
        return next;
    }

    // Solo con las dos GPUs paradas. Devuelve cuántos frames quedaron sin entregar.
    template <class F = Ignore>
    unsigned reset(F&& onLost = {}) {
        std::lock_guard lock(mutex_);
        unsigned lost = 0;
        for (Slot& s : slots_) {
            if (s.state == State::Pending) {
                onLost(s.payload);
                ++lost;
            }
            s = {};
        }
        return lost;
    }

private:
    enum class State { Free, Filling, Pending, Dropped, Reading };
    struct Slot {
        State state = State::Free;
        std::uint64_t seq = 0;
        std::uint64_t releaseValue = 0;
        Payload payload{};
    };
    static bool isReady(const Slot& s, std::uint64_t ready) { return s.state == State::Pending && s.seq <= ready; }

    mutable std::mutex mutex_;
    std::array<Slot, N> slots_{};
};
