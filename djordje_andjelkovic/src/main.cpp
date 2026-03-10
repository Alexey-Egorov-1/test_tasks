#include "bybit/client.hpp"
#include <thread>

#include <unistd.h>

net::io_context ioc;

void signalHandler(int signum)
{
    ioc.stop();
}

// main should return int
int main(int argc, char** argv)
{
    signal(SIGINT, signalHandler);
    int messages = std::stoi(argv[1]);

    ssl::context ctx{ssl::context::tlsv12_client};
    ctx.set_verify_mode(ssl::verify_none);

    // so client stays alive after run is done
    auto client = std::make_shared<bybit::Client>(ioc, ctx, messages);
    client->run();
    ioc.run();

    return 0;
}

/*
If the program is run without an argument (argc < 2), argv[1] is invalid then undefined behavior.
std::stoi(argv[1]) may also throw and is unchecked.
Prefer creating io_context inside main
*/