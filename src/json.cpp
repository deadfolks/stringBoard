#include "json.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace json
{
    const Value* Value::find (std::string_view key) const
    {
        for (auto& [k, v] : members)
            if (k == key) return &v;
        return nullptr;
    }

    std::string Value::text (std::string_view key) const
    {
        auto* v = find (key);
        return v != nullptr && v->isString() ? v->string : std::string();
    }

    void Value::set (std::string key, Value v)
    {
        type = Type::object;
        for (auto& [k, existing] : members)
            if (k == key) { existing = std::move (v); return; }
        members.emplace_back (std::move (key), std::move (v));
    }

    namespace
    {
        struct Parser
        {
            std::string_view s;
            size_t i = 0;
            std::string error;

            bool fail (const char* what)
            {
                if (error.empty())
                {
                    int line = 1;
                    for (size_t k = 0; k < i && k < s.size(); ++k)
                        if (s[k] == '\n') ++line;
                    error = "line " + std::to_string (line) + ": " + what;
                }
                return false;
            }

            void skipSpace()
            {
                while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n'))
                    ++i;
            }

            bool literal (std::string_view word)
            {
                if (s.substr (i, word.size()) != word) return fail ("unexpected word");
                i += word.size();
                return true;
            }

            static void appendUtf8 (std::string& out, unsigned cp)
            {
                if (cp < 0x80)        out += (char) cp;
                else if (cp < 0x800)  { out += (char) (0xc0 | (cp >> 6)); out += (char) (0x80 | (cp & 0x3f)); }
                else if (cp < 0x10000){ out += (char) (0xe0 | (cp >> 12)); out += (char) (0x80 | ((cp >> 6) & 0x3f)); out += (char) (0x80 | (cp & 0x3f)); }
                else                  { out += (char) (0xf0 | (cp >> 18)); out += (char) (0x80 | ((cp >> 12) & 0x3f));
                                        out += (char) (0x80 | ((cp >> 6) & 0x3f)); out += (char) (0x80 | (cp & 0x3f)); }
            }

            bool hex4 (unsigned& out)
            {
                if (i + 4 > s.size()) return fail ("short \\u escape");
                out = 0;
                for (int k = 0; k < 4; ++k)
                {
                    const char c = s[i++];
                    out <<= 4;
                    if (c >= '0' && c <= '9')      out |= (unsigned) (c - '0');
                    else if (c >= 'a' && c <= 'f') out |= (unsigned) (c - 'a' + 10);
                    else if (c >= 'A' && c <= 'F') out |= (unsigned) (c - 'A' + 10);
                    else return fail ("bad \\u escape");
                }
                return true;
            }

            bool parseString (std::string& out)
            {
                ++i;   // opening quote
                while (i < s.size())
                {
                    const char c = s[i++];
                    if (c == '"') return true;
                    if (c != '\\') { out += c; continue; }
                    if (i >= s.size()) break;
                    switch (s[i++])
                    {
                        case '"':  out += '"'; break;
                        case '\\': out += '\\'; break;
                        case '/':  out += '/'; break;
                        case 'b':  out += '\b'; break;
                        case 'f':  out += '\f'; break;
                        case 'n':  out += '\n'; break;
                        case 'r':  out += '\r'; break;
                        case 't':  out += '\t'; break;
                        case 'u':
                        {
                            unsigned cp = 0;
                            if (! hex4 (cp)) return false;
                            // a surrogate pair arrives as two escapes
                            if (cp >= 0xd800 && cp < 0xdc00 && s.substr (i, 2) == "\\u")
                            {
                                i += 2;
                                unsigned lo = 0;
                                if (! hex4 (lo)) return false;
                                cp = 0x10000 + ((cp - 0xd800) << 10) + (lo - 0xdc00);
                            }
                            appendUtf8 (out, cp);
                            break;
                        }
                        default: return fail ("bad escape in a string");
                    }
                }
                return fail ("a string never ends");
            }

            bool parseNumber (Value& v)
            {
                const size_t start = i;
                while (i < s.size() && (std::string_view ("+-.eE0123456789").find (s[i]) != std::string_view::npos))
                    ++i;
                const std::string digits (s.substr (start, i - start));
                char* end = nullptr;
                v = Value (std::strtod (digits.c_str(), &end));
                if (digits.empty() || end != digits.c_str() + digits.size()) return fail ("bad number");
                return true;
            }

            bool parseValue (Value& v, int depth)
            {
                if (depth > 200) return fail ("nested too deep");
                skipSpace();
                if (i >= s.size()) return fail ("ends too early");
                switch (s[i])
                {
                    case '{':
                    {
                        v = Value::object();
                        ++i;
                        skipSpace();
                        if (i < s.size() && s[i] == '}') { ++i; return true; }
                        for (;;)
                        {
                            skipSpace();
                            if (i >= s.size() || s[i] != '"') return fail ("expected a \"key\"");
                            std::string key;
                            if (! parseString (key)) return false;
                            skipSpace();
                            if (i >= s.size() || s[i] != ':') return fail ("expected ':' after a key");
                            ++i;
                            Value item;
                            if (! parseValue (item, depth + 1)) return false;
                            v.set (std::move (key), std::move (item));
                            skipSpace();
                            if (i < s.size() && s[i] == ',') { ++i; continue; }
                            if (i < s.size() && s[i] == '}') { ++i; return true; }
                            return fail ("expected ',' or '}'");
                        }
                    }
                    case '[':
                    {
                        v = Value::array();
                        ++i;
                        skipSpace();
                        if (i < s.size() && s[i] == ']') { ++i; return true; }
                        for (;;)
                        {
                            Value item;
                            if (! parseValue (item, depth + 1)) return false;
                            v.push (std::move (item));
                            skipSpace();
                            if (i < s.size() && s[i] == ',') { ++i; continue; }
                            if (i < s.size() && s[i] == ']') { ++i; return true; }
                            return fail ("expected ',' or ']'");
                        }
                    }
                    case '"':
                        v = Value (std::string());
                        return parseString (v.string);
                    case 't': v = Value (true);  return literal ("true");
                    case 'f': v = Value (false); return literal ("false");
                    case 'n': v = Value();       return literal ("null");
                    default:  return parseNumber (v);
                }
            }
        };

        void writeString (std::string& out, const std::string& s)
        {
            out += '"';
            for (unsigned char c : s)
            {
                switch (c)
                {
                    case '"':  out += "\\\""; break;
                    case '\\': out += "\\\\"; break;
                    case '\n': out += "\\n"; break;
                    case '\r': out += "\\r"; break;
                    case '\t': out += "\\t"; break;
                    default:
                        if (c < 0x20)
                        {
                            char buf[8];
                            std::snprintf (buf, sizeof buf, "\\u%04x", c);
                            out += buf;
                        }
                        else out += (char) c;
                }
            }
            out += '"';
        }

        void writeValue (std::string& out, const Value& v, int indent)
        {
            const std::string pad ((size_t) indent * 2, ' '), inner ((size_t) (indent + 1) * 2, ' ');
            switch (v.type)
            {
                case Value::Type::null:    out += "null"; break;
                case Value::Type::boolean: out += v.boolean ? "true" : "false"; break;
                case Value::Type::string:  writeString (out, v.string); break;
                case Value::Type::number:
                {
                    char buf[32];
                    if (v.number == std::floor (v.number) && std::fabs (v.number) < 1e15)
                        std::snprintf (buf, sizeof buf, "%lld", (long long) v.number);
                    else
                        std::snprintf (buf, sizeof buf, "%.17g", v.number);
                    out += buf;
                    break;
                }
                case Value::Type::array:
                    if (v.items.empty()) { out += "[]"; break; }
                    out += "[\n";
                    for (size_t k = 0; k < v.items.size(); ++k)
                    {
                        out += inner;
                        writeValue (out, v.items[k], indent + 1);
                        out += k + 1 < v.items.size() ? ",\n" : "\n";
                    }
                    out += pad + "]";
                    break;
                case Value::Type::object:
                    if (v.members.empty()) { out += "{}"; break; }
                    out += "{\n";
                    for (size_t k = 0; k < v.members.size(); ++k)
                    {
                        out += inner;
                        writeString (out, v.members[k].first);
                        out += ": ";
                        writeValue (out, v.members[k].second, indent + 1);
                        out += k + 1 < v.members.size() ? ",\n" : "\n";
                    }
                    out += pad + "}";
                    break;
            }
        }
    }

    ParseResult parse (std::string_view text)
    {
        if (text.substr (0, 3) == "\xef\xbb\xbf") text.remove_prefix (3);   // BOM from some editors
        Parser p { text };
        ParseResult r;
        if (p.parseValue (r.value, 0))
        {
            p.skipSpace();
            if (p.i != text.size()) p.fail ("extra text after the end");
        }
        r.error = p.error;
        return r;
    }

    std::string write (const Value& v)
    {
        std::string out;
        writeValue (out, v, 0);
        out += '\n';
        return out;
    }
}
