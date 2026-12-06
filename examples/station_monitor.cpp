// appconfig, in full: a program whose settings are real classes.
//
// Everything in examples/demo.cpp is a plain struct, which keeps that file short
// but leaves the question open: does this work with the classes an application
// actually has - private members, constructors that set the defaults, accessors,
// invariants, enums rather than strings?
//
// It does, and this file is the answer. Nothing below exposes a data member, and
// describe() reaches the private ones because it is a member function like any
// other: appconfig never needs access that the class does not already have.
//
// What is shown here, in order:
//
//   * private state with accessors, and defaults set by the constructor
//   * a section inside a section, three levels deep
//   * a section the file may leave out as a whole
//   * an enum in the program and a string in the file, in both directions
//   * a list of sections, each with a section of its own inside it
//   * an invariant that no single setting can state
//   * a section whose keys are the data, read and written by hand
//   * reading, changing, writing back, and a sample made of the defaults
//
// Run it with no arguments and it uses a configuration of its own; run it with a
// path and it reads that file instead.

#include "appconfig/appconfig.hpp"

#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <vector>

namespace station {

// ---------------------------------------------------------------------------
//  where the station is: a leaf section, with a range on every setting
// ---------------------------------------------------------------------------

class Location {
public:
    Location() : latitude_(0.0), longitude_(0.0), description_() {}

    double latitude() const { return latitude_; }
    double longitude() const { return longitude_; }
    const std::string& description() const { return description_; }

    // Public, because appconfig calls it. The members it binds stay private.
    void describe(appconfig::Binder& binder) {
        binder.required("latitude", latitude_).inRange(-90.0, 90.0);
        binder.required("longitude", longitude_).inRange(-180.0, 180.0);
        binder.optional("description", description_, "");
    }

private:
    double latitude_;
    double longitude_;
    std::string description_;
};

// ---------------------------------------------------------------------------
//  the station's identity: a section with a section inside it
// ---------------------------------------------------------------------------

class Identity {
public:
    Identity() : name_(), number_(0), serialNumber_(0), location_() {}

    const std::string& name() const { return name_; }
    std::uint32_t number() const { return number_; }
    std::int64_t serialNumber() const { return serialNumber_; }
    const Location& location() const { return location_; }

    void describe(appconfig::Binder& binder) {
        binder.required("name", name_).notEmpty();
        binder.required("number", number_).inRange(1u, 9999u);
        binder.required("serial_number", serialNumber_).atLeast(1);
        binder.section("location", location_);
    }

private:
    std::string name_;
    std::uint32_t number_;
    std::int64_t serialNumber_;
    Location location_;
};

// ---------------------------------------------------------------------------
//  TLS: three settings that only make sense together
// ---------------------------------------------------------------------------

class TlsSettings {
public:
    TlsSettings() : enabled_(false), certificateFile_(), privateKeyFile_() {}

    bool enabled() const { return enabled_; }
    const std::string& certificateFile() const { return certificateFile_; }

    void describe(appconfig::Binder& binder) {
        binder.optional("enabled", enabled_, false);
        binder.optional("certificate_file", certificateFile_, "");
        binder.optional("private_key_file", privateKeyFile_, "");

        // Neither setting is wrong on its own, so neither can say this.
        binder.require(!enabled_ || !certificateFile_.empty(),
                       "certificate_file is needed when enabled is true");
        binder.require(!enabled_ || !privateKeyFile_.empty(),
                       "private_key_file is needed when enabled is true");
    }

private:
    bool enabled_;
    std::string certificateFile_;
    std::string privateKeyFile_;
};

// ---------------------------------------------------------------------------
//  the network, with TLS nested in it and left out of most files
// ---------------------------------------------------------------------------

class NetworkSettings {
public:
    NetworkSettings()
        : listenHost_("0.0.0.0"), listenPort_(8161), timeoutSeconds_(30), tls_() {}

    const std::string& listenHost() const { return listenHost_; }
    int listenPort() const { return listenPort_; }
    int timeoutSeconds() const { return timeoutSeconds_; }
    const TlsSettings& tls() const { return tls_; }

    // What a program changes at runtime and writes back.
    void setListenPort(int port) { listenPort_ = port; }

