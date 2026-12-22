#include "http_agent_client.h"
#include "strings.h"
#include <Windows.h>
#include <array>
#include <objbase.h>
#include <thread>
#include <winrt/base.h>

namespace
{
enum Id
{
    Chat = 1,
    Input,
    Send,
    Fresh,
    Title,
    Refresh,
    Back,
    Next,
    Items,
    Detail,
    Add,
    Approve,
    Reject,
    Revoke,
    Quarantine,
    Restore,
    Status,
    Count
};
constexpr UINT Done = WM_APP + 1;

std::wstring NewId()
{
    GUID id{};
    winrt::check_hresult(CoCreateGuid(&id));
    wchar_t buf[40]{};
    StringFromGUID2(id, buf, 40);
    return std::wstring(buf + 1, 36);
}

std::wstring Read(HWND h)
{
    std::wstring value(GetWindowTextLengthW(h) + 1, L'\0');
    value.resize(GetWindowTextW(h, value.data(), static_cast<int>(value.size())));
    return value;
}

void Append(HWND h, const std::wstring &text)
{
    auto end = GetWindowTextLengthW(h);
    SendMessageW(h, EM_SETSEL, end, end);
    SendMessageW(h, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(text.c_str()));
}

struct Result
{
    std::vector<Memory> rows;
    std::wstring reply, error;
    Review review;
    bool saved = false;
};

struct Window
{
    HWND hwnd{};
    std::array<HWND, Count> controls{};
    HFONT font{};
    std::wstring thread = NewId(), requestId, lastNote;
    std::wstring approval;
    std::string base;
    std::vector<Memory> rows;
    unsigned offset = 0, target = 0;
    int operation = 0;
    bool closing = false;
    Result result;
    std::jthread worker;

    HWND operator[](int i) const
    {
        return controls[i];
    }
    int selected() const
    {
        return int(SendMessageW(controls[Items], LB_GETCURSEL, 0, 0));
    }

    void enable()
    {
        int index = selected();
        bool valid = index >= 0 && size_t(index) < rows.size();
        std::wstring state = valid ? rows[index].status : L"";
        bool idle = !operation && approval.empty();
        for (int i : {Input, Send, Add, Refresh, Fresh, Items})
            EnableWindow(controls[i], idle);
        if (!operation && !approval.empty())
        {
            EnableWindow(controls[Send], TRUE);
            EnableWindow(controls[Fresh], TRUE);
        }
        SetWindowTextW(controls[Send], approval.empty() ? L"Send" : L"Approve");
        SetWindowTextW(controls[Fresh], approval.empty() ? L"New session" : L"Cancel review");
        EnableWindow(controls[Back], idle && offset > 0);
        EnableWindow(controls[Next], idle && rows.size() == 100);
        EnableWindow(controls[Approve], idle && state == L"pending");
        EnableWindow(controls[Reject], idle && state == L"pending");
        EnableWindow(controls[Revoke], idle && state == L"approved");
        EnableWindow(controls[Quarantine], idle && (state == L"pending" || state == L"approved"));
        EnableWindow(controls[Restore], idle && (state == L"rejected" || state == L"revoked"));
        SetWindowTextW(controls[Detail], valid ? rows[index].text.c_str() : L"");
    }

    void place()
    {
        RECT r{};
        GetClientRect(hwnd, &r);
        int width = r.right - 24, height = r.bottom;
        int side = width / 2, x = width - side + 12;
        auto move = [&](Id id, int l, int t, int w, int h) { MoveWindow(controls[id], l, t, w, h, TRUE); };
        move(Fresh, 12, 12, 132, 30);
        move(Chat, 12, 50, width - side - 12, height - 146);
        move(Title, x, 18, side - 198, 24);
        move(Refresh, x + side - 194, 12, 88, 30);
        move(Back, x + side - 100, 12, 46, 30);
        move(Next, x + side - 50, 12, 50, 30);
        move(Items, x, 50, side, height / 2 - 60);
        move(Detail, x, height / 2, side, height / 2 - 136);
        for (int i = 0; i < 5; ++i)
            move(Id(Approve + i), x + i * (side / 5), height - 126, side / 5 - 2, 30);
        move(Input, 12, height - 80, width - 235, 32);
        move(Send, width - 215, height - 80, 86, 32);
        move(Add, width - 121, height - 80, 133, 32);
        move(Status, 12, height - 38, width, 28);
    }

