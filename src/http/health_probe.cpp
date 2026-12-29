#include "gateway/http/health_probe.h"

#include <boost/asio/connect.hpp>
#include <boost/asio/ip/tcp.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>

#include <chrono>
#include <string>

namespace gateway::http {

int probeLocalPath(std::uint16_t port, const char* path) {
    try {
        namespace beast = boost::beast;
        namespace http = beast::http;
        namespace net = boost::asio;
        using tcp = net::ip::tcp;

        net::io_context ioc;
        tcp::resolver resolver(ioc);
        beast::tcp_stream stream(ioc);
        stream.expires_after(std::chrono::seconds(2));
        stream.connect(resolver.resolve("127.0.0.1", std::to_string(port)));

        http::request<http::empty_body> request{http::verb::get, path, 11};
        request.set(http::field::host, "127.0.0.1");
        request.set(http::field::user_agent, "SynapseGateway-healthcheck");
        http::write(stream, request);

        beast::flat_buffer buffer;
        http::response<http::string_body> response;
        http::read(stream, buffer, response);
        beast::error_code error;
        stream.socket().shutdown(tcp::socket::shutdown_both, error);
        return response.result_int() == 200 ? 0 : 1;
    } catch (const std::exception&) {
        return 1;
    }
}

int probeLocalHealth(std::uint16_t port) {
    return probeLocalPath(port, "/live");
}

}  // namespace gateway::http
