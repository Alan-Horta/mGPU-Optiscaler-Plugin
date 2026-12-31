// Lo que escribe dlssg-to-xefg va a nuestro registro. Sustituye a su Log.cpp, que abriría un archivo
// con el mismo nombre que el nuestro. Counted repite su criterio (FakeMichau, GPL-3.0).
#include "Log.h"

#include "common/log.h"

#include <cstdint>
#include <map>
#include <mutex>

void Log::Write(std::string_view level, std::string_view message) {
    logLine("XeFG [%.*s] %.*s", static_cast<int>(level.size()), level.data(), static_cast<int>(message.size()), message.data());
}

void Log::Counted(std::string_view level, const std::string& message) {
    static std::mutex mutex;
    static std::map<std::string, std::uint64_t> counts;
    std::uint64_t count = 0;
    {
        std::lock_guard lock(mutex);
        if (counts.size() >= 200 && !counts.contains(message)) return;
        count = ++counts[message];
    }
    std::uint64_t next = 1;
    while (next < count) next *= 10;
    if (next == count) Write(level, count == 1 ? message : std::format("{} ({} times)", message, count));
}