    void describe(appconfig::Binder& binder) {
        binder.required("listen_host", listenHost_).notEmpty();
        binder.required("listen_port", listenPort_).inRange(1024, 65535);
        binder.optional("timeout_seconds", timeoutSeconds_, 30).inRange(1, 3600);

        // Left out of the file as a whole: then TlsSettings keeps what its own
        // constructor put there, and its describe() is not run at all.
        binder.optionalSection("tls", tls_);
    }

private:
    std::string listenHost_;
    int listenPort_;
    int timeoutSeconds_;
    TlsSettings tls_;
};

// ---------------------------------------------------------------------------
//  logging: a string in the file, an enum in the program
// ---------------------------------------------------------------------------

class LogSettings {
public:
    enum Level { Error, Warn, Info, Debug };

    LogSettings()
        : level_(Info), file_("/var/log/station.log"), toConsole_(true),
          maxSizeMegabytes_(16) {}

    Level level() const { return level_; }
    const std::string& file() const { return file_; }
    bool toConsole() const { return toConsole_; }
    int maxSizeMegabytes() const { return maxSizeMegabytes_; }

    static std::string nameOf(Level level) {
        switch (level) {
            case Error: return "error";
            case Warn:  return "warn";
            case Info:  return "info";
            case Debug: return "debug";
        }
        return "info";  // not reachable: every level is above
    }

    void describe(appconfig::Binder& binder) {
        // A program wants an enum; a file holds a string. Bind a string that
        // stands in for the enum and convert after it, and the same four lines
        // work in every direction: the stand-in starts out as the name of the
        // level the object already has, so writing and sampling find it filled
        // in, and reading overwrites it first.
        std::string levelName = nameOf(level_);
        binder.optional("level", levelName, "info")
            .oneOf({"error", "warn", "info", "debug"});
        level_ = levelNamed(binder, levelName);

        binder.optional("file", file_, "/var/log/station.log").notEmpty();
        binder.optional("to_console", toConsole_, true);
        binder.optional("max_size_megabytes", maxSizeMegabytes_, 16).inRange(1, 4096);
    }

private:
    // oneOf has already refused anything that is not in the list, so the last
    // line is unreachable - but a conversion that cannot fail is better written
    // as one that reports rather than one that guesses.
    static Level levelNamed(const appconfig::Binder& binder, const std::string& name) {
        if (name == "error") return Error;
        if (name == "warn")  return Warn;
        if (name == "info")  return Info;
        if (name == "debug") return Debug;
        binder.reject("there is no log level called \"" + name + "\"");
        return Info;
    }

    Level level_;
    std::string file_;
    bool toConsole_;
    int maxSizeMegabytes_;
};

// ---------------------------------------------------------------------------
//  a sensor: an entry of a list, with a section of its own inside it
// ---------------------------------------------------------------------------

class Calibration {
public:
    Calibration() : offset_(0.0), scale_(1.0) {}

    double offset() const { return offset_; }
    double scale() const { return scale_; }
    double apply(double reading) const { return reading * scale_ + offset_; }

    void describe(appconfig::Binder& binder) {
        binder.optional("offset", offset_, 0.0).inRange(-1000.0, 1000.0);
        binder.optional("scale", scale_, 1.0).inRange(0.001, 1000.0);
    }

private:
    double offset_;
    double scale_;
};

class Sensor {
public:
    enum Kind { Temperature, Humidity, Pressure };

    // A list of sections is replaced by what the file holds, so this one has to
    // be default-constructible. The defaults are the ones an entry gets when the
    // file leaves a setting of it out.
    Sensor()
        : name_(), kind_(Temperature), address_(0), pollSeconds_(60), enabled_(true),
          calibration_() {}

    const std::string& name() const { return name_; }
    Kind kind() const { return kind_; }
    std::uint32_t address() const { return address_; }
    int pollSeconds() const { return pollSeconds_; }
    bool enabled() const { return enabled_; }
    const Calibration& calibration() const { return calibration_; }

    static std::string nameOf(Kind kind) {
        switch (kind) {
            case Temperature: return "temperature";
            case Humidity:    return "humidity";
            case Pressure:    return "pressure";
        }
        return "temperature";  // not reachable
    }

