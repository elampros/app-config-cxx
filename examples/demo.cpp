// appconfig by example: a program with a configuration file.
//
// The settings classes here are what the application owns. appconfig is handed
// them and knows nothing else about them.

#include "appconfig/appconfig.hpp"

#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

using appconfig::Binder;
using appconfig::ConfigError;

// ---------------------------------------------------------------------------
//  the application's settings
// ---------------------------------------------------------------------------

struct NetworkSettings {
    std::string host;
    int port;
    int timeoutSeconds;
    bool tlsEnabled;
    std::string certificateFile;

    NetworkSettings()
        : host("127.0.0.1"), port(1161), timeoutSeconds(30), tlsEnabled(false),
          certificateFile() {}

    void describe(Binder& binder) {
        binder.required("host", host).notEmpty();
        binder.required("port", port).inRange(1, 65535);
        binder.optional("timeout_seconds", timeoutSeconds, 30).inRange(1, 3600);
        binder.optional("tls_enabled", tlsEnabled, false);
        binder.optional("certificate_file", certificateFile, "");

        // A rule that is about two settings at once belongs here, where both of
        // them are in front of you.
        binder.require(!tlsEnabled || !certificateFile.empty(),
                       "certificate_file is needed when tls_enabled is true");
    }
};

struct LogSettings {
    std::string level;
    std::string file;

    LogSettings() : level("info"), file("/var/log/demo.log") {}

    void describe(Binder& binder) {
        binder.optional("level", level, "info")
            .oneOf({"error", "warn", "info", "debug"});
        binder.optional("file", file, "/var/log/demo.log").notEmpty();
    }
};

struct DeviceSettings {
    std::string name;
    std::string address;
    int port;

    DeviceSettings() : name("thermostat-1"), address("10.0.0.2"), port(161) {}

    void describe(Binder& binder) {
        binder.required("name", name).notEmpty();
        binder.required("address", address).notEmpty();
        binder.optional("port", port, 161).inRange(1, 65535);
    }
};

struct DemoSettings {
    std::string site;
    NetworkSettings network;
    LogSettings log;
    std::vector<DeviceSettings> devices;
    std::vector<std::string> tags;

    DemoSettings() : site("the-office"), network(), log(), devices(), tags() {}

    void describe(Binder& binder) {
        binder.required("site", site).notEmpty();
        binder.section("network", network);
        binder.optionalSection("log", log);          // may be left out as a whole
        binder.sectionList("devices", devices).minSize(1);
        binder.list("tags", tags);
    }
};

// ---------------------------------------------------------------------------
//  using them
// ---------------------------------------------------------------------------

static void show(const DemoSettings& settings) {
    std::cout << "site:    " << settings.site << std::endl;
    std::cout << "host:    " << settings.network.host << ":"
              << settings.network.port << std::endl;
    std::cout << "timeout: " << settings.network.timeoutSeconds << "s"
              << " (tls " << (settings.network.tlsEnabled ? "on" : "off") << ")"
              << std::endl;
    std::cout << "log:     " << settings.log.level << " -> " << settings.log.file
              << std::endl;
    for (size_t index = 0; index < settings.devices.size(); ++index) {
        std::cout << "device:  " << settings.devices[index].name << " at "
                  << settings.devices[index].address << ":"
                  << settings.devices[index].port << std::endl;
    }
    for (size_t index = 0; index < settings.tags.size(); ++index) {
        std::cout << "tag:     " << settings.tags[index] << std::endl;
    }
}

// What a program does on startup: read the file, or say exactly what is wrong
// with it and stop.
static void readingAFile() {
    const std::string filePath = "/tmp/appconfig_demo.json";

    const std::string fileContent =
        "{\n"
        "  \"site\": \"athens-office\",\n"
        "  \"network\": { \"host\": \"10.0.0.1\", \"port\": 1161,\n"
        "                \"timeout_seconds\": 45 },\n"
        "  \"log\": { \"level\": \"debug\" },\n"
        "  \"devices\": [ { \"name\": \"thermostat-1\", \"address\": \"10.0.0.2\" },\n"
        "                { \"name\": \"thermostat-2\", \"address\": \"10.0.0.3\",\n"
        "                  \"port\": 162 } ],\n"
        "  \"tags\": [ \"indoor\", \"heating\" ]\n"
        "}\n";
    std::ofstream(filePath.c_str()) << fileContent;

    try {
        DemoSettings settings = appconfig::loadFromFile<DemoSettings>(filePath);
        show(settings);
    } catch (const ConfigError& error) {
        std::cout << "cannot start: " << error.what() << std::endl;
    }
    std::remove(filePath.c_str());
}

