#include "client.hpp"

#include <nlohmann/json.hpp>

#include <iostream>
#include <memory>
#include <string>
#include <print>

using json = nlohmann::json;

namespace bybit {

Client::Client(net::io_context& ioc, ssl::context& ctx, int messages):
    resolver_(net::make_strand(ioc)),
    ws_(net::make_strand(ioc), ctx),
    ping_timer_(net::make_strand(ioc), boost::asio::chrono::seconds(20)),
    num_messages_(messages)
{
    topic_ = "orderbook." + std::to_string(BYBIT_DEPTH) + ".BTCUSDT";
    subscribe_msg_ = R"({"op": "subscribe", "args": [")" + topic_ + R"("]})";
    ping_msg_ = R"({"op": "ping"})";
    builder_ = std::make_unique<Bookbuilder>(&book_);
}

Client::~Client() = default;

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

    ping_timer_.expires_after(boost::asio::chrono::seconds(20));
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
        if (ec == net::error::operation_aborted) {
            return;  // Normal cancellation during shutdown
        }
        return on_error(ec, "ping_timer");
    }

    ws_.async_write(net::buffer(ping_msg_), beast::bind_front_handler(
                &Client::on_write_ping,
                this));
}

void Client::on_write_ping(beast::error_code ec, std::size_t bytes_transferred)
{
    if (ec) {
        if (ec == net::error::operation_aborted) {
            return;  // Normal cancellation during shutdown
        }
        return on_error(ec, "write_ping");
    }

    ping_timer_.expires_after(boost::asio::chrono::seconds(20));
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
    buffer_.consume(buffer_.size());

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

void Client::handleMessage(const std::string& message)
{
    // Parse multiple JSON objects that may be concatenated in the message
    size_t pos = 0;
    while (pos < message.length()) {
        // Skip whitespace
        while (pos < message.length() && std::isspace(message[pos])) {
            pos++;
        }

        if (pos >= message.length()) {
            break;
        }

        // Find the end of this JSON object by counting braces
        int brace_count = 0;
        size_t start = pos;
        bool in_string = false;
        bool escape = false;

        while (pos < message.length()) {
            char c = message[pos];

            if (escape) {
                escape = false;
            } else if (c == '\\' && in_string) {
                escape = true;
            } else if (c == '"') {
                in_string = !in_string;
            } else if (!in_string) {
                if (c == '{') {
                    brace_count++;
                } else if (c == '}') {
                    brace_count--;
                    if (brace_count == 0) {
                        pos++;
                        break;
                    }
                }
            }
            pos++;
        }

        // Extract and parse this JSON object
        std::string json_str = message.substr(start, pos - start);

        try {
            auto js = json::parse(json_str);

            // Process this JSON object
            if (!js.contains("topic")) {
                std::cerr << "Filtered: Message without topic (likely subscription confirmation or ping)\n";
                std::cerr << "  Content: " << js.dump() << "\n";
                continue;
            }
            if (js["topic"] != topic_) {
                std::cerr << "Filtered: Topic mismatch (expected: " << topic_ << ", got: " << js["topic"] << ")\n";
                continue;
            }

            std::string msg_type = js["type"];

            if (msg_type == "snapshot") {
                // Snapshot: reset the orderbook and load all levels
                builder_->clear();

                // Parse and load bids (buy orders)
                std::vector<std::pair<double, double>> bids;
                for (auto& kv: js["data"]["b"]) {
                    double px = std::stod(kv[0].get<nlohmann::json::string_t>());
                    double amt = std::stod(kv[1].get<nlohmann::json::string_t>());
                    bids.emplace_back(px, amt);
                }
                builder_->applySnapshot(Side::Buy, bids);

                // Parse and load asks (sell orders)
                std::vector<std::pair<double, double>> asks;
                for (auto& kv: js["data"]["a"]) {
                    double px = std::stod(kv[0].get<nlohmann::json::string_t>());
                    double amt = std::stod(kv[1].get<nlohmann::json::string_t>());
                    asks.emplace_back(px, amt);
                }
                builder_->applySnapshot(Side::Sell, asks);

            } else if (msg_type == "delta") {
                // Delta: apply updates to existing orderbook
                // "b" = bids (buy orders), "a" = asks (sell orders)
                for (auto& kv: js["data"]["b"]) {
                    double px = std::stod(kv[0].get<nlohmann::json::string_t>());
                    double amt = std::stod(kv[1].get<nlohmann::json::string_t>());
                    builder_->applyDelta(Side::Buy, px, amt, amt == 0);
                }

                for (auto& kv: js["data"]["a"]) {
                    double px = std::stod(kv[0].get<nlohmann::json::string_t>());
                    double amt = std::stod(kv[1].get<nlohmann::json::string_t>());
                    builder_->applyDelta(Side::Sell, px, amt, amt == 0);
                }
            }

            std::print("{} ({}) | {} ({})\n", book_.level(Side::Buy, 0).px, book_.level(Side::Buy, 0).amt,
                    book_.level(Side::Sell, 0).px, book_.level(Side::Sell, 0).amt);
        } catch (const json::exception& e) {
            std::cerr << "JSON parse error: " << e.what() << "\n";
            break;
        } catch (const std::invalid_argument& e) {
            std::cerr << "Invalid number format in message: " << e.what() << "\n";
            break;
        } catch (const std::out_of_range& e) {
            std::cerr << "Number out of range in message: " << e.what() << "\n";
            break;
        }
    }
}

} // namespace bybit
