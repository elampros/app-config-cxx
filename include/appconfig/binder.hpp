// appconfig - the binder a settings class describes its own fields to.
//
// https://github.com/elampros/app-config-cxx

#ifndef APPCONFIG_BINDER_HPP
#define APPCONFIG_BINDER_HPP

#include "appconfig/config_error.hpp"

#include "jsonw/json_value.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

namespace appconfig {

// Which way a binder is working. One describe() serves all three.
enum class Direction {
    Reading,   // the file -> the settings, with every check applied
    Writing,   // the settings -> a file, with every check applied
    Sampling   // the defaults -> a file, without checks, to show what a file looks like
};

namespace detail {

// A value as it should appear in a message.
inline std::string describeValue(const std::string& value) {
    return "\"" + value + "\"";
}

inline std::string describeValue(bool value) { return value ? "true" : "false"; }
inline std::string describeValue(int value) { return std::to_string(value); }
inline std::string describeValue(std::int64_t value) { return std::to_string(value); }
inline std::string describeValue(std::uint32_t value) { return std::to_string(value); }

// Not std::to_string: that one is printf("%f") and turns 2.5 into "2.500000".
//
// The precision is raised from the default 6, which would report a latitude of
// 137.9838 as "137.984" - a message that quotes a number the file does not
// contain is worse than no number at all. digits10 is 15, enough for every
// double a person types into a configuration file, and short of max_digits10
// (17), which would start reporting 0.1 as "0.10000000000000001".
inline std::string describeValue(double value) {
    std::ostringstream text;
    text.precision(std::numeric_limits<double>::digits10);
    text << value;
    return text.str();
}

}  // namespace detail

class Binder;

// ---------------------------------------------------------------------------
//  the checks that can be put on one setting
// ---------------------------------------------------------------------------

// Returned by Binder::required and Binder::optional, and used by chaining onto
// the same line:
//
//   binder.required("port", port_).inRange(1, 65535);
//   binder.required("level", level_).oneOf({"error", "warn", "info"});
//
// A check runs the moment it is named, so the first one that fails is the one
// reported. A check that does not fit the type of the field does not compile:
// notEmpty() needs a std::string, and the others need something comparable.
template <class Value>
class FieldRule {
public:
    FieldRule(const Binder& binder, const std::string& where, const Value& value,
              bool checksApply)
        : binder_(&binder), where_(where), value_(&value), checksApply_(checksApply) {}

    const FieldRule& inRange(const Value& lowest, const Value& highest) const {
        if (checksApply_ && (*value_ < lowest || highest < *value_)) {
            reportProblem(detail::describeValue(*value_) + " is out of range " +
                          detail::describeValue(lowest) + ".." +
                          detail::describeValue(highest));
        }
        return *this;
    }

    const FieldRule& atLeast(const Value& lowest) const {
        if (checksApply_ && *value_ < lowest) {
            reportProblem(detail::describeValue(*value_) + " is less than " +
                          detail::describeValue(lowest));
        }
        return *this;
    }

    const FieldRule& atMost(const Value& highest) const {
        if (checksApply_ && highest < *value_) {
            reportProblem(detail::describeValue(*value_) + " is more than " +
                          detail::describeValue(highest));
        }
        return *this;
    }

    const FieldRule& notEmpty() const {
        if (checksApply_ && value_->empty()) {
            reportProblem("must not be empty");
        }
        return *this;
    }

    const FieldRule& oneOf(std::initializer_list<Value> allowedValues) const {
        if (!checksApply_) {
            return *this;
        }
        if (std::find(allowedValues.begin(), allowedValues.end(), *value_) !=
            allowedValues.end()) {
            return *this;
        }

        std::string allowed;
        for (typename std::initializer_list<Value>::const_iterator allowedValue =
                 allowedValues.begin();
             allowedValue != allowedValues.end(); ++allowedValue) {
            if (!allowed.empty()) {
                allowed += ", ";
            }
            allowed += detail::describeValue(*allowedValue);
        }
        reportProblem(detail::describeValue(*value_) + " is not one of: " + allowed);
        return *this;
    }

private:
    // Defined below: the binder has to be a complete type for this one.
    void reportProblem(const std::string& problem) const;

