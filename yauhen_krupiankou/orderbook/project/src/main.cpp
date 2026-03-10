#include "bybit/client.hpp"
#include <print>

#include <boost/asio/signal_set.hpp>

int main(int argc, char** argv)
{
    namespace net = boost::asio;
    namespace ssl = boost::asio::ssl;

    if (argc != 2) {
        std::println(stderr, "Usage: {} <number_of_messages>", argv[0]);
        return 1;
    }

    net::io_context ioc;

    net::signal_set signals(ioc, SIGINT, SIGTERM);
    signals.async_wait([&]([[maybe_unused]] boost::system::error_code ec, [[maybe_unused]] int signo) {
        ioc.stop();
    });

    auto on_done = [&] {
        ioc.stop();
    };

    const int messages = std::stoi(argv[1]);

    ssl::context ctx{ssl::context::tlsv12_client};
    ctx.set_verify_mode(ssl::verify_none);

    std::make_shared<bybit::Client>(ioc, ctx, messages, std::move(on_done))->run();
    ioc.run();
}
