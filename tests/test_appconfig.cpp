// Automated tests for appconfig.
//
// The settings classes below are what an application would write: plain structs
// with a describe() member function. appconfig knows nothing about them.

#include "appconfig/appconfig.hpp"
#include "tinytest.hpp"

#include <cstdio>
#include <string>
#include <vector>

using appconfig::Binder;
using appconfig::ConfigError;

// ===========================================================================
//  the application's own settings classes
// ===========================================================================

struct LogSettings {
    std::string level;
    std::string file;
    bool toConsole;

    LogSettings() : level("info"), file("/var/log/myapp.log"), toConsole(true) {}

    void describe(Binder& binder) {
        binder.optional("level", level, "info")
            .oneOf({"error", "warn", "info", "debug"});
        binder.optional("file", file, "/var/log/myapp.log").notEmpty();
        binder.optional("to_console", toConsole, true);
    }
};

struct NetworkSettings {
    std::string host;
    int port;
    int timeoutSeconds;
    bool tlsEnabled;
    std::string certificateFile;
    double retryFactor;

    NetworkSettings()
        : host(), port(0), timeoutSeconds(30), tlsEnabled(false), certificateFile(),
          retryFactor(1.5) {}

    void describe(Binder& binder) {
        binder.required("host", host).notEmpty();
        binder.required("port", port).inRange(1, 65535);
        binder.optional("timeout_seconds", timeoutSeconds, 30).inRange(1, 3600);
        binder.optional("tls_enabled", tlsEnabled, false);
        binder.optional("certificate_file", certificateFile, "");
        binder.optional("retry_factor", retryFactor, 1.5).inRange(1.0, 10.0);

        // What no single setting can say on its own:
        binder.require(!tlsEnabled || !certificateFile.empty(),
                       "certificate_file is needed when tls_enabled is true");
    }
};

struct DeviceSettings {
    std::string name;
    std::uint32_t address;
    int port;

    DeviceSettings() : name(), address(0), port(161) {}

    void describe(Binder& binder) {
        binder.required("name", name).notEmpty();
        binder.required("address", address);
        binder.optional("port", port, 161).inRange(1, 65535);
    }
};

struct AppSettings {
    std::string site;
    NetworkSettings network;
    LogSettings log;
    std::vector<DeviceSettings> devices;
    std::vector<std::string> tags;

    AppSettings() : site(), network(), log(), devices(), tags() {}

    void describe(Binder& binder) {
        binder.required("site", site).notEmpty();
        binder.section("network", network);
        binder.optionalSection("log", log);
        binder.sectionList("devices", devices).minSize(1);
        binder.list("tags", tags);
    }
};

// A section whose keys are not known in advance: the names are the data.
struct ThresholdSettings {
    std::vector<std::string> names;
    std::vector<int> values;

    ThresholdSettings() : names(), values() {}

    void describe(Binder& binder) {
        binder.allowUnknownKeys();

        if (!binder.isReading()) {
            // The keys are the data, so they are written the same way they are
            // read: through the object itself.
            for (size_t index = 0; index < names.size(); ++index) {
                binder.object().setInt(names[index], values[index]);
            }
            return;
        }

        names.clear();
        values.clear();
        const std::vector<std::string> keys = binder.object().keys();
        for (size_t index = 0; index < keys.size(); ++index) {
            if (binder.object().valueTypeOf(keys[index]) != jsonw::ValueType::Int) {
                binder.reject("every threshold has to be a whole number, and " +
                              keys[index] + " is not");
            }
            names.push_back(keys[index]);
            values.push_back(binder.object().getInt(keys[index]));
        }
    }
};

// ===========================================================================
//  the text the tests work on
// ===========================================================================

static const char* const validConfig =
    "{\n"
    "  \"site\": \"athens-office\",\n"
    "  \"network\": {\n"
    "    \"host\": \"10.0.0.1\",\n"
    "    \"port\": 1161,\n"
    "    \"timeout_seconds\": 45\n"
    "  },\n"
    "  \"log\": { \"level\": \"debug\" },\n"
    "  \"devices\": [\n"
    "    { \"name\": \"thermostat-1\", \"address\": 4294967295 },\n"
    "    { \"name\": \"thermostat-2\", \"address\": 2, \"port\": 162 }\n"
    "  ],\n"
    "  \"tags\": [ \"indoor\", \"heating\" ]\n"
    "}\n";

