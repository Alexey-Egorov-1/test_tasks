#pragma once

#include <boost/beast/core.hpp>
#include <boost/beast/websocket.hpp>
#include <boost/beast/websocket/ssl.hpp>
#include <boost/asio/ssl.hpp>
#include <boost/asio/strand.hpp>

#include <string>

#include "bookbuilder.hpp"
#include "constants.hpp"

namespace beast = boost::beast;
namespace http = beast::http;
namespace websocket = beast::websocket;
namespace net = boost::asio;
namespace ssl = boost::asio::ssl;
using namespace boost::asio::ip;

namespace bybit {

class Client {
public:
    Client(net::io_context& ioc, ssl::context& ctx, int messages);
    ~Client();

    void run();

private:
    void on_resolve(beast::error_code ec, tcp::resolver::results_type results);
    void on_connect(beast::error_code ec, tcp::resolver::results_type::endpoint_type ep);
    void on_ssl_handshake(beast::error_code ec);
    void on_handshake(beast::error_code ec);
    void on_write_subscribe(beast::error_code ec, std::size_t bytes_transferred);
    void on_write_ping(beast::error_code ec, std::size_t bytes_transferred);
    void on_read(beast::error_code ec, std::size_t bytes_transferred);
    void on_close(beast::error_code ec);
    void on_error(beast::error_code ec, char const* what);
    void on_ping_timer(beast::error_code ec);

    void handleMessage(std::string message);

private:
    tcp::resolver resolver_;
    websocket::stream<ssl::stream<beast::tcp_stream>> ws_;
    boost::asio::steady_timer ping_timer_;
    beast::flat_buffer buffer_;
    std::string topic_;
    std::string subscribe_msg_;
    int num_messages_;

    Book<BYBIT_DEPTH> book_;

    //We have a Raw pointer for builder_, its better to put it unique for example.
    Bookbuilder* builder_;
};

} // namespace bybit
