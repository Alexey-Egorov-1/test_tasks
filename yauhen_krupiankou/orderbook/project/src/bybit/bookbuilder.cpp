#include "bookbuilder.hpp"

namespace bybit {

Bookbuilder::Bookbuilder(Book<BYBIT_DEPTH>* _book): book(_book)
{
}

void Bookbuilder::clear()
{
    book->clear();
}

void Bookbuilder::applyDelta(Side side, double px, double amt)
{
    const auto [found, index] = findLevelIndex(side, px);

    if (index >= book->depth()) {
        return;
    }

    if (found && amt != 0) {
        book->level(side, index).amt = amt;
        return;
    }

    if (found && amt == 0) {
        book->deleteLevel(side, index);
        return;
    }

    if (!found && amt != 0) {
        book->insertLevel(side, index, px, amt);
        return;
    }
}

std::pair<bool, std::size_t> Bookbuilder::findLevelIndex(Side side, double px)
{
    const auto begin = book->begin(side);
    const auto end = book->end(side);
    const PriceLevel level{px, 0};
    const auto pos = std::lower_bound(begin, end, level,
        [side](const PriceLevel& a, const PriceLevel& b) {
            if (a.empty()) {
                return false;
            }

            if (b.empty()) {
                return true;
            }

            if (side == Side::Buy) {
                return a.px > b.px;
            }

            return a.px < b.px;
        });

    const std::size_t index = static_cast<std::size_t>(std::distance(begin, pos));
    const bool found = (pos != end && pos->px == px);

    return {found, index};
}

} // namespace bybit

