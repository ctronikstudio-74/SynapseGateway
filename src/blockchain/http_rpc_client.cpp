#include "gateway/blockchain/rpc_client.h"

#include <boost/asio/connect.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/asio/ssl.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <boost/beast/ssl.hpp>
#include <boost/beast/websocket.hpp>
#include <openssl/ssl.h>

#include <chrono>
#include <condition_variable>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <utility>
#include <vector>

namespace gateway::blockchain {
namespace {

namespace beast = boost::beast;
namespace http = beast::http;
namespace net = boost::asio;
namespace ssl = net::ssl;
using tcp = net::ip::tcp;

struct ParsedUrl {
    std::string scheme;
    std::string host;
    std::string port;
    std::string target;
};

ParsedUrl parseUrl(const std::string& url) {
    const auto scheme_end = url.find("://");
    if (scheme_end == std::string::npos || scheme_end == 0) {
        throw std::runtime_error("RPC URL is missing a scheme: " + url);
    }
    ParsedUrl parsed;
    parsed.scheme = url.substr(0, scheme_end);
    std::string rest = url.substr(scheme_end + 3);
    const auto slash = rest.find('/');
    const std::string host_port = slash == std::string::npos ? rest : rest.substr(0, slash);
    parsed.target = slash == std::string::npos ? "/" : rest.substr(slash);
    if (host_port.empty()) {
        throw std::runtime_error("RPC URL is missing a host: " + url);
    }
    const auto colon = host_port.rfind(':');
    if (colon != std::string::npos && host_port.find(':') == colon) {
        parsed.host = host_port.substr(0, colon);
        parsed.port = host_port.substr(colon + 1);
    } else {
        parsed.host = host_port;
    }
    if (parsed.host.empty()) {
        throw std::runtime_error("RPC URL is missing a host: " + url);
    }
    if (parsed.port.empty()) {
        if (parsed.scheme == "https" || parsed.scheme == "wss") {
            parsed.port = "443";
        } else if (parsed.scheme == "http" || parsed.scheme == "ws") {
            parsed.port = "80";
        } else {
            throw std::runtime_error("unsupported RPC scheme: " + parsed.scheme);
        }
    }
    return parsed;
}

class PoolGuard {
public:
    PoolGuard(std::mutex& mutex, std::condition_variable& cv, std::size_t& in_use, std::size_t limit)
        : mutex_(mutex), cv_(cv), in_use_(in_use) {
        std::unique_lock lock(mutex_);
        cv_.wait(lock, [&] { return in_use_ < limit; });
        ++in_use_;
    }

    ~PoolGuard() {
        {
            std::lock_guard lock(mutex_);
            --in_use_;
        }
        cv_.notify_one();
    }

    PoolGuard(const PoolGuard&) = delete;
    PoolGuard& operator=(const PoolGuard&) = delete;

private:
    std::mutex& mutex_;
    std::condition_variable& cv_;
    std::size_t& in_use_;
};

template <typename Stream>
std::string postJson(Stream& stream, const ParsedUrl& url, const std::string& body, bool& keep_alive) {
    http::request<http::string_body> request{http::verb::post, url.target, 11};
    request.set(http::field::host, url.host);
    request.set(http::field::content_type, "application/json");
    request.set(http::field::user_agent, "SynapseGateway");
    request.set(http::field::connection, "keep-alive");
    request.body() = body;
    request.prepare_payload();

    http::write(stream, request);
    beast::flat_buffer buffer;
    http::response<http::string_body> response;
    http::read(stream, buffer, response);
    keep_alive = response.keep_alive();
    if (response.result_int() >= 400) {
        throw std::runtime_error("RPC HTTP status " + std::to_string(response.result_int()));
    }
    return response.body();
}

struct HttpSession {
    net::io_context ioc;
    std::unique_ptr<beast::tcp_stream> stream;
};

struct HttpsSession {
    net::io_context ioc;
    std::unique_ptr<beast::ssl_stream<beast::tcp_stream>> stream;
};

std::unique_ptr<HttpSession> openHttp(const ParsedUrl& url) {
    auto session = std::make_unique<HttpSession>();
    tcp::resolver resolver(session->ioc);
    const auto endpoints = resolver.resolve(url.host, url.port);
    session->stream = std::make_unique<beast::tcp_stream>(session->ioc);
    session->stream->expires_after(std::chrono::seconds(5));
    session->stream->connect(endpoints);
    return session;
}

std::unique_ptr<HttpsSession> openHttps(ssl::context& ssl_context, const ParsedUrl& url) {
    auto session = std::make_unique<HttpsSession>();
    tcp::resolver resolver(session->ioc);
    const auto endpoints = resolver.resolve(url.host, url.port);
    session->stream = std::make_unique<beast::ssl_stream<beast::tcp_stream>>(session->ioc, ssl_context);
    if (!SSL_set_tlsext_host_name(session->stream->native_handle(), url.host.c_str())) {
        throw std::runtime_error("failed to set TLS server name");
    }
    beast::get_lowest_layer(*session->stream).expires_after(std::chrono::seconds(5));
    beast::get_lowest_layer(*session->stream).connect(endpoints);
    session->stream->handshake(ssl::stream_base::client);
    return session;
}

std::string exchangeWebSocket(net::io_context& ioc, const ParsedUrl& url, const std::string& body, bool tls,
                              ssl::context& ssl_context) {
    tcp::resolver resolver(ioc);
    const auto endpoints = resolver.resolve(url.host, url.port);
    auto read_frame = [&](auto& ws) {
        ws.set_option(beast::websocket::stream_base::timeout::suggested(beast::role_type::client));
        ws.handshake(url.host, url.target);
        ws.write(net::buffer(body));
        beast::flat_buffer buffer;
        ws.read(buffer);
        return beast::buffers_to_string(buffer.data());
    };

    if (!tls) {
        beast::websocket::stream<beast::tcp_stream> ws(ioc);
        beast::get_lowest_layer(ws).expires_after(std::chrono::seconds(5));
        beast::get_lowest_layer(ws).connect(endpoints);
        beast::get_lowest_layer(ws).expires_never();
        return read_frame(ws);
    }

    beast::websocket::stream<beast::ssl_stream<beast::tcp_stream>> ws(ioc, ssl_context);
    if (!SSL_set_tlsext_host_name(ws.next_layer().native_handle(), url.host.c_str())) {
        throw std::runtime_error("failed to set TLS server name");
    }
    beast::get_lowest_layer(ws).expires_after(std::chrono::seconds(5));
    beast::get_lowest_layer(ws).connect(endpoints);
    ws.next_layer().handshake(ssl::stream_base::client);
    beast::get_lowest_layer(ws).expires_never();
    return read_frame(ws);
}

nlohmann::json parseResult(const std::string& body) {
    const nlohmann::json parsed = nlohmann::json::parse(body);
    if (parsed.contains("error") && !parsed["error"].is_null()) {
        throw std::runtime_error("RPC error: " + parsed["error"].dump());
    }
    if (!parsed.contains("result")) {
        throw std::runtime_error("RPC response has no result");
    }
    return parsed["result"];
}

}  // namespace

struct HttpRpcClient::Impl {
    std::mutex pool_mutex;
    std::condition_variable pool_cv;
    std::size_t in_use = 0;
    ssl::context ssl_context{ssl::context::tls_client};
    std::mutex idle_mutex;
    std::map<std::string, std::vector<std::unique_ptr<HttpSession>>> http_idle;
    std::map<std::string, std::vector<std::unique_ptr<HttpsSession>>> https_idle;
    bool closed = false;