// Loads text that is expected to be wrong and returns "<where>: <problem>", so
// that a check can be written against the whole message a person would see.
template <class Settings>
static std::string problemIn(const std::string& text) {
    try {
        Settings settings = appconfig::loadFromText<Settings>(text, "config.json");
        (void)settings;
    } catch (const ConfigError& error) {
        return error.where() + ": " + error.problem();
    }
    return "<nothing was reported>";
}

// The same, for a configuration that is wrong as a whole and has no setting to
// name: returns just the problem.
template <class Settings>
static std::string wholeFileProblemIn(const std::string& text) {
    try {
        Settings settings = appconfig::loadFromText<Settings>(text, "config.json");
        (void)settings;
    } catch (const ConfigError& error) {
        return error.problem();
    }
    return "<nothing was reported>";
}

// A copy of validConfig with one line replaced.
static std::string configWith(const std::string& find, const std::string& replaceWith) {
    std::string text(validConfig);
    const size_t at = text.find(find);
    if (at == std::string::npos) {
        return "the test's own search string is not in validConfig: " + find;
    }
    return text.substr(0, at) + replaceWith + text.substr(at + find.size());
}

// ===========================================================================
//  reading
// ===========================================================================

static void testReadingAWholeConfiguration() {
    TT_SECTION("reading a whole configuration");

    AppSettings settings = appconfig::loadFromText<AppSettings>(validConfig,
                                                                "config.json");

    TT_EQ("a setting of the root", std::string("athens-office"), settings.site);
    TT_EQ("a setting of a section", std::string("10.0.0.1"), settings.network.host);
    TT_EQ("an int of a section", 1161, settings.network.port);
    TT_EQ("a setting that is in the file", 45, settings.network.timeoutSeconds);
    TT_EQ("a section that is optional and present", std::string("debug"),
          settings.log.level);

    TT_EQ("a list of sections is sized by the file", static_cast<size_t>(2),
          settings.devices.size());
    TT_EQ("a setting of the first entry", std::string("thermostat-1"),
          settings.devices[0].name);
    TT_EQ("the biggest uint32 is read", static_cast<std::uint32_t>(4294967295u),
          settings.devices[0].address);
    TT_EQ("a default inside a list entry", 161, settings.devices[0].port);
    TT_EQ("a setting inside the second entry", 162, settings.devices[1].port);

    TT_EQ("a list of plain values", static_cast<size_t>(2), settings.tags.size());
    TT_EQ("the first entry of the list", std::string("indoor"), settings.tags[0]);

    AppSettings intoExisting;
    appconfig::loadFromTextInto(intoExisting, validConfig, "config.json");
    TT_EQ("loading into an object that already exists",
          std::string("athens-office"), intoExisting.site);
}

static void testDefaults() {
    TT_SECTION("settings that are left out");

    const std::string text = configWith("    \"timeout_seconds\": 45\n", "");
    AppSettings settings = appconfig::loadFromText<AppSettings>(text, "config.json");

    TT_EQ("the default is used", 30, settings.network.timeoutSeconds);
    TT_EQ("a default that is not in the describe", 1.5, settings.network.retryFactor);
    TT_EQ("a default bool", false, settings.network.tlsEnabled);

    // A whole section that is left out keeps what the settings class put there.
    const std::string withoutLog =
        configWith("  \"log\": { \"level\": \"debug\" },\n", "");
    AppSettings noLog = appconfig::loadFromText<AppSettings>(withoutLog,
                                                             "config.json");
    TT_EQ("an optional section that is missing keeps its own values",
          std::string("info"), noLog.log.level);
    TT_EQ("and all of them, not just the first", true, noLog.log.toConsole);

    // A section that is there uses the defaults of the keys it leaves out.
    AppSettings settingsWithLog =
        appconfig::loadFromText<AppSettings>(validConfig, "config.json");
    TT_EQ("a key left out of a section that is there",
          std::string("/var/log/myapp.log"), settingsWithLog.log.file);
}

