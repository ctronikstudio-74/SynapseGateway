#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

#include "agentgw/erc8004/agent_card.hpp"

int run_agent_card_tests() {
  std::ifstream in("examples/agent-card-agentgw.json");
  if (!in) {
    in.open("../examples/agent-card-agentgw.json");
  }
  if (!in) {
    throw std::runtime_error("missing examples/agent-card-agentgw.json");
  }
  std::ostringstream ss;
  ss << in.rdbuf();
  const auto card = agentgw::erc8004::parse_agent_card(ss.str());
  std::string err;
  if (!agentgw::erc8004::validate_agent_card(card, err)) {
    throw std::runtime_error(err);
  }
  if (!card.x402_support) {
    throw std::runtime_error("expected x402Support true");
  }
  bool has_mcp = false;
  for (const auto& s : card.services) {
    if (s.name == "MCP") has_mcp = true;
  }
  if (!has_mcp) {
    throw std::runtime_error("expected MCP service");
  }
  std::cout << "agent card ok: " << card.name << "\n";
  return 0;
}