    Impl() {
        ssl_context.set_default_verify_paths();
        ssl_context.set_verify_mode(ssl::verify_peer);
        SSL_CTX_set_session_cache_mode(ssl_context.native_handle(), SSL_SESS_CACHE_CLIENT);
    }
};

HttpRpcClient::HttpRpcClient(std::size_t pool_size)
    : pool_size_(pool_size == 0 ? 1 : pool_size), impl_(std::make_unique<Impl>()) {}

HttpRpcClient::~HttpRpcClient() {
    close();
}

void HttpRpcClient::close() {
    std::lock_guard lock(impl_->idle_mutex);
    impl_->closed = true;
    impl_->http_idle.clear();
    impl_->https_idle.clear();
}

nlohmann::json HttpRpcClient::call(const std::string& rpc_url,
                                   const std::string& method,
                                   const nlohmann::json& params) {
    const ParsedUrl url = parseUrl(rpc_url);
    nlohmann::json request = {{"jsonrpc", "2.0"}, {"id", 1}, {"method", method}, {"params", params}};
    const std::string payload = request.dump();

    PoolGuard guard(impl_->pool_mutex, impl_->pool_cv, impl_->in_use, pool_size_);
    std::exception_ptr failure;
    for (int attempt = 0; attempt < 2; ++attempt) {
        try {
            std::string body;
            if (url.scheme == "https") {
                std::unique_ptr<HttpsSession> session;
                {
                    std::lock_guard lock(impl_->idle_mutex);
                    if (impl_->closed) {
                        throw std::runtime_error("RPC client is closed");
                    }
                    auto& idle = impl_->https_idle[rpc_url];
                    if (!idle.empty()) {
                        session = std::move(idle.back());
                        idle.pop_back();
                    }
                }
                if (!session) {
                    session = openHttps(impl_->ssl_context, url);
                }
                bool keep_alive = false;
                try {
                    beast::get_lowest_layer(*session->stream).expires_after(std::chrono::seconds(5));
                    body = postJson(*session->stream, url, payload, keep_alive);
                } catch (...) {
                    session.reset();
                    throw;
                }
                if (keep_alive) {
                    std::lock_guard lock(impl_->idle_mutex);
                    if (!impl_->closed) {
                        impl_->https_idle[rpc_url].push_back(std::move(session));
                    }
                }
            } else if (url.scheme == "http") {
                std::unique_ptr<HttpSession> session;
                {
                    std::lock_guard lock(impl_->idle_mutex);
                    if (impl_->closed) {
                        throw std::runtime_error("RPC client is closed");
                    }
                    auto& idle = impl_->http_idle[rpc_url];
                    if (!idle.empty()) {
                        session = std::move(idle.back());
                        idle.pop_back();
                    }
                }
                if (!session) {
                    session = openHttp(url);
                }
                bool keep_alive = false;
                try {
                    session->stream->expires_after(std::chrono::seconds(5));
                    body = postJson(*session->stream, url, payload, keep_alive);
                } catch (...) {
                    session.reset();
                    throw;
                }
                if (keep_alive) {
                    std::lock_guard lock(impl_->idle_mutex);
                    if (!impl_->closed) {
                        impl_->http_idle[rpc_url].push_back(std::move(session));
                    }
                }
            } else if (url.scheme == "ws" || url.scheme == "wss") {
                net::io_context ioc;
                body = exchangeWebSocket(ioc, url, payload, url.scheme == "wss", impl_->ssl_context);
            } else {
                throw std::runtime_error("unsupported RPC scheme: " + url.scheme);
            }
            return parseResult(body);
        } catch (const std::exception&) {
            failure = std::current_exception();
        }
    }
    std::rethrow_exception(failure);
}

}  // namespace gateway::blockchain