// ===========================================================================
//  problems
// ===========================================================================

static void testProblemsNameTheSetting() {
    TT_SECTION("problems name the setting and what is wrong");

    TT_EQ("a missing key", std::string("network.host: required key is missing"),
          problemIn<AppSettings>(
              configWith("    \"host\": \"10.0.0.1\",\n", "")));

    TT_EQ("a key of the wrong type",
          std::string("network.port: expected an integer, but found a string"),
          problemIn<AppSettings>(
              configWith("\"port\": 1161", "\"port\": \"1161\"")));

    TT_EQ("a key that is null",
          std::string("network.host: expected a string, but found null"),
          problemIn<AppSettings>(
              configWith("\"host\": \"10.0.0.1\"", "\"host\": null")));

    TT_EQ("a number out of the range the field allows",
          std::string("network.port: 70000 is out of range 1..65535"),
          problemIn<AppSettings>(configWith("\"port\": 1161", "\"port\": 70000")));

    TT_EQ("a number too big for the type of the field",
          std::string("network.port: 5000000000 is out of range "
                      "-2147483648..2147483647"),
          problemIn<AppSettings>(
              configWith("\"port\": 1161", "\"port\": 5000000000")));

    TT_EQ("a negative number in an unsigned field",
          std::string("devices[1].address: -2 is out of range 0..4294967295"),
          problemIn<AppSettings>(configWith("\"address\": 2", "\"address\": -2")));

    TT_EQ("a string that must not be empty",
          std::string("network.host: must not be empty"),
          problemIn<AppSettings>(configWith("\"host\": \"10.0.0.1\"",
                                            "\"host\": \"\"")));

    TT_EQ("a string that is not one of the allowed ones",
          std::string("log.level: \"verbose\" is not one of: \"error\", \"warn\", "
                      "\"info\", \"debug\""),
          problemIn<AppSettings>(
              configWith("\"level\": \"debug\"", "\"level\": \"verbose\"")));

    TT_EQ("a double out of range",
          std::string("network.retry_factor: 20.5 is out of range 1..10"),
          problemIn<AppSettings>(
              configWith("    \"timeout_seconds\": 45\n",
                         "    \"retry_factor\": 20.5\n")));

    TT_EQ("a double is reported with the digits the file holds",
          std::string("network.retry_factor: 137.9838 is out of range 1..10"),
          problemIn<AppSettings>(
              configWith("    \"timeout_seconds\": 45\n",
                         "    \"retry_factor\": 137.9838\n")));

    TT_EQ("a check that spans two settings",
          std::string("network: certificate_file is needed when tls_enabled is true"),
          problemIn<AppSettings>(
              configWith("    \"timeout_seconds\": 45\n",
                         "    \"tls_enabled\": true\n")));
}

static void testProblemsInsideLists() {
    TT_SECTION("problems inside a list say which entry");

    TT_EQ("the entry is numbered",
          std::string("devices[1].name: must not be empty"),
          problemIn<AppSettings>(
              configWith("\"name\": \"thermostat-2\"", "\"name\": \"\"")));

    TT_EQ("an entry of the wrong type",
          std::string("devices[0]: expected an object, but found an integer"),
          problemIn<AppSettings>(configWith(
              "{ \"name\": \"thermostat-1\", \"address\": 4294967295 }", "7")));

    TT_EQ("an element of a list of plain values",
          std::string("tags[1]: expected a string, but found an integer"),
          problemIn<AppSettings>(configWith("\"heating\"", "7")));

    TT_EQ("a list that is too short",
          std::string("devices: has 0 entries, but at least 1 are needed"),
          problemIn<AppSettings>(configWith(
              "    { \"name\": \"thermostat-1\", \"address\": 4294967295 },\n"
              "    { \"name\": \"thermostat-2\", \"address\": 2, \"port\": 162 }\n",
              "")));

    TT_EQ("a list where an object was expected",
          std::string("devices: expected an array, but found an object"),
          problemIn<AppSettings>(configWith(
              "[\n"
              "    { \"name\": \"thermostat-1\", \"address\": 4294967295 },\n"
              "    { \"name\": \"thermostat-2\", \"address\": 2, \"port\": 162 }\n"
              "  ]",
              "{ }")));

    TT_EQ("a section where something else was found",
          std::string("network: expected an object, but found an array"),
          problemIn<AppSettings>(configWith(
              "{\n"
              "    \"host\": \"10.0.0.1\",\n"
              "    \"port\": 1161,\n"
              "    \"timeout_seconds\": 45\n"
              "  }",
              "[ ]")));
}

