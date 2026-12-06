// What a program that uses appconfig looks like from the outside.
//
// This one is deliberately small and says nothing about CMake, so that the same
// file can be built two ways, which is what CI does with it:
//
//   * as a subproject, by tests/consumer/CMakeLists.txt, in a CMake project
//     that pulls jsonw in itself - the case where appconfig has to use the
//     jsonw target that is already there instead of adding a second one
//
//   * against the installed headers, with nothing but -I and -ljson-c
//
// It returns non-zero if anything is not as the README says, so CI can simply
// run it.

#include "appconfig/appconfig.hpp"

#include <iostream>
#include <string>

#if APPCONFIG_VERSION_NUMBER < 100
#error this program needs appconfig 0.1.0 or newer
#endif

struct ServerSettings {
    std::string host;
    int port;

    ServerSettings() : host(), port(0) {}

    void describe(appconfig::Binder& binder) {
        binder.required("host", host).notEmpty();
        binder.optional("port", port, 8080).inRange(1, 65535);
    }
};

static int complain(const std::string& what) {
    std::cerr << "consumer: " << what << std::endl;
    return 1;
}

int main() {
    std::cout << "appconfig " << appconfig::version() << " (header says "
              << APPCONFIG_VERSION_STRING << ")" << std::endl;

    if (appconfig::version() != APPCONFIG_VERSION_STRING) {
        return complain("version() and the macro disagree");
    }

    const ServerSettings settings = appconfig::loadFromText<ServerSettings>(
        "{ \"host\": \"127.0.0.1\" }", "the built-in configuration");
    if (settings.host != "127.0.0.1") {
        return complain("the host was not read");
    }
    if (settings.port != 8080) {
        return complain("the default port was not used");
    }

    try {
        const ServerSettings wrong = appconfig::loadFromText<ServerSettings>(
            "{ \"host\": \"\" }", "the built-in configuration");
        (void)wrong;
        return complain("a configuration that is wrong was accepted");
    } catch (const appconfig::ConfigError& error) {
        const std::string expected =
            "the built-in configuration: host: must not be empty";
        if (std::string(error.what()) != expected) {
            return complain("the message was \"" + std::string(error.what()) +
                            "\" instead of \"" + expected + "\"");
        }
    }

    std::cout << "consumer: ok" << std::endl;
    return 0;
}
