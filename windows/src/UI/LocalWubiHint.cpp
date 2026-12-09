#include "Private.h"
#include "MetasequoiaIME.h"
#include "EditSession.h"
#include "FanyUtils.h"
#include "../../../engine/contracts/wubi_quick_recent.h"
#include "../../../engine/contracts/wubi_habit_store_win.h"
#include "../../../engine/contracts/wubi_sentence_store_win.h"
#include "../../../engine/contracts/wubi_commit_history_win.h"
#include <commctrl.h>
#include <wrl/client.h>
#include <algorithm>

using Microsoft::WRL::ComPtr;
HMODULE PinThisModuleForCallback();
namespace
{
SRWLOCK historyLock = SRWLOCK_INIT;
WubiHistory::Event *historyQueue[64]{};
unsigned firstEvent{}, eventCount{};
bool flushing{};
void CALLBACK FlushHistory(PTP_CALLBACK_INSTANCE instance, PVOID module)
{
    FreeLibraryWhenCallbackReturns(instance, static_cast<HMODULE>(module));
    for (;;)
    {
        AcquireSRWLockExclusive(&historyLock);
        if (!eventCount) { flushing=false; ReleaseSRWLockExclusive(&historyLock); return; }
        auto *event=historyQueue[firstEvent];
        firstEvent=(firstEvent+1)%64; --eventCount;
        ReleaseSRWLockExclusive(&historyLock);
        try { WubiHistory::Write(*event); } catch (...) {}
        delete event;
    }
}
void QueueHistory(WubiHistory::Event e)
{
    auto *event=new(std::nothrow) WubiHistory::Event(std::move(e));
    if(!event) return;
    AcquireSRWLockExclusive(&historyLock);
    if(!flushing)
    {
        auto module=PinThisModuleForCallback();
        if(module && TrySubmitThreadpoolCallback(FlushHistory,module,nullptr)) flushing=true;
        else if(module) FreeLibrary(module);
    }
    if(flushing && eventCount<64) { historyQueue[(firstEvent+eventCount++)%64]=event; event=nullptr; }
    ReleaseSRWLockExclusive(&historyLock);
    delete event;
}
using WubiHabit::Word;
Word Token(const std::wstring &s)
{
    return s.size() <= WubiHabit::MaxLetters ? WubiHabit::Token(s.data(), static_cast<unsigned>(s.size())) : Word{};
}

std::wstring Display(Word word)
{
    std::wstring result;
    for (char16_t c : word.letters)
    {
        if (!c) break;
        result.push_back(static_cast<wchar_t>(c));
    }
    return Token(result) == word ? result : std::wstring{};
}

ComPtr<ITfRange> Caret(ITfContext *ctx, TfEditCookie ec)
{
    TF_SELECTION s{};
    ULONG count = 0;
    ComPtr<ITfRange> range;
    if (ctx->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &s, &count) != S_OK || count != 1 || !s.range)
        return range;
    range.Attach(s.range);
    BOOL empty = FALSE;
    if (range->IsEmpty(ec, &empty) != S_OK || !empty) range.Reset();
    return range;
}

// Only inspect a suffix equal in length to text this instance just committed.
// This avoids learning from a stale server reply, a cancelled edit, or pasted text.
ComPtr<ITfRange> VerifiedSpan(ITfRange *caret, TfEditCookie ec, const std::wstring &text)
{
    ComPtr<ITfRange> span;
    constexpr unsigned maxSpan = 3 * WubiSentence::Limit;
    if (!caret || text.empty() || text.size() > maxSpan || FAILED(caret->Clone(&span))) return {};
    LONG shifted = 0;
    const LONG offset = -static_cast<LONG>(text.size());
    WCHAR buf[maxSpan]{};
    ULONG got = 0;
    if (FAILED(span->ShiftStart(ec, offset, &shifted, nullptr)) || shifted != offset ||
        FAILED(span->GetText(ec, 0, buf, maxSpan, &got)) || got != text.size() ||
        !std::equal(text.begin(), text.end(), buf)) return {};
    return span;
}

class HintSession final : public CEditSessionBase
{
  public:
    HintSession(CMetasequoiaIME *ime, ITfContext *ctx, UINT_PTR token)
        : CEditSessionBase(ime, ctx), token_(token) {}
    STDMETHODIMP DoEditSession(TfEditCookie ec) override
    {
        return _pTextService->_AcceptLocalWubiHint(ec, _pContext, token_);
    }
  private:
    UINT_PTR token_;
};

