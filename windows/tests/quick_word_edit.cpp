#include "../src/Key/QuickWordNativeEdit.h"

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
    return 0;
}
