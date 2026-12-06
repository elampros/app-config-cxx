# appconfig

[![ci](https://github.com/elampros/app-config-cxx/actions/workflows/ci.yml/badge.svg)](https://github.com/elampros/app-config-cxx/actions/workflows/ci.yml)
[![version](https://img.shields.io/github/v/tag/elampros/app-config-cxx?label=version&color=blue)](https://github.com/elampros/app-config-cxx/tags)
![C++11](https://img.shields.io/badge/C%2B%2B-11-blue)
![header-only](https://img.shields.io/badge/header--only-yes-blue)
![json-c](https://img.shields.io/badge/json--c-0.11%2B-blue)

**One consistent way to read, validate and write a JSON configuration file.**
Header-only C++11, built on [jsonw](https://github.com/elampros/jsonw).

A settings class of your own says what it holds, once. That one description is
used to read a file, to write one back, and to show what a file should look
like - and when the file is wrong, the message names the file, the setting and
the problem.

```cpp
#include "appconfig/appconfig.hpp"

struct NetworkSettings {
    std::string host;
    int         port;
    int         timeoutSeconds;

    NetworkSettings() : host(), port(0), timeoutSeconds(30) {}

    void describe(appconfig::Binder& binder) {
        binder.required("host", host).notEmpty();
        binder.required("port", port).inRange(1, 65535);
        binder.optional("timeout_seconds", timeoutSeconds, 30).inRange(1, 3600);
    }
};

struct AppSettings {
    std::string                 site;
    NetworkSettings             network;
    std::vector<DeviceSettings> devices;

    void describe(appconfig::Binder& binder) {
        binder.required("site", site).notEmpty();
        binder.section("network", network);
        binder.sectionList("devices", devices).minSize(1);
    }
};

AppSettings settings =
    appconfig::loadFromFile<AppSettings>("/etc/myapp/config.json");
```

The settings classes are yours. appconfig is handed them and knows nothing else
about them: no macros, no code generation, no base class to inherit from, and
nothing in them that belongs to this library. The only thing it asks for is a
`describe()` member function.

## What goes wrong, and what you are told about it

A configuration file is written by a person, so the message about it is read by
a person. Every problem names the file, the setting by its path through the
file, and what is actually wrong:

```
/etc/myapp/config.json: site: required key is missing
/etc/myapp/config.json: network.port: expected an integer, but found a string
/etc/myapp/config.json: network.port: 70000 is out of range 1..65535
/etc/myapp/config.json: network.port: 5000000000 is out of range -2147483648..2147483647
/etc/myapp/config.json: network.host: expected a string, but found null
/etc/myapp/config.json: log.level: "verbose" is not one of: "error", "warn", "info", "debug"
/etc/myapp/config.json: network.timout: unknown key
/etc/myapp/config.json: devices[1].name: must not be empty
/etc/myapp/config.json: devices: has 0 entries, but at least 1 are needed
/etc/myapp/config.json: network: certificate_file is needed when tls_enabled is true
/etc/myapp/config.json: cannot parse JSON: unexpected end of data
```

All of them are one exception, `appconfig::ConfigError`, which keeps the three
parts apart so a program can log them its own way:

```cpp
try {
    settings = appconfig::loadFromFile<AppSettings>(path);
} catch (const appconfig::ConfigError& error) {
    std::cerr << "cannot start: " << error.what() << std::endl;
    std::cerr << "  the file:    " << error.source()  << std::endl;
    std::cerr << "  the setting: " << error.where()   << std::endl;
    std::cerr << "  the problem: " << error.problem() << std::endl;
    return 1;
}
```

Reading stops at the first problem. A configuration file that is wrong is not a
file to carry on reading, and a program that will not start has nothing to gain
from a second message. Reporting every problem of a file in one go is useful for
a different job - checking a file someone is editing - and is on the list below;
it would be a second entry point, not a change to this one.

One consequence worth knowing: a typo in a key that is **required** is reported
as that key missing (`site: required key is missing`), because that is the first
thing found. A key nobody described gets its turn once every described key is
there.

## Requirements

| | |
|---|---|
| C++ | C++11 (gcc 4.8.5 and newer) |
| [jsonw](https://github.com/elampros/jsonw) | the `main` branch; comes in as a git submodule |
| json-c | 0.11 and newer, through jsonw |
| CMake | 3.5 and newer (on CentOS 7 use the `cmake3` package; the stock `cmake` is 2.8.12 and too old) |

Like jsonw, this is built for **json-c 0.11 on CentOS 7** and tested against
modern json-c as well. `scripts/check-api-compat.sh` compiles everything against
the 0.11 headers so that nothing newer can slip in.

## Using it

```sh
git clone --recurse-submodules https://github.com/elampros/app-config-cxx
# a version you can count on:
git clone --branch v0.2.0 --recurse-submodules https://github.com/elampros/app-config-cxx
# in a clone that already exists:
git submodule update --init
```

```cmake
add_subdirectory(app-config-cxx)
target_link_libraries(my_app PRIVATE appconfig)
```

jsonw is found in this order: a `jsonw` target the enclosing project already
defined, then `-DAPPCONFIG_JSONW_DIR=/path/to/jsonw`, then `external/jsonw`
(the submodule), then `../jsonw`. Or by hand:

```sh
g++ -std=c++11 -Wall -Wextra -pedantic \
    -Iapp-config-cxx/include -Ijsonw/include my_app.cpp -o my_app -ljson-c
```

One name is used for all of it - the `appconfig` namespace, the include
directory, the CMake target and the include guards - and the name says nothing
about JSON or about jsonw, because the namespace appears at every call site and
should not have to change if what is underneath it does.

## The two examples

| | |
|---|---|
| [`examples/demo.cpp`](examples/demo.cpp) | the short one: plain structs, every kind of problem, writing and sampling |
| [`examples/station_monitor.cpp`](examples/station_monitor.cpp) | the full one: a program whose settings are real classes |

The second one is there because the first leaves a fair question open - does
this work with the classes an application actually has? Nothing in it exposes a
data member: the settings are classes with private state, constructors that set
the defaults, accessors, and invariants. `describe()` reaches the private
members because it is a member function like any other, so appconfig never needs
access the class does not already have:

```cpp
class Location {
public:
    Location() : latitude_(0.0), longitude_(0.0) {}

    double latitude() const { return latitude_; }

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
```

It also carries sections three levels deep, a list of sections each with a
section of its own inside it - so a problem is reported at
`sensors[0].calibration.scale` - an invariant that no single setting can state,
and the two patterns below. `examples/station_monitor_config.json` is a file it
can be pointed at:

```sh
./build/station_monitor                       # uses a configuration of its own
./build/station_monitor my-config.json        # reads yours instead
```

### An enum in the program, a string in the file

A program wants an enum; a file holds a string. Bind a string that stands in for
the enum and convert after it, and the same lines work in every direction -
reading overwrites the stand-in, while writing and sampling find it already
filled in from the enum:

```cpp
void describe(appconfig::Binder& binder) {
    std::string levelName = nameOf(level_);
    binder.optional("level", levelName, "info")
        .oneOf({"error", "warn", "info", "debug"});
    level_ = levelNamed(binder, levelName);
}
```

`oneOf` has already refused anything outside the list, so the conversion cannot
fail; `binder.reject()` is what it says if it somehow does.

## Describing the settings

### One setting

| | |
|---|---|
| `required(key, field)` | has to be in the file |
| `optional(key, field, valueIfMissing)` | the default is used **only** when the key is absent |

A key that is there but holds the wrong type, or `null`, is a problem even when
the setting is optional: `optional` is about a key that may be left out, not
about a key that may be wrong.

The field can be a `std::string`, an `int`, an `std::int64_t`, an
`std::uint32_t`, a `bool` or a `double`. There is no unsigned 64-bit setting,
for the reason jsonw gives: json-c saturates anything above `INT64_MAX` while
parsing and reports success, so there is nothing left to detect. Carry such a
value as a string.

### The checks on one setting

```cpp
binder.required("port", port).inRange(1, 65535);
binder.required("host", host).notEmpty();
binder.required("level", level).oneOf({"error", "warn", "info", "debug"});
binder.optional("workers", workers, 4).atLeast(1).atMost(64);
```

A check runs the moment it is named, so the first one that fails is the one
reported. A check needs a field it fits: `notEmpty()` asks the field for
`.empty()`, so it does not compile on a number, and the comparing checks ask for
`<`.

### Sections, lists and lists of sections

```cpp
binder.section("network", network);              // an object, described by a class
binder.optionalSection("log", log);              // the file may leave it out whole
binder.sectionList("devices", devices).minSize(1);   // an array of objects
binder.list("tags", tags);                       // an array of plain values
```

A section is just another class with a `describe()`, nested as deep as you like;
the path in the message follows it (`devices[1].network.port`). When an
`optionalSection` is missing, its `describe()` is not run at all and its fields
keep the values its own constructor put there - so what a settings class
initialises itself to is what the program gets.

`sectionList` replaces the vector with what the file holds, so the section class
also has to be default-constructible.

### A check that spans two settings

```cpp
void describe(appconfig::Binder& binder) {
    binder.optional("tls_enabled", tlsEnabled, false);
    binder.optional("certificate_file", certificateFile, "");
    binder.require(!tlsEnabled || !certificateFile.empty(),
                   "certificate_file is needed when tls_enabled is true");
}
```

`require` is reported against the section rather than one key, because it is
about more than one of them. `reject("...")` is the same thing without a
condition, for a section that has looked at what it was given and will not take
it.

### Keys that are not known in advance

By default a key in the file that no `describe()` mentioned is a problem: it is
almost always a typo, and keeping quiet about it costs hours. A section whose
keys *are* the data says so, and then reads them through jsonw:

```cpp
void describe(appconfig::Binder& binder) {
    binder.allowUnknownKeys();
    if (!binder.isReading()) {
        return;
    }
    const std::vector<std::string> keys = binder.object().keys();
    for (size_t index = 0; index < keys.size(); ++index) {
        if (binder.object().valueTypeOf(keys[index]) != jsonw::ValueType::Int) {
            binder.reject(keys[index] + " has to be a whole number");
        }
        thresholds[keys[index]] = binder.object().getInt(keys[index]);
    }
}
```

Writing such a section back works the same way round, through the object it is
handed:

```cpp
if (!binder.isReading()) {
    for (/* each threshold */) {
        binder.object().setInt(name, value);
    }
    return;
}
```

`object()` is for this and for nothing else. Anything whose key is known while
the program is being written belongs in `required` or `optional`, which check
it, name it by its path and report it; nothing written through `object()` is
checked, and in a section that did not say `allowUnknownKeys()` it would come
back as an unknown key the next time the file is read.

`allowUnknownKeys()` is also how a program stays readable by a *newer*
configuration file than it knows about.

## The other two directions

The same `describe()` is read in both directions, so there is one place where a
setting, its default and its rules are written down, and no second place to
forget.

```cpp
appconfig::saveToFile(settings, "/etc/myapp/config.json");
std::string text   = appconfig::toPrettyText(settings);   // indented
std::string line   = appconfig::toText(settings);         // one line
std::string sample = appconfig::sampleText<AppSettings>();
```

Writing applies every check as well: what gets written is a file that can be
read back.

`sampleText` is a file made of the defaults - every key, the default of every
optional one, and one entry per list so the shape of an entry can be seen. It is
**not** checked, because a required setting has no default to pass its checks
with, so a sample is as useful as the initial values your settings classes give
their fields. JSON has no comments, so this is the closest a program can come to
handing out a documented starting point that cannot drift away from what it
actually reads.

## Version

Versions are [semantic](https://semver.org/), and before 1.0.0 the **minor**
number is where a change that breaks what is already written lands. What changed
in each one is in [CHANGELOG.md](CHANGELOG.md).

```cpp
#include "appconfig/version.hpp"      // appconfig.hpp includes it for you

appconfig::version();                 // "0.2.0", for a log line or --version

#if APPCONFIG_VERSION_NUMBER < 200    // 0.1.0 is 100, 0.2.0 is 200, 1.0.0 is 10000
#error appconfig 0.2.0 or newer is needed
#endif
```

The version is written down in `include/appconfig/version.hpp` and nowhere else;
CMake reads the three numbers out of that header, so what a program compiles
against and what the build reports cannot drift apart.

## Building and testing

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

`ctest` runs the suite and both examples: an example is documentation that
compiles, and each one returns non-zero if what it says turns out not to be
true, so it is registered as a test rather than left to be run by hand.

The suite reports `PASS`/`FAIL` per check and ends with `RESULT: OK` or
`RESULT: NOT OK`; the checks are written against the whole message a person
would see, not just against the fact that something was thrown.

```sh
scripts/check-api-compat.sh      # compiles everything against json-c 0.11 headers
```

CI builds it with gcc and with clang, runs the suite and the examples under
both, runs them again under ASan and UBSan with leak detection on, checks it
against the json-c 0.11 headers, and then checks the three ways this page says
appconfig can be used: as a subproject of a project that pulls jsonw in itself
(`tests/consumer`), against the installed headers with nothing but `-I` and
`-ljson-c`, and with jsonw found through `APPCONFIG_JSONW_DIR`.

## Still to do

| | |
|---|---|
| every problem at once | a second entry point that collects the problems of a file instead of stopping at the first, for checking a file rather than starting a program |
| `map`-like sections | binding `std::map<std::string, T>` directly, instead of walking `keys()` by hand |
| nested arrays | an array of arrays, which needs `getArrayAt` in jsonw first |
| merging files | `/etc/defaults.json` under `/etc/myapp.json`, and environment variables over both |
| escaped slashes | json-c writes `/var/log` as `\/var\/log`. Valid JSON, ugly in a file people edit; fixing it needs a custom serialiser in jsonw (its BUG-7) |
