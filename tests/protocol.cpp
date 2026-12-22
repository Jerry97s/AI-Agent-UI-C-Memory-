#include "protocol.h"

int main()
{
    winrt::init_apartment();
    const auto input = "첫 줄\n\"quoted\" \\ 🌐";
    auto encoded = winrt::Windows::Data::Json::JsonObject::Parse(EncodeChat(input, L"one"));
    if (encoded.GetNamedString(L"thread_id") != L"one" || WideToUtf8(encoded.GetNamedString(L"message")) != input)
        return 1;
    if (DecodeReply(LR"({"reply":"\ud55c\uad6d","thread_id":"one"})", L"one") != "한국")
        return 2;
    if (DecodeReply(LR"({"reply":"legacy"})", L"one") != "legacy")
        return 3;
    auto approved = winrt::Windows::Data::Json::JsonObject::Parse(WithApproval(EncodeChat(input, L"one"), L"test"));
    if (approved.GetNamedString(L"approval") != L"test" || approved.GetNamedString(L"thread_id") != L"one")
        return 5;
    try
    {
        DecodeReply(LR"({"reply":"wrong","thread_id":"two"})", L"one");
        return 4;
    }
    catch (const std::runtime_error &)
    {
        return 0;
    }
}
