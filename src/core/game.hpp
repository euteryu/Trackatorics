#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "core/board.hpp"
#include "core/cards.hpp"
#include "core/deck.hpp"
#include "core/pathfinding.hpp"
#include "core/player.hpp"
#include "core/rules.hpp"

namespace linie2 { class IGameMode; }

namespace linie2 {

enum class GameMode : std::uint8_t { Classic = 0, Economy = 1, Business = 2, FirstClass = 3 };

enum class GamePhase : std::uint8_t { Setup, LayingTrack, Driving, Auction, GameOver };

enum class DieFace : std::uint8_t { N1 = 1, N2 = 2, N3 = 3, N4 = 4, Stop = 'H' };

struct GameConfig {
    int numPlayers{2};
    int numAI{1};                      // first numAI players are AI
    std::uint64_t seed{0xC0FFEEULL};
    int aiDifficulty{1};               // 0 = Easy, 1 = Normal, 2 = Hard
    bool shuffleBuildings{false};
    float aiMinThinkSec{0.4f};         // min seconds before AI commits its move
    float aiMaxThinkSec{1.2f};         // max seconds (random in [min,max] per turn)
    int colorPreset{0};                // 0..5 — selects a permutation of player colors
    bool enableMarket{false};          // false = Classic (no market); true = future modes
    GameMode gameMode{GameMode::Classic};
};

struct AuctionState {
    bool active{false};
    TileType tile{};
    int current_bid{0};
    int highest_bidder{-1};
    std::vector<bool> passed;
    int consecutive_passes{0};
    int next_bidder{0};
};

struct TradeOffer {
    bool pending{false};
    int from_player{-1};
    int to_player{-1};
    std::vector<int> offer_hand_indices;
    int offer_coins{0};
    std::vector<int> request_hand_indices;
    int request_coins{0};
    bool counter_made{false};
    // Tile snapshots taken at initiation. Hands mutate between proposal and
    // response (the proposer keeps placing tiles that turn), so acceptance
    // re-resolves tiles by shape instead of trusting the indices above.
    // Filled by try_initiate_trade; UI should render these, not the indices.
    std::vector<TileType> offer_tiles;
    std::vector<TileType> request_tiles;
};

struct ActionLog {
    std::string text;
};

class Game {
public:
    static Game create(const GameConfig& cfg);

    GamePhase phase() const noexcept { return phase_; }
    Board& board() noexcept { return board_; }
    const Board& board() const noexcept { return board_; }
    Deck& deck() noexcept { return deck_; }
    const Deck& deck() const noexcept { return deck_; }
    int active_player_index() const noexcept { return active_; }
    Player& active_player() noexcept { return players_[active_]; }
    const Player& active_player() const noexcept { return players_[active_]; }
    std::vector<Player>& players() noexcept { return players_; }
    const std::vector<Player>& players() const noexcept { return players_; }
    int actions_left() const noexcept { return kMaxActions - actions_taken_; }
    const std::vector<ActionLog>& log() const noexcept { return log_; }
    std::optional<int> winner() const noexcept { return winner_; }
    const GameConfig& config() const noexcept { return config_; }
    bool economy_mode()    const noexcept { return config_.gameMode == GameMode::Economy; }
    bool first_class_mode() const noexcept { return config_.gameMode == GameMode::FirstClass; }

    // Strategy accessor — never null after Game::create.
    IGameMode&        mode()       noexcept { return *mode_; }
    const IGameMode&  mode() const noexcept { return *mode_; }

    // Round counter — increments when active player wraps to player 0.
    int round_count() const noexcept { return round_count_; }

    // Public log append (called by mode strategies that need to emit messages).
    void append_log(std::string s) { log_msg(std::move(s)); }

    // Public auction starter — called by EconomyMode::trigger_event.
    void start_auction() { trigger_auction_(); }

    // ---- Phase 1 actions ----
    RuleResult try_place(int handIndex, int rotation, Coord c);
    RuleResult try_exchange(int handIndex, int rotation, Coord c);

    // ── Staging ──────────────────────────────────────────────────────────
    //
    // try_place / try_exchange tentatively STAGE moves on the board. The
    // board mutates immediately (so the player sees the proposed state), but
    // the move's validity is computed against the live state with OTHER
    // staged moves applied. This lets two-tile combos succeed even when each
    // tile alone would be invalid (e.g. swap two adjacent tiles whose curves
    // connect each other).
    //
    // Each call returns RuleResult::yes() on a HARD-rule pass (in-bounds,
    // cell empty/occupied appropriately, hand/phase OK). The SOFT validity
    // (connection rules) is held on each StagedAction's is_valid flag. End
    // Turn is only accepted when all_staged_valid() returns true.

