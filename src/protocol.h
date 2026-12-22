#pragma once
#include "strings.h"
#include <stdexcept>
#include <winrt/Windows.Data.Json.h>

inline std::wstring EncodeChat(std::string_view message, std::wstring_view thread)
{
    using namespace winrt::Windows::Data::Json;
    JsonObject j;
    j.SetNamedValue(L"message", JsonValue::CreateStringValue(Utf8ToWide(message)));
    j.SetNamedValue(L"thread_id", JsonValue::CreateStringValue(thread));
    return j.Stringify().c_str();
}

inline std::wstring WithApproval(std::wstring_view encoded, std::wstring_view approval)
{
    using namespace winrt::Windows::Data::Json;
    auto body = JsonObject::Parse(encoded);
    if (!approval.empty())
        body.SetNamedValue(L"approval", JsonValue::CreateStringValue(approval));
    return body.Stringify().c_str();
}

inline std::string DecodeReply(std::wstring_view body, std::wstring_view thread)
{
    auto response = winrt::Windows::Data::Json::JsonObject::Parse(body);
    if (response.GetNamedString(L"thread_id", thread) != thread)
        throw std::runtime_error("Session mismatch");
    return WideToUtf8(response.GetNamedString(L"reply"));
}