    void init()
    {
        auto url = GetEnvWide(L"AGENT_BASE_URL");
        if (url.empty())
            url = GetEnvWide(L"AI_AGENT_URL");
        base = WideToUtf8(url.empty() ? L"http://127.0.0.1:8787" : url);
        const wchar_t *labels[Count] = {
            L"",
            L"",
            L"",
            L"Send",
            L"New session",
            L"Memory Explorer",
            L"Refresh",
            L"<",
            L">",
            L"",
            L"",
            L"Propose note",
            L"Approve",
            L"Reject",
            L"Revoke",
            L"Quarantine",
            L"Restore",
            L"Ready. Refresh to review memory. Send shares chat with the configured model."};
        NONCLIENTMETRICSW info{sizeof(info)};
        SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(info), &info, 0);
        font = CreateFontIndirectW(&info.lfMessageFont);
        for (int i = 1; i < Count; ++i)
        {
            const wchar_t *type = L"BUTTON";
            DWORD style = WS_CHILD | WS_VISIBLE | WS_TABSTOP;
            if (i == Chat || i == Detail)
            {
                type = L"EDIT";
                style |= ES_MULTILINE | ES_READONLY | WS_VSCROLL | ES_AUTOVSCROLL;
            }
            else if (i == Input)
            {
                type = L"EDIT";
                style |= ES_AUTOHSCROLL;
            }
            else if (i == Items)
            {
                type = L"LISTBOX";
                style |= LBS_NOTIFY | WS_VSCROLL | LBS_NOINTEGRALHEIGHT;
            }
            else if (i == Title || i == Status)
            {
                type = L"STATIC";
                style &= ~WS_TABSTOP;
            }
            controls[i] = CreateWindowExW(i == Input || i == Items || i == Detail || i == Chat ? WS_EX_CLIENTEDGE : 0,
                                          type, labels[i], style, 0, 0, 0, 0, hwnd, reinterpret_cast<HMENU>(INT_PTR(i)),
                                          GetModuleHandleW(nullptr), nullptr);
            SendMessageW(controls[i], WM_SETFONT, WPARAM(font), TRUE);
        }
        SendMessageW(controls[Chat], EM_SETLIMITTEXT, 0x7ffffffe, 0);
        SendMessageW(controls[Input], EM_SETLIMITTEXT, 4000, 0);
        place();
        enable();
        SetFocus(controls[Input]);
    }

    void start(int id)
    {
        if (operation || closing || !IsWindowEnabled(controls[id]))
            return;
        if (id == Fresh && !approval.empty())
        {
            approval.clear();
            enable();
            SetWindowTextW(controls[Status], L"Review cancelled. No model request sent.");
            return;
        }
        if (id == Fresh)
        {
            thread = NewId();
            SetWindowTextW(controls[Chat], L"");
            SetWindowTextW(controls[Status], L"New chat. Approved project memory remains available.");
            return;
        }
        auto text = Read(controls[Input]);
        if ((id == Send || id == Add) && text.empty())
            return;
        Memory item{};
        if (id >= Approve && id <= Restore)
        {
            auto i = selected();
            if (i < 0 || size_t(i) >= rows.size())
                return;
            item = rows[i];
            if (id == Approve && MessageBoxW(hwnd, L"Allow this entire note in future model requests?",
                                             L"Approve memory", MB_OKCANCEL | MB_ICONQUESTION) != IDOK)
                return;
        }
        if (id == Add && (requestId.empty() || text != lastNote))
        {
            requestId = NewId();
            lastNote = text;
        }
        target = id == Back ? offset - 100 : id == Next ? offset + 100 : id == Add || id == Refresh ? 0 : offset;
        operation = id;
        result = {};
        enable();
        SetWindowTextW(controls[Status], L"Working... Closing waits for the active network call.");
        try
        {
            worker = std::jthread([this, id, item, text](std::stop_token stop) {
                try
                {
                    winrt::init_apartment();
                    struct Apartment
                    {
                        ~Apartment()
                        {
                            winrt::uninit_apartment();
                        }
                    } apartment;
                    HttpAgentClient api(base, stop);
                    if (id == Send)
                        result.reply = Utf8ToWide(api.Chat(WideToUtf8(text), thread, approval));
                    else
                    {
                        if (id == Add)
                        {
                            api.Add(text, requestId);
                            result.saved = true;
                        }
                        if (id >= Approve && id <= Restore)
                        {
                            constexpr const wchar_t *actions[] = {L"approve", L"reject", L"revoke", L"quarantine",
                                                                  L"restore"};
                            api.Decide(item, actions[id - Approve]);
                            result.saved = true;
                        }
                        result.rows = api.List(target);
                    }
                }
                catch (const Review &r)
                {
                    result.review = r;
                }
                catch (const std::runtime_error &err)
                {
                    std::string reason = err.what();
                    result.error = reason == "access" ? L"Check your access token and review permission."
                                   : reason == "conflict"
                                       ? L"Data changed. Refresh before reviewing again."
                                       : L"Connection failed. The outcome is uncertain. Check before retrying.";
                }
                catch (...)
                {
                    result.error = L"Unable to read response. Check the result before retrying.";
                }
                PostMessageW(hwnd, Done, 0, 0);
            });
        }
        catch (...)
        {
            operation = 0;
            enable();
            SetWindowTextW(controls[Status], L"Could not start the request. Try again.");
        }
    }

