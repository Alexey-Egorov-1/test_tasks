#include "client.hpp"

#include <nlohmann/json.hpp>

#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <format>
#include <print>

using json = nlohmann::json;

namespace bybit {

Client::Client(net::io_context& ioc, ssl::context& ctx, int messages):
    resolver_(net::make_strand(ioc)),
    ws_(net::make_strand(ioc), ctx),
    ping_timer_(net::make_strand(ioc), boost::asio::chrono::minutes(1)),
    num_messages_(messages)
{
   // clang does not support std print and format, so I used stringstream instead of fmt
    std::ostringstream topic_ss;
    topic_ss << "orderbook." << BYBIT_DEPTH << ".BTCUSDT";
    topic_ = topic_ss.str();

    std::ostringstream msg_ss;
    msg_ss << "{\"op\": \"subscribe\", \"args\": [\"" << topic_ << "\"]}";
    subscribe_msg_ = msg_ss.str();
    builder_ = new Bookbuilder(&book_);
}

Client::~Client()
{
    delete builder_;
}

void Client::run()
{
    if (!SSL_set_tlsext_host_name(ws_.next_layer().native_handle(), BYBIT_HOST)) {
        beast::error_code ec{static_cast<int>(::ERR_get_error()), net::error::get_ssl_category()};
        std::cerr << ec.message() << "\n";
        return;
    }

    ws_.next_layer().set_verify_callback(ssl::host_name_verification(BYBIT_HOST));

    resolver_.async_resolve(BYBIT_HOST, BYBIT_PORT, beast::bind_front_handler(
                &Client::on_resolve,
                this));
}

void Client::on_error(beast::error_code ec, char const* what)
{
    std::cerr << what << ": " << ec.message() << "\n";
}

void Client::on_resolve(beast::error_code ec, tcp::resolver::results_type results)
{
    if (ec) {
        return on_error(ec, "resolve");
    }

    beast::get_lowest_layer(ws_).expires_after(std::chrono::seconds(30));

    beast::get_lowest_layer(ws_).async_connect(results, beast::bind_front_handler(
                &Client::on_connect,
                this));
}

void Client::on_connect(beast::error_code ec, tcp::resolver::results_type::endpoint_type ep)
{
    if (ec) {
        return on_error(ec, "connect");
    }

    beast::get_lowest_layer(ws_).expires_after(std::chrono::seconds(30));
 
    ws_.next_layer().async_handshake(ssl::stream_base::client, beast::bind_front_handler(
                &Client::on_ssl_handshake,
                this));
}

void Client::on_ssl_handshake(beast::error_code ec)
{
    if (ec) {
        return on_error(ec, "ssl_handshake");
    }

    beast::get_lowest_layer(ws_).expires_never();

    ws_.set_option(websocket::stream_base::timeout::suggested(beast::role_type::client));

    ws_.async_handshake(BYBIT_HOST, BYBIT_ENDPOINT, beast::bind_front_handler(
                &Client::on_handshake,
                this));
}

void Client::on_handshake(beast::error_code ec)
{
    if (ec) {
        return on_error(ec, "handshake");
    }

    ws_.async_write(net::buffer(subscribe_msg_), beast::bind_front_handler(
                &Client::on_write_subscribe,
                this));
}

void Client::on_write_subscribe(beast::error_code ec, std::size_t bytes_transferred)
{
    if (ec) {
        return on_error(ec, "write_subscribe");
    }

    ping_timer_.async_wait(beast::bind_front_handler(
                &Client::on_ping_timer,
                this));

    ws_.async_read(buffer_, beast::bind_front_handler(
                &Client::on_read,
                this));
}

void Client::on_ping_timer(beast::error_code ec)
{
    if (ec) {
        return on_error(ec, "ping_timer");
    }

    ws_.async_write(net::buffer(subscribe_msg_), beast::bind_front_handler(
                &Client::on_write_ping,
                this));
}

void Client::on_write_ping(beast::error_code ec, std::size_t bytes_transferred)
{
    if (ec) {
        return on_error(ec, "write_ping");
    }

    ping_timer_.async_wait(beast::bind_front_handler(
                &Client::on_ping_timer,
                this));
}

void Client::on_read(beast::error_code ec, std::size_t bytes_transferred)
{
    if (ec) {
        return on_error(ec, "read");
    }

    std::string message = beast::buffers_to_string(buffer_.data());
    buffer_.consume(buffer_.size()); // clear the buffer

    handleMessage(message);

    num_messages_--;
    if (num_messages_ > 0) {
        ws_.async_read(buffer_, beast::bind_front_handler(
                    &Client::on_read,
                    this));
    } else {
        ws_.async_close(websocket::close_code::normal, beast::bind_front_handler(
                    &Client::on_close,
                    this));
    }
}

void Client::on_close(beast::error_code ec)
{
    if (ec) {
        return on_error(ec, "close");
    }
}

void Client::handleMessage(std::string message)
{
    std::cout << "[ RAW] " << message << "\n";
    auto js = json::parse(message);
    if (!js.contains("topic"))
        return;
    if (js["topic"] != topic_)
        return;

    for (auto& kv: js["data"]["a"]) {
        double px = std::stod(kv[0].get<nlohmann::json::string_t>());
        double amt = std::stod(kv[1].get<nlohmann::json::string_t>());
        builder_->applyDelta(Side::Buy, px, amt, amt == 0); // looks like reversed as ask is a sell
    }

    for (auto& kv: js["data"]["b"]) {
        double px = std::stod(kv[0].get<nlohmann::json::string_t>());
        double amt = std::stod(kv[1].get<nlohmann::json::string_t>());
        builder_->applyDelta(Side::Sell, px, amt, amt == 0);  //and bid is a buy
    }
    // in clang std::print is not supported yet, it was easier for me just to transform to cout
    std::cout 
    << book_.level(Side::Buy, 0).px << " (" 
    << book_.level(Side::Buy, 0).amt << ") | "
    << book_.level(Side::Sell, 0).px << " (" 
    << book_.level(Side::Sell, 0).amt << ")\n";
}

} // namespace bybit

/*
Bybit orderbook channels usually deliver an initial snapshot then incremental deltas. 
handleMessage assumes deltas only, 
and applies whatever’s in data["a"]/["b"] without first having a base snapshot or sequence control 

*/