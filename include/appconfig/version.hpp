// appconfig - the version of the library.
//
// This header is the one place the version is written down. CMake reads the
// three numbers out of it, so the project version and the header can never say
// different things.
//
// https://github.com/elampros/app-config-cxx

#ifndef APPCONFIG_VERSION_HPP
#define APPCONFIG_VERSION_HPP

#include <string>

#define APPCONFIG_VERSION_MAJOR 0
#define APPCONFIG_VERSION_MINOR 1
#define APPCONFIG_VERSION_PATCH 1

#define APPCONFIG_VERSION_STRING "0.1.1"

// One number to compare against, so a program can ask for what it needs:
//
//   #if APPCONFIG_VERSION_NUMBER < 200
//   #error appconfig 0.2.0 or newer is needed
//   #endif
#define APPCONFIG_VERSION_NUMBER                                  \
    (APPCONFIG_VERSION_MAJOR * 10000 + APPCONFIG_VERSION_MINOR * 100 + \
     APPCONFIG_VERSION_PATCH)

namespace appconfig {

// The same string, for a log line or a --version flag.
inline std::string version() { return APPCONFIG_VERSION_STRING; }

}  // namespace appconfig

#endif  // APPCONFIG_VERSION_HPP
