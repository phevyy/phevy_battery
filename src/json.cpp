#include "json.h"

#include <cstdlib>
#include <cstring>

namespace json {

const Value *Value::Get(const char *key) const
{
    if (type != Object) return nullptr;
    for (size_t i = 0; i < keys.size(); ++i)
        if (keys[i] == key) return &items[i];
    return nullptr;
}

std::string Value::GetStr(const char *key, const std::string &def) const
{
    const Value *v = Get(key);
    return v && v->type == String ? v->s : def;
}

double Value::GetNum(const char *key, double def) const
{
    const Value *v = Get(key);
    return v && v->type == Number ? v->n : def;
}

bool Value::GetBool(const char *key, bool def) const
{
    const Value *v = Get(key);
    return v && v->type == Bool ? v->b : def;
}

namespace {

struct Parser
{
    const char *p;
    const char *end;
    int depth = 0;

    void Ws()
    {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) ++p;
    }

    bool Lit(const char *word)
    {
        size_t n = strlen(word);
        if ((size_t)(end - p) < n || memcmp(p, word, n) != 0) return false;
        p += n;
        return true;
    }

    static void PutUtf8(std::string &o, unsigned cp)
    {
        if (cp < 0x80) o += (char)cp;
        else if (cp < 0x800) { o += (char)(0xC0 | (cp >> 6)); o += (char)(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000)
        {
            o += (char)(0xE0 | (cp >> 12));
            o += (char)(0x80 | ((cp >> 6) & 0x3F));
            o += (char)(0x80 | (cp & 0x3F));
        }
        else
        {
            o += (char)(0xF0 | (cp >> 18));
            o += (char)(0x80 | ((cp >> 12) & 0x3F));
            o += (char)(0x80 | ((cp >> 6) & 0x3F));
            o += (char)(0x80 | (cp & 0x3F));
        }
    }

    bool Hex4(unsigned &cp)
    {
        if (end - p < 4) return false;
        cp = 0;
        for (int i = 0; i < 4; ++i)
        {
            char c = *p++;
            cp <<= 4;
            if (c >= '0' && c <= '9') cp |= c - '0';
            else if (c >= 'a' && c <= 'f') cp |= c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') cp |= c - 'A' + 10;
            else return false;
        }
        return true;
    }

    bool Str(std::string &o)
    {
        if (p >= end || *p != '"') return false;
        ++p;
        while (p < end && *p != '"')
        {
            char c = *p++;
            if (c != '\\') { o += c; continue; }
            if (p >= end) return false;
            char e = *p++;
            switch (e)
            {
            case '"': o += '"'; break;
            case '\\': o += '\\'; break;
            case '/': o += '/'; break;
            case 'b': o += '\b'; break;
            case 'f': o += '\f'; break;
            case 'n': o += '\n'; break;
            case 'r': o += '\r'; break;
            case 't': o += '\t'; break;
            case 'u':
            {
                unsigned cp;
                if (!Hex4(cp)) return false;
                if (cp >= 0xD800 && cp < 0xDC00 && end - p >= 6 && p[0] == '\\' && p[1] == 'u')
                {
                    p += 2;
                    unsigned lo;
                    if (!Hex4(lo)) return false;
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                }
                PutUtf8(o, cp);
                break;
            }
            default: return false;
            }
        }
        if (p >= end) return false;
        ++p;
        return true;
    }

    bool Val(Value &v)
    {
        if (++depth > 64) return false;
        Ws();
        if (p >= end) return false;
        bool ok = true;
        char c = *p;
        if (c == '{')
        {
            v.type = Value::Object;
            ++p;
            Ws();
            if (p < end && *p == '}') ++p;
            else
                for (;;)
                {
                    Ws();
                    std::string k;
                    if (!Str(k)) { ok = false; break; }
                    Ws();
                    if (p >= end || *p != ':') { ok = false; break; }
                    ++p;
                    Value child;
                    if (!Val(child)) { ok = false; break; }
                    v.keys.push_back(std::move(k));
                    v.items.push_back(std::move(child));
                    Ws();
                    if (p < end && *p == ',') { ++p; continue; }
                    if (p < end && *p == '}') { ++p; break; }
                    ok = false;
                    break;
                }
        }
        else if (c == '[')
        {
            v.type = Value::Array;
            ++p;
            Ws();
            if (p < end && *p == ']') ++p;
            else
                for (;;)
                {
                    Value child;
                    if (!Val(child)) { ok = false; break; }
                    v.items.push_back(std::move(child));
                    Ws();
                    if (p < end && *p == ',') { ++p; continue; }
                    if (p < end && *p == ']') { ++p; break; }
                    ok = false;
                    break;
                }
        }
        else if (c == '"') { v.type = Value::String; ok = Str(v.s); }
        else if (Lit("true")) { v.type = Value::Bool; v.b = true; }
        else if (Lit("false")) { v.type = Value::Bool; v.b = false; }
        else if (Lit("null")) v.type = Value::Null;
        else
        {
            std::string num;
            while (p < end && (strchr("+-.eE", *p) || (*p >= '0' && *p <= '9'))) num += *p++;
            if (num.empty()) ok = false;
            else { v.type = Value::Number; v.n = strtod(num.c_str(), nullptr); }
        }
        --depth;
        return ok;
    }
};

} // namespace

bool Parse(const std::string &text, Value &out)
{
    Parser ps{text.data(), text.data() + text.size()};
    // Skip a UTF-8 byte order mark.
    if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB &&
        (unsigned char)text[2] == 0xBF)
        ps.p += 3;
    out = Value();
    if (!ps.Val(out)) return false;
    ps.Ws();
    return ps.p == ps.end;
}

} // namespace json