    void describe(appconfig::Binder& binder) {
        binder.required("name", name_).notEmpty();

        std::string kindName = nameOf(kind_);
        binder.required("kind", kindName)
            .oneOf({"temperature", "humidity", "pressure"});
        kind_ = kindNamed(binder, kindName);

        binder.required("address", address_).inRange(1u, 65535u);
        binder.optional("poll_seconds", pollSeconds_, 60).inRange(1, 86400);
        binder.optional("enabled", enabled_, true);
        binder.optionalSection("calibration", calibration_);
    }

private:
    static Kind kindNamed(const appconfig::Binder& binder, const std::string& name) {
        if (name == "temperature") return Temperature;
        if (name == "humidity")    return Humidity;
        if (name == "pressure")    return Pressure;
        binder.reject("there is no sensor kind called \"" + name + "\"");
        return Temperature;
    }

    std::string name_;
    Kind kind_;
    std::uint32_t address_;
    int pollSeconds_;
    bool enabled_;
    Calibration calibration_;
};

// ---------------------------------------------------------------------------
//  the thresholds: a section whose keys are the data
// ---------------------------------------------------------------------------

// One threshold per sensor, so a new sensor means a new key and no describe()
// can know the keys in advance. Such a section says so, and then reads and
// writes the object itself, in jsonw's terms.
class ThresholdTable {
public:
    ThresholdTable() : byName_() {}

    const std::map<std::string, int>& byName() const { return byName_; }
    void set(const std::string& name, int value) { byName_[name] = value; }

    void describe(appconfig::Binder& binder) {
        binder.allowUnknownKeys();

        if (binder.isReading()) {
            byName_.clear();
            const std::vector<std::string> names = binder.object().keys();
            for (size_t index = 0; index < names.size(); ++index) {
                const std::string& name = names[index];
                if (binder.object().valueTypeOf(name) != jsonw::ValueType::Int) {
                    binder.reject("threshold \"" + name +
                                  "\" has to be a whole number, and it is " +
                                  jsonw::describeValueType(
                                      binder.object().valueTypeOf(name)));
                }
                const int value = binder.object().getInt(name);
                if (value < 0 || value > 1000) {
                    binder.reject("threshold \"" + name + "\" is " +
                                  std::to_string(value) +
                                  ", which is out of range 0..1000");
                }
                byName_[name] = value;
            }
        } else {
            for (std::map<std::string, int>::const_iterator threshold = byName_.begin();
                 threshold != byName_.end(); ++threshold) {
                binder.object().setInt(threshold->first, threshold->second);
            }
        }
    }

private:
    std::map<std::string, int> byName_;
};

class AlertSettings {
public:
    AlertSettings() : thresholds_(), recipients_() {}

    const ThresholdTable& thresholds() const { return thresholds_; }
    const std::vector<std::string>& recipients() const { return recipients_; }
    void addThreshold(const std::string& name, int value) {
        thresholds_.set(name, value);
    }

    void describe(appconfig::Binder& binder) {
        binder.section("thresholds", thresholds_);
        binder.list("recipients", recipients_).minSize(1).maxSize(32);
    }

private:
    ThresholdTable thresholds_;
    std::vector<std::string> recipients_;
};

// ---------------------------------------------------------------------------
//  the whole thing
// ---------------------------------------------------------------------------

class StationSettings {
public:
    StationSettings() : identity_(), network_(), log_(), sensors_(), alerts_() {}

    const Identity& identity() const { return identity_; }
    const NetworkSettings& network() const { return network_; }
    const LogSettings& log() const { return log_; }
    const std::vector<Sensor>& sensors() const { return sensors_; }
    const AlertSettings& alerts() const { return alerts_; }

    // The few things a program changes at runtime and writes back.
    void setListenPort(int port) { network_.setListenPort(port); }
    AlertSettings& alerts() { return alerts_; }

    void describe(appconfig::Binder& binder) {
        binder.section("station", identity_);
        binder.section("network", network_);
        binder.optionalSection("log", log_);
        binder.sectionList("sensors", sensors_).minSize(1).maxSize(64);
        binder.optionalSection("alerts", alerts_);
    }

private:
    Identity identity_;
    NetworkSettings network_;
    LogSettings log_;
    std::vector<Sensor> sensors_;
    AlertSettings alerts_;
};

}  // namespace station

// ===========================================================================
//  the program
// ===========================================================================

using appconfig::ConfigError;
using station::LogSettings;
using station::Sensor;
using station::StationSettings;

