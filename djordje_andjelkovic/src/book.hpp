#include <array>
#include <limits>
#include <cstring>
#include <cmath>     // for std::isnan

enum Side {
    Buy = 0,
    Sell = 1
}; // missing semicolon

struct PriceLevel {
    double px;
    double amt;

    PriceLevel(): px{std::numeric_limits<double>::quiet_NaN()}, amt{0}
    {
    }

    void clear()
    {
        px = std::numeric_limits<double>::quiet_NaN();
        amt = 0;
    }

    bool empty() const
    {
        //In IEEE-754 floating-point arithmetic (which C++ uses), NaN is never equal to anything, not even to itself.
          return std::isnan(px);

        // return px == std::numeric_limits<double>::quiet_NaN();
    }
};

// Represents level 2 orderbook (orderbook with aggregated price levels)
// You can learn more about ie here: https://academy.binance.com/en/articles/what-is-an-order-book-and-how-does-it-work
template<size_t MAX_NUM_LEVELS>
class Book {
public:
    constexpr void clear()
    {
        for (int d = 0; d < depth(); ++d) {
            bidLevelsArr[d].clear();
            askLevelsArr[d].clear();
        }
    }

    constexpr size_t depth() const
    {
        return MAX_NUM_LEVELS;
    }

    PriceLevel& level(Side side, size_t l)
    {
        return side == Buy ? bidLevelsArr[l] : askLevelsArr[l];
    }

    void deleteLevel(Side side, size_t lvlIdx)
    {
        shuffleLevels(side, lvlIdx + 1, lvlIdx, depth() - lvlIdx - 1);
        auto& last_level = side == Buy ? bidLevelsArr[depth() - 1] : askLevelsArr[depth() - 1];
        last_level.clear();
    }

    void insertLevel(Side side, size_t lvlIdx, double px, double amt)
    {
        shuffleLevels(side, lvlIdx, lvlIdx + 1, depth() - lvlIdx - 1);
        auto& lvl = side == Buy ? bidLevelsArr[lvlIdx] : askLevelsArr[lvlIdx];
        lvl.px = px;
        lvl.amt = amt;
    }

private:
    void shuffleLevels(Side side, size_t fromIdx, size_t toIdx, size_t count) {
        if (count == 0) [[unlikely]] {
            return;
        }

        char* levels = (char*)(side == Side::Buy ? bidLevelsArr : askLevelsArr).data();
        // seems a hack as it will bind to a temp array
        // auto* levels = (side == Side::Buy) ? bidLevelsArr.data() : askLevelsArr.data(); would be cleaner, but gives us a seg fault

        std::memmove(levels + toIdx * sizeof(PriceLevel), levels + fromIdx * sizeof(PriceLevel), count * sizeof(PriceLevel));
    }

    std::array<PriceLevel, MAX_NUM_LEVELS> bidLevelsArr;
    std::array<PriceLevel, MAX_NUM_LEVELS> askLevelsArr;
};
