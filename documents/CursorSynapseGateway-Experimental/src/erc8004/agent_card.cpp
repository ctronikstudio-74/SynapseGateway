#include "agentgw/erc8004/agent_card.hpp"

namespace agentgw::erc8004 {

void to_json(nlohmann::json& j, const Service& s) {
  j = nlohmann::json{{"name", s.name}, {"endpoint", s.endpoint}};
  if (s.version) {
    j["version"] = *s.version;
  }
  if (!s.mcp_tools.empty()) {
    j["mcpTools"] = s.mcp_tools;
  }
  if (!s.skills.empty()) {
    j["skills"] = s.skills;
  }
  if (!s.domains.empty()) {
    j["domains"] = s.domains;
  }
}

void from_json(const nlohmann::json& j, Service& s) {
  j.at("name").get_to(s.name);
  j.at("endpoint").get_to(s.endpoint);
  if (j.contains("version") && !j["version"].is_null()) {
    s.version = j["version"].get<std::string>();
  }
  if (j.contains("mcpTools")) {
    s.mcp_tools = j["mcpTools"].get<std::vector<std::string>>();
  }
  if (j.contains("skills")) {
    s.skills = j["skills"].get<std::vector<std::string>>();
  }
  if (j.contains("domains")) {
    s.domains = j["domains"].get<std::vector<std::string>>();
  }
}

void to_json(nlohmann::json& j, const Registration& r) {
  j = nlohmann::json{{"agentId", r.agent_id}, {"agentRegistry", r.agent_registry}};
}

void from_json(const nlohmann::json& j, Registration& r) {
  j.at("agentId").get_to(r.agent_id);
  j.at("agentRegistry").get_to(r.agent_registry);
}

void to_json(nlohmann::json& j, const AgentCard& c) {
  j = nlohmann::json{
      {"type", c.type},
      {"name", c.name},
      {"description", c.description},
      {"image", c.image},
      {"services", c.services},
      {"x402Support", c.x402_support},
      {"active", c.active},
      {"registrations", c.registrations},
      {"supportedTrust", c.supported_trust},
  };
}

void from_json(const nlohmann::json& j, AgentCard& c) {
  j.at("type").get_to(c.type);
  j.at("name").get_to(c.name);
  j.at("description").get_to(c.description);
  if (j.contains("image")) {
    j.at("image").get_to(c.image);
  }
  if (j.contains("services")) {
    c.services = j["services"].get<std::vector<Service>>();
  }
  if (j.contains("x402Support")) {
    c.x402_support = j["x402Support"].get<bool>();
  }
  if (j.contains("active")) {
    c.active = j["active"].get<bool>();
  }
  if (j.contains("registrations")) {
    c.registrations = j["registrations"].get<std::vector<Registration>>();
  }
  if (j.contains("supportedTrust")) {
    c.supported_trust = j["supportedTrust"].get<std::vector<std::string>>();
  }
}

AgentCard parse_agent_card(std::string_view json_text) {
  const auto j = nlohmann::json::parse(json_text);
  return j.get<AgentCard>();
}

std::string serialize_agent_card(const AgentCard& card) {
  return nlohmann::json(card).dump(2);
}

bool validate_agent_card(const AgentCard& card, std::string& error) {
  if (card.type != "https://eips.ethereum.org/EIPS/eip-8004#registration-v1") {
    error = "type must be ERC-8004 registration-v1";
    return false;
  }
  if (card.name.empty()) {
    error = "name is required";
    return false;
  }
  if (card.description.empty()) {
    error = "description is required";
    return false;
  }
  if (card.registrations.empty()) {
    error = "at least one registration is required by ERC-8004";
    return false;
  }
  for (const auto& reg : card.registrations) {
    if (reg.agent_registry.find(':') == std::string::npos) {
      error = "agentRegistry must be {namespace}:{chainId}:{identityRegistry}";
      return false;
    }
  }
  return true;
}

}  // namespace agentgw::erc8004
