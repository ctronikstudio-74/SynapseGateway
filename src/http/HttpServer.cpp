#define _CRT_SECURE_NO_WARNINGS

#include "gateway/http/HttpServer.h"

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#include <drogon/drogon.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <atomic>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <coroutine>
#include <deque>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

namespace gateway::http {
namespace {

std::atomic<HttpServer*> active_server{nullptr};

void onPosixSignal(int) {
    if (HttpServer* server = active_server.load()) {
        server->notifySignal();
    }
}

#ifdef _WIN32
BOOL WINAPI onConsoleSignal(DWORD type) {
    if (type == CTRL_C_EVENT || type == CTRL_BREAK_EVENT || type == CTRL_CLOSE_EVENT || type == CTRL_SHUTDOWN_EVENT) {
        if (HttpServer* server = active_server.load()) {
            server->notifySignal();
        }
        return TRUE;
    }
    return FALSE;
}
#endif

drogon::HttpResponsePtr toResponse(const gateway::core::GatewayResponse& result) {
    auto response = drogon::HttpResponse::newHttpResponse();
    response->setStatusCode(static_cast<drogon::HttpStatusCode>(result.status));
    response->setBody(result.body);
    if (!result.content_type.empty()) {
        response->setContentTypeString(result.content_type);
    }
    for (const auto& header : result.headers) {
        if (header.name.size() == 12) {
            bool content_type = true;
            const char expected[] = "content-type";
            for (std::size_t index = 0; index < 12; ++index) {
                const auto character = static_cast<unsigned char>(header.name[index]);
                if (std::tolower(character) != static_cast<unsigned char>(expected[index])) {
                    content_type = false;
                    break;
                }
            }
            if (content_type) {
                continue;
            }
        }
        response->addHeader(header.name, header.value);
    }
    return response;
}

class WorkPool {
public:
    explicit WorkPool(std::size_t threads) {
        const std::size_t count = threads == 0 ? 1 : threads;
        workers_.reserve(count);
        for (std::size_t index = 0; index < count; ++index) {
            workers_.emplace_back([this] { run(); });
        }
    }

    ~WorkPool() {
        {
            std::lock_guard lock(mutex_);
            stop_ = true;
        }
        cv_.notify_all();
        for (std::thread& worker : workers_) {
            if (worker.joinable()) {
                worker.join();
            }
        }
    }

    void post(std::function<void()> work) {
        {
            std::lock_guard lock(mutex_);
            queue_.push_back(std::move(work));
        }
        cv_.notify_one();
    }

private:
    void run() {
        while (true) {
            std::function<void()> work;
            {
                std::unique_lock lock(mutex_);
                cv_.wait(lock, [this] { return stop_ || !queue_.empty(); });
                if (stop_ && queue_.empty()) {
                    return;
                }
                work = std::move(queue_.front());
                queue_.pop_front();
            }
            work();
        }
    }

    std::mutex mutex_;
    std::condition_variable cv_;
    std::deque<std::function<void()>> queue_;
    std::vector<std::thread> workers_;
    bool stop_ = false;
};

struct HandleAwaiter : drogon::CallbackAwaiter<drogon::HttpResponsePtr> {
    WorkPool* pool = nullptr;
    std::function<drogon::HttpResponsePtr()> work;

    void await_suspend(std::coroutine_handle<> handle) {
        pool->post([this, handle]() {
            try {
                setValue(work());
            } catch (...) {
                setException(std::current_exception());
            }
            handle.resume();
        });
    }
};

std::uint32_t resolveThreads(std::uint32_t threads_in) {
    if (threads_in >= 2) {
        return threads_in;
    }
    const unsigned detected = std::thread::hardware_concurrency();
    if (threads_in == 1) {
        return 2;
    }
    return detected < 2 ? 2 : detected;
}

}  // namespace

struct HttpServer::Impl {
    gateway::core::GatewayRouter& router;
    std::string listen_address;
    std::uint16_t port = 0;
    std::uint32_t threads = 2;
    std::string tls_cert;
    std::string tls_key;
    WorkPool workers;
    std::atomic<bool> signal_stop{false};
    std::atomic<bool> stopping{false};