    const Binder* binder_;
    std::string where_;
    const Value* value_;
    bool checksApply_;
};

// ---------------------------------------------------------------------------
//  the checks that can be put on a list
// ---------------------------------------------------------------------------

// Returned by Binder::list and Binder::sectionList:
//
//   binder.sectionList("devices", devices_).minSize(1);
class ListRule {
public:
    ListRule(const Binder& binder, const std::string& where, size_t size,
             bool checksApply)
        : binder_(&binder), where_(where), size_(size), checksApply_(checksApply) {}

    const ListRule& minSize(size_t smallestAllowed) const {
        if (checksApply_ && size_ < smallestAllowed) {
            reportProblem("has " + std::to_string(size_) + " entries, but at least " +
                          std::to_string(smallestAllowed) + " are needed");
        }
        return *this;
    }

    const ListRule& maxSize(size_t largestAllowed) const {
        if (checksApply_ && size_ > largestAllowed) {
            reportProblem("has " + std::to_string(size_) + " entries, but at most " +
                          std::to_string(largestAllowed) + " are allowed");
        }
        return *this;
    }

private:
    void reportProblem(const std::string& problem) const;

    const Binder* binder_;
    std::string where_;
    size_t size_;
    bool checksApply_;
};

// ---------------------------------------------------------------------------
//  the binder
// ---------------------------------------------------------------------------

// Binds one JSON object to the fields of one of the application's own classes.
// The class says what it holds once, in a describe() member function:
//
//   struct NetworkSettings {
//       std::string host;
//       int         port;
//       int         timeoutSeconds;
//
//       void describe(appconfig::Binder& binder) {
//           binder.required("host", host).notEmpty();
//           binder.required("port", port).inRange(1, 65535);
//           binder.optional("timeout_seconds", timeoutSeconds, 30).inRange(1, 3600);
//       }
//   };
//
// and that one description is used to read a file, to write one back, and to
// show what a file should look like. The settings class is the application's;
// appconfig never needs to know what is in it.
//
// Every problem is reported at once, by throwing ConfigError, and nothing is
// read after it: a configuration file that is wrong is not a file to carry on
// with. Collecting every problem of a file in one go is on the list of things
// to add, and would be a second entry point, not a change to this one.
class Binder {
public:
    // appconfig builds the binders; a settings class is handed one.
    Binder(const jsonw::JsonValue& object, const std::string& source,
           const std::string& where, Direction direction)
        : object_(object),
          source_(source),
          where_(where),
          direction_(direction),
          unknownKeysAllowed_(false),
          describedKeys_() {}

    // ---------- settings that have to be in the file ----------

    FieldRule<std::string> required(const std::string& key, std::string& field) {
        return bindRequired(key, field);
    }

    FieldRule<int> required(const std::string& key, int& field) {
        return bindRequired(key, field);
    }

    FieldRule<std::int64_t> required(const std::string& key, std::int64_t& field) {
        return bindRequired(key, field);
    }

    FieldRule<std::uint32_t> required(const std::string& key, std::uint32_t& field) {
        return bindRequired(key, field);
    }

    FieldRule<bool> required(const std::string& key, bool& field) {
        return bindRequired(key, field);
    }

    FieldRule<double> required(const std::string& key, double& field) {
        return bindRequired(key, field);
    }

    // ---------- settings that may be left out ----------
    //
    // The default is used only when the key is absent. A key that is there but
    // holds the wrong type, or null, is a problem and is reported as one.

    FieldRule<std::string> optional(const std::string& key, std::string& field,
                                    const std::string& valueIfMissing) {
        return bindOptional(key, field, valueIfMissing);
    }

    FieldRule<int> optional(const std::string& key, int& field, int valueIfMissing) {
        return bindOptional(key, field, valueIfMissing);
    }

    FieldRule<std::int64_t> optional(const std::string& key, std::int64_t& field,
                                     std::int64_t valueIfMissing) {
        return bindOptional(key, field, valueIfMissing);
    }

