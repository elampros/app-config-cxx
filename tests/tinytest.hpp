// tinytest - a dependency-free check framework, taken from jsonw
// (https://github.com/elampros/jsonw) so that both projects report the same way.
//
// One change from jsonw's copy: the checks catch std::exception rather than
// jsonw::JsonError. That covers appconfig::ConfigError, and it also catches a
// jsonw error leaking out of appconfig, which the message check then reports as
// the wrong message instead of letting it pass quietly.
//
// Deliberately tiny and C++11-only, so it compiles with gcc 4.8.5 on CentOS 7.
//
// Besides plain PASS/FAIL it understands *known issues*: a check registered with
// a TT_KNOWN_* macro is expected to fail today. While it fails it prints KNOWN
// and does not break the build. The moment it starts passing it prints FIXED and
// does break the build, so that a bug fix cannot be forgotten in the test file.

#ifndef APPCONFIG_TINYTEST_HPP
#define APPCONFIG_TINYTEST_HPP

#include <exception>
#include <iostream>
#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace tinytest {

struct Totals {
    int passed;
    int failed;
    int knownStillBroken;
    int knownNowFixed;
};

inline Totals& totals() {
    static Totals t = {0, 0, 0, 0};
    return t;
}

inline std::vector<std::string>& failureList() {
    static std::vector<std::string> v;
    return v;
}

inline std::vector<std::string>& fixedList() {
    static std::vector<std::string> v;
    return v;
}

template <typename T>
inline std::string describe(const T& value) {
    std::ostringstream out;
    out << value;
    return out.str();
}

inline std::string describe(const std::string& value) { return "\"" + value + "\""; }
inline std::string describe(const char* value) {
    return std::string("\"") + (value ? value : "(null)") + "\"";
}
inline std::string describe(bool value) { return value ? "true" : "false"; }

inline void section(const std::string& name) {
    std::cout << "\n--- " << name << " ---" << std::endl;
}

// knownIssueId is 0 for an ordinary check, or a short tag like "BUG-3" for a
// check that is expected to fail until that bug is fixed.
inline void report(bool ok, const std::string& description,
                   const std::string& detail, const char* knownIssueId) {
    if (knownIssueId == 0) {
        if (ok) {
            ++totals().passed;
            std::cout << "  PASS  " << description << std::endl;
        } else {
            ++totals().failed;
            failureList().push_back(description + (detail.empty() ? "" : "  " + detail));
            std::cout << "  FAIL  " << description;
            if (!detail.empty()) std::cout << "\n          " << detail;
            std::cout << std::endl;
        }
        return;
    }
    if (ok) {
        ++totals().knownNowFixed;
        fixedList().push_back(std::string(knownIssueId) + ": " + description);
        std::cout << "  FIXED " << description << "  [" << knownIssueId
                  << " now passes - remove the TT_KNOWN_ tag]" << std::endl;
    } else {
        ++totals().knownStillBroken;
        std::cout << "  KNOWN " << description << "  [" << knownIssueId << "]";
        if (!detail.empty()) std::cout << "\n          " << detail;
        std::cout << std::endl;
    }
}

inline void checkTrue(const std::string& description, bool value,
                      const char* knownIssueId) {
    report(value, description, value ? "" : "expected true, got false", knownIssueId);
}

template <typename A, typename B>
inline void checkEqual(const std::string& description, const A& expected,
                       const B& actual, const char* knownIssueId) {
    const bool ok = (expected == actual);
    std::string detail;
    if (!ok) {
        detail = "expected " + describe(expected) + ", got " + describe(actual);
    }
    report(ok, description, detail, knownIssueId);
}

// Runs body in a forked child, so that a crash is observable instead of taking
// the whole test binary down with it.
//
// Only two outcomes count as surviving: the body returned, or it threw. Every
// other way out - a fatal signal, or any other exit code - is a crash. The exit
// code matters because a sanitizer intercepts a fatal fault and leaves through
// exit(1) rather than letting the process die by signal, which would otherwise
// look like a clean run.
template <typename Body>
inline bool survivesInChildProcess(Body body) {
    static const int kReturnedNormally = 0;
    static const int kThrew = 2;

    std::cout.flush();
    const pid_t child = fork();
    if (child == 0) {
        // In the child: silence output, run the body, report how it ended.
        std::fclose(stdout);
        std::fclose(stderr);
        try {
            body();
        } catch (...) {
            _exit(kThrew);  // an exception is a controlled outcome, not a crash
        }
        _exit(kReturnedNormally);
    }
    if (child < 0) {
        return true;  // cannot fork: do not claim a crash we did not observe
    }
    int status = 0;
    waitpid(child, &status, 0);
    if (!WIFEXITED(status)) {
        return false;  // killed by a signal
    }
    const int code = WEXITSTATUS(status);
    return code == kReturnedNormally || code == kThrew;
}