LRESULT CALLBACK HintWindow(HWND h, UINT msg, WPARAM w, LPARAM l, UINT_PTR token, DWORD_PTR owner)
{
    if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (msg == WM_LBUTTONUP)
    {
        PostMessageW(reinterpret_cast<HWND>(owner), WM_AcceptLocalWubiHint, token, 0);
        return 0;
    }
    if (msg == WM_TIMER)
    {
        KillTimer(h, 1);
        ShowWindow(h, SW_HIDE);
        return 0;
    }
    return DefSubclassProc(h, msg, w, l);
}
}

void CMetasequoiaIME::_HideHabitPopup()
{
    DWORD_PTR owner = 0;
    if (_habitPopup && GetWindowSubclass(_habitPopup, HintWindow, _habitGeneration, &owner) &&
        owner == reinterpret_cast<DWORD_PTR>(_msgWndHandle)) DestroyWindow(_habitPopup);
    ++_habitGeneration;
    _habitPopup = nullptr;
    _habitNext.clear();
    _sentenceSuggestion = false;
}

void CMetasequoiaIME::_ResetSentence()
{
    if (_sentenceAnchor) _sentenceAnchor->Release();
    if (_sentenceContext) _sentenceContext->Release();
    _sentenceAnchor = nullptr;
    _sentenceContext = nullptr;
    _sentenceOlder.clear();
    _sentenceLast.clear();
    _sentenceDraft.clear();
}

void CMetasequoiaIME::_ResetHabits(bool all)
{
    if (all) { _ResetSentence(); _ClearQuickRecent(); }
    _HideHabitPopup();
    if (_habitAnchor) _habitAnchor->Release();
    if (_habitContext) _habitContext->Release();
    _habitAnchor = nullptr;
    _habitContext = nullptr;
    _habitFocus = nullptr;
    _habitRecent = {};
    _habitPrevious.clear();
    _habitPendingFrom.clear();
}

bool CMetasequoiaIME::_HabitAllowed(TfEditCookie ec, ITfContext *ctx, bool sentence)
{
    auto config = FanyUtils::ReadConfiguredSwitchLanguageHotkeys();
    auto configured=WubiHistory::Number(L"Generation",0)!=0;
    auto allowed=!configured || WubiHistory::Allowed(FanyUtils::wstring_to_string(FanyUtils::GetCurrentProcessName()));
    if (!ctx || !_pThreadMgr || !allowed || !(sentence ? (configured ? config.history_sentences : config.local_wubi_sentences) : configured ? config.history_habits : config.local_wubi_habits) ||
        Global::JapaneseInputModeEnabled.load() || _IsUiLessMode() || _IsKeyboardDisabled() ||
        _HabitSensitive(ec, ctx)) return false;
    HWND focus = GetFocus();
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    if (!focus || pid != GetCurrentProcessId()) return false;
    wchar_t cls[96]{};
    GetClassNameW(focus, cls, 96);
    if ((!_wcsicmp(cls, L"Edit") || !_wcsnicmp(cls, L"RichEdit", 8)) &&
        (GetWindowLongPtrW(focus, GWL_STYLE) & ES_PASSWORD)) return false;
    ComPtr<ITfDocumentMgr> doc;
    ComPtr<ITfContext> top;
    return SUCCEEDED(_pThreadMgr->GetFocus(&doc)) && doc && SUCCEEDED(doc->GetTop(&top)) && top &&
           _IsSameComObject(top.Get(), ctx);
}

void CMetasequoiaIME::_HabitCommitted(TfEditCookie ec, ITfContext *ctx, const std::wstring &word, bool offer)
{
    _RememberQuickCommit(ec, ctx, word);
    if (!WubiHistory::Number(L"Generation",0)) _ObserveWord(ec, ctx, word, offer);
    _SentenceCommitted(ec, ctx, word);
}

void CMetasequoiaIME::_ClearQuickRecent()
{
    if (_msgWndHandle && _quickRecentContext) KillTimer(_msgWndHandle, TIMER_QUICK_RECENT);
    if (_quickRecentAnchor) _quickRecentAnchor->Release();
    if (_quickRecentContext) _quickRecentContext->Release();
    _quickRecentAnchor = nullptr;
    _quickRecentContext = nullptr;
    _quickRecentFocus = nullptr;
    _quickRecentOwnEdit = false;
    _quickRecent.clear();
    _historySession=0;
    _historyPrevious.clear();
}

