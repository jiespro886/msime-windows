#include "../src/Key/QuickWordNativeEdit.h"
#include "../../engine/contracts/wubi_quick_recent.h"
#define MSIME_TEST_HISTORY
#include "../../engine/contracts/wubi_commit_history_win.h"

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
    using namespace WubiHistory;
    RegDeleteTreeW(HKEY_CURRENT_USER,Control);
    if(Allowed("a.exe") || !Change(L"Enabled",1) || !SetExclusions("b.exe") || !Allowed("a.exe") || Allowed("B.EXE")) return 10;
    auto now=Now(); auto gen=Number(L"Generation",0);
    Write({now,1,1,gen,"a.exe",L"水"});
    Write({now+1,1,1,gen,"a.exe",L"杉"});
    Write({now+2,2,2,gen,"a.exe",L"输入"});
    Write({now+3,2,2,gen,"b.exe",L"不应保存"});
    Write({now-Day*8,2,2,gen,"a.exe",L"已经过期"});
    auto choices=Choices();
    if(choices!=std::vector<std::wstring>{L"输入",L"水杉"}) return 11;
    if(!Change(L"Enabled",0) || Allowed("a.exe") || !Choices().empty()) return 12;
    if(!Clear() || !Change(L"Enabled",1)) return 13;
    Write({now,1,1,gen,"a.exe",L"旧队列"});
    if(!Choices().empty()) return 14;
    RegDeleteTreeW(HKEY_CURRENT_USER,Control);
    return 0;
}