static void testUnknownKeys() {
    TT_SECTION("keys the program does not know");

    TT_EQ("a typo in a section is reported",
          std::string("network.timout: unknown key"),
          problemIn<AppSettings>(
              configWith("    \"timeout_seconds\": 45\n", "    \"timout\": 45\n")));

    TT_EQ("a key of the root nobody described is reported",
          std::string("extra: unknown key"),
          problemIn<AppSettings>(configWith("  \"site\": \"athens-office\",\n",
                                            "  \"site\": \"athens-office\",\n"
                                            "  \"extra\": 1,\n")));

    // Fail-fast has a consequence worth knowing: a typo in a key that is
    // required is reported as that key missing, because that is the first thing
    // found. Only once every described key is there does an undescribed one get
    // its turn.
    TT_EQ("a typo in a required key is reported as the key missing",
          std::string("site: required key is missing"),
          problemIn<AppSettings>(configWith("\"site\":", "\"sight\":")));

    TT_EQ("a typo inside a list entry is reported",
          std::string("devices[1].prot: unknown key"),
          problemIn<AppSettings>(configWith("\"port\": 162", "\"prot\": 162")));

    // A section that says its keys are not known in advance keeps them all.
    ThresholdSettings thresholds = appconfig::loadFromText<ThresholdSettings>(
        "{ \"cpu\": 80, \"ram\": 90 }", "config.json");
    TT_EQ("an open section accepts every key", static_cast<size_t>(2),
          thresholds.names.size());
    TT_EQ("and reads it", std::string("cpu"), thresholds.names[0]);
    TT_EQ("with its value", 90, thresholds.values[1]);

    ThresholdSettings written;
    written.names.push_back("cpu");
    written.values.push_back(80);
    written.names.push_back("ram");
    written.values.push_back(90);
    const ThresholdSettings reloaded = appconfig::loadFromText<ThresholdSettings>(
        appconfig::toText(written), "written.json");
    TT_EQ("an open section writes its keys back", static_cast<size_t>(2),
          reloaded.names.size());
    TT_EQ("with their names", std::string("ram"), reloaded.names[1]);
    TT_EQ("and their values", 80, reloaded.values[0]);

    TT_EQ("an open section can still refuse what it is given",
          std::string(": every threshold has to be a whole number, and ram is not"),
          problemIn<ThresholdSettings>("{ \"cpu\": 80, \"ram\": \"high\" }"));
}

static void testTheConfigurationAsAWhole() {
    TT_SECTION("the configuration as a whole");

    TT_EQ("text that is not JSON at all",
          std::string("cannot parse JSON: unexpected end of data"),
          wholeFileProblemIn<AppSettings>("{ \"site\": "));

    TT_EQ("JSON that is not an object",
          std::string("the configuration has to be a JSON object, but it is an array"),
          wholeFileProblemIn<AppSettings>("[ 1, 2 ]"));

    TT_THROWS("a file that is not there", "cannot open the file for reading",
              appconfig::loadFromFile<AppSettings>("/tmp/appconfig_no_such_file.json"));

    // The three parts of a ConfigError, and the message they make together.
    try {
        AppSettings settings = appconfig::loadFromText<AppSettings>(
            configWith("\"port\": 1161", "\"port\": 70000"),
            "/etc/myapp/config.json");
        (void)settings;
        TT_TRUE("a wrong configuration throws", false);
    } catch (const ConfigError& error) {
        TT_EQ("ConfigError names the source", std::string("/etc/myapp/config.json"),
              error.source());
        TT_EQ("ConfigError names the setting", std::string("network.port"),
              error.where());
        TT_EQ("ConfigError says what is wrong",
              std::string("70000 is out of range 1..65535"), error.problem());
        TT_EQ("and what() puts the three together",
              std::string("/etc/myapp/config.json: network.port: "
                          "70000 is out of range 1..65535"),
              std::string(error.what()));
    }
}

