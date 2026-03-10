#include "client.hpp"

#include <nlohmann/json.hpp>

#include <cstdlib>
#include <string>
#include <format>
#include <print>

using json = nlohmann::json;

namespace bybit {

Client::Client(net::io_context& ioc, ssl::context& ctx, int messages, std::move_only_function<void()> on_done):
    resolver_(net::make_strand(ioc)),
    ws_(net::make_strand(ioc), ctx),
    on_done_(std::move(on_done)),
    ping_timer_(net::make_strand(ioc)),
    topic_(std::format("orderbook.{}.BTCUSDT", BYBIT_DEPTH)),
    subscribe_msg_(std::format(R"({{"op": "subscribe", "args": ["{}"]}})", topic_)),
    ping_msg_(R"({"op":"ping"})"),
    num_messages_(messages),
    builder_(&book_)
{
}

void Client::run()
{
    if (!SSL_set_tlsext_host_name(ws_.next_layer().native_handle(), BYBIT_HOST.data())) {
        const beast::error_code ec{static_cast<int>(::ERR_get_error()), net::error::get_ssl_category()};
        std::println(stderr, "{}", ec.message());
        return;
    }

    ws_.next_layer().set_verify_callback(ssl::host_name_verification(std::string(BYBIT_HOST)));

    resolver_.async_resolve(BYBIT_HOST, BYBIT_PORT, beast::bind_front_handler(
                &Client::on_resolve,
                shared_from_this()));
}

void Client::on_error(beast::error_code ec, char const* what)
{
    std::println(stderr, "{}: {}", what, ec.message());
}

void Client::on_resolve(beast::error_code ec, ip::tcp::resolver::results_type results)
{
    if (ec) {
        on_error(ec, "resolve");
        return;
    }

    beast::get_lowest_layer(ws_).expires_after(std::chrono::seconds(30));

    beast::get_lowest_layer(ws_).async_connect(results, beast::bind_front_handler(
                &Client::on_connect,
                shared_from_this()));
}

void Client::on_connect(beast::error_code ec, [[maybe_unused]] ip::tcp::resolver::results_type::endpoint_type ep)
{
    if (ec) {
        on_error(ec, "connect");
        return;
    }

    beast::get_lowest_layer(ws_).expires_after(std::chrono::seconds(30));

    ws_.next_layer().async_handshake(ssl::stream_base::client, beast::bind_front_handler(
                &Client::on_ssl_handshake,
                shared_from_this()));
}

void Client::on_ssl_handshake(beast::error_code ec)
{
    if (ec) {
        on_error(ec, "ssl_handshake");
        return;
    }

    beast::get_lowest_layer(ws_).expires_never();

    ws_.set_option(websocket::stream_base::timeout::suggested(beast::role_type::client));

    ws_.async_handshake(BYBIT_HOST, BYBIT_ENDPOINT, beast::bind_front_handler(
                &Client::on_handshake,
                shared_from_this()));
}

void Client::on_handshake(beast::error_code ec)
{
    if (ec) {
        on_error(ec, "handshake");
        return;
    }

    ws_.async_write(net::buffer(subscribe_msg_), beast::bind_front_handler(
                &Client::on_write_subscribe,
                shared_from_this()));
}

void Client::on_write_subscribe(beast::error_code ec, [[maybe_unused]] std::size_t bytes_transferred)
{
    if (ec) {
        on_error(ec, "write_subscribe");
        return;
    }

    pingLater();

    ws_.async_read(buffer_, beast::bind_front_handler(
                &Client::on_read,
                shared_from_this()));
}

void Client::on_ping_timer(beast::error_code ec)
{
    if (ec) {
        if (ec != net::error::operation_aborted){
            on_error(ec, "ping_timer");
        }
        return;
    }

    ws_.async_write(net::buffer(ping_msg_), beast::bind_front_handler(
                &Client::on_write_ping,
                shared_from_this()));
}

void Client::on_write_ping(beast::error_code ec, [[maybe_unused]] std::size_t bytes_transferred)
{
    if (ec) {
        if (ec != net::error::operation_aborted){
            on_error(ec, "write_ping");
        }
        return;
    }

    pingLater();
}

void Client::on_read(beast::error_code ec, [[maybe_unused]] std::size_t bytes_transferred)
{
    if (ec) {
        on_error(ec, "read");
        return;
    }

    const std::string message = beast::buffers_to_string(buffer_.data());
    buffer_.consume(buffer_.size());

    if(handleMessage(message)){
        num_messages_--;
    }

    if (num_messages_ > 0) {
        ws_.async_read(buffer_, beast::bind_front_handler(
                    &Client::on_read,
                    shared_from_this()));
    } else {
        ping_timer_.cancel();
        ws_.async_close(websocket::close_code::normal, beast::bind_front_handler(
                    &Client::on_close,
                    shared_from_this()));
    }
}

void Client::on_close(beast::error_code ec)
{
    if (ec) {
        on_error(ec, "close");
    }

    on_done_();
}

bool Client::handleMessage(std::string_view message)
{
    auto js = json::parse(message);
    if (!js.contains("topic")) {
        return false;
    }

    if (js["topic"] != topic_) {
        return false;
    }

    for (auto& kv: js["data"]["a"]) {
        const double px = std::stod(kv[0].get<nlohmann::json::string_t>());
        const double amt = std::stod(kv[1].get<nlohmann::json::string_t>());
        builder_.applyDelta(Side::Sell, px, amt);
    }

    for (auto& kv: js["data"]["b"]) {
        const double px = std::stod(kv[0].get<nlohmann::json::string_t>());
        const double amt = std::stod(kv[1].get<nlohmann::json::string_t>());
        builder_.applyDelta(Side::Buy, px, amt);
    }

    const PriceLevel bestBid = book_.level(Side::Buy, 0);
    const PriceLevel bestAsk = book_.level(Side::Sell, 0);
    std::println("{} ({}) | {} ({})", bestBid.px, bestBid.amt, bestAsk.px, bestAsk.amt);

    return true;
}

void Client::pingLater()
{
    ping_timer_.expires_after(boost::asio::chrono::seconds(20));
    ping_timer_.async_wait(beast::bind_front_handler(
                &Client::on_ping_timer,
                shared_from_this()));
}

} // namespace bybit