void CMetasequoiaIME::_RememberQuickCommit(TfEditCookie ec, ITfContext *ctx, const std::wstring &word, bool learn)
{
    HWND focus = GetFocus();
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    wchar_t cls[96]{};
    const auto generation=WubiHistory::Number(L"Generation",0);
    if(generation)
    {
        const auto app=FanyUtils::GetCurrentProcessName();
        auto name=FanyUtils::wstring_to_string(app);
        if(!ctx || !focus || pid!=GetCurrentProcessId() || !GetClassNameW(focus,cls,ARRAYSIZE(cls)) ||
           ((!_wcsicmp(cls,L"Edit") || !_wcsnicmp(cls,L"RichEdit",8)) && (GetWindowLongPtrW(focus,GWL_STYLE)&ES_PASSWORD)) ||
           !WubiHistory::Allowed(name) || _IsKeyboardDisabled() || _HabitSensitive(ec,ctx) ||
           word.empty() || word.size()>8192)
        { _ClearQuickRecent(); _ResetSentence(); return; }
        auto stamp=WubiHistory::Now();
        if(!_historySession || generation!=_historyGeneration || focus!=_quickRecentFocus ||
           !_quickRecentContext ||
           GetTickCount64()-_quickRecentTick>=WubiQuickWord::RecentLifetimeMs)
        {
            _ClearQuickRecent();
            _ResetSentence();
            _historySession=stamp;
            _historyGeneration=generation;
            _quickRecentContext=ctx; ctx->AddRef();
            _quickRecentFocus=focus;
        }
        _quickRecentTick=GetTickCount64();
        if(_quickRecentContext!=ctx)
        {
            ctx->AddRef(); _quickRecentContext->Release(); _quickRecentContext=ctx;
        }
        if(_msgWndHandle) SetTimer(_msgWndHandle,TIMER_QUICK_RECENT,WubiQuickWord::RecentLifetimeMs,nullptr);
        QueueHistory({stamp,_historySession,pid,generation,name,word});
        WubiHistory::AppendRuns(_quickRecent,word,[](const auto &){});
        if(learn && FanyUtils::ReadConfiguredSwitchLanguageHotkeys().history_habits)
        {
            auto current=Token(word);
            auto previous=Token(_historyPrevious);
            auto prediction=WubiHabit::Observe(app.c_str(),previous,current,{},current);
            _historyPrevious=current.letters[0] ? word : std::wstring{};
            if(prediction.letters[0] && !_IsComposing())
            {
                auto caret=Caret(ctx,ec);
                _ResetHabits(false);
                if(caret)
                {
                    _habitAnchor=caret.Detach(); _habitContext=ctx; ctx->AddRef();
                    _habitFocus=focus; _habitPrevious=word; _habitNext=Display(prediction);
                    _ShowHabitPopup(ec,ctx);
                }
            }
        }
        return;
    }
    if (!ctx || !_msgWndHandle || !focus || pid != GetCurrentProcessId() ||
        !GetClassNameW(focus, cls, ARRAYSIZE(cls)) ||
        ((!_wcsicmp(cls,L"Edit") || !_wcsnicmp(cls,L"RichEdit",8)) &&
         (GetWindowLongPtrW(focus,GWL_STYLE) & ES_PASSWORD)) ||
        !FanyUtils::ReadConfiguredSwitchLanguageHotkeys().quick_wubi_chord.key ||
        word.size() > WubiQuickWord::MaxUnits ||
        !WubiQuickWord::Valid(word.data(), static_cast<unsigned>(word.size()), 1) || _HabitSensitive(ec, ctx))
    { _ClearQuickRecent(); return; }
    // Only compare positions. The history contains our commit payload, never GetText from the host.
    auto caret = Caret(ctx, ec);
    if (!caret || FAILED(caret->SetGravity(ec, TF_GRAVITY_BACKWARD, TF_GRAVITY_BACKWARD)))
    { _ClearQuickRecent(); return; }
    ComPtr<ITfRange> start;
    LONG shifted = 0, delta = 1;
    auto now = GetTickCount64();
    LONG length = static_cast<LONG>(word.size());
    bool adjacent = _quickRecentContext && _IsSameComObject(ctx, _quickRecentContext) &&
        focus == _quickRecentFocus && now - _quickRecentTick < WubiQuickWord::RecentLifetimeMs &&
        SUCCEEDED(caret->Clone(&start)) && SUCCEEDED(start->ShiftStart(ec, -length, &shifted, nullptr)) &&
        shifted == -length && SUCCEEDED(start->CompareStart(ec, _quickRecentAnchor, TF_ANCHOR_START, &delta)) && !delta;
    std::wstring previous;
    if (adjacent) previous.swap(_quickRecent);
    _ClearQuickRecent();
    WubiQuickWord::Append(previous, word);
    _quickRecent.swap(previous);
    _quickRecentContext = ctx; ctx->AddRef();
    _quickRecentAnchor = caret.Detach();
    _quickRecentFocus = focus;
    _quickRecentTick = now;
    _quickRecentOwnEdit = true;
    if (!SetTimer(_msgWndHandle, TIMER_QUICK_RECENT, WubiQuickWord::RecentLifetimeMs, nullptr)) _ClearQuickRecent();
}