// ===========================================================================
//  writing and sampling
// ===========================================================================

static void testWritingItBack() {
    TT_SECTION("writing the settings back");

    AppSettings settings = appconfig::loadFromText<AppSettings>(validConfig,
                                                                "config.json");
    settings.site = "athens-lab";
    settings.network.port = 1162;

    const std::string written = appconfig::toText(settings);
    AppSettings readBack = appconfig::loadFromText<AppSettings>(written,
                                                                "written.json");

    TT_EQ("what was changed is in it", std::string("athens-lab"), readBack.site);
    TT_EQ("and the change to a section", 1162, readBack.network.port);
    TT_EQ("what was not changed survives", std::string("10.0.0.1"),
          readBack.network.host);
    TT_EQ("a value read from a default is written out", 161,
          readBack.devices[0].port);
    TT_EQ("the entries of a list keep their order", std::string("thermostat-2"),
          readBack.devices[1].name);
    TT_EQ("a list of plain values survives", std::string("heating"),
          readBack.tags[1]);
    TT_EQ("the biggest uint32 survives", static_cast<std::uint32_t>(4294967295u),
          readBack.devices[0].address);

    // The checks apply on the way out too: what is written can be read back.
    AppSettings broken = settings;
    broken.network.port = 70000;
    TT_THROWS("writing checks the settings as well",
              "network.port: 70000 is out of range 1..65535",
              appconfig::toText(broken));

    const std::string filePath = "/tmp/appconfig_test_written.json";
    appconfig::saveToFile(settings, filePath);
    AppSettings fromFile = appconfig::loadFromFile<AppSettings>(filePath);
    TT_EQ("a round trip through a file", std::string("athens-lab"), fromFile.site);
    std::remove(filePath.c_str());

    TT_THROWS("a path that cannot be written", "cannot open the file for writing",
              appconfig::saveToFile(settings, "/tmp/appconfig_no_such_dir/x.json"));
}

static void testASample() {
    TT_SECTION("a sample configuration");

    const std::string sample = appconfig::sampleText<AppSettings>();

    // It is a configuration file: it parses, and it has every section in it.
    jsonw::JsonValue parsed = jsonw::JsonValue::parseFromText(sample);
    TT_EQ("the sample has every key of the root", static_cast<size_t>(5),
          parsed.keyCount());
    TT_EQ("the defaults of an optional setting are in it", 30,
          parsed.getObject("network").getInt("timeout_seconds"));
    TT_EQ("and of one the settings class sets itself", std::string("info"),
          parsed.getObject("log").getString("level"));
    TT_EQ("a list shows one entry, so that its shape can be seen",
          static_cast<size_t>(1), parsed.getArray("devices").arraySize());
    TT_EQ("and that entry has the keys of an entry", 161,
          parsed.getArray("devices").getObjectAt(0).getInt("port"));

    // A required setting has no default to pass its checks with, which is why a
    // sample is not checked. Filling the required ones in makes it loadable.
    TT_THROWS("the sample is not a valid configuration by itself",
              "site: must not be empty",
              appconfig::loadFromText<AppSettings>(sample, "sample.json"));
}

int main() {
    std::cout << "appconfig test suite" << std::endl;

    testReadingAWholeConfiguration();
    testDefaults();
    testProblemsNameTheSetting();
    testProblemsInsideLists();
    testUnknownKeys();
    testTheConfigurationAsAWhole();
    testWritingItBack();
    testASample();

    return TT_SUMMARY();
}