// Every kind of problem, as a person would see it.
static void whatProblemsLookLike() {
    const char* const wrongConfigurations[] = {
        // a setting that has to be there
        "{ \"network\": { \"port\": 1161 },"
        "  \"devices\": [ { \"name\": \"d\", \"address\": \"a\" } ], \"tags\": [] }",

        // the wrong type
        "{ \"site\": \"s\", \"network\": { \"host\": \"h\", \"port\": \"1161\" },"
        "  \"devices\": [ { \"name\": \"d\", \"address\": \"a\" } ], \"tags\": [] }",

        // outside the range the setting allows
        "{ \"site\": \"s\", \"network\": { \"host\": \"h\", \"port\": 70000 },"
        "  \"devices\": [ { \"name\": \"d\", \"address\": \"a\" } ], \"tags\": [] }",

        // not one of the values that mean something
        "{ \"site\": \"s\", \"network\": { \"host\": \"h\", \"port\": 1161 },"
        "  \"log\": { \"level\": \"verbose\" },"
        "  \"devices\": [ { \"name\": \"d\", \"address\": \"a\" } ], \"tags\": [] }",

        // a typo: a key nobody described
        "{ \"site\": \"s\", \"network\": { \"host\": \"h\", \"port\": 1161,"
        "                                \"timout\": 45 },"
        "  \"devices\": [ { \"name\": \"d\", \"address\": \"a\" } ], \"tags\": [] }",

        // which entry of the list, and which setting of it
        "{ \"site\": \"s\", \"network\": { \"host\": \"h\", \"port\": 1161 },"
        "  \"devices\": [ { \"name\": \"d\", \"address\": \"a\" },"
        "                { \"name\": \"\", \"address\": \"b\" } ], \"tags\": [] }",

        // a list that has to have something in it
        "{ \"site\": \"s\", \"network\": { \"host\": \"h\", \"port\": 1161 },"
        "  \"devices\": [], \"tags\": [] }",

        // two settings that do not go together
        "{ \"site\": \"s\", \"network\": { \"host\": \"h\", \"port\": 1161,"
        "                                \"tls_enabled\": true },"
        "  \"devices\": [ { \"name\": \"d\", \"address\": \"a\" } ], \"tags\": [] }",

        // not a configuration at all
        "{ \"site\": "
    };

    const size_t count = sizeof(wrongConfigurations) / sizeof(wrongConfigurations[0]);
    for (size_t index = 0; index < count; ++index) {
        try {
            DemoSettings settings = appconfig::loadFromText<DemoSettings>(
                wrongConfigurations[index], "/etc/demo/config.json");
            std::cout << "no problem found, which is itself a problem" << std::endl;
            show(settings);
        } catch (const ConfigError& error) {
            std::cout << error.what() << std::endl;
        }
    }
}

// The same description, used the other way round.
static void writingAndSampling() {
    DemoSettings settings;
    settings.site = "athens-lab";
    settings.network.host = "10.0.0.9";

    DeviceSettings device;
    device.name = "thermostat-9";
    device.address = "10.0.0.10";
    settings.devices.push_back(device);
    settings.tags.push_back("outdoor");

    std::cout << "the settings as a file:" << std::endl;
    std::cout << appconfig::toPrettyText(settings) << std::endl;

    std::cout << "a sample file, made of the defaults:" << std::endl;
    std::cout << appconfig::sampleText<DemoSettings>() << std::endl;
}

int main() {
    std::cout << "--- reading a file ---" << std::endl;
    readingAFile();
    std::cout << "--- what problems look like ---" << std::endl;
    whatProblemsLookLike();
    std::cout << "--- writing and sampling ---" << std::endl;
    writingAndSampling();
    return 0;
}
