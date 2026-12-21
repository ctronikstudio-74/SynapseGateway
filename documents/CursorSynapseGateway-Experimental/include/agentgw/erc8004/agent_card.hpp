#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace agentgw::erc8004 {

struct Service {
  std::string name;
  std::string endpoint;
  std::optional<std::string> version;
  std::vector<std::string> mcp_tools;
  std::vector<std::string> skills;
  std::vector<std::string> domains;
};

struct Registration {
  std::uint64_t agent_id{};
  std::string agent_registry;
};

struct AgentCard {
  std::string type{"https://eips.ethereum.org/EIPS/eip-8004#registration-v1"};
  std::string name;
  std::string description;
  std::string image;
  std::vector<Service> services;
  bool x402_support{false};
  bool active{true};
  std::vector<Registration> registrations;
  std::vector<std::string> supported_trust;
};

void to_json(nlohmann::json& j, const Service& s);
void from_json(const nlohmann::json& j, Service& s);
void to_json(nlohmann::json& j, const Registration& r);
void from_json(const nlohmann::json& j, Registration& r);
void to_json(nlohmann::json& j, const AgentCard& c);
void from_json(const nlohmann::json& j, AgentCard& c);

[[nodiscard]] AgentCard parse_agent_card(std::string_view json_text);
[[nodiscard]] std::string serialize_agent_card(const AgentCard& card);
[[nodiscard]] bool validate_agent_card(const AgentCard& card, std::string& error);

}  // namespace agentgw::erc8004