// A configuration of its own, so that the example runs with no arguments and no
// file to install anywhere.
static const char* const builtInConfiguration =
    "{\n"
    "  \"station\": {\n"
    "    \"name\": \"athens-roof\",\n"
    "    \"number\": 17,\n"
    "    \"serial_number\": 8000000000,\n"
    "    \"location\": {\n"
    "      \"latitude\": 37.9838,\n"
    "      \"longitude\": 23.7275,\n"
    "      \"description\": \"on the roof, north side\"\n"
    "    }\n"
    "  },\n"
    "  \"network\": {\n"
    "    \"listen_host\": \"0.0.0.0\",\n"
    "    \"listen_port\": 8161,\n"
    "    \"tls\": {\n"
    "      \"enabled\": true,\n"
    "      \"certificate_file\": \"/etc/station/cert.pem\",\n"
    "      \"private_key_file\": \"/etc/station/key.pem\"\n"
    "    }\n"
    "  },\n"
    "  \"log\": { \"level\": \"debug\", \"to_console\": false },\n"
    "  \"sensors\": [\n"
    "    { \"name\": \"roof-temp\", \"kind\": \"temperature\", \"address\": 161,\n"
    "      \"calibration\": { \"offset\": -0.5, \"scale\": 1.02 } },\n"
    "    { \"name\": \"roof-humidity\", \"kind\": \"humidity\", \"address\": 162,\n"
    "      \"poll_seconds\": 300 },\n"
    "    { \"name\": \"spare\", \"kind\": \"pressure\", \"address\": 163,\n"
    "      \"enabled\": false }\n"
    "  ],\n"
    "  \"alerts\": {\n"
    "    \"thresholds\": { \"roof-temp\": 45, \"roof-humidity\": 90 },\n"
    "    \"recipients\": [ \"ops@example.invalid\", \"oncall@example.invalid\" ]\n"
    "  }\n"
    "}\n";

static int unexpected = 0;

static void expect(bool condition, const std::string& what) {
    if (!condition) {
        std::cout << "UNEXPECTED: " << what << std::endl;
        ++unexpected;
    }
}

// Loads a configuration that is meant to be wrong, prints the message a person
// would see, and says so if it is not the message this example promises.
static void expectProblem(const std::string& text, const std::string& expected) {
    try {
        const StationSettings settings =
            appconfig::loadFromText<StationSettings>(text, "/etc/station/config.json");
        (void)settings;
        std::cout << "UNEXPECTED: this was accepted: " << text << std::endl;
        ++unexpected;
    } catch (const ConfigError& error) {
        std::cout << "  " << error.what() << std::endl;
        if (error.where() + ": " + error.problem() != expected) {
            std::cout << "UNEXPECTED: the message should have been \"" << expected
                      << "\"" << std::endl;
            ++unexpected;
        }
    }
}

// The configuration above with one piece of it replaced.
static std::string configurationWith(const std::string& find,
                                     const std::string& replaceWith) {
    std::string text(builtInConfiguration);
    const size_t at = text.find(find);
    if (at == std::string::npos) {
        std::cout << "UNEXPECTED: this example cannot find its own text: " << find
                  << std::endl;
        ++unexpected;
        return text;
    }
    return text.substr(0, at) + replaceWith + text.substr(at + find.size());
}

static void show(const StationSettings& settings) {
    const station::Identity& identity = settings.identity();
    std::cout << "station " << identity.name() << " (number " << identity.number()
              << ", serial " << identity.serialNumber() << ")" << std::endl;
    std::cout << "  at " << identity.location().latitude() << ", "
              << identity.location().longitude() << " - "
              << identity.location().description() << std::endl;
    std::cout << "  listening on " << settings.network().listenHost() << ":"
              << settings.network().listenPort() << ", timeout "
              << settings.network().timeoutSeconds() << "s, tls "
              << (settings.network().tls().enabled() ? "on" : "off") << std::endl;
    std::cout << "  logging " << LogSettings::nameOf(settings.log().level())
              << " to " << settings.log().file() << " (console "
              << (settings.log().toConsole() ? "on" : "off") << ", at most "
              << settings.log().maxSizeMegabytes() << " MB)" << std::endl;

    for (size_t index = 0; index < settings.sensors().size(); ++index) {
        const Sensor& sensor = settings.sensors()[index];
        std::cout << "  sensor " << sensor.name() << ": "
                  << Sensor::nameOf(sensor.kind()) << " at " << sensor.address()
                  << ", every " << sensor.pollSeconds() << "s"
                  << (sensor.enabled() ? "" : " (disabled)") << ", 20.0 reads as "
                  << sensor.calibration().apply(20.0) << std::endl;
    }

    const std::map<std::string, int>& thresholds =
        settings.alerts().thresholds().byName();
    for (std::map<std::string, int>::const_iterator threshold = thresholds.begin();
         threshold != thresholds.end(); ++threshold) {
        std::cout << "  alert above " << threshold->second << " on "
                  << threshold->first << std::endl;
    }
    for (size_t index = 0; index < settings.alerts().recipients().size(); ++index) {
        std::cout << "  alert goes to " << settings.alerts().recipients()[index]
                  << std::endl;
    }
}