    struct StagedAction {
        enum Kind { Place, Exchange } kind{Place};
        int        handIndex{0};
        TileType   handTile{};        // original (rotation 0 from hand)
        int        applied_rotation{0};
        Coord      coord{};
        char       stop_sign_building{0};
        bool       was_empty{true};   // true if cell had no tile pre-stage
        PlacedTile prev_placed{};     // valid only when was_empty == false
        bool       is_valid{true};    // soft rule check; gated by all_staged_valid()
    };

    const std::vector<StagedAction>& staged_actions() const noexcept { return staged_actions_; }
    bool all_staged_valid() const noexcept {
        for (auto& s : staged_actions_) if (!s.is_valid) return false;
        return true;
    }
    bool can_undo() const noexcept { return !staged_actions_.empty(); }
    bool try_undo_last();   // unstages the most-recent staged action

    // Pass remaining actions / commit end of turn (draws tiles, advances turn).
    // Refuses if any staged action is currently invalid.
    void end_turn();

    // True if the active player still has at least one fully-valid placement
    // or exchange available (excluding cells already staged this turn). The UI
    // uses this to require all kMaxActions actions before ending a turn —
    // ending early is only allowed when the player is genuinely stuck.
    bool has_any_legal_move() const;

    int turn_count() const noexcept { return turn_count_; }

    // ---- Open market ----
    // Classic mode: 3 face-up tiles, once-per-turn free swap.
    // Economy mode: tiles have prices; use try_market_buy / try_market_sell.
    static constexpr int kMarketSize = 3;
    const std::array<std::optional<TileType>, kMarketSize>& market() const noexcept { return market_; }
    bool market_swap_used_this_turn() const noexcept { return market_swap_used_; }
    RuleResult try_market_swap(int handIndex, int marketIndex);

    // Economy market: buy (costs coins) / sell (earns half-price)
    int market_tile_price(int marketIndex) const;
    RuleResult try_market_buy(int marketIndex, int handSlot);
    RuleResult try_market_sell(int handSlot);

    // ---- Auction (Economy mode) ----
    const AuctionState& auction() const noexcept { return auction_; }
    RuleResult try_auction_bid(int playerIdx, int amount);
    void try_auction_pass(int playerIdx);

    // ---- Direct trading (Economy mode) ----
    const TradeOffer& pending_trade() const noexcept { return pending_trade_; }
    RuleResult try_initiate_trade(TradeOffer offer);
    RuleResult try_accept_trade();
    RuleResult try_counter_trade(TradeOffer counter);
    void try_reject_trade();

    // ---- Phase 2 actions ----
    DieFace roll_die();
    // Advance active player's streetcar by `face` (number) or to next stop (H).
    // Returns the number of route-steps actually advanced.
    int drive(DieFace face);
    // Spend a re-roll token; returns the new face. Returns nullopt if no token.
    std::optional<DieFace> spend_reroll();

    // Re-evaluate the active player's route completion status. If complete,
    // transitions the player to Driving and stores their path.
    bool check_active_player_route_complete();

    // Called by the game scene after an auction overlay resolves.
    void continue_after_auction();

    static constexpr int kMaxActions = 2;
    static constexpr int kHandLimit = 5;
    static constexpr int kMaxConsecutivePasses = 3;

    // Game owns a unique_ptr to IGameMode (forward-declared above), so Game
    // must be move-only. Defaulted special members suffice — declared here
    // so the compiler sees them with a complete IGameMode at the .cpp level.
    Game(Game&&) noexcept;
    Game& operator=(Game&&) noexcept;
    Game(const Game&) = delete;
    Game& operator=(const Game&) = delete;
    ~Game();

private:
    Game();
    void start_turn_();
    void advance_turn_();
    void trigger_auction_();
    void resolve_auction_();
    void advance_auction_bidder_();
    void log_msg(std::string s) { log_.push_back({std::move(s)}); }

    GameConfig config_;
    Board board_;
    Deck deck_;
    std::vector<Player> players_;
    std::unique_ptr<IGameMode> mode_;
    int active_{0};
    int actions_taken_{0};
    int turn_count_{0};            // increments at each end_turn
    int round_count_{0};           // increments when active wraps to player 0
    int next_finish_rank_{1};      // 1 to first finisher, 2 to second, etc.
    GamePhase phase_{GamePhase::Setup};
    GamePhase pre_auction_phase_{GamePhase::LayingTrack};
    std::optional<int> winner_;
    std::mt19937_64 rng_;
    std::vector<ActionLog> log_;
    std::array<std::optional<TileType>, kMarketSize> market_{};
    bool market_swap_used_{false};
    bool enable_market_{false};

    AuctionState auction_;
    TradeOffer pending_trade_;

    // Stack of tentatively staged actions for the current turn. Pushed by
    // try_place / try_exchange, popped by try_undo_last, cleared by end_turn.
    std::vector<StagedAction> staged_actions_;

    void refill_market_();
    void recompute_staged_validity_();
};

}  // namespace linie2