    Impl(gateway::core::GatewayRouter& router_in, std::string address, std::uint16_t port_in, std::uint32_t threads_in)
        : router(router_in)
        , listen_address(std::move(address))
        , port(port_in)
        , threads(resolveThreads(threads_in))
        , workers(threads) {}

    Impl(gateway::core::GatewayRouter& router_in, gateway::core::ServerConfig server)
        : router(router_in)
        , listen_address(std::move(server.listen_address))
        , port(server.listen_port)
        , threads(resolveThreads(server.thread_pool_size))
        , tls_cert(std::move(server.tls_cert))
        , tls_key(std::move(server.tls_key))
        , workers(threads) {}

    drogon::Task<drogon::HttpResponsePtr> handleRequest(drogon::HttpRequestPtr request) {
        gateway::core::ForwardRequest incoming;
        incoming.method = request->methodString();
        incoming.target = request->path();
        if (!request->query().empty()) {
            incoming.target.push_back('?');
            incoming.target += request->query();
        }
        incoming.body = std::string(request->getBody());
        for (const auto& header : request->headers()) {
            incoming.headers.push_back(gateway::core::HttpHeader{header.first, header.second});
        }
        HandleAwaiter awaiter;
        awaiter.pool = &workers;
        awaiter.work = [this, incoming = std::move(incoming)]() mutable {
            return toResponse(router.handle(incoming));
        };
        co_return co_await awaiter;
    }
};

HttpServer::HttpServer(gateway::core::GatewayRouter& router,
                       std::string listen_address,
                       std::uint16_t port,
                       std::uint32_t threads)
    : impl_(std::unique_ptr<Impl>(new Impl(router, std::move(listen_address), port, threads))) {}

HttpServer::HttpServer(gateway::core::GatewayRouter& router, gateway::core::ServerConfig server)
    : impl_(std::unique_ptr<Impl>(new Impl(router, std::move(server)))) {}

HttpServer::~HttpServer() {
    if (active_server.load() == this) {
        active_server.store(nullptr);
    }
}

void HttpServer::notifySignal() {
    impl_->signal_stop.store(true);
}

void HttpServer::requestStop() {
    if (impl_->stopping.exchange(true)) {
        return;
    }
    impl_->router.shutdown(std::chrono::seconds{30});
    drogon::app().quit();
}

void HttpServer::run() {
    active_server.store(this);
    std::signal(SIGTERM, onPosixSignal);
    std::signal(SIGINT, onPosixSignal);
#ifdef _WIN32
    SetConsoleCtrlHandler(onConsoleSignal, TRUE);
#endif

    auto& app = drogon::app();
    app.setThreadNum(impl_->threads);
    const bool tls = !impl_->tls_cert.empty() && !impl_->tls_key.empty();
    app.addListener(impl_->listen_address, impl_->port, tls, impl_->tls_cert, impl_->tls_key);
    app.registerBeginningAdvice([this] {
        drogon::app().getLoop()->runEvery(0.2, [this] {
            if (impl_->signal_stop.exchange(false)) {
                requestStop();
            }
        });
    });
    app.registerHandlerViaRegex(
        ".*",
        [this](drogon::HttpRequestPtr request) -> drogon::Task<drogon::HttpResponsePtr> {
            co_return co_await impl_->handleRequest(std::move(request));
        });
    app.run();
    if (active_server.load() == this) {
        active_server.store(nullptr);
    }
}

void HttpServer::reloadListen(const gateway::core::ServerConfig& server) {
    if (server.listen_port == impl_->port && server.listen_address == impl_->listen_address) {
        impl_->tls_cert = server.tls_cert;
        impl_->tls_key = server.tls_key;
        return;
    }
    const bool tls = !server.tls_cert.empty() && !server.tls_key.empty();
    drogon::app().addListener(server.listen_address, server.listen_port, tls, server.tls_cert, server.tls_key);
    impl_->listen_address = server.listen_address;
    impl_->port = server.listen_port;
    impl_->tls_cert = server.tls_cert;
    impl_->tls_key = server.tls_key;
}

}  // namespace gateway::http
