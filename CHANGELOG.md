# Changelog

Versions are [semantic](https://semver.org/). Before 1.0.0 the **minor** number
is where a change that breaks what is already written lands, so pin a tag if
that matters to you.

## 0.1.1 - 2026-12-06

Nothing in appconfig itself changed: the library, its API and its behaviour are
what 0.1.0 shipped.

* The jsonw submodule points at a commit of jsonw's `main` instead of one that
  only its `key-iteration` branch reached. 0.1.0 was tagged while the second of
  the two jsonw changes appconfig needs was still on that branch, so a clone of
  v0.1.0 depends on a branch that is meant to be deleted. The files are
  byte-for-byte the same; only the commit that is pinned is different.

## 0.1.0 - 2026-12-06

The first version. A settings class of the application's own says what it holds
once, in a `describe()` member function, and that one description is read in
three directions: into the settings, back out into a file, and into a sample
file made of the defaults.

### Describing the settings

* `required(key, field)` and `optional(key, field, valueIfMissing)` for a
  `std::string`, an `int`, an `std::int64_t`, an `std::uint32_t`, a `bool` or a
  `double`. The default is used only when the key is absent; a key that is
  there and wrong is a problem whether the setting is optional or not.
* `inRange`, `atLeast`, `atMost`, `notEmpty` and `oneOf` as checks on one
  setting, chained onto the line that binds it.
* `section`, `optionalSection` and `sectionList` for the application's own
  nested classes, and `list` for an array of plain values, with `minSize` and
  `maxSize`.
* `require(condition, problem)` and `reject(problem)` for a rule that is about
  more than one setting.
* `allowUnknownKeys()` for a section whose keys are the data, which then reads
  them through jsonw's `keys()`.

### Reading, writing, sampling

* `loadFromFile`, `loadFromText`, `loadFromFileInto` and `loadFromTextInto`.
* `saveToFile`, `toText`, `toPrettyText`, with every check applied on the way
  out as well, so what is written can be read back.
* `sampleText` and `saveSampleToFile`: a file made of the defaults, with one
  entry per list so the shape of an entry can be seen. Not checked, because a
  required setting has no default to pass its checks with.

### Problems

* One exception, `ConfigError`, carrying the source, the setting and the problem
  separately, and putting them together in `what()`:
  `/etc/myapp/config.json: network.port: 70000 is out of range 1..65535`.
* Every setting is named by its path through the file, list entries included
  (`devices[1].name`).
* A key that no `describe()` mentioned is reported rather than ignored.
* Reading stops at the first problem. Collecting every problem of a file in one
  go is on the list in the README, as a second entry point.

### Built on

[jsonw](https://github.com/elampros/jsonw), and through it json-c 0.11 and
newer. C++11, gcc 4.8.5 and newer, header-only.
