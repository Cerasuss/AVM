#pragma once

namespace avm {

// Host application: command line parsing, config load, logger init, module
// loading and lifecycle, work loop coordination, shutdown and cleanup.
class AvmApp {
public:
    int run(int argc, char** argv);
};

} // namespace avm
