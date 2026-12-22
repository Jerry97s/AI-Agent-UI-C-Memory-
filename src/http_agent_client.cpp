#include "http_agent_client.h"
#include <Windows.h>
#include "protocol.h"
#include "strings.h"
#include <chrono>
#include <memory>
#include <stdexcept>
#include <winhttp.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>

using namespace winrt::Windows::Data::Json;

namespace
{
using Handle = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;
void Check(bool ok)
{
    if (!ok)
        throw std::runtime_error("Request failed");
}
} // namespace

HttpAgentClient::HttpAgentClient(std::string base_url, std::stop_token stop)
    : base_url_(std::move(base_url)), stop_(stop)
{
}

std::wstring HttpAgentClient::Request(const wchar_t *path, std::wstring body) const
{
    const auto url = Utf8ToWide(base_url_);
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    uc.dwHostNameLength = uc.dwUrlPathLength = uc.dwUserNameLength = uc.dwPasswordLength = uc.dwExtraInfoLength =
        DWORD(-1);
    Check(WinHttpCrackUrl(url.c_str(), 0, 0, &uc) && uc.dwHostNameLength && !uc.dwUserNameLength &&
          !uc.dwPasswordLength && !uc.dwExtraInfoLength);
    std::wstring host(uc.lpszHostName, uc.dwHostNameLength);
    bool tls = uc.nScheme == INTERNET_SCHEME_HTTPS;
    Check(tls || (uc.nScheme == INTERNET_SCHEME_HTTP &&
                  (host == L"127.0.0.1" || host == L"localhost" || host == L"[::1]" || host == L"::1")));
    std::wstring resource;
    if (uc.dwUrlPathLength)
        resource.assign(uc.lpszUrlPath, uc.dwUrlPathLength);
    while (!resource.empty() && resource.back() == L'/')
        resource.pop_back();
    resource += path;

    auto token = GetEnvWide(L"AGENT_CLIENT_TOKEN");
    std::wstring headers = L"Accept: application/json\r\nContent-Type: application/json\r\n";
    if (!token.empty())
    {
        Check(token.find_first_of(L"\r\n") == std::wstring::npos);
        headers += L"Authorization: Bearer " + token + L"\r\n";
    }
    Handle session(WinHttpOpen(L"AiAgentUiCpp/0.2", WINHTTP_ACCESS_TYPE_NO_PROXY, nullptr, nullptr, 0),
                   WinHttpCloseHandle);
    Check(session && WinHttpSetTimeouts(session.get(), 5000, 5000, 10000, 30000));
    Handle connect(WinHttpConnect(session.get(), host.c_str(), uc.nPort, 0), WinHttpCloseHandle);
    Check(connect && !stop_.stop_requested());
    Handle request(WinHttpOpenRequest(connect.get(), body.empty() ? L"GET" : L"POST", resource.c_str(), nullptr,
                                      nullptr, nullptr, tls ? WINHTTP_FLAG_SECURE : 0),
                   WinHttpCloseHandle);
    DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    Check(request && WinHttpSetOption(request.get(), WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy)));
    auto bytes = WideToUtf8(body);
    DWORD len = static_cast<DWORD>(bytes.size());
    Check(!stop_.stop_requested() &&
          WinHttpSendRequest(request.get(), headers.c_str(), DWORD(-1), len ? bytes.data() : nullptr, len, len, 0));
    Check(WinHttpReceiveResponse(request.get(), nullptr));
    DWORD code = 0, size = sizeof(code);
    Check(WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code,
                              &size, nullptr));
    if (code == 401 || code == 403)
        throw std::runtime_error("access");
    if (code == 409)
        throw std::runtime_error("conflict");
    Check((code >= 200 && code < 300) || code == 428);
    std::string response;
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(45);
    for (;;)
    {
        char buf[16384];
        DWORD count = 0;
        Check(!stop_.stop_requested() && std::chrono::steady_clock::now() < deadline &&
              WinHttpReadData(request.get(), buf, sizeof(buf), &count));
        if (!count)
            break;
        response.append(buf, count);
        Check(response.size() <= 4 * 1024 * 1024);
    }
    if (code == 428 && std::wstring_view(path) == L"/chat")
    {
        auto data = JsonObject::Parse(Utf8ToWide(response));
        throw Review{data.GetNamedString(L"preview").c_str(), data.GetNamedString(L"approval").c_str()};
    }
    Check(code != 428);
    return Utf8ToWide(response);
}

AgentHealth HttpAgentClient::GetHealth() const
{
    auto j = JsonObject::Parse(Request(L"/health"));
    return {WideToUtf8(j.GetNamedString(L"status")), WideToUtf8(j.GetNamedString(L"version", L"")),
            WideToUtf8(j.GetNamedString(L"mode", L"")), WideToUtf8(j.GetNamedString(L"model", L""))};
}

std::string HttpAgentClient::Chat(std::string_view message, std::wstring_view thread, std::wstring_view approval) const
{
    return DecodeReply(Request(L"/chat", WithApproval(EncodeChat(message, thread), approval)), thread);
}

std::vector<Memory> HttpAgentClient::List(unsigned offset) const
{
    std::vector<Memory> result;
    auto path = L"/v1/memory?review=true&offset=" + std::to_wstring(offset);
    auto items = JsonObject::Parse(Request(path.c_str())).GetNamedArray(L"items");
    for (const auto &value : items)
    {
        auto j = value.GetObject();
        auto id = j.GetNamedString(L"id");
        Check(id.size() == 32 && std::wstring_view(id).find_first_not_of(L"0123456789abcdef") == std::wstring::npos);
        result.push_back({id.c_str(), j.GetNamedString(L"label").c_str(), j.GetNamedString(L"text").c_str(),
                          j.GetNamedString(L"status").c_str(), j.GetNamedString(L"origin").c_str(),
                          int(j.GetNamedNumber(L"revision"))});
    }
    return result;
}

void HttpAgentClient::Add(std::wstring_view note, std::wstring_view requestId) const
{
    JsonObject j;
    j.SetNamedValue(L"request_id", JsonValue::CreateStringValue(requestId));
    j.SetNamedValue(L"label", JsonValue::CreateStringValue(L"Note"));
    j.SetNamedValue(L"text", JsonValue::CreateStringValue(note));
    Request(L"/v1/memory", j.Stringify().c_str());
}

void HttpAgentClient::Decide(const Memory &item, std::wstring_view action) const
{
    JsonObject j;
    j.SetNamedValue(L"action", JsonValue::CreateStringValue(action));
    j.SetNamedValue(L"revision", JsonValue::CreateNumberValue(item.revision));
    Request((L"/v1/memory/" + item.id).c_str(), j.Stringify().c_str());
}
