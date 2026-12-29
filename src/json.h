// Just enough JSON for board files: parse, build, and write back out with
// the keys in the order they were added, so diffs stay readable.
#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace json
{
    struct Value
    {
        enum class Type { null, boolean, number, string, array, object };

        Type type = Type::null;
        bool boolean = false;
        double number = 0;
        std::string string;                                    // UTF-8
        std::vector<Value> items;                              // array
        std::vector<std::pair<std::string, Value>> members;    // object, in order

        Value() = default;
        Value (bool b)                  : type (Type::boolean), boolean (b) {}
        Value (double n)                : type (Type::number), number (n) {}
        Value (int n)                   : type (Type::number), number (n) {}
        Value (std::string s)           : type (Type::string), string (std::move (s)) {}
        Value (const char* s)           : type (Type::string), string (s) {}

        static Value array()            { Value v; v.type = Type::array; return v; }
        static Value object()           { Value v; v.type = Type::object; return v; }

        bool isString() const           { return type == Type::string; }
        bool isNumber() const           { return type == Type::number; }
        bool isArray() const            { return type == Type::array; }
        bool isObject() const           { return type == Type::object; }

        const Value* find (std::string_view key) const;
        std::string text (std::string_view key) const;        // "" unless it's a string

        void set (std::string key, Value v);
        void push (Value v)             { items.push_back (std::move (v)); }
    };

    struct ParseResult
    {
        Value value;
        std::string error;      // empty on success, else "line N: what went wrong"
        bool ok() const { return error.empty(); }
    };

    ParseResult parse (std::string_view text);
    std::string write (const Value& v);    // two-space indent, one item per line
}
