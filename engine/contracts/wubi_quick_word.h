#pragma once

namespace WubiQuickWord
{
constexpr unsigned MaxUnits = 32;
template <class C> constexpr bool Valid(const C *text, unsigned size, unsigned minimum = 2)
{
    if (!text || size < minimum || size > MaxUnits) return false;
    unsigned count = 0;
    for (unsigned i = 0; i < size; ++i, ++count)
    {
        unsigned c = text[i];
        if (c >= 0xd800 && c <= 0xdbff && i + 1 < size)
        {
            unsigned low = text[++i];
            if (low < 0xdc00 || low > 0xdfff) return false;
            c = 0x10000 + (c - 0xd800) * 1024 + low - 0xdc00;
        }
        if (!((c >= 0x3400 && c <= 0x4dbf) || (c >= 0x4e00 && c <= 0x9fff) ||
              (c >= 0xf900 && c <= 0xfaff) || (c >= 0x20000 && c <= 0x3ffff))) return false;
    }
    return count >= minimum;
}
}