    FieldRule<std::uint32_t> optional(const std::string& key, std::uint32_t& field,
                                      std::uint32_t valueIfMissing) {
        return bindOptional(key, field, valueIfMissing);
    }

    FieldRule<bool> optional(const std::string& key, bool& field, bool valueIfMissing) {
        return bindOptional(key, field, valueIfMissing);
    }

    FieldRule<double> optional(const std::string& key, double& field,
                               double valueIfMissing) {
        return bindOptional(key, field, valueIfMissing);
    }

    // ---------- lists of plain values ----------

    ListRule list(const std::string& key, std::vector<std::string>& values) {
        return bindList(key, values);
    }

    ListRule list(const std::string& key, std::vector<int>& values) {
        return bindList(key, values);
    }

    ListRule list(const std::string& key, std::vector<std::int64_t>& values) {
        return bindList(key, values);
    }

    ListRule list(const std::string& key, std::vector<std::uint32_t>& values) {
        return bindList(key, values);
    }

    ListRule list(const std::string& key, std::vector<bool>& values) {
        return bindList(key, values);
    }

    ListRule list(const std::string& key, std::vector<double>& values) {
        return bindList(key, values);
    }

    // ---------- sections: the application's own objects ----------

    // A JSON object of its own, described by a class of its own. Section needs
    // a describe() member function, and that is the whole requirement on it.
    template <class Section>
    void section(const std::string& key, Section& sectionObject) {
        noteKeyIsDescribed(key);
        const std::string sectionWhere = pathOf(key);

        if (isReading()) {
            requireKeyExists(key);
            requireType(key, jsonw::ValueType::Object);
            Binder sectionBinder(object_.getObject(key), source_, sectionWhere,
                                 direction_);
            sectionObject.describe(sectionBinder);
            sectionBinder.reportUnknownKeys();
        } else {
            jsonw::JsonValue written = jsonw::JsonValue::createEmptyObject();
            Binder sectionBinder(written, source_, sectionWhere, direction_);
            sectionObject.describe(sectionBinder);
            object_.setObject(key, written);
        }
    }

    // A section the file may leave out as a whole. When it is missing, its
    // describe() is not run at all and its fields keep the values they have, so
    // what the settings class puts in them is what the program gets.
    template <class Section>
    void optionalSection(const std::string& key, Section& sectionObject) {
        if (isReading() && !object_.hasKey(key)) {
            noteKeyIsDescribed(key);
            return;
        }
        section(key, sectionObject);
    }

    // A JSON array of objects, each one described by a class of its own. The
    // vector is replaced by what the file holds, so Section also has to be
    // default-constructible.
    template <class Section>
    ListRule sectionList(const std::string& key, std::vector<Section>& sections) {
        noteKeyIsDescribed(key);
        const std::string listWhere = pathOf(key);

        if (isReading()) {
            requireKeyExists(key);
            requireType(key, jsonw::ValueType::Array);

            jsonw::JsonValue array = object_.getArray(key);
            const size_t count = array.arraySize();
            sections.assign(count, Section());
            for (size_t index = 0; index < count; ++index) {
                const std::string elementWhere = elementPath(listWhere, index);
                requireElementType(array, index, elementWhere,
                                   jsonw::ValueType::Object);
                Binder elementBinder(array.getObjectAt(index), source_, elementWhere,
                                     direction_);
                sections[index].describe(elementBinder);
                elementBinder.reportUnknownKeys();
            }
        } else {
            jsonw::JsonValue array = jsonw::JsonValue::createEmptyArray();
            if (direction_ == Direction::Sampling && sections.empty()) {
                // An empty list shows nothing of what an entry looks like, so a
                // sample gets one entry made of the defaults.
                Section oneEntry;
                appendSection(array, listWhere, 0, oneEntry);
            } else {
                for (size_t index = 0; index < sections.size(); ++index) {
                    appendSection(array, listWhere, index, sections[index]);
                }
            }
            object_.setArray(key, array);
        }

        return ListRule(*this, listWhere, sections.size(), checksApply());
    }

    // ---------- checks that span more than one setting ----------

