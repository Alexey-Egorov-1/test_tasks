#pragma once

#include "book.hpp"

namespace bybit {

/* Implements orderbook building from snapshot and delta messages. From Bybit documentation:
 * To apply delta updates:
 * If you receive an amount that is 0, delete the entry
 * If you receive an amount that does not exist, insert it
 * If the entry exists, you simply update the value
 */
class Bookbuilder {
public:
// we probably want to use BYBIT_DEPTH constant here instead of hardcoded 200
    Bookbuilder(Book<200>* _book);

    void clear();
    void applyDelta(Side side, double px, double amt, bool remove);

private:
    static inline int pxCmp(double left, double right)
    {
        if (left > right) {
            return 1;
        } else if (left == right) {
            return 0;
        } else {
            return -1;
        }
    }

    //maybe better ref as we will not own
    Book<200>* book;
};

} // namespace bybit
