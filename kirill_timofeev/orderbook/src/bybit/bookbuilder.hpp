#pragma once

#include "book.hpp"
#include <vector>
#include <utility>

namespace bybit {

/* Implements orderbook building from snapshot and delta messages. From Bybit documentation:
 * To apply delta updates:
 * If you receive an amount that is 0, delete the entry
 * If you receive an amount that does not exist, insert it
 * If the entry exists, you simply update the value
 */
class Bookbuilder {
public:
    Bookbuilder(Book<200>* _book);

    void clear();
    void applySnapshot(Side side, const std::vector<std::pair<double, double>>& levels);
    void applyDelta(Side side, double px, double amt, bool remove);

private:
    static inline int pxCmp(double left, double right)
    {
        // Use epsilon comparison for floating point numbers
        constexpr double epsilon = 1e-9;
        double diff = left - right;

        if (diff > epsilon) {
            return 1;
        } else if (diff < -epsilon) {
            return -1;
        } else {
            return 0;
        }
    }

    Book<200>* book;
};

} // namespace bybit
