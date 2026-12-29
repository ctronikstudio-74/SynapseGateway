#include "gateway/core/openapi_catalog.h"

#include <cctype>
#include <chrono>
#include <fstream>
#include <sstream>

namespace gateway::core {
namespace {

std::string readFile(const std::string& path) {
    std::ifstream input(path);
    if (!input) {
        return {};
    }
    std::ostringstream buffer;
    buffer << input.rdbuf();
    return buffer.str();
}

std::string pathPattern(std::string path) {
    std::string pattern;
    pattern.push_back('^');
    for (std::size_t index = 0; index < path.size(); ++index) {
        const char character = path[index];
        if (character == '{') {
            const auto close = path.find('}', index);
            if (close == std::string::npos) {
                pattern.push_back(character);
                continue;
            }
            pattern += "[^/]+";
            index = close;
            continue;
        }
        if (std::isalnum(static_cast<unsigned char>(character)) == 0 && character != '/' && character != '_' &&
            character != '-' && character != '.') {
            pattern.push_back('\\');
        }
        pattern.push_back(character);
    }
    pattern.push_back('$');
    return pattern;
}

}  // namespace

OpenApiCatalog loadOpenApiCatalog(const std::string& document, BackendClient* backend) {
    OpenApiCatalog catalog;
    catalog.source = document;
    if (document.empty()) {
        return catalog;
    }
    std::string text;
    if (document.rfind("http://", 0) == 0 || document.rfind("https://", 0) == 0) {
        if (backend == nullptr) {
            catalog.error = "OpenAPI URL needs an HTTP client";
            return catalog;
        }
        ForwardRequest request;
        request.method = "GET";
        request.target = "/";
        const auto slash = document.find('/', document.find("://") + 3);
        std::string base = document;
        if (slash != std::string::npos) {
            base = document.substr(0, slash);
            request.target = document.substr(slash);
        }
        const ForwardResult result =
            backend->forward(base, request, std::chrono::seconds{2}, std::chrono::seconds{5});
        if (result.kind != ForwardResult::Kind::Ok || result.status >= 400) {
            catalog.error = "failed to fetch OpenAPI document";
            return catalog;
        }
        text = result.body;
    } else {
        text = readFile(document);
        if (text.empty()) {
            catalog.error = "OpenAPI file is missing or empty";
            return catalog;
        }
    }
    const nlohmann::json body = nlohmann::json::parse(text, nullptr, false);
    if (!body.is_object() || !body.contains("paths") || !body["paths"].is_object()) {
        catalog.error = "OpenAPI document has no paths object";
        return catalog;
    }
    for (const auto& item : body["paths"].items()) {
        if (!item.value().is_object()) {
            continue;
        }
        for (const auto& method : item.value().items()) {
            std::string verb = method.key();
            for (char& character : verb) {
                character = static_cast<char>(std::toupper(static_cast<unsigned char>(character)));
            }
            if (verb != "GET" && verb != "POST" && verb != "PUT" && verb != "PATCH" && verb != "DELETE") {
                continue;
            }
            OpenApiOperation operation;
            operation.method = verb;
            operation.path = item.key();
            if (method.value().is_object()) {
                operation.operation_id = method.value().value("operationId", "");
                operation.summary = method.value().value("summary", "");
            }
            catalog.operations.push_back(std::move(operation));
        }
    }
    return catalog;
}

std::vector<EndpointConfig> endpointsFromCatalog(const OpenApiCatalog& catalog,
                                                 const OpenApiConfig& defaults,
                                                 const EndpointConfig& template_endpoint) {
    std::vector<EndpointConfig> endpoints;
    for (const OpenApiOperation& operation : catalog.operations) {
        EndpointConfig endpoint = template_endpoint;
        endpoint.path_pattern = pathPattern(operation.path);
        endpoint.price_usdc = defaults.default_price_usdc;
        endpoint.trust_threshold = defaults.default_trust_threshold;
        endpoints.push_back(std::move(endpoint));
    }
    return endpoints;
}

void mergeImportedEndpoints(Configuration& config, const std::vector<EndpointConfig>& imported) {
    for (const EndpointConfig& candidate : imported) {
        bool exists = false;
        for (const EndpointConfig& existing : config.endpoints) {
            exists = exists || existing.path_pattern == candidate.path_pattern;
        }
        if (!exists) {
            config.endpoints.push_back(candidate);
        }
    }
}

nlohmann::json catalogTools(const OpenApiCatalog& catalog, const Configuration& config, const std::string& wallet) {
    nlohmann::json tools = nlohmann::json::array();
    for (const OpenApiOperation& operation : catalog.operations) {
        const std::string name = operation.operation_id.empty() ? operation.method + " " + operation.path
                                                               : operation.operation_id;
        tools.push_back({{"name", name},
                         {"path", operation.path},
                         {"method", operation.method},
                         {"description", operation.summary.empty() ? "Backend OpenAPI operation" : operation.summary},
                         {"price_usdc", config.openapi.default_price_usdc},
                         {"trust_threshold", config.openapi.default_trust_threshold},
                         {"payment_wallet", wallet},
                         {"inputSchema", {{"type", "object"}, {"properties", {{"body", {{"type", "string"}}}}}}}});
    }
    return tools;
}

std::string catalogToToml(const std::vector<EndpointConfig>& endpoints) {
    std::ostringstream out;
    for (const EndpointConfig& endpoint : endpoints) {
        out << "[[endpoints]]\n"
            << "path_pattern = \"" << endpoint.path_pattern << "\"\n"
            << "price_usdc = " << endpoint.price_usdc << "\n"
            << "trust_threshold = " << endpoint.trust_threshold << "\n"
            << "required_proofs = []\n"
            << "backend_url = \"" << endpoint.backend_url << "\"\n"
            << "backend_timeout = " << endpoint.backend_timeout.count() << "\n"
            << "rate_limit_per_minute = " << endpoint.rate_limit_per_minute << "\n"
            << "new_agents_allowed = " << (endpoint.new_agents_allowed ? "true" : "false") << "\n\n";
    }
    return out.str();
}

}  // namespace gateway::core