inline int summary() {
    const Totals& t = totals();
    std::cout << "\n========================================" << std::endl;
    std::cout << "passed: " << t.passed << "   failed: " << t.failed
              << "   known issues still open: " << t.knownStillBroken << std::endl;

    if (!failureList().empty()) {
        std::cout << "\nfailures:" << std::endl;
        for (size_t i = 0; i < failureList().size(); ++i) {
            std::cout << "  - " << failureList()[i] << std::endl;
        }
    }
    if (!fixedList().empty()) {
        std::cout << "\nknown issues that now pass (update the test file):" << std::endl;
        for (size_t i = 0; i < fixedList().size(); ++i) {
            std::cout << "  - " << fixedList()[i] << std::endl;
        }
    }

    const bool allGood = (t.failed == 0 && t.knownNowFixed == 0);
    std::cout << "\n" << (allGood ? "RESULT: OK" : "RESULT: NOT OK") << std::endl;
    std::cout << "========================================" << std::endl;
    return allGood ? 0 : 1;
}

}  // namespace tinytest

// ---------- ordinary checks ----------

#define TT_SECTION(name) ::tinytest::section(name)

#define TT_TRUE(description, expression) \
    ::tinytest::checkTrue(description, (expression), 0)

#define TT_EQ(description, expected, actual) \
    ::tinytest::checkEqual(description, expected, actual, 0)

// Expects the statement to throw, with a message that contains needle.
#define TT_THROWS(description, needle, statement)                                 \
    do {                                                                          \
        bool threw = false;                                                       \
        std::string message;                                                      \
        try {                                                                     \
            statement;                                                            \
        } catch (const std::exception& error) {                               \
            threw = true;                                                         \
            message = error.what();                                               \
        }                                                                         \
        const bool matches =                                                      \
            threw && message.find(needle) != std::string::npos;                   \
        std::string detail;                                                       \
        if (!threw) {                                                             \
            detail = "expected an exception containing \"" + std::string(needle) +   \
                     "\", but nothing was thrown";                                \
        } else if (!matches) {                                                    \
            detail = "expected an exception containing \"" + std::string(needle) +   \
                     "\", got \"" + message + "\"";                               \
        }                                                                         \
        ::tinytest::report(matches, description, detail, 0);                      \
    } while (0)

#define TT_NO_THROW(description, statement)                                       \
    do {                                                                          \
        bool threw = false;                                                       \
        std::string message;                                                      \
        try {                                                                     \
            statement;                                                            \
        } catch (const std::exception& error) {                               \
            threw = true;                                                         \
            message = error.what();                                               \
        }                                                                         \
        ::tinytest::report(!threw, description,                                   \
                           threw ? "unexpected exception: " + message : "", 0);   \
    } while (0)

// ---------- checks for bugs that are not fixed yet ----------

#define TT_KNOWN_TRUE(issueId, description, expression) \
    ::tinytest::checkTrue(description, (expression), issueId)

#define TT_KNOWN_EQ(issueId, description, expected, actual) \
    ::tinytest::checkEqual(description, expected, actual, issueId)

#define TT_KNOWN_THROWS(issueId, description, needle, statement)                  \
    do {                                                                          \
        bool threw = false;                                                       \
        std::string message;                                                      \
        try {                                                                     \
            statement;                                                            \
        } catch (const std::exception& error) {                               \
            threw = true;                                                         \
            message = error.what();                                               \
        }                                                                         \
        const bool matches =                                                      \
            threw && message.find(needle) != std::string::npos;                   \
        std::string detail;                                                       \
        if (!threw) {                                                             \
            detail = "expected an exception containing \"" + std::string(needle) +   \
                     "\", but nothing was thrown";                                \
        } else if (!matches) {                                                    \
            detail = "expected an exception containing \"" + std::string(needle) +   \
                     "\", got \"" + message + "\"";                               \
        }                                                                         \
        ::tinytest::report(matches, description, detail, issueId);                 \
    } while (0)

#define TT_SUMMARY() ::tinytest::summary()

#endif  // APPCONFIG_TINYTEST_HPP
