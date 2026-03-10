#pragma once

#include <array>
#include <limits>
#include <cstring>

#include <cmath>

enum class Side {
    Buy = 0,
    Sell = 1
};

struct PriceLevel {
    double px = std::numeric_limits<double>::quiet_NaN();
    double amt = 0;

    void clear()
    {
        px = std::numeric_limits<double>::quiet_NaN();
        amt = 0;
    }

    bool empty() const
    {
        return std::isnan(px);
    }
};

// Represents level 2 orderbook (orderbook with aggregated price levels)
// You can learn more about ie here: https://academy.binance.com/en/articles/what-is-an-order-book-and-how-does-it-work
template<size_t MAX_NUM_LEVELS>
class Book {
public:
    auto begin(this auto&& self, Side side)
    {
        return side == Side::Buy ? self.bidLevelsArr.begin() : self.askLevelsArr.begin();
    }

    auto end(this auto&& self, Side side)
    {
        return side == Side::Buy ? self.bidLevelsArr.end() : self.askLevelsArr.end();
    }

    constexpr void clear()
    {
        for (auto& level : bidLevelsArr) {
            level.clear();
        }

        for (auto& level : askLevelsArr) {
            level.clear();
        }
    }

    constexpr size_t depth() const
    {
        return MAX_NUM_LEVELS;
    }

    PriceLevel& level(Side side, size_t l)
    {
        return side == Side::Buy ? bidLevelsArr[l] : askLevelsArr[l];
    }

    void deleteLevel(Side side, size_t lvlIdx)
    {
        shiftLevels(side, lvlIdx + 1, lvlIdx, depth() - lvlIdx - 1);
        auto& last_level = level(side, depth() - 1);
        last_level.clear();
    }

    void insertLevel(Side side, size_t lvlIdx, double px, double amt)
    {
        shiftLevels(side, lvlIdx, lvlIdx + 1, depth() - lvlIdx - 1);
        auto& lvl = level(side, lvlIdx);
        lvl.px = px;
        lvl.amt = amt;
    }

private:
    void shiftLevels(Side side, size_t fromIdx, size_t toIdx, size_t count) {
        static_assert(std::is_trivially_copyable_v<PriceLevel>);

        if (count == 0) [[unlikely]] {
            return;
        }

        std::array<PriceLevel, MAX_NUM_LEVELS>& levels = (side == Side::Buy ? bidLevelsArr : askLevelsArr);
        std::memmove(&levels[toIdx], &levels[fromIdx], count * sizeof(PriceLevel));
    }

    std::array<PriceLevel, MAX_NUM_LEVELS> bidLevelsArr;
    std::array<PriceLevel, MAX_NUM_LEVELS> askLevelsArr;
};
