#pragma once
#include <stop_token>
#include <string>
#include <vector>

struct Review
{
    std::wstring preview, ticket;
};
struct AgentHealth
{
    std::string status, version, mode, model;
};
struct Memory
{
    std::wstring id, label, text, status, origin;
    int revision;
};

class HttpAgentClient
{
  public:
    explicit HttpAgentClient(std::string base_url, std::stop_token stop = {});
    AgentHealth GetHealth() const;
    std::string Chat(std::string_view message, std::wstring_view thread, std::wstring_view approval) const;
    std::vector<Memory> List(unsigned offset = 0) const;
    void Add(std::wstring_view note, std::wstring_view requestId) const;
    void Decide(const Memory &item, std::wstring_view action) const;

  private:
    std::wstring Request(const wchar_t *path, std::wstring body = {}) const;
    std::string base_url_;
    std::stop_token stop_;
};
