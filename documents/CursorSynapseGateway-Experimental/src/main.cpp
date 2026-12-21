#include <iostream>
#include <string>

#include "agentgw/config.hpp"
#include "agentgw/gateway.hpp"

int main(int argc, char** argv) {
  try {
    agentgw::GatewayConfig cfg = agentgw::default_config();
    for (int i = 1; i < argc; ++i) {
      const std::string arg = argv[i];
      if ((arg == "--config" || arg == "-c") && i + 1 < argc) {
        cfg = agentgw::load_config(argv[++i]);
      } else if (arg == "--prod") {
        cfg.dev_mode = false;
      } else if (arg == "--help" || arg == "-h") {
        std::cout << "AgentGW — C++20 x402 + ERC-8004 payment gateway\n"
                     "Usage: agentgw [--config path.json] [--prod]\n";
        return 0;
      }
    }
    return agentgw::run_gateway(cfg);
  } catch (const std::exception& ex) {
    std::cerr << "agentgw: " << ex.what() << "\n";
    return 1;
  }
}
