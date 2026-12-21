#include "agentgw/gateway.hpp"

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include <httplib.h>
#include <nlohmann/json.hpp>

#include "agentgw/base64.hpp"
#include "agentgw/x402/protocol.hpp"

namespace agentgw {
namespace {

httplib::Headers copy_hop_headers(const httplib::Request& req) {
  httplib::Headers out;
  for (const auto& [k, v] : req.headers) {
    const auto key = k;
    if (key == "Host" || key == "Content-Length" || key == "PAYMENT-SIGNATURE" ||
        key == "PAYMENT-REQUIRED") {
      continue;
    }
    out.emplace(k, v);
  }
  return out;
}

int proxy_status(const httplib::Result& result) {
  if (!result) {
    return 502;
  }
  return result->status;
}

}  // namespace

int run_gateway(const GatewayConfig& cfg) {
  httplib::Server server;

  server.Get("/health", [](const httplib::Request&, httplib::Response& res) {
    res.set_content(R"({"ok":true,"service":"agentgw"})", "application/json");
  });

  server.Get("/.well-known/agent-registration.json", [](const httplib::Request&,
                                                        httplib::Response& res) {
    std::ifstream in("examples/agent-card-agentgw.json");
    if (!in) {
      res.status = 404;
      res.set_content(R"({"error":"agent card not found"})", "application/json");
      return;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    res.set_content(ss.str(), "application/json");
  });

  auto handle = [&](const httplib::Request& req, httplib::Response& res) {
    if (cfg.require_registered_agent) {
      const auto agent_header = req.get_header_value("X-ERC8004-Agent");
      if (agent_header.empty()) {
        res.status = 403;
        res.set_content(
            R"({"error":"registered ERC-8004 agent identity required","header":"X-ERC8004-Agent"})",
            "application/json");
        return;
      }
    }

    const auto payment = req.get_header_value("PAYMENT-SIGNATURE");
    if (payment.empty()) {
      const auto challenge = x402::challenge_from_config(cfg, req.path);
      res.status = 402;
      res.set_header("PAYMENT-REQUIRED", x402::encode_payment_required_header(challenge));
      res.set_content(
          nlohmann::json({{"error", "Payment Required"},
                          {"protocol", "x402"},
                          {"hint", "Retry with PAYMENT-SIGNATURE (base64 PaymentPayload)"}})
              .dump(2),
          "application/json");
      return;
    }

    const auto payload = x402::decode_payment_signature(payment);
    std::string err;
    if (!payload || !x402::payload_structurally_valid(*payload, err)) {
      res.status = 402;
      res.set_content(nlohmann::json({{"error", "invalid PAYMENT-SIGNATURE"}, {"detail", err}})
                          .dump(),
                      "application/json");
      return;
    }

    if (!cfg.dev_mode) {
      res.status = 501;
      res.set_content(
          R"({"error":"on-chain EIP-3009 settlement is not enabled; set devMode true or plug a facilitator"})",
          "application/json");
      return;
    }

    httplib::Client upstream(cfg.upstream);
    upstream.set_connection_timeout(5, 0);
    upstream.set_read_timeout(30, 0);

    auto headers = copy_hop_headers(req);
    httplib::Result result;
    if (req.method == "GET") {
      result = upstream.Get(req.path, headers);
    } else if (req.method == "POST") {
      result = upstream.Post(req.path, headers, req.body,
                             req.get_header_value("Content-Type"));
    } else if (req.method == "PUT") {
      result = upstream.Put(req.path, headers, req.body,
                            req.get_header_value("Content-Type"));
    } else if (req.method == "DELETE") {
      result = upstream.Delete(req.path, headers);
    } else {
      res.status = 405;
      res.set_content(R"({"error":"method not proxied"})", "application/json");
      return;
    }

    res.status = proxy_status(result);
    if (result) {
      res.set_content(result->body, result->get_header_value("Content-Type"));
    } else {
      res.set_content(
          nlohmann::json({{"error", "upstream unreachable"}, {"upstream", cfg.upstream}}).dump(),
          "application/json");
    }

    const nlohmann::json settlement = {
        {"success", res.status < 500},
        {"devMode", true},
        {"payerNote", "structural x402 payload accepted; chain settlement skipped"},
    };
    res.set_header("PAYMENT-RESPONSE", base64_encode(settlement.dump()));
  };

  server.set_pre_routing_handler([&](const httplib::Request& req, httplib::Response& res) {
    if (req.path == "/health" || req.path == "/.well-known/agent-registration.json") {
      return httplib::Server::HandlerResponse::Unhandled;
    }
    handle(req, res);
    return httplib::Server::HandlerResponse::Handled;
  });

  std::cout << "AgentGW listening on " << cfg.listen_host << ":" << cfg.listen_port
            << " -> " << cfg.upstream << (cfg.dev_mode ? " [devMode]" : "") << "\n";
  if (!server.listen(cfg.listen_host, cfg.listen_port)) {
    std::cerr << "failed to bind " << cfg.listen_host << ":" << cfg.listen_port << "\n";
    return 1;
  }
  return 0;
}

}  // namespace agentgw