    void finish()
    {
        if (!worker.joinable())
            return;
        worker.join();
        if (closing)
        {
            DestroyWindow(hwnd);
            return;
        }
        approval.clear();
        if (!result.review.ticket.empty())
        {
            approval = result.review.ticket;
            operation = 0;
            auto preview = result.review.preview;
            for (size_t i = 0; (i = preview.find(L'\n', i)) != std::wstring::npos; i += 2)
                preview.replace(i, 1, L"\r\n");
            Append(controls[Chat], L"Review outbound model request:\r\n" + preview + L"\r\n\r\n");
            enable();
            SetWindowTextW(controls[Status],
                           L"Read the full preview above. Approve once within 5 minutes or Cancel review.");
            SetFocus(controls[Fresh]);
            return;
        }
        auto status = result.error;
        if (operation == Add && result.saved)
        {
            requestId.clear();
            lastNote.clear();
            SetWindowTextW(controls[Input], L"");
        }
        if (operation == Send && status.empty())
        {
            Append(controls[Chat], L"You: " + Read(controls[Input]) + L"\r\n\r\nAgent: " + result.reply + L"\r\n\r\n");
            SetWindowTextW(controls[Input], L"");
            status = L"Ready. Refresh memory to see any proposals.";
        }
        else if (operation != Send)
        {
            SendMessageW(controls[Items], LB_RESETCONTENT, 0, 0);
            rows.clear();
            if (status.empty())
            {
                rows = std::move(result.rows);
                offset = target;
                for (const auto &row : rows)
                {
                    auto line =
                        L"[" + row.status + L"] " + row.origin + L" / " + row.label + L"  " + row.text.substr(0, 40);
                    SendMessageW(controls[Items], LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
                }
                status = L"Memory page " + std::to_wstring(offset / 100 + 1) + L" · " + std::to_wstring(rows.size()) +
                         L" items";
            }
            else if (result.saved)
                status = L"Saved. Could not reload the list. Refresh to see the result.";
        }
        operation = 0;
        enable();
        SetWindowTextW(controls[Status], status.c_str());
        SetFocus(controls[Input]);
    }
};

LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    auto s = reinterpret_cast<Window *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_CREATE)
    {
        s = static_cast<Window *>(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams);
        s->hwnd = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, LONG_PTR(s));
        s->init();
        return 0;
    }
    if (msg == WM_GETMINMAXINFO)
    {
        reinterpret_cast<MINMAXINFO *>(lp)->ptMinTrackSize = {980, 540};
        return 0;
    }
    if (s)
        switch (msg)
        {
        case WM_SIZE:
            s->place();
            return 0;
        case WM_COMMAND:
            if (LOWORD(wp) == Items && HIWORD(wp) == LBN_SELCHANGE)
                s->enable();
            else if (HIWORD(wp) == BN_CLICKED && LOWORD(wp) >= Send && LOWORD(wp) <= Restore && LOWORD(wp) != Items &&
                     LOWORD(wp) != Title && LOWORD(wp) != Detail)
                s->start(LOWORD(wp));
            return 0;
        case Done:
            s->finish();
            return 0;
        case WM_CLOSE:
            if (s->operation)
            {
                s->closing = true;
                s->worker.request_stop();
                SetWindowTextW((*s)[Status], L"Closing after the current network call. A sent change may still apply.");
                return 0;
            }
            break;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show)
{
    winrt::init_apartment(winrt::apartment_type::single_threaded);
    Window state;
    WNDCLASSW wc{};
    wc.lpfnWndProc = Proc;
    wc.hInstance = instance;
    wc.lpszClassName = L"AiAgentUiCppMainWindow";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = HBRUSH(COLOR_WINDOW + 1);
    RegisterClassW(&wc);
    auto hwnd = CreateWindowExW(0, wc.lpszClassName, L"AiAgentUiCpp", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                1120, 690, nullptr, nullptr, instance, &state);
    if (!hwnd)
        return 1;
    ShowWindow(hwnd, show);
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN && msg.hwnd == state[Input])
            state.start(Send);
        else if (!IsDialogMessageW(hwnd, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    DeleteObject(state.font);
    return 0;
}
