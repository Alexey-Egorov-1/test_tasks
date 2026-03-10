#include "bookbuilder.hpp"

#include <cmath>

namespace bybit {

Bookbuilder::Bookbuilder(Book<200>* _book): book(_book)
{
}

void Bookbuilder::clear()
{
    book->clear();
}

void Bookbuilder::applySnapshot(Side side, const std::vector<std::pair<double, double>>& levels)
{
    // Bybit sends snapshot data already sorted:
    // - Bids (Buy): descending by price (highest first)
    // - Asks (Sell): ascending by price (lowest first)
    // We can directly load them into the book in order
    size_t idx = 0;
    for (const auto& [px, amt] : levels) {
        if (idx >= book->depth()) {
            break;  // Book is full
        }
        auto& lvl = book->level(side, idx);
        lvl.px = px;
        lvl.amt = amt;
        idx++;
    }
}

void Bookbuilder::applyDelta(Side side, double px, double amt, bool remove)
{
    int insertIdx = 0;

    for (auto idx = static_cast<int>(book->depth()) - 1; idx >= 0; idx--) {
        auto& lvl = book->level(side, idx);
        if (lvl.empty()) {
            continue;
        }
        // +1 if existing level better than 'px', 0 if same, -1 if existing level is worse than 'px'
        int px_cmp = (side == Side::Buy) ? pxCmp(lvl.px, px) : pxCmp(px, lvl.px);

        if (px_cmp == 0) { // existing level is at price 'px'; shuffle the rest of the book up (and clear out last level)
            lvl.px = px;
            lvl.amt = amt;
            if (remove) {
                book->deleteLevel(side, idx);
            }
            return;
        } else if (px_cmp > 0) { // existing level is better than 'px': therefore there is no existing level *at* price 'px'
            insertIdx = idx + 1;
            break;
        } else { // existing level is worse than 'px', so inspect the next one
            continue;
        }
    }

    if (!remove && insertIdx < book->depth()) {
        book->insertLevel(side, insertIdx, px, amt);
    }
}

} // namespace bybit
