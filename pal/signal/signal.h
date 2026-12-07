#pragma once

namespace avm::pal {

using InterruptHandler = void (*)();

// Installs a handler invoked on Ctrl+C (Windows) / SIGINT and SIGTERM (Linux).
bool install_interrupt_handler(InterruptHandler handler);

} // namespace avm::pal
