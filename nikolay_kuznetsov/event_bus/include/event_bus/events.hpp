#pragma once

#include <string>
namespace event_bus {

struct FileChangeEvent {
  std::string change_type;
  std::string file_name;
};

struct MarketTradeEvent {
  std::size_t security_id;
  int price;
  std::size_t quantity;
};
} // namespace event_bus