    // For what a single field cannot say, at the end of a describe():
    //
    //   binder.require(!tlsEnabled || !certificateFile.empty(),
    //                  "certificate_file is needed when tls_enabled is true");
    //
    // The problem is reported against the section, not against one key, because
    // it is about more than one of them. Not checked while sampling.
    void require(bool condition, const std::string& problem) const {
        if (checksApply() && !condition) {
            reportProblem(where_, problem);
        }
    }

    // Reports a problem with this section and gives up, whatever the direction.
    void reject(const std::string& problem) const { reportProblem(where_, problem); }

    // ---------- keys this section does not describe ----------

    // By default a key in the file that the section did not describe is a
    // problem: it is almost always a typo, and silence about it costs hours.
    // A section whose keys are not known in advance - a table of thresholds, a
    // map keyed by name - says so, and then walks jsonw's keys() itself.
    void allowUnknownKeys() { unknownKeysAllowed_ = true; }

    // Called by appconfig once describe() has run. An application does not
    // need it, but it is public so that the entry points can use it.
    void reportUnknownKeys() const {
        if (!isReading() || unknownKeysAllowed_) {
            return;
        }
        const std::vector<std::string> keysInTheFile = object_.keys();
        for (size_t index = 0; index < keysInTheFile.size(); ++index) {
            if (std::find(describedKeys_.begin(), describedKeys_.end(),
                          keysInTheFile[index]) == describedKeys_.end()) {
                reportProblem(pathOf(keysInTheFile[index]), "unknown key");
            }
        }
    }

    // ---------- what is going on ----------

    Direction direction() const { return direction_; }
    bool isReading() const { return direction_ == Direction::Reading; }
    const std::string& source() const { return source_; }
    const std::string& where() const { return where_; }

    // The JSON object this binder is working on, in jsonw's own terms.
    //
    // This is for a section that said allowUnknownKeys(), and for nothing else:
    // its keys are the data, so they cannot be bound one by one. Reading it with
    // keys() and valueTypeOf() is how such a section reads them, and writing it
    // with setInt() and the rest is how it writes them back - the two halves of
    // the same job, which is why the object is handed over both ways.
    //
    // Anything whose key is known while the program is being written belongs in
    // required() or optional() instead: those check it, name it by its path and
    // report it. Nothing written through here is checked by appconfig, and in a
    // section that did not say allowUnknownKeys() it would be reported as an
    // unknown key the next time the file is read.
    jsonw::JsonValue& object() { return object_; }
    const jsonw::JsonValue& object() const { return object_; }

private:
    template <class Value> friend class FieldRule;
    friend class ListRule;

    // ----- one field -----

    template <class Value>
    FieldRule<Value> bindRequired(const std::string& key, Value& field) {
        noteKeyIsDescribed(key);
        if (isReading()) {
            requireKeyExists(key);
            readInto(key, field);
        } else {
            writeFrom(key, field);
        }
        return FieldRule<Value>(*this, pathOf(key), field, checksApply());
    }

    template <class Value>
    FieldRule<Value> bindOptional(const std::string& key, Value& field,
                                  const Value& valueIfMissing) {
        noteKeyIsDescribed(key);
        if (isReading()) {
            if (object_.hasKey(key)) {
                readInto(key, field);
            } else {
                field = valueIfMissing;
            }
        } else if (direction_ == Direction::Sampling) {
            // A sample is worth more with the default in it than with whatever
            // the field happens to hold.
            writeFrom(key, valueIfMissing);
        } else {
            writeFrom(key, field);
        }
        return FieldRule<Value>(*this, pathOf(key), field, checksApply());
    }

    // ----- a list of plain values -----

    template <class Value>
    ListRule bindList(const std::string& key, std::vector<Value>& values) {
        noteKeyIsDescribed(key);
        const std::string listWhere = pathOf(key);

        if (isReading()) {
            requireKeyExists(key);
            requireType(key, jsonw::ValueType::Array);

            jsonw::JsonValue array = object_.getArray(key);
            const size_t count = array.arraySize();
            values.clear();
            for (size_t index = 0; index < count; ++index) {
                Value one = Value();
                readElementInto(array, index, elementPath(listWhere, index), one);
                values.push_back(one);
            }
        } else {
            jsonw::JsonValue array = jsonw::JsonValue::createEmptyArray();
            for (size_t index = 0; index < values.size(); ++index) {
                const Value one = values[index];
                appendValue(array, one);
            }
            object_.setArray(key, array);
        }

        return ListRule(*this, listWhere, values.size(), checksApply());
    }

