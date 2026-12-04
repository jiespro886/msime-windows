#pragma once

#include <msctf.h>
#include <string>
#include "../../../engine/contracts/wubi_quick_word.h"

namespace QuickWordRange
{
enum class Result { Selected, Empty, Invalid, Unavailable, LaunchFailed, Recent, History, Paused };

// The range is a selection snapshot. Some hosts return only one text run per GetText.
template<class Range> Result Read(Range *range, TfEditCookie cookie, std::wstring &word)
{
    word.clear();
    wchar_t data[WubiQuickWord::MaxUnits + 1]{};
    ULONG used = 0;
    for (;;)
    {
        BOOL empty = FALSE;
        if (FAILED(range->IsEmpty(cookie, &empty))) return Result::Unavailable;
        if (empty) break;
        ULONG count = 0;
        const ULONG remaining = ARRAYSIZE(data) - used;
        if (FAILED(range->GetText(cookie, TF_TF_MOVESTART, data + used, remaining, &count)) ||
            !count || count > remaining) return Result::Unavailable;
        used += count;
        if (used > WubiQuickWord::MaxUnits) return Result::Invalid;
    }
    if (!used) return Result::Empty;
    if (!WubiQuickWord::Valid(data, used)) return Result::Invalid;
    word.assign(data, used);
    return Result::Selected;
}
}
