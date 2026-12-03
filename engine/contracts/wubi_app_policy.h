#pragma once
#include <string_view>

namespace WubiAppPolicy
{
inline char Fold(char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; }
inline bool Same(std::string_view a, std::string_view b)
{
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) if (Fold(a[i]) != Fold(b[i])) return false;
    return true;
}
inline bool Check(std::string_view list, std::string_view app, bool validateOnly = false)
{
    if (list.size() > 1024) return false;
    if (list.empty()) return validateOnly;
    bool match = false;
    for (;;)
    {
        auto pos = list.find(';');
        auto name = list.substr(0, pos);
        while (!name.empty() && name.front() == ' ') name.remove_prefix(1);
        while (!name.empty() && name.back() == ' ') name.remove_suffix(1);
        if (name.size() <= 4 || name.size() > 128 || !Same(name.substr(name.size()-4), ".exe")) return false;
        for (unsigned char c : name)
            if (c < 32 || c == 127 || std::string_view("\\/:*?\"<>|#").find(char(c)) != std::string_view::npos) return false;
        match = match || Same(name, app);
        if (pos == list.npos) return validateOnly || match;
        list.remove_prefix(pos + 1);
    }
}
inline unsigned FunctionKey(std::string_view key)
{
    for (unsigned n = 1; n <= 12; ++n)
    {
        char label[4] = {'F', char(n < 10 ? '0'+n : '1'), char(n < 10 ? 0 : '0'+n-10), 0};
        if (key == label) return n;
    }
    return 0;
}
}