void CMetasequoiaIME::_CheckQuickCaret(TfEditCookie ec, ITfContext *ctx, ITfEditRecord *record)
{
    if (_historySession) return;
    if (!_quickRecentContext) return;
    if (!ctx || !_IsSameComObject(ctx, _quickRecentContext) || GetFocus() != _quickRecentFocus ||
        GetTickCount64() - _quickRecentTick >= WubiQuickWord::RecentLifetimeMs || !record)
    { _ClearQuickRecent(); return; }
    bool own = _quickRecentOwnEdit;
    _quickRecentOwnEdit = false;
    if (_IsComposing()) return;
    auto caret = Caret(ctx, ec);
    LONG delta = 1;
    if (!caret || FAILED(caret->CompareStart(ec, _quickRecentAnchor, TF_ANCHOR_START, &delta)) || delta)
    { _ClearQuickRecent(); return; }
    if (!own)
    {
        ComPtr<IEnumTfRanges> edits;
        ComPtr<ITfRange> edit;
        ULONG count = 0;
        if (FAILED(record->GetTextAndPropertyUpdates(TF_GTP_INCL_TEXT, nullptr, 0, &edits)) || !edits ||
            edits->Next(1, &edit, &count) != S_FALSE) _ClearQuickRecent();
    }
}

void CMetasequoiaIME::_ObserveWord(TfEditCookie ec, ITfContext *ctx, const std::wstring &word, bool offer)
{
    const auto current = Token(word);
    if (!current.letters[0] || _IsComposing() || !_HabitAllowed(ec, ctx))
    {
        _ResetHabits(false);
        return;
    }
    auto caret = Caret(ctx, ec);
    auto span = VerifiedSpan(caret.Get(), ec, word);
    if (!span)
    {
        _ResetHabits(false);
        return;
    }
    Word previous{};
    LONG delta = -1;
    const bool same = _habitContext == ctx && _habitFocus == GetFocus();
    const bool adjacent = same && _habitAnchor &&
                          SUCCEEDED(span->CompareStart(ec, _habitAnchor, TF_ANCHOR_START, &delta)) && delta == 0;
    if (WubiHabit::CanLink(_habitContext == ctx, _habitFocus == GetFocus(), adjacent,
                           adjacent && VerifiedSpan(_habitAnchor, ec, _habitPrevious), GetTickCount64() - _habitTick))
        previous = Token(_habitPrevious);
    auto recent = previous.letters[0] ? _habitRecent : WubiHabit::Recent{};
    auto pending = previous.letters[0] && !_habitPendingFrom.empty() &&
                   VerifiedSpan(_habitAnchor, ec, _habitPendingFrom + _habitPrevious) ? Token(_habitPendingFrom) : Word{};
    _ResetHabits(false);
    if (FAILED(caret->SetGravity(ec, TF_GRAVITY_BACKWARD, TF_GRAVITY_BACKWARD))) return;
    recent.Push(current);
    _habitRecent = recent;
    _habitContext = ctx;
    ctx->AddRef();
    _habitFocus = GetFocus();
    _habitTick = GetTickCount64();
    _habitPrevious = word;
    _habitPendingFrom = Display(previous);
    _habitAnchor = caret.Detach();
    _habitNext = Display(WubiHabit::Observe(FanyUtils::GetCurrentProcessName().c_str(), pending, current, recent, previous));
    if (!offer || _habitNext.empty()) return;
    _ShowHabitPopup(ec, ctx);
}

