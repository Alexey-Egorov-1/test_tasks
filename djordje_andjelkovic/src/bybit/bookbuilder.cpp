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

void Bookbuilder::applyDelta(Side side, double px, double amt, bool remove)
{
    int insertIdx = 0;

    //auto is size_t, so we better change it to int, so we dont do unsigned underflow in for loop
    for (int idx = book->depth() - 1; idx >= 0; idx--) {
        auto& lvl = book->level(side, idx);
        if (lvl.empty()) {
            continue;
        }
        // +1 if existing level better than 'px', 0 if same, -1 if existing level is worse than 'px'
        int px_cmp = (side == Side::Buy) ? pxCmp(lvl.px, px) : pxCmp(px, lvl.px);

        // int cmp = pxCmp(lvl.px, px);  // compare normally
        // int px_cmp = (side == Side::Buy) ? (cmp > 0) : (cmp < 0);
        // this would be more readable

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
        // check if it keeps them sorted
        book->insertLevel(side, insertIdx, px, amt);
    }
}

} // namespace bybit
