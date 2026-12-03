#pragma once
#include "input_state_shortcuts.h"

namespace WubiWordShortcut
{
inline FanyImeKeyChord::Binding Parse(std::string_view value)
{
    FanyImeKeyChord::Binding chord;
    if (!FanyImeKeyChord::Parse(value, chord) || !chord.key) return {};
    for (const auto &rule : FanyImeInputStateShortcuts::Reserved)
        if (rule.binding == value) return {};
    for (const auto &rule : FanyImeInputStateShortcuts::Warnings)
        if (rule.binding == value) return {};
    return chord;
}
}
