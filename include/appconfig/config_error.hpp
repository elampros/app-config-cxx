// appconfig - reading, writing and validating a JSON configuration file.
//
// Target platform: json-c 0.11 on CentOS 7 (gcc 4.8.5, C++11).
//
// Always compile with: -std=c++11 -Wall -Wextra -pedantic
//
// https://github.com/elampros/app-config-cxx

#ifndef APPCONFIG_CONFIG_ERROR_HPP
#define APPCONFIG_CONFIG_ERROR_HPP

#include <stdexcept>
#include <string>

namespace appconfig {

// The only thing this library throws. It keeps the three parts of the message
// apart, so a program can log them, show them or group them its own way:
//
//   source   where the configuration came from  "/etc/myapp/config.json"
//   where    which setting it is about          "network.devices[1].port"
//   problem  what is wrong with it              "70000 is out of range 1..65535"
//
// what() puts them together with ": " between them, which is what a person
// reading a log wants to see:
//
//   /etc/myapp/config.json: network.devices[1].port: 70000 is out of range 1..65535
//
// Either of the first two can be empty - a problem with the file as a whole has
// no setting to name - and then it is left out of the message.
class ConfigError : public std::runtime_error {
public:
    ConfigError(const std::string& source, const std::string& where,
                const std::string& problem)
        : std::runtime_error(buildMessage(source, where, problem)),
          source_(source),
          where_(where),
          problem_(problem) {}

    const std::string& source() const { return source_; }
    const std::string& where() const { return where_; }
    const std::string& problem() const { return problem_; }

private:
    static std::string buildMessage(const std::string& source,
                                    const std::string& where,
                                    const std::string& problem) {
        std::string message;
        if (!source.empty()) {
            message += source + ": ";
        }
        if (!where.empty()) {
            message += where + ": ";
        }
        return message + problem;
    }

    std::string source_;
    std::string where_;
    std::string problem_;
};

}  // namespace appconfig

#endif  // APPCONFIG_CONFIG_ERROR_HPP
