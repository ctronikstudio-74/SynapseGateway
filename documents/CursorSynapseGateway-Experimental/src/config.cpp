#include "agentgw/config.hpp"

#include <fstream>
#include <stdexcept>

namespace agentgw {

void to_json(nlohmann::json& j, const GatewayConfig& c) {
  j = nlohmann::json{
      {"listenHost", c.listen_host},
      {"listenPort", c.listen_port},
      {"upstream", c.upstream},
      {"payTo", c.pay_to},
      {"network", c.network},
      {"asset", c.asset},
      {"amount", c.amount},
      {"assetName", c.asset_name},
      {"assetVersion", c.asset_version},
      {"maxTimeoutSeconds", c.max_timeout_seconds},
      {"minReputation", c.min_reputation},
      {"requireRegisteredAgent", c.require_registered_agent},
      {"devMode", c.dev_mode},
      {"serviceName", c.service_name},
      {"resourceDescription", c.resource_description},
  };
}

void from_json(const nlohmann::json& j, GatewayConfig& c) {
  c = default_config();
  if (j.contains("listenHost")) j.at("listenHost").get_to(c.listen_host);
  if (j.contains("listenPort")) j.at("listenPort").get_to(c.listen_port);
  if (j.contains("upstream")) j.at("upstream").get_to(c.upstream);
  if (j.contains("payTo")) j.at("payTo").get_to(c.pay_to);
  if (j.contains("network")) j.at("network").get_to(c.network);
  if (j.contains("asset")) j.at("asset").get_to(c.asset);
  if (j.contains("amount")) j.at("amount").get_to(c.amount);
  if (j.contains("assetName")) j.at("assetName").get_to(c.asset_name);
  if (j.contains("assetVersion")) j.at("assetVersion").get_to(c.asset_version);
  if (j.contains("maxTimeoutSeconds")) j.at("maxTimeoutSeconds").get_to(c.max_timeout_seconds);
  if (j.contains("minReputation")) j.at("minReputation").get_to(c.min_reputation);
  if (j.contains("requireRegisteredAgent")) j.at("requireRegisteredAgent").get_to(c.require_registered_agent);
  if (j.contains("devMode")) j.at("devMode").get_to(c.dev_mode);
  if (j.contains("serviceName")) j.at("serviceName").get_to(c.service_name);
  if (j.contains("resourceDescription")) j.at("resourceDescription").get_to(c.resource_description);
}

GatewayConfig default_config() { return GatewayConfig{}; }

GatewayConfig load_config(const std::string& path) {
  std::ifstream in(path);
  if (!in) {
    throw std::runtime_error("cannot open config file: " + path);
  }
  nlohmann::json j;
  in >> j;
  return j.get<GatewayConfig>();
}

}  // namespace agentgw
