#include "../src/Key/QuickWordNativeEdit.h"
#include "../../engine/contracts/wubi_quick_recent.h"

int main()
{
    using namespace QuickWordNativeEdit;
    HWND edit = CreateWindowExW(0, L"EDIT", L"前缀 云杉试词 后缀", WS_POPUP | ES_MULTILINE,
                                0, 0, 200, 80, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!edit) return 1;
    std::wstring word;
    SendMessageW(edit, EM_SETSEL, 3, 7);
    if (ReadSelection(edit, word) != Result::Selected || word != L"云杉试词") return 2;
    if (Read(edit, word) != Result::NotApplicable) return 3;
    SendMessageW(edit, EM_SETSEL, 3, 3);
    if (ReadSelection(edit, word) != Result::Empty || !word.empty()) return 4;
    SendMessageW(edit, EM_SETSEL, 2, 7);
    if (ReadSelection(edit, word) != Result::Invalid || !word.empty()) return 5;
    DestroyWindow(edit);
    std::wstring recent;
    WubiQuickWord::Append(recent, L"前");
    WubiQuickWord::Append(recent, L"熊");
    WubiQuickWord::Append(recent, L"差");
    if (recent != L"前熊差" || recent.substr(WubiQuickWord::LastTwo(recent)) != L"熊差") return 6;
    WubiQuickWord::Append(recent, L"!");
    if (!recent.empty()) return 7;
    WubiQuickWord::Append(recent, L"\U00020000");
    WubiQuickWord::Append(recent, std::wstring(31, L'字'));
    if (recent != std::wstring(31, L'字')) return 8;
    recent = L"前\U00020000差";
    if (WubiQuickWord::LastTwo(recent) != 1 || WubiQuickWord::Next(recent,1) != 3) return 9;
    return 0;
}
