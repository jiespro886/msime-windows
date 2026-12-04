#include <windows.h>
#include <msctf.h>
#include <textstor.h>
#include <wrl.h>
#include <algorithm>
#include <cstdio>
#include "../src/Key/QuickWordRange.h"
#include "../src/Key/QuickInputScope.h"

using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Make;
using Microsoft::WRL::RuntimeClass;
using Microsoft::WRL::RuntimeClassFlags;
using Microsoft::WRL::ClassicCom;

class Scope final : public RuntimeClass<RuntimeClassFlags<ClassicCom>, ITfInputScope>
{
  public:
    InputScope type = IS_SEARCH;
    STDMETHODIMP GetInputScopes(InputScope **out, UINT *count) override
    {
        *out = static_cast<InputScope *>(CoTaskMemAlloc(sizeof(InputScope)));
        if (!*out) return E_OUTOFMEMORY;
        **out = type; *count = 1; return S_OK;
    }
    STDMETHODIMP GetPhrase(BSTR **, UINT *) override { return E_NOTIMPL; }
    STDMETHODIMP GetRegularExpression(BSTR *) override { return E_NOTIMPL; }
    STDMETHODIMP GetSRGS(BSTR *) override { return E_NOTIMPL; }
    STDMETHODIMP GetXML(BSTR *) override { return E_NOTIMPL; }
};

// An isolated TSF editor: no visible window, installed TIP, hotkey injection or clipboard.
class Store final : public RuntimeClass<RuntimeClassFlags<ClassicCom>, ITextStoreACP>
{
  public:
    std::wstring text = L"前缀云杉试词后缀";
    LONG from = 2, to = 6;
    bool delay = false;
    DWORD waiting = 0;
    ComPtr<Scope> inputScope = Make<Scope>();
    bool requested = false;
    ComPtr<ITextStoreACPSink> sink;
    STDMETHODIMP AdviseSink(REFIID iid, IUnknown *obj, DWORD) override
    {
        if (iid != __uuidof(ITextStoreACPSink)) return E_NOINTERFACE;
        return obj->QueryInterface(IID_PPV_ARGS(sink.ReleaseAndGetAddressOf()));
    }
    STDMETHODIMP UnadviseSink(IUnknown *) override { sink.Reset(); return S_OK; }
    STDMETHODIMP RequestLock(DWORD flags, HRESULT *session) override
    {
        if (delay && !(flags & TS_LF_SYNC)) { waiting = flags; *session = TS_S_ASYNC; }
        else *session = sink->OnLockGranted(flags);
        return S_OK;
    }
    STDMETHODIMP GetStatus(TS_STATUS *s) override { *s = {}; return S_OK; }
    STDMETHODIMP GetSelection(ULONG i, ULONG n, TS_SELECTION_ACP *s, ULONG *got) override
    {
        *got = n && (i == 0 || i == TS_DEFAULT_SELECTION);
        if (*got) *s = {from, to, {TS_AE_END, FALSE}};
        return S_OK;
    }
    STDMETHODIMP GetText(LONG a, LONG b, WCHAR *buf, ULONG max, ULONG *got, TS_RUNINFO *runs, ULONG cap,
                         ULONG *nr, LONG *next) override
    {
        if (b == -1) b = static_cast<LONG>(text.size());
        if (a < 0 || a > b || b > static_cast<LONG>(text.size())) return TS_E_INVALIDPOS;
        ULONG n = static_cast<ULONG>(b - a);
        if (buf) n = (std::min)(n, max);
        if (buf) text.copy(buf, n, a);
        if (got) *got = buf ? n : 0;
        if (nr) *nr = cap && n ? 1 : 0;
        if (cap && n) runs[0] = {n, TS_RT_PLAIN};
        *next = a + n;
        return S_OK;
    }
    STDMETHODIMP GetEndACP(LONG *end) override { *end = static_cast<LONG>(text.size()); return S_OK; }
    STDMETHODIMP GetActiveView(TsViewCookie *v) override { *v = 1; return S_OK; }
    STDMETHODIMP GetWnd(TsViewCookie, HWND *h) override { *h = nullptr; return S_OK; }
    STDMETHODIMP RequestSupportedAttrs(DWORD, ULONG n, const TS_ATTRID *ids) override
    {
        requested = !n;
        for (ULONG i = 0; i < n; ++i) requested |= ids[i] == QuickInputScope::kGuidPropInputScope;
        return S_OK;
    }
    STDMETHODIMP RequestAttrsAtPosition(LONG, ULONG n, const TS_ATTRID *ids, DWORD flags) override
    { return RequestSupportedAttrs(flags,n,ids); }
    STDMETHODIMP RetrieveRequestedAttrs(ULONG cap, TS_ATTRVAL *attrs, ULONG *n) override
    {
        *n = requested && cap;
        if (*n)
        {
            attrs[0] = {};
            attrs[0].idAttr = QuickInputScope::kGuidPropInputScope;
            attrs[0].varValue.vt = VT_UNKNOWN;
            attrs[0].varValue.punkVal = inputScope.Get();
            attrs[0].varValue.punkVal->AddRef();
        }
        requested = false;
        return S_OK;
    }
#define UNSUPPORTED(name, args) STDMETHODIMP name args override { return E_NOTIMPL; }
    UNSUPPORTED(QueryInsert, (LONG, LONG, ULONG, LONG *, LONG *))
    UNSUPPORTED(SetSelection, (ULONG, const TS_SELECTION_ACP *))
    UNSUPPORTED(SetText, (DWORD, LONG, LONG, const WCHAR *, ULONG, TS_TEXTCHANGE *))
    UNSUPPORTED(GetFormattedText, (LONG, LONG, IDataObject **))
    UNSUPPORTED(GetEmbedded, (LONG, REFGUID, REFIID, IUnknown **))
    UNSUPPORTED(InsertEmbedded, (DWORD, LONG, LONG, IDataObject *, TS_TEXTCHANGE *))
    UNSUPPORTED(RequestAttrsTransitioningAtPosition, (LONG, ULONG, const TS_ATTRID *, DWORD))
    UNSUPPORTED(FindNextAttrTransition, (LONG, LONG, ULONG, const TS_ATTRID *, DWORD, LONG *, BOOL *, LONG *))
    UNSUPPORTED(GetACPFromPoint, (TsViewCookie, const POINT *, DWORD, LONG *))
    UNSUPPORTED(GetTextExt, (TsViewCookie, LONG, LONG, RECT *, BOOL *))
    UNSUPPORTED(GetScreenExt, (TsViewCookie, RECT *))
    UNSUPPORTED(QueryInsertEmbedded, (const GUID *, const FORMATETC *, BOOL *))
    UNSUPPORTED(InsertTextAtSelection, (DWORD, const WCHAR *, ULONG, LONG *, LONG *, TS_TEXTCHANGE *))
    UNSUPPORTED(InsertEmbeddedAtSelection, (DWORD, IDataObject *, LONG *, LONG *, TS_TEXTCHANGE *))
#undef UNSUPPORTED
};

