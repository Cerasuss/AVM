#include "signal.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <csignal>
#endif

namespace avm::pal {

namespace {

InterruptHandler g_handler = nullptr;

#if defined(_WIN32)
BOOL WINAPI console_ctrl_handler(DWORD ctrl_type)
{
    if (ctrl_type == CTRL_C_EVENT || ctrl_type == CTRL_BREAK_EVENT || ctrl_type == CTRL_CLOSE_EVENT) {
        if (g_handler != nullptr) {
            g_handler();
        }
        return TRUE;
    }
    return FALSE;
}
#else
extern "C" void posix_signal_handler(int)
{
    if (g_handler != nullptr) {
        g_handler();
    }
}
#endif

} // namespace

bool install_interrupt_handler(InterruptHandler handler)
{
    g_handler = handler;
#if defined(_WIN32)
    return SetConsoleCtrlHandler(console_ctrl_handler, TRUE) != 0;
#else
    struct sigaction action = {};
    action.sa_handler = posix_signal_handler;
    sigemptyset(&action.sa_mask);
    action.sa_flags = 0;
    if (sigaction(SIGINT, &action, nullptr) != 0) {
        return false;
    }
    if (sigaction(SIGTERM, &action, nullptr) != 0) {
        return false;
    }
    return true;
#endif
}

} // namespace avm::pal