    template <class Section>
    void appendSection(jsonw::JsonValue& array, const std::string& listWhere,
                       size_t index, Section& sectionObject) {
        jsonw::JsonValue element = jsonw::JsonValue::createEmptyObject();
        Binder elementBinder(element, source_, elementPath(listWhere, index),
                             direction_);
        sectionObject.describe(elementBinder);
        array.appendObject(element);
    }

    // ----- reading one value out of this object -----

    void readInto(const std::string& key, std::string& field) const {
        requireType(key, jsonw::ValueType::String);
        field = object_.getString(key);
    }

    void readInto(const std::string& key, bool& field) const {
        requireType(key, jsonw::ValueType::Boolean);
        field = object_.getBool(key);
    }

    void readInto(const std::string& key, std::int64_t& field) const {
        requireType(key, jsonw::ValueType::Int);
        field = object_.getInt64(key);
    }

    void readInto(const std::string& key, int& field) const {
        requireType(key, jsonw::ValueType::Int);
        field = static_cast<int>(wholeNumberInRange(
            pathOf(key), object_.getInt64(key),
            std::numeric_limits<int>::min(), std::numeric_limits<int>::max()));
    }

    void readInto(const std::string& key, std::uint32_t& field) const {
        requireType(key, jsonw::ValueType::Int);
        field = static_cast<std::uint32_t>(wholeNumberInRange(
            pathOf(key), object_.getInt64(key), 0,
            static_cast<std::int64_t>(std::numeric_limits<std::uint32_t>::max())));
    }

    void readInto(const std::string& key, double& field) const {
        requireNumber(key);
        field = object_.getDouble(key);
    }

    // ----- writing one value into this object -----

    void writeFrom(const std::string& key, const std::string& value) {
        object_.setString(key, value);
    }
    void writeFrom(const std::string& key, bool value) { object_.setBool(key, value); }
    void writeFrom(const std::string& key, int value) { object_.setInt(key, value); }
    void writeFrom(const std::string& key, std::int64_t value) {
        object_.setInt64(key, value);
    }
    void writeFrom(const std::string& key, std::uint32_t value) {
        object_.setUnsignedInt32(key, value);
    }
    void writeFrom(const std::string& key, double value) {
        object_.setDouble(key, value);
    }

    // ----- reading one element out of an array -----

    void readElementInto(const jsonw::JsonValue& array, size_t index,
                         const std::string& where, std::string& field) const {
        requireElementType(array, index, where, jsonw::ValueType::String);
        field = array.getStringAt(index);
    }

    void readElementInto(const jsonw::JsonValue& array, size_t index,
                         const std::string& where, bool& field) const {
        requireElementType(array, index, where, jsonw::ValueType::Boolean);
        field = array.getBoolAt(index);
    }

    void readElementInto(const jsonw::JsonValue& array, size_t index,
                         const std::string& where, std::int64_t& field) const {
        requireElementType(array, index, where, jsonw::ValueType::Int);
        field = array.getInt64At(index);
    }

    void readElementInto(const jsonw::JsonValue& array, size_t index,
                         const std::string& where, int& field) const {
        requireElementType(array, index, where, jsonw::ValueType::Int);
        field = static_cast<int>(wholeNumberInRange(
            where, array.getInt64At(index), std::numeric_limits<int>::min(),
            std::numeric_limits<int>::max()));
    }

    void readElementInto(const jsonw::JsonValue& array, size_t index,
                         const std::string& where, std::uint32_t& field) const {
        requireElementType(array, index, where, jsonw::ValueType::Int);
        field = static_cast<std::uint32_t>(wholeNumberInRange(
            where, array.getInt64At(index), 0,
            static_cast<std::int64_t>(std::numeric_limits<std::uint32_t>::max())));
    }

