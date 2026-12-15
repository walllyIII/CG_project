#include "app/app.hpp"
#include "app/cli.hpp"
#include "engine/log.hpp"
#include "engine/paths.hpp"

#include <cstdio>
#include <string>

int main(int argc, char** argv) {
    Options options;
    std::string error;
    if (!parseOptions(argc, argv, options, error)) {
        std::printf("argument error: %s\n\n", error.c_str());
        printUsage();
        return 2;
    }
    if (options.help) {
        printUsage();
        return 0;
    }

    std::string logName = "titanic_interactive.log";
    switch (options.mode) {
        case Options::Mode::Capture: logName = "titanic_capture.log"; break;
        case Options::Mode::Record: logName = "titanic_record.log"; break;
        case Options::Mode::Benchmark: logName = "titanic_benchmark.log"; break;
        default: break;
    }
    logger::init(paths::join(paths::exeDir(), logName));

    App app;
    int rc = app.run(options);
    logger::info("exit code %d", rc);
    logger::shutdown();
    return rc;
}
