#pragma once

#include "book.hpp"
#include "constants.hpp"

namespace bybit {

/* Implements orderbook building from snapshot and delta messages. From Bybit documentation:
 * To apply delta updates:
 * If you receive an amount that is 0, delete the entry
 * If you receive an amount that does not exist, insert it
 * If the entry exists, you simply update the value
 */
class Bookbuilder {
public:
    explicit Bookbuilder(Book<BYBIT_DEPTH>* _book);

    void clear();
    void applyDelta(Side side, double px, double amt);

private:
    std::pair<bool, std::size_t> findLevelIndex(Side side, double px);
    Book<BYBIT_DEPTH>* book;
};

} // namespace bybit