void CMetasequoiaIME::_SentenceCommitted(TfEditCookie ec, ITfContext *ctx, const std::wstring &text)
{
    using namespace WubiSentence;
    if(WubiHistory::Number(L"Generation",0))
    {
        if(!_historySession || !_HabitAllowed(ec,ctx,true)) { _ResetSentence(); return; }
        auto app=FanyUtils::GetCurrentProcessName();
        auto make=[](const std::wstring &s){return Make(s.data(),static_cast<unsigned>(s.size()));};
        for(auto c:text)
        {
            if((!Body(c) && !End(c)) || _sentenceDraft.size()>=Limit) { _ResetSentence(); continue; }
            _sentenceDraft+=c;
            if(!End(c)) continue;
            auto current=make(_sentenceDraft);
            if(!current.text[0]) { _ResetSentence(); continue; }
            auto previous=make(_sentenceLast);
            _sentenceLast.swap(_sentenceDraft); _sentenceDraft.clear();
            auto next=WubiSentence::Display(Observe(app,previous,current,current));
            if(!next.empty() && !_IsComposing())
            {
                auto caret=Caret(ctx,ec);
                if(caret)
                {
                    _ResetHabits(false);
                    _habitAnchor=caret.Detach(); _habitContext=ctx; ctx->AddRef();
                    _habitFocus=GetFocus(); _habitPrevious=_sentenceLast; _habitNext=next;
                    _sentenceSuggestion=true; _ShowHabitPopup(ec,ctx);
                }
            }
        }
        return;
    }
    if (!_HabitAllowed(ec, ctx, true) || _IsComposing() || text.empty() || text.size() > Limit)
    { _ResetSentence(); return; }
    for (auto c : text) if (!Body(c) && !End(c)) { _ResetSentence(); return; }
    auto caret = Caret(ctx, ec);
    auto span = VerifiedSpan(caret.Get(), ec, text);
    if (!span || FAILED(caret->SetGravity(ec, TF_GRAVITY_BACKWARD, TF_GRAVITY_BACKWARD)))
    { _ResetSentence(); return; }
    LONG delta = -1;
    if (_sentenceContext != ctx || _sentenceFocus != GetFocus() || !_sentenceAnchor ||
        GetTickCount64()-_sentenceTick > 90000 ||
        FAILED(span->CompareStart(ec, _sentenceAnchor, TF_ANCHOR_START, &delta)) || delta ||
        !VerifiedSpan(_sentenceAnchor, ec, _sentenceOlder + _sentenceLast + _sentenceDraft))
        _ResetSentence();
    else
    {
        _sentenceContext->Release();
        _sentenceAnchor->Release();
    }
    _sentenceContext = ctx; ctx->AddRef();
    _sentenceAnchor = caret.Detach();
    _sentenceFocus = GetFocus();
    _sentenceTick = GetTickCount64();
    auto make = [](const std::wstring &s) { return Make(s.data(), static_cast<unsigned>(s.size())); };
    // Persist the preceding pair only after a later, independent commit verifies it.
    if (!_sentenceOlder.empty() && !_sentenceLast.empty())
    {
        Observe(FanyUtils::GetCurrentProcessName(), make(_sentenceOlder), make(_sentenceLast), {});
        _sentenceOlder.clear();
    }
    for (auto c : text)
    {
        _sentenceDraft += c;
        if (_sentenceDraft.size() > Limit) { _ResetSentence(); return; }
        if (!End(c)) continue;
        if (!make(_sentenceDraft).text[0]) { _ResetSentence(); return; }
        _sentenceOlder = _sentenceLast;
        _sentenceLast = _sentenceDraft;
        _sentenceDraft.clear();
    }
    if (!_sentenceDraft.empty() || _sentenceLast.empty()) return;
    auto predicted = WubiSentence::Display(Observe(FanyUtils::GetCurrentProcessName(), {}, {}, make(_sentenceLast)));
    if (predicted.empty()) return;
    _ResetHabits(false);
    _habitContext = ctx; ctx->AddRef();
    _habitFocus = GetFocus();
    _habitAnchor = _sentenceAnchor; _habitAnchor->AddRef();
    _habitPrevious = _sentenceLast;
    _habitNext = predicted;
    _sentenceSuggestion = true;
    _ShowHabitPopup(ec, ctx);
}

