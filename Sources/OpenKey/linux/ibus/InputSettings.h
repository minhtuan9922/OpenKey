#pragma once
#include "../ApplicationRules.h"
#include "../MacroTable.h"
#include "Composition.h"
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace openkey {

using KeyValues = std::map<std::string, std::string>;

// "Key=Value" lines without a section, like the Fcitx5 addon's file, so the
// settings UI reads both the same way. Values never contain a line break.
inline KeyValues readKeyValues(const std::string& path) {
    KeyValues out;
    std::ifstream file(path);
    for (std::string line; std::getline(file, line) && out.size() < 256;) {
        if (line.empty() || line[0] == '#' || line[0] == '[') continue;
        const auto equals = line.find('=');
        if (equals != std::string::npos) out[line.substr(0, equals)] = line.substr(equals + 1);
    }
    return out;
}
inline std::string formatKeyValues(const KeyValues& values) {
    std::string out;
    for (const auto& [key, value] : values) out += key + "=" + value + "\n";
    return out;
}

struct TypingMethod {
    const char* value; // InputType option value
    const char* token; // name used by the UI, the tray and application memory
    const char* name;
    const char* symbol;
    int mode;
};
inline const std::vector<TypingMethod>& typingMethods() {
    static const std::vector<TypingMethod> methods{
        {"Telex", "openkey-telex", "Telex", "T", vTelex},
        {"VNI", "openkey-vni", "VNI", "N", vVNI},
        {"SimpleTelex1", "openkey-simple-telex1", "Simple Telex 1", "S1", vSimpleTelex1},
        {"SimpleTelex2", "openkey-simple-telex2", "Simple Telex 2", "S2", vSimpleTelex2}};
    return methods;
}

struct OptionSpec {
    enum class Kind { Boolean, String, Enum };
    const char* key;
    Kind kind;
    const char* description;
    const char* fallback;
    std::vector<std::string> values; // Enum only
};

// Same option names, value encoding and defaults as the Fcitx5 addon. InputStyle
// lists only the styles this engine implements; the UI offers exactly those.
class InputSettings {
public:
    static const std::vector<OptionSpec>& specs() {
        using Kind = OptionSpec::Kind;
        static const std::vector<OptionSpec> specs{
            {"InputType", Kind::Enum, "Kiểu gõ / Typing method", "Telex", {"Telex", "VNI", "SimpleTelex1", "SimpleTelex2"}},
            {"InputStyle", Kind::Enum, "Chế độ gõ / Input style", "Preedit", {"Preedit", "Direct"}},
            {"DirectDiagnostics", Kind::Boolean, "Diagnostics (no text content)", "False", {}},
            {"RememberInputMethodPerApplication", Kind::Boolean, "Ghi nhớ bộ gõ theo ứng dụng", "False", {}},
            {"UseGnomeApplicationIdentity", Kind::Boolean, "Nhận diện ứng dụng qua extension GNOME", "False", {}},
            {"ApplicationRules", Kind::String, "Chế độ theo ứng dụng / Application rules (encoded)", "", {}},
            {"MacrosEnabled", Kind::Boolean, "Bật gõ tắt / Enable macros", "False", {}},
            {"MacroTable", Kind::String, "Bảng gõ tắt / Macro table (encoded)", "", {}},
            {"FreeMark", Kind::Boolean, "Đặt dấu tự do / Free tone placement", "False", {}},
            {"AllowConsonantZFWJ", Kind::Boolean, "Cho phép phụ âm Z F W J", "False", {}},
            {"QuickStartConsonant", Kind::Boolean, "Gõ nhanh phụ âm đầu", "False", {}},
            {"QuickEndConsonant", Kind::Boolean, "Gõ nhanh phụ âm cuối", "False", {}},
            {"RestoreWrongSpelling", Kind::Boolean, "Khôi phục từ sai chính tả", "False", {}},
            {"QuickTelex", Kind::Boolean, "Gõ nhanh Telex / Quick Telex", "False", {}},
            {"CheckSpelling", Kind::Boolean, "Kiểm tra chính tả / Check spelling", "True", {}},
            {"UseModernOrthography", Kind::Boolean, "Đặt dấu kiểu mới / Modern tone placement", "True", {}}};
        return specs;
    }
    InputSettings() {
        for (const auto& spec : specs()) values_[spec.key] = spec.fallback;
    }
    static bool valid(const std::string& key, const std::string& value) {
        for (const auto& spec : specs()) {
            if (key != spec.key) continue;
            if (spec.kind == OptionSpec::Kind::Boolean) return value == "True" || value == "False";
            if (spec.kind == OptionSpec::Kind::Enum) {
                for (const auto& allowed : spec.values) if (value == allowed) return true;
                return false;
            }
            MacroTable::Entries entries;
            return key == "ApplicationRules" ? ApplicationRules::parse(value, entries) : MacroTable::parse(value, entries);
        }
        return false;
    }
    // From a file: a bad or unknown entry falls back to its default alone.
    void load(const KeyValues& stored) {
        *this = InputSettings();
        for (const auto& [key, value] : stored) if (valid(key, value)) values_[key] = value;
        parseTables();
    }
    // From the UI: one bad entry rejects the whole patch.
    bool patch(const KeyValues& changes) {
        for (const auto& [key, value] : changes) if (!valid(key, value)) return false;
        for (const auto& [key, value] : changes) values_[key] = value;
        parseTables();
        return true;
    }
    const KeyValues& values() const { return values_; }
    const std::string& value(const std::string& key) const { return values_.at(key); }
    bool enabled(const std::string& key) const { return value(key) == "True"; }
    const MacroTable::Entries& macros() const { return macros_; }
    const ApplicationRules::Entries& rules() const { return rules_; }
    const TypingMethod& method() const {
        for (const auto& method : typingMethods()) if (value("InputType") == method.value) return method;
        return typingMethods().front();
    }
    Composition::Options compositionOptions() const {
        return {enabled("CheckSpelling"), enabled("UseModernOrthography"), enabled("QuickTelex"),
            enabled("FreeMark"), enabled("AllowConsonantZFWJ"), enabled("QuickStartConsonant"),
            enabled("QuickEndConsonant"), enabled("RestoreWrongSpelling")};
    }
private:
    void parseTables() {
        rules_.clear();
        ApplicationRules::parse(value("ApplicationRules"), rules_);
        macros_.clear();
        if (enabled("MacrosEnabled")) MacroTable::parse(value("MacroTable"), macros_);
    }
    KeyValues values_;
    ApplicationRules::Entries rules_;
    MacroTable::Entries macros_; // empty while macros are off
};
}