class Reader final : public RuntimeClass<RuntimeClassFlags<ClassicCom>, ITfEditSession>
{
  public:
    ComPtr<ITfContext> context;
    unsigned calls = 0;
    std::wstring word;
    QuickWordRange::Result result = QuickWordRange::Result::Unavailable;
    STDMETHODIMP DoEditSession(TfEditCookie cookie) override
    {
        ++calls;
        TF_SELECTION selection{};
        ULONG n = 0;
        if (!QuickInputScope::SelectionHasSensitiveInputScope(context.Get(),cookie,true) &&
            context->GetSelection(cookie, TF_DEFAULT_SELECTION, 1, &selection, &n) == S_OK && n && selection.range)
            result = QuickWordRange::Read(selection.range, cookie, word);
        if (selection.range) selection.range->Release();
        return S_OK;
    }
};

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #expr); return 1; } } while (0)
int main()
{
    CHECK(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)));
    ComPtr<ITfThreadMgrEx> mgr;
    CHECK(SUCCEEDED(CoCreateInstance(CLSID_TF_ThreadMgr, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&mgr))));
    TfClientId owner;
    CHECK(SUCCEEDED(mgr->ActivateEx(&owner, TF_TMAE_NOACTIVATETIP)));
    ComPtr<ITfDocumentMgr> doc;
    CHECK(SUCCEEDED(mgr->CreateDocumentMgr(&doc)));
    auto store = Make<Store>();
    ComPtr<ITfContext> context;
    TfEditCookie ownerCookie;
    CHECK(SUCCEEDED(doc->CreateContext(owner, 0, store.Get(), &context, &ownerCookie)));
    CHECK(SUCCEEDED(doc->Push(context.Get())));
    ComPtr<ITfClientId> ids;
    TfClientId readerId;
    GUID guid;
    CHECK(SUCCEEDED(CoCreateGuid(&guid)) && SUCCEEDED(mgr.As(&ids)) && SUCCEEDED(ids->GetClientId(guid, &readerId)));
    const auto read = [&](bool delayed, QuickWordRange::Result expected) {
        store->delay = delayed;
        auto reader = Make<Reader>();
        reader->context = context;
        HRESULT hr = E_FAIL;
        // Force queuing in one case to exercise a callback after the request returns.
        DWORD mode = delayed ? TF_ES_ASYNC : TF_ES_ASYNCDONTCARE;
        CHECK(SUCCEEDED(context->RequestEditSession(readerId, reader.Get(), mode | TF_ES_READ, &hr)));
        CHECK(hr == S_OK || hr == TF_S_ASYNC);
        if (delayed) CHECK(hr == TF_S_ASYNC && reader->calls == 0);
        for (int i = 0; !reader->calls && i < 200; ++i)
        {
            MSG m;
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
            if (store->waiting)
            {
                const DWORD flags = store->waiting;
                store->waiting = 0;
                store->sink->OnLockGranted(flags);
            }
            Sleep(5);
        }
        CHECK(reader->calls == 1 && reader->result == expected);
        CHECK(reader->word == (expected == QuickWordRange::Result::Selected ? L"云杉试词" : L""));
        return 0;
    };
    CHECK(read(false, QuickWordRange::Result::Selected) == 0);
    CHECK(read(true, QuickWordRange::Result::Selected) == 0);
    store->to = store->from;
    CHECK(read(false, QuickWordRange::Result::Empty) == 0);
    store->to = store->from + 1;
    CHECK(read(false, QuickWordRange::Result::Invalid) == 0);
    store->to = 6;
    store->inputScope->type = IS_PASSWORD;
    CHECK(read(false, QuickWordRange::Result::Unavailable) == 0);
    CHECK(SUCCEEDED(doc->Pop(TF_POPF_ALL)));
    context.Reset();
    doc.Reset();
    store.Reset();
    ids.Reset();
    mgr->Deactivate();
    mgr.Reset();
    CoUninitialize();
    return 0;
}
