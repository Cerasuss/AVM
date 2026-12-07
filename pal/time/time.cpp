#include "time.h"

#include <chrono>
#include <cstdio>
#include <ctime>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <time.h>
#endif

namespace avm::pal {

std::int64_t monotonic_ms()
{
#if defined(_WIN32)
    static LARGE_INTEGER frequency = {};
    LARGE_INTEGER counter = {};
    if (frequency.QuadPart == 0) {
        QueryPerformanceFrequency(&frequency);
    }
    QueryPerformanceCounter(&counter);
    return static_cast<std::int64_t>(counter.QuadPart * 1000 / frequency.QuadPart);
#else
    timespec ts = {};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<std::int64_t>(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000;
#endif
}

void sleep_ms(std::int64_t milliseconds)
{
    if (milliseconds <= 0) {
        return;
    }
#if defined(_WIN32)
    Sleep(static_cast<DWORD>(milliseconds));
#else
    timespec ts = {};
    ts.tv_sec = static_cast<time_t>(milliseconds / 1000);
    ts.tv_nsec = static_cast<long>((milliseconds % 1000) * 1000000);
    nanosleep(&ts, nullptr);
#endif
}

std::string wall_time_string()
{
    using namespace std::chrono;
    const auto now = system_clock::now();
    const auto ms = duration_cast<milliseconds>(now.time_since_epoch()).count();
    const std::time_t seconds = static_cast<std::time_t>(ms / 1000);
    const int millis = static_cast<int>(ms % 1000);

    std::tm tm_value = {};
#if defined(_WIN32)
    if (localtime_s(&tm_value, &seconds) != 0) {
        return std::string();
    }
#else
    if (localtime_r(&seconds, &tm_value) == nullptr) {
        return std::string();
    }
#endif

    char buffer[32] = {};
    std::snprintf(buffer, sizeof(buffer), "%04d-%02d-%02d %02d:%02d:%02d.%03d",
                  tm_value.tm_year + 1900, tm_value.tm_mon + 1, tm_value.tm_mday,
                  tm_value.tm_hour, tm_value.tm_min, tm_value.tm_sec, millis);
    return buffer;
}

} // namespace avm::pal
