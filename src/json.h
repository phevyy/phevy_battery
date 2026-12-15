#pragma once
// Small JSON reader: enough for the engine's device list. No dependencies.
#include <string>
#include <vector>

namespace json {

struct Value
{
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    bool b = false;
    double n = 0;
    std::string s;
    std::vector<Value> items;      // Array elements, or Object values
    std::vector<std::string> keys; // Object keys (same order as items)

    const Value *Get(const char *key) const;
    std::string GetStr(const char *key, const std::string &def = "") const;
    double GetNum(const char *key, double def = 0) const;
    bool GetBool(const char *key, bool def = false) const;
};

// Parses a whole document. Returns false on malformed input.
bool Parse(const std::string &text, Value &out);

} // namespace json