void CMetasequoiaIME::_ShowHabitPopup(TfEditCookie ec, ITfContext *ctx)
{
    RECT rect{};
    BOOL clipped = FALSE;
    ComPtr<ITfContextView> view;
    if (FAILED(ctx->GetActiveView(&view)) || !view ||
        FAILED(view->GetTextExt(ec, _habitAnchor, &rect, &clipped)) || clipped) return;
    const UINT dpi = GetDpiForWindow(_habitFocus);
    const auto label = _habitNext + L"  [空格]";
    const int width = MulDiv(static_cast<int>(_habitNext.size()) * 20 + 78, dpi ? dpi : 96, 96);
    const int height = MulDiv(30, dpi ? dpi : 96, 96);
    MONITORINFO monitor{sizeof(monitor)};
    if (!GetMonitorInfoW(MonitorFromRect(&rect, MONITOR_DEFAULTTONEAREST), &monitor)) return;
    const LONG x = (std::max)(monitor.rcWork.left, (std::min)(rect.left, monitor.rcWork.right - width));
    const LONG y = rect.bottom + height <= monitor.rcWork.bottom ? rect.bottom : rect.top - height;
    _habitPopup = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"STATIC", label.c_str(),
                                  WS_POPUP | WS_BORDER | SS_NOTIFY | SS_CENTER | SS_CENTERIMAGE,
                                  x, y, width, height, _habitFocus, nullptr, nullptr, nullptr);
    if (!_habitPopup) return;
    if (!SetWindowSubclass(_habitPopup, HintWindow, _habitGeneration, reinterpret_cast<DWORD_PTR>(_msgWndHandle)))
    {
        DestroyWindow(_habitPopup);
        _habitPopup = nullptr;
        return;
    }
    SendMessageW(_habitPopup, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), FALSE);
    SetTimer(_habitPopup, 1, 6000, nullptr);
    ShowWindow(_habitPopup, SW_SHOWNOACTIVATE);
}

HRESULT CMetasequoiaIME::_RequestLocalWubiHint(UINT_PTR token, bool synchronous)
{
    if (!_habitContext || !_habitPopup || !IsWindowVisible(_habitPopup) || token != _habitGeneration) return S_FALSE;
    auto *session = new (std::nothrow) HintSession(this, _habitContext, token);
    if (!session) return E_OUTOFMEMORY;
    HRESULT result = E_FAIL;
    const auto request = _habitContext->RequestEditSession(_tfClientId, session,
        (synchronous ? TF_ES_SYNC : TF_ES_ASYNCDONTCARE) | TF_ES_READWRITE, &result);
    session->Release();
    return request==S_OK ? result : request;
}

HRESULT CMetasequoiaIME::_AcceptLocalWubiHint(TfEditCookie ec, ITfContext *ctx, UINT_PTR token)
{
    if (!_habitPopup || !IsWindowVisible(_habitPopup) || token != _habitGeneration || ctx != _habitContext ||
        GetFocus() != _habitFocus || _IsComposing() || !_HabitAllowed(ec, ctx, _sentenceSuggestion)) return S_FALSE;
    auto caret = Caret(ctx, ec);
    LONG delta = -1;
    const auto word = _habitNext;
    if (!caret || !_habitAnchor || FAILED(caret->CompareStart(ec, _habitAnchor, TF_ANCHOR_START, &delta)) ||
        delta != 0 || !VerifiedSpan(caret.Get(), ec, _habitPrevious) ||
        (_sentenceSuggestion ? WubiSentence::Display(WubiSentence::Observe(FanyUtils::GetCurrentProcessName(), {}, {},
             WubiSentence::Make(_habitPrevious.data(), static_cast<unsigned>(_habitPrevious.size())))) :
         Display(WubiHabit::Observe(FanyUtils::GetCurrentProcessName().c_str(), {}, Token(_habitPrevious),
                                   _habitRecent))) != word)
    {
        _ResetHabits();
        return S_FALSE;
    }
    _HideHabitPopup();
    CStringRange insert;
    insert.Set(word.c_str(), word.size());
    const HRESULT hr = _AddCharAndFinalize(ec, ctx, &insert, true);
    _ResetHabits(false);
    _ResetSentence();
    _historyPrevious.clear();
    if(hr==S_OK) _RememberQuickCommit(ec,ctx,word,false);
    return hr;
}
