#pragma once

#include <boost/beast/core.hpp>
#include <boost/beast/websocket.hpp>
#include <boost/beast/websocket/ssl.hpp>
#include <boost/asio/ssl.hpp>
#include <boost/asio/strand.hpp>

#include <functional>
#include <string>
#include <string_view>

#include "bookbuilder.hpp"
#include "constants.hpp"

namespace bybit {

namespace beast = boost::beast;
namespace websocket = beast::websocket;
namespace net = boost::asio;
namespace ssl = boost::asio::ssl;
namespace ip = boost::asio::ip;

class Client : public std::enable_shared_from_this<Client> {
public:
    Client(net::io_context& ioc, ssl::context& ctx, int messages, std::move_only_function<void()> on_done);

    void run();

private:
    void on_resolve(beast::error_code ec, ip::tcp::resolver::results_type results);
    void on_connect(beast::error_code ec, ip::tcp::resolver::results_type::endpoint_type ep);
    void on_ssl_handshake(beast::error_code ec);
    void on_handshake(beast::error_code ec);
    void on_write_subscribe(beast::error_code ec, std::size_t bytes_transferred);
    void on_write_ping(beast::error_code ec, std::size_t bytes_transferred);
    void on_read(beast::error_code ec, std::size_t bytes_transferred);
    void on_close(beast::error_code ec);
    void on_error(beast::error_code ec, char const* what);
    void on_ping_timer(beast::error_code ec);

    bool handleMessage(std::string_view message);
    void pingLater();

    ip::tcp::resolver resolver_;
    websocket::stream<ssl::stream<beast::tcp_stream>> ws_;
    std::move_only_function<void()> on_done_;
    boost::asio::steady_timer ping_timer_;
    beast::flat_buffer buffer_;
    std::string topic_;
    std::string subscribe_msg_;
    std::string ping_msg_;
    int num_messages_;

    Book<BYBIT_DEPTH> book_;
    Bookbuilder builder_;
};

} // namespace bybit
