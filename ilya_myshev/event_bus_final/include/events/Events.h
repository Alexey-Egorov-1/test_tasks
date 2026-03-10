#pragma once
#include <string>

enum class FileChangeType
{
    Created,
    Modified,
    Deleted,
    Renamed
};

struct FileChangeEvent {
    FileChangeType change_type;
    std::string file_name;
};

struct MarketTradeEvent {
    int security_id;
    double price;
    int quantity;
};