    void readElementInto(const jsonw::JsonValue& array, size_t index,
                         const std::string& where, double& field) const {
        const jsonw::ValueType found = array.valueTypeAt(index);
        if (found != jsonw::ValueType::Int && found != jsonw::ValueType::Double) {
            reportProblem(where, "expected a number, but found " +
                                     jsonw::describeValueType(found));
        }
        field = array.getDoubleAt(index);
    }

    // ----- writing one element into an array -----

    static void appendValue(jsonw::JsonValue& array, const std::string& value) {
        array.appendString(value);
    }
    static void appendValue(jsonw::JsonValue& array, bool value) {
        array.appendBool(value);
    }
    static void appendValue(jsonw::JsonValue& array, int value) {
        array.appendInt(value);
    }
    static void appendValue(jsonw::JsonValue& array, std::int64_t value) {
        array.appendInt64(value);
    }
    static void appendValue(jsonw::JsonValue& array, std::uint32_t value) {
        array.appendUnsignedInt32(value);
    }
    static void appendValue(jsonw::JsonValue& array, double value) {
        array.appendDouble(value);
    }

    // ----- the checks appconfig makes itself -----
    //
    // The type of a key is asked for rather than tried and caught, so that the
    // message can name the setting by its path through the file and say what
    // was expected and what is there instead.

    void requireKeyExists(const std::string& key) const {
        if (!object_.hasKey(key)) {
            reportProblem(pathOf(key), "required key is missing");
        }
    }

    void requireType(const std::string& key, jsonw::ValueType expected) const {
        const jsonw::ValueType found = object_.valueTypeOf(key);
        if (found != expected) {
            reportProblem(pathOf(key), "expected " + jsonw::describeValueType(expected) +
                                           ", but found " +
                                           jsonw::describeValueType(found));
        }
    }

    void requireNumber(const std::string& key) const {
        const jsonw::ValueType found = object_.valueTypeOf(key);
        if (found != jsonw::ValueType::Int && found != jsonw::ValueType::Double) {
            reportProblem(pathOf(key),
                          "expected a number, but found " +
                              jsonw::describeValueType(found));
        }
    }

    void requireElementType(const jsonw::JsonValue& array, size_t index,
                            const std::string& where,
                            jsonw::ValueType expected) const {
        const jsonw::ValueType found = array.valueTypeAt(index);
        if (found != expected) {
            reportProblem(where, "expected " + jsonw::describeValueType(expected) +
                                     ", but found " + jsonw::describeValueType(found));
        }
    }

    std::int64_t wholeNumberInRange(const std::string& where, std::int64_t value,
                                    std::int64_t lowest,
                                    std::int64_t highest) const {
        if (value < lowest || value > highest) {
            reportProblem(where, detail::describeValue(value) + " is out of range " +
                                     detail::describeValue(lowest) + ".." +
                                     detail::describeValue(highest));
        }
        return value;
    }

    // ----- the rest -----

    void reportProblem(const std::string& whereExactly,
                       const std::string& problem) const {
        throw ConfigError(source_, whereExactly, problem);
    }

    std::string pathOf(const std::string& key) const {
        return where_.empty() ? key : where_ + "." + key;
    }

    static std::string elementPath(const std::string& listWhere, size_t index) {
        return listWhere + "[" + std::to_string(index) + "]";
    }

    void noteKeyIsDescribed(const std::string& key) {
        describedKeys_.push_back(key);
    }

    bool checksApply() const { return direction_ != Direction::Sampling; }

    jsonw::JsonValue object_;
    std::string source_;
    std::string where_;
    Direction direction_;
    bool unknownKeysAllowed_;
    std::vector<std::string> describedKeys_;
};

// ---------------------------------------------------------------------------
//  what the rules above could not say until the binder was complete
// ---------------------------------------------------------------------------

template <class Value>
inline void FieldRule<Value>::reportProblem(const std::string& problem) const {
    binder_->reportProblem(where_, problem);
}

inline void ListRule::reportProblem(const std::string& problem) const {
    binder_->reportProblem(where_, problem);
}

}  // namespace appconfig

#endif  // APPCONFIG_BINDER_HPP
