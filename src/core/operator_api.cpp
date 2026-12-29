#include "gateway/core/operator_api.h"

#include "gateway/version.h"

#include <cctype>
#include <sstream>
#include <utility>

namespace gateway::core {
namespace {

std::string htmlEscape(std::string_view text) {
    std::string escaped;
    escaped.reserve(text.size());
    for (const char character : text) {
        switch (character) {
            case '&':
                escaped += "&amp;";
                break;
            case '<':
                escaped += "&lt;";
                break;
            case '>':
                escaped += "&gt;";
                break;
            case '"':
                escaped += "&quot;";
                break;
            default:
                escaped.push_back(character);
                break;
        }
    }
    return escaped;
}

int hexValue(char character) {
    if (character >= '0' && character <= '9') {
        return character - '0';
    }
    if (character >= 'a' && character <= 'f') {
        return character - 'a' + 10;
    }
    if (character >= 'A' && character <= 'F') {
        return character - 'A' + 10;
    }
    return -1;
}

std::string urlDecode(std::string_view text) {
    std::string decoded;
    decoded.reserve(text.size());
    for (std::size_t index = 0; index < text.size(); ++index) {
        if (text[index] == '+') {
            decoded.push_back(' ');
            continue;
        }
        if (text[index] == '%' && index + 2 < text.size()) {
            const int high = hexValue(text[index + 1]);
            const int low = hexValue(text[index + 2]);
            if (high >= 0 && low >= 0) {
                decoded.push_back(static_cast<char>((high << 4) | low));
                index += 2;
                continue;
            }
        }
        decoded.push_back(text[index]);
    }
    return decoded;
}

nlohmann::json publicEndpoints() {
    return nlohmann::json::array({
        {{"method", "GET"}, {"path", "/"}, {"purpose", "Operator landing page"}},
        {{"method", "GET"}, {"path", "/health"}, {"purpose", "Process and chain health"}},
        {{"method", "GET"}, {"path", "/live"}, {"purpose", "Process is accepting requests"}},
        {{"method", "GET"}, {"path", "/ready"}, {"purpose", "Process can serve paid traffic"}},
        {{"method", "GET"}, {"path", "/v1/ledger"}, {"purpose", "Pending, verified, and refundable payments"}},
        {{"method", "GET"}, {"path", "/v1/status"}, {"purpose", "Runtime status, routes, and networks"}},
        {{"method", "GET"}, {"path", "/v1/quote"}, {"purpose", "Price preview for a path, no signature"}},
        {{"method", "GET"}, {"path", "/openapi.json"}, {"purpose", "OpenAPI document of this process"}},
        {{"method", "GET"}, {"path", "/.well-known/agent-card.json"}, {"purpose", "ERC-8004 service card"}},
        {{"method", "GET"}, {"path", "/mcp"}, {"purpose", "Route catalog for agent builders"}},
        {{"method", "POST"}, {"path", "/mcp"}, {"purpose", "MCP initialize and tools/list"}},
        {{"method", "GET"}, {"path", "/v1/auth"}, {"purpose", "Allow or deny decision for nginx, Traefik, Envoy"}},
    });
}

nlohmann::json routeRows(const Configuration& config) {
    nlohmann::json routes = nlohmann::json::array();
    for (const EndpointConfig& endpoint : config.endpoints) {
        nlohmann::json proofs = nlohmann::json::array();
        for (const ProofType proof : endpoint.required_proofs) {
            proofs.push_back(ProofTypeToString(proof));
        }
        routes.push_back({{"path_pattern", endpoint.path_pattern},
                          {"price_usdc", endpoint.price_usdc},
                          {"trust_threshold", endpoint.trust_threshold},
                          {"backend_url", endpoint.backend_url},
                          {"rate_limit_per_minute", endpoint.rate_limit_per_minute},
                          {"new_agents_allowed", endpoint.new_agents_allowed},
                          {"required_proofs", std::move(proofs)},
                          {"prepaid", endpoint.gas_budget_usdc > endpoint.price_usdc}});
    }
    return routes;
}

nlohmann::json networkRows(const OperatorSnapshot& snapshot) {
    nlohmann::json networks = nlohmann::json::array();
    if (snapshot.config == nullptr) {
        return networks;
    }
    for (const BlockchainNetworkConfig& network : snapshot.config->networks) {
        if (!network.enabled) {
            continue;
        }
        const bool healthy = snapshot.network_healthy ? snapshot.network_healthy(network.network) : false;
        networks.push_back({{"network", NetworkToString(network.network)},
                            {"healthy", healthy},
                            {"usdc_contract", network.usdc_contract},
                            {"identity_registry", network.identity_registry}});
    }
    return networks;
}

std::string preferredNetworkName(const OperatorSnapshot& snapshot) {
    if (snapshot.preferred_network) {
        return NetworkToString(*snapshot.preferred_network);
    }
    if (snapshot.config != nullptr) {
        for (const BlockchainNetworkConfig& network : snapshot.config->networks) {
            if (network.enabled) {
                return NetworkToString(network.network);
            }
        }
    }
    return "base";
}

GatewayResponse jsonResponse(int status, const nlohmann::json& body) {
    GatewayResponse response;
    response.status = status;
    response.body = body.dump();
    response.content_type = "application/json";
    return response;
}

}  // namespace

std::string pathOnly(std::string_view target) {
    const auto query = target.find('?');
    return std::string(query == std::string_view::npos ? target : target.substr(0, query));
}

std::string queryOnly(std::string_view target) {
    const auto query = target.find('?');
    if (query == std::string_view::npos) {
        return {};
    }
    return std::string(target.substr(query + 1));
}

std::optional<std::string> queryValue(std::string_view query, std::string_view name) {
    std::size_t start = 0;
    while (start <= query.size()) {
        const auto amp = query.find('&', start);
        const auto piece = query.substr(start, amp == std::string_view::npos ? query.size() - start : amp - start);
        const auto eq = piece.find('=');
        const auto key = urlDecode(eq == std::string_view::npos ? piece : piece.substr(0, eq));
        if (key == name) {
            if (eq == std::string_view::npos) {
                return std::string{};
            }
            return urlDecode(piece.substr(eq + 1));
        }
        if (amp == std::string_view::npos) {
            break;
        }
        start = amp + 1;
    }
    return std::nullopt;
}

bool wantsJson(const ForwardRequest& request) {
    for (const HttpHeader& header : request.headers) {
        std::string lowered = header.name;
        for (char& character : lowered) {
            character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
        }
        if (lowered != "accept") {
            continue;
        }
        std::string accept = header.value;
        for (char& character : accept) {
            character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
        }
        if (accept.find("application/json") != std::string::npos) {
            return true;
        }
    }
    return false;
}

bool isPublicDiscoveryPath(std::string_view method, std::string_view path) {
    if (method == "OPTIONS") {
        return true;
    }
    if (method == "GET" && (path == "/" || path == "/health" || path == "/live" || path == "/ready" ||
                            path == "/v1/status" || path == "/v1/quote" || path == "/v1/ledger" ||
                            path == "/openapi.json" || path == "/.well-known/agent-card.json" || path == "/mcp")) {
        return true;
    }
    return path == "/mcp" && method == "POST";
}

GatewayResponse operatorError(int status, std::string error, std::string hint) {
    nlohmann::json body = {{"error", std::move(error)}};
    if (!hint.empty()) {
        body["hint"] = std::move(hint);
    }
    return jsonResponse(status, body);
}

GatewayResponse corsPreflight() {
    GatewayResponse response;
    response.status = 204;
    response.body.clear();
    response.content_type = "text/plain";
    return response;
}

void addOperatorHeaders(GatewayResponse& response, std::string_view request_id) {
    response.headers.push_back(HttpHeader{"X-Request-Id", std::string(request_id)});
    response.headers.push_back(HttpHeader{"X-SynapseGateway-Version", kVersion});
    response.headers.push_back(HttpHeader{"Access-Control-Allow-Origin", "*"});
    response.headers.push_back(HttpHeader{"Access-Control-Allow-Methods", "GET, POST, PUT, PATCH, DELETE, OPTIONS"});
    response.headers.push_back(HttpHeader{
        "Access-Control-Allow-Headers",
        "Accept, Content-Type, Authorization, X-Agent-Signature, X-Agent-Wallet, X-Wallet-Address, X-Payment-Wallet, "
        "X-Payment-Tx, X-Payment-Reference, X-Payment-Authorization, X-Agent-Proof, X-Request-Id, PAYMENT-SIGNATURE"});
    response.headers.push_back(HttpHeader{"Access-Control-Expose-Headers",
                                          "X-Request-Id, X-SynapseGateway-Version, X-Payment-Amount, X-Transaction-Hash, "
                                          "PAYMENT-REQUIRED, Retry-After"});
}

nlohmann::json buildStatusDocument(const OperatorSnapshot& snapshot) {
    const Configuration& config = *snapshot.config;
    return nlohmann::json{{"service", kProductName},
                          {"version", kVersion},
                          {"accepting", snapshot.accepting},
                          {"in_flight", snapshot.in_flight},
                          {"uptime_seconds", snapshot.uptime_seconds},
                          {"payment_wallet", snapshot.payment_wallet},
                          {"listen_address", config.server.listen_address},
                          {"listen_port", config.server.listen_port},
                          {"monitoring_port", config.server.monitoring_port},
                          {"preferred_network", preferredNetworkName(snapshot)},
                          {"networks", networkRows(snapshot)},
                          {"routes", routeRows(config)},
                          {"public_endpoints", publicEndpoints()}};
}

nlohmann::json buildQuoteDocument(const OperatorSnapshot& snapshot, std::string_view path) {
    const EndpointConfig& endpoint = matchEndpoint(*snapshot.config, std::string(path));
    nlohmann::json proofs = nlohmann::json::array();
    for (const ProofType proof : endpoint.required_proofs) {
        proofs.push_back(ProofTypeToString(proof));
    }
    const bool payment_required = endpoint.price_usdc > 0.0;
    return nlohmann::json{{"path", path},
                          {"matched_pattern", endpoint.path_pattern.empty() ? "default" : endpoint.path_pattern},
                          {"price_usdc", endpoint.price_usdc},
                          {"payment_required", payment_required},
                          {"trust_threshold", endpoint.trust_threshold},
                          {"required_proofs", std::move(proofs)},
                          {"backend_url", endpoint.backend_url},
                          {"rate_limit_per_minute", endpoint.rate_limit_per_minute},
                          {"payment_wallet", snapshot.payment_wallet},
                          {"network", preferredNetworkName(snapshot)},
                          {"prepaid", endpoint.gas_budget_usdc > endpoint.price_usdc},
                          {"headers_required",
                           nlohmann::json::array({"X-Agent-Signature", "X-Agent-Wallet"})},
                          {"next_step", payment_required
                                            ? "Sign the request, call the path, pay the HTTP 402 quote, then retry with "
                                              "X-Payment-Tx and X-Payment-Reference."
                                            : "Sign the request with X-Agent-Signature and X-Agent-Wallet, then call the path."}};
}

nlohmann::json buildOpenApiDocument(const OperatorSnapshot& snapshot) {
    nlohmann::json paths = nlohmann::json::object();
    auto addGet = [&](const char* path, const char* summary) {
        paths[path] = {{"get", {{"summary", summary}, {"responses", {{"200", {{"description", "OK"}}}}}}}};
    };
    addGet("/", "Operator landing page");
    addGet("/health", "Process and chain health");
    addGet("/live", "Process is accepting requests");
    addGet("/ready", "Process can serve paid traffic");
    addGet("/v1/ledger", "Payment ledger");
    addGet("/v1/status", "Runtime status");
    paths["/v1/quote"] = {{"get",
                           {{"summary", "Price preview for a backend path"},
                            {"parameters",
                             nlohmann::json::array({{{"name", "path"},
                                                     {"in", "query"},
                                                     {"required", true},
                                                     {"schema", {{"type", "string"}}}}})},
                            {"responses", {{"200", {{"description", "Quote preview"}}}}}}}};
    addGet("/openapi.json", "This document");
    addGet("/.well-known/agent-card.json", "ERC-8004 agent card");
    addGet("/mcp", "MCP route catalog");
    paths["/mcp"]["post"] = {{"summary", "MCP JSON-RPC"}, {"responses", {{"200", {{"description", "JSON-RPC result"}}}}}};
    paths["/v1/auth"] = {{"get", {{"summary", "Edge auth decision"}, {"responses", {{"200", {{"description", "Allowed"}}}}}}},
                         {"post", {{"summary", "Edge auth decision"}, {"responses", {{"200", {{"description", "Allowed"}}}}}}}};
    paths["/v1/credits"] = {{"post", {{"summary", "Prepaid deposit"}, {"responses", {{"200", {{"description", "Credited"}}}}}}}};
    paths["/v1/refunds"] = {{"post", {{"summary", "Refund a verified payment"}, {"responses", {{"200", {{"description", "Refunded"}}}}}}}};

    if (snapshot.config != nullptr) {
        for (const EndpointConfig& endpoint : snapshot.config->endpoints) {
            paths[endpoint.path_pattern] = {{"x-path-pattern", endpoint.path_pattern},
                                 {"x-price-usdc", endpoint.price_usdc},
                                 {"x-trust-threshold", endpoint.trust_threshold},
                                 {"get",
                                  {{"summary", "Protected backend route"},
                                   {"security", nlohmann::json::array({{{"agentSignature", nlohmann::json::array()}}})},
                                   {"responses",
                                    {{"200", {{"description", "Backend response"}}},
                                     {"401", {{"description", "Missing signature or wallet"}}},
                                     {"402", {{"description", "Payment required"}}},
                                     {"403", {{"description", "Identity, reputation, or policy denial"}}}}}}}};
        }
    }

    return nlohmann::json{
        {"openapi", "3.0.3"},
        {"info",
         {{"title", kProductName},
          {"version", kVersion},
          {"description", "Identity, reputation, and x402 payment gateway in front of an existing HTTP API."}}},
        {"servers", nlohmann::json::array({{{"url", "http://127.0.0.1:" +
                                                       std::to_string(snapshot.config ? snapshot.config->server.listen_port : 8080)}}})},
        {"paths", std::move(paths)},
        {"components",
         {{"securitySchemes",
           {{"agentSignature",
             {{"type", "apiKey"}, {"in", "header"}, {"name", "X-Agent-Signature"},
              {"description", "EIP-712 signature, domain AgentGateway version 1"}}}}}}}};
}

nlohmann::json buildLandingDocument(const OperatorSnapshot& snapshot) {
    return nlohmann::json{{"service", kProductName},
                          {"version", kVersion},
                          {"payment_wallet", snapshot.payment_wallet},
                          {"public_endpoints", publicEndpoints()},
                          {"routes", snapshot.config ? routeRows(*snapshot.config) : nlohmann::json::array()},
                          {"how_to_call",
                           "Protected paths need X-Agent-Signature and X-Agent-Wallet. A priced path answers HTTP 402 "
                           "until the agent retries with X-Payment-Tx and X-Payment-Reference."},
                          {"docs", nlohmann::json{{"status", "/v1/status"},
                                                  {"quote", "/v1/quote?path=/api/v1/chat"},
                                                  {"openapi", "/openapi.json"},
                                                  {"agent_card", "/.well-known/agent-card.json"},
                                                  {"mcp", "/mcp"}}}};
}

std::string buildLandingHtml(const OperatorSnapshot& snapshot) {
    const Configuration* config = snapshot.config;
    std::ostringstream html;
    html << "<!DOCTYPE html><html lang=\"en\"><head><meta charset=\"utf-8\">"
         << "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
         << "<title>" << kProductName << ' ' << kVersion << "</title>"
         << "<style>"
         << "body{font-family:ui-sans-serif,system-ui,sans-serif;margin:0;background:#0f1419;color:#e7ecf1;}"
         << "main{max-width:880px;margin:0 auto;padding:32px 20px 64px;}"
         << "h1{font-size:1.8rem;margin:0 0 8px;} p,li{line-height:1.5;color:#c5d0da;}"
         << "code,pre{font-family:ui-monospace,Menlo,monospace;background:#1b232c;padding:2px 6px;border-radius:4px;}"
         << "pre{padding:12px;overflow:auto;} table{width:100%;border-collapse:collapse;margin:16px 0;}"
         << "th,td{text-align:left;padding:8px;border-bottom:1px solid #2a3540;}"
         << "a{color:#7cc4ff;} .ok{color:#8ee0a8;} .muted{color:#8b9aaa;}"
         << "</style></head><body><main>"
         << "<p class=\"muted\">" << kProductName << ' ' << kVersion << "</p>"
         << "<h1>Pay-per-call gateway for AI agents</h1>"
         << "<p>This process sits in front of your HTTP API. Agents prove an ERC-8004 identity, pay with a "
            "stablecoin when a route has a price, then the original request is forwarded to the backend.</p>"
         << "<p>Collection wallet: <code>" << htmlEscape(snapshot.payment_wallet) << "</code></p>"
         << "<h2>Try these public URLs</h2><ul>"
         << "<li><a href=\"/health\">/health</a> — process and chain health</li>"
         << "<li><a href=\"/live\">/live</a> — process is accepting requests</li>"
         << "<li><a href=\"/ready\">/ready</a> — ready for paid traffic</li>"
         << "<li><a href=\"/v1/ledger\">/v1/ledger</a> — payment ledger</li>"
         << "<li><a href=\"/v1/status\">/v1/status</a> — runtime status</li>"
         << "<li><a href=\"/v1/quote?path=/api/hello\">/v1/quote?path=/api/hello</a> — price of a path</li>"
         << "<li><a href=\"/openapi.json\">/openapi.json</a> — OpenAPI document</li>"
         << "<li><a href=\"/.well-known/agent-card.json\">/.well-known/agent-card.json</a> — agent card</li>"
         << "<li><a href=\"/mcp\">/mcp</a> — route catalog</li>"
         << "</ul><h2>Configured routes</h2>";
    if (config == nullptr || config->endpoints.empty()) {
        html << "<p>No endpoints are configured.</p>";
    } else {
        html << "<table><thead><tr><th>Path</th><th>Price USDC</th><th>Trust</th><th>Backend</th></tr></thead><tbody>";
        for (const EndpointConfig& endpoint : config->endpoints) {
            html << "<tr><td><code>" << htmlEscape(endpoint.path_pattern) << "</code></td><td>" << endpoint.price_usdc
                 << "</td><td>" << endpoint.trust_threshold << "</td><td><code>" << htmlEscape(endpoint.backend_url)
                 << "</code></td></tr>";
        }
        html << "</tbody></table>";
    }
    html << "<h2>Call a protected route</h2>"
         << "<pre>curl -i http://127.0.0.1:" << (config ? config->server.listen_port : 8080)
         << "/api/hello \\\n"
         << "  -H \"X-Agent-Signature: &lt;eip-712-signature&gt;\" \\\n"
         << "  -H \"X-Agent-Wallet: 0xYourAgentWallet\"</pre>"
         << "<p>A missing signature returns 401 with a hint. A priced route returns 402 with the amount and the "
            "collection wallet. After payment, retry with <code>X-Payment-Tx</code> and "
            "<code>X-Payment-Reference</code>.</p>"
         << "<p class=\"muted\">JSON view: send <code>Accept: application/json</code> to this page.</p>"
         << "</main></body></html>";
    return html.str();
}

GatewayResponse handleOperatorRequest(const OperatorSnapshot& snapshot, const ForwardRequest& request) {
    const std::string path = pathOnly(request.target);
    if (request.method == "OPTIONS") {
        return corsPreflight();
    }
    if (snapshot.config == nullptr) {
        return operatorError(500, "configuration is unavailable", "Restart the process with a valid TOML file.");
    }
    if (request.method == "GET" && path == "/") {
        if (wantsJson(request)) {
            return jsonResponse(200, buildLandingDocument(snapshot));
        }
        GatewayResponse response;
        response.status = 200;
        response.body = buildLandingHtml(snapshot);
        response.content_type = "text/html; charset=utf-8";
        return response;
    }
    if (request.method == "GET" && path == "/v1/status") {
        return jsonResponse(200, buildStatusDocument(snapshot));
    }
    if (request.method == "GET" && path == "/v1/quote") {
        const auto quoted_path = queryValue(queryOnly(request.target), "path");
        if (!quoted_path || quoted_path->empty() || quoted_path->front() != '/') {
            return operatorError(400, "path query parameter is required",
                                 "Call GET /v1/quote?path=/api/hello with the backend path you intend to use.");
        }
        return jsonResponse(200, buildQuoteDocument(snapshot, *quoted_path));
    }
    if (request.method == "GET" && path == "/openapi.json") {
        return jsonResponse(200, buildOpenApiDocument(snapshot));
    }
    return operatorError(404, "unknown operator path", "Open GET / for the public endpoint list.");
}

}  // namespace gateway::core