// What a daemon does when it starts.
//
// The checks at the end are about the configuration this file carries, so they
// are made only when that is what was read: pointed at a file of your own, the
// example has nothing to expect of it beyond it being valid.
static void startUp(const std::string& filePath, bool itIsOurOwnConfiguration) {
    try {
        const StationSettings settings =
            appconfig::loadFromFile<StationSettings>(filePath);
        show(settings);

        if (!itIsOurOwnConfiguration) {
            return;
        }

        // The values came out as the classes promised.
        expect(settings.identity().number() == 17u, "the station number");
        expect(settings.identity().serialNumber() == 8000000000LL,
               "a serial number that needs 64 bits");
        expect(settings.log().level() == LogSettings::Debug,
               "a string in the file became the enum in the program");
        expect(settings.network().timeoutSeconds() == 30,
               "a setting the file leaves out keeps its default");
        expect(settings.sensors().size() == 3, "the number of sensors");
        expect(settings.sensors()[1].kind() == Sensor::Humidity,
               "the kind of the second sensor");
        expect(settings.sensors()[1].pollSeconds() == 300,
               "a setting of a list entry");
        expect(settings.sensors()[1].calibration().scale() == 1.0,
               "a section left out of a list entry keeps its defaults");
        expect(settings.alerts().thresholds().byName().size() == 2,
               "the thresholds, whose keys nobody described");
    } catch (const ConfigError& error) {
        std::cout << "cannot start: " << error.what() << std::endl;
        ++unexpected;
    }
}

// Every kind of problem, in a file that is nested deep enough for the path to
// earn its keep.
static void whatProblemsLookLike() {
    expectProblem(configurationWith("\"latitude\": 37.9838", "\"latitude\": 137.9838"),
                  "station.location.latitude: 137.9838 is out of range -90..90");

    expectProblem(configurationWith("\"longitude\": 23.7275,", ""),
                  "station.location.longitude: required key is missing");

    expectProblem(configurationWith("\"number\": 17", "\"number\": -17"),
                  "station.number: -17 is out of range 0..4294967295");

    expectProblem(configurationWith("\"listen_port\": 8161", "\"listen_port\": 80"),
                  "network.listen_port: 80 is out of range 1024..65535");

    expectProblem(configurationWith("\"private_key_file\": \"/etc/station/key.pem\"\n",
                                    "\"private_key_file\": \"\"\n"),
                  "network.tls: private_key_file is needed when enabled is true");

    expectProblem(configurationWith("\"level\": \"debug\"", "\"level\": \"chatty\""),
                  "log.level: \"chatty\" is not one of: \"error\", \"warn\", "
                  "\"info\", \"debug\"");

    expectProblem(configurationWith("\"to_console\": false", "\"to_consol\": false"),
                  "log.to_consol: unknown key");

    expectProblem(configurationWith("\"kind\": \"humidity\"", "\"kind\": \"wetness\""),
                  "sensors[1].kind: \"wetness\" is not one of: \"temperature\", "
                  "\"humidity\", \"pressure\"");

    expectProblem(configurationWith("\"scale\": 1.02", "\"scale\": 0"),
                  "sensors[0].calibration.scale: 0 is out of range 0.001..1000");

    expectProblem(configurationWith("\"address\": 162", "\"address\": \"162\""),
                  "sensors[1].address: expected an integer, but found a string");

    expectProblem(configurationWith("\"roof-humidity\": 90", "\"roof-humidity\": 9000"),
                  "alerts.thresholds: threshold \"roof-humidity\" is 9000, which is "
                  "out of range 0..1000");

    expectProblem(configurationWith("\"roof-temp\": 45", "\"roof-temp\": \"hot\""),
                  "alerts.thresholds: threshold \"roof-temp\" has to be a whole "
                  "number, and it is a string");

    expectProblem(configurationWith(" \"ops@example.invalid\", \"oncall@example.invalid\" ",
                                    ""),
                  "alerts.recipients: has 0 entries, but at least 1 are needed");
}

