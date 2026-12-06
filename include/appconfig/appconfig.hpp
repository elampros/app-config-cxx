// appconfig - reading, writing and validating a JSON configuration file.
//
// This is the header to include. A settings class of the application's own says
// what it holds, once:
//
//   struct AppSettings {
//       std::string     site;
//       NetworkSettings network;
//       std::vector<DeviceSettings> devices;
//
//       void describe(appconfig::Binder& binder) {
//           binder.required("site", site).notEmpty();
//           binder.section("network", network);
//           binder.sectionList("devices", devices).minSize(1);
//       }
//   };
//
// and the program reads it in one line:
//
//   AppSettings settings = appconfig::loadFromFile<AppSettings>("/etc/myapp/config.json");
//
// which either returns settings that passed every check the classes describe,
// or throws appconfig::ConfigError naming the file, the setting and the problem.
//
// https://github.com/elampros/app-config-cxx

#ifndef APPCONFIG_APPCONFIG_HPP
#define APPCONFIG_APPCONFIG_HPP

#include "appconfig/binder.hpp"
#include "appconfig/config_error.hpp"
#include "appconfig/version.hpp"

#include "jsonw/json_value.hpp"

#include <fstream>
#include <sstream>
#include <string>

namespace appconfig {

namespace detail {

// appconfig reads and writes the file itself rather than through jsonw, so that
// every message is built the same way and names the file once, not twice.
inline std::string readWholeFile(const std::string& filePath) {
    std::ifstream file(filePath.c_str());
    if (!file) {
        throw ConfigError(filePath, std::string(), "cannot open the file for reading");
    }
    std::ostringstream fileContent;
    fileContent << file.rdbuf();
    if (file.bad()) {
        throw ConfigError(filePath, std::string(), "cannot read the file");
    }
    return fileContent.str();
}

inline void writeWholeFile(const std::string& filePath, const std::string& content) {
    std::ofstream file(filePath.c_str());
    if (!file) {
        throw ConfigError(filePath, std::string(), "cannot open the file for writing");
    }
    file << content << std::endl;
    if (!file) {
        throw ConfigError(filePath, std::string(), "cannot write the file");
    }
}

inline jsonw::JsonValue parseRootObject(const std::string& text,
                                        const std::string& source) {
    jsonw::JsonValue root = jsonw::JsonValue::createEmptyObject();
    try {
        root = jsonw::JsonValue::parseFromText(text);
    } catch (const jsonw::JsonError& error) {
        throw ConfigError(source, std::string(), error.what());
    }
    if (root.valueType() != jsonw::ValueType::Object) {
        throw ConfigError(source, std::string(),
                          "the configuration has to be a JSON object, but it is " +
                              jsonw::describeValueType(root.valueType()));
    }
    return root;
}

// One describe() serves both directions, so it cannot be a const member
// function: it binds the fields it is handed. Writing never assigns to a field -
// every branch that does is behind isReading() - so nothing is written through
// this cast, and the caller keeps the const reference it is used to.
template <class Settings>
jsonw::JsonValue settingsToJson(const Settings& settings, const std::string& source,
                                Direction direction) {
    Settings& describable = const_cast<Settings&>(settings);
    jsonw::JsonValue root = jsonw::JsonValue::createEmptyObject();
    Binder binder(root, source, std::string(), direction);
    describable.describe(binder);
    return root;
}

}  // namespace detail

// ---------------------------------------------------------------------------
//  reading
// ---------------------------------------------------------------------------

// Fills settings from JSON text. source is what the messages call the text -
// a file path, a URL, the name of a database column - and is only ever shown,
// never opened.
template <class Settings>
void loadFromTextInto(Settings& settings, const std::string& text,
                      const std::string& source) {
    jsonw::JsonValue root = detail::parseRootObject(text, source);
    Binder binder(root, source, std::string(), Direction::Reading);
    try {
        settings.describe(binder);
    } catch (const jsonw::JsonError& error) {
        // appconfig asks for the type and the presence of every key before it
        // reads it, so this is a safety net and not the way problems normally
        // come out.
        throw ConfigError(source, std::string(), error.what());
    }
    binder.reportUnknownKeys();
}

template <class Settings>
void loadFromFileInto(Settings& settings, const std::string& filePath) {
    loadFromTextInto(settings, detail::readWholeFile(filePath), filePath);
}

// The same, for a settings class that can be default-constructed and returned.
template <class Settings>
Settings loadFromText(const std::string& text,
                      const std::string& source = "the configuration") {
    Settings settings;
    loadFromTextInto(settings, text, source);
    return settings;
}

template <class Settings>
Settings loadFromFile(const std::string& filePath) {
    Settings settings;
    loadFromFileInto(settings, filePath);
    return settings;
}

// ---------------------------------------------------------------------------
//  writing
// ---------------------------------------------------------------------------

// The settings as JSON, indented, with every check applied on the way out: what
// is written is a file that can be read back.
template <class Settings>
std::string toPrettyText(const Settings& settings,
                         const std::string& source = "the settings") {
    return detail::settingsToJson(settings, source, Direction::Writing)
        .toPrettyText();
}

template <class Settings>
std::string toText(const Settings& settings,
                   const std::string& source = "the settings") {
    return detail::settingsToJson(settings, source, Direction::Writing).toText();
}

template <class Settings>
void saveToFile(const Settings& settings, const std::string& filePath) {
    const std::string content =
        detail::settingsToJson(settings, filePath, Direction::Writing).toPrettyText();
    detail::writeWholeFile(filePath, content);
}

// ---------------------------------------------------------------------------
//  showing what a file should look like
// ---------------------------------------------------------------------------

// A configuration file made of the defaults: every key the settings classes
// describe, with the default of every optional one, and one entry for every
// list, so that what an entry looks like can be seen. Checks are not applied
// here - a required setting has no default to pass them with - so a sample is
// as useful as the initial values the settings classes give their fields.
//
// JSON has no comments, so this is the only way a program can hand out a
// starting point that cannot drift away from what it actually reads.
template <class Settings>
std::string sampleText() {
    Settings defaults;
    return detail::settingsToJson(defaults, "the sample", Direction::Sampling)
        .toPrettyText();
}

template <class Settings>
void saveSampleToFile(const std::string& filePath) {
    detail::writeWholeFile(filePath, sampleText<Settings>());
}

}  // namespace appconfig

#endif  // APPCONFIG_APPCONFIG_HPP
