#include "bybit/client.hpp"

#include <iostream>
#include <unistd.h>

static net::io_context* g_ioc = nullptr;

void signalHandler(int signum)
{
    if (g_ioc) {
        g_ioc->stop();
    }
}

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::cerr << "Usage: " << argv[0] << " <number_of_messages>\n";
        return 1;
    }

    net::io_context ioc;
    g_ioc = &ioc;

    signal(SIGINT, signalHandler);
    int messages = std::stoi(argv[1]);

    ssl::context ctx{ssl::context::tlsv12_client};
    ctx.load_verify_file("/opt/homebrew/etc/openssl@3/cert.pem");
    ctx.set_verify_mode(ssl::verify_peer);

    auto client = std::make_shared<bybit::Client>(ioc, ctx, messages);
    client->run();
    ioc.run();
    return 0;
}