// The same describe(), used the other way: change something, write it back,
// read it again.
static void changeItAndWriteItBack(const std::string& filePath) {
    // Not next to the file that was read: a program writing into the directory
    // it was handed is a surprise nobody asked for.
    const std::string writtenPath = "/tmp/appconfig_station_monitor_written.json";

    StationSettings settings;
    appconfig::loadFromFileInto(settings, filePath);

    // What was read, to compare the round trip against. Whatever file this is,
    // nothing in it may be lost on the way out and back.
    const LogSettings::Level levelBefore = settings.log().level();
    const size_t sensorsBefore = settings.sensors().size();
    const double firstScaleBefore =
        sensorsBefore == 0 ? 0.0 : settings.sensors()[0].calibration().scale();
    const size_t thresholdsBefore = settings.alerts().thresholds().byName().size();
    const std::int64_t serialBefore = settings.identity().serialNumber();

    settings.setListenPort(9161);
    settings.alerts().addThreshold("a-threshold-added-by-the-program", 300);

    appconfig::saveToFile(settings, writtenPath);

    const StationSettings readBack =
        appconfig::loadFromFile<StationSettings>(writtenPath);

    expect(readBack.network().listenPort() == 9161, "the changed port survived");
    expect(readBack.log().level() == levelBefore,
           "the enum went out as a string and came back as the enum");
    expect(readBack.sensors().size() == sensorsBefore, "the sensors survived");
    expect(sensorsBefore == 0 ||
               readBack.sensors()[0].calibration().scale() == firstScaleBefore,
           "a section inside a list entry survived");
    expect(readBack.alerts().thresholds().byName().size() == thresholdsBefore + 1,
           "a key added to a section whose keys are the data survived");
    expect(readBack.identity().serialNumber() == serialBefore,
           "the serial number survived the round trip");

    std::cout << "written and read back: port "
              << readBack.network().listenPort() << ", "
              << readBack.alerts().thresholds().byName().size() << " thresholds"
              << std::endl;
    std::remove(writtenPath.c_str());

    // The checks apply on the way out too, so a file that is written can be read.
    StationSettings broken;
    appconfig::loadFromFileInto(broken, filePath);
    broken.setListenPort(80);
    try {
        const std::string text = appconfig::toText(broken);
        (void)text;
        std::cout << "UNEXPECTED: a port of 80 was written out" << std::endl;
        ++unexpected;
    } catch (const ConfigError& error) {
        std::cout << "refused on the way out: " << error.where() << ": "
                  << error.problem() << std::endl;
    }
}

int main(int argumentCount, char** arguments) {
    const bool pathWasGiven = argumentCount > 1;
    std::string filePath =
        pathWasGiven ? arguments[1] : "/tmp/appconfig_station_monitor.json";

    if (!pathWasGiven) {
        std::ofstream(filePath.c_str()) << builtInConfiguration;
    }

    std::cout << "--- starting up ---" << std::endl;
    startUp(filePath, !pathWasGiven);

    if (!pathWasGiven) {
        std::cout << "--- what problems look like ---" << std::endl;
        whatProblemsLookLike();
    }

    std::cout << "--- changing it and writing it back ---" << std::endl;
    changeItAndWriteItBack(filePath);

    std::cout << "--- a sample file, made of the defaults ---" << std::endl;
    std::cout << appconfig::sampleText<StationSettings>() << std::endl;

    if (!pathWasGiven) {
        std::remove(filePath.c_str());
    }

    if (unexpected != 0) {
        std::cout << unexpected << " thing(s) did not happen as this example says"
                  << std::endl;
        return 1;
    }
    std::cout << "appconfig " << appconfig::version() << ": all as described"
              << std::endl;
    return 0;
}
