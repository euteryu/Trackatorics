#include "core/game.hpp"
#include "core/panic.hpp"

#include <algorithm>
#include <random>
#include <sstream>
#include <stdexcept>

#include "core/mode/game_mode.hpp"

namespace linie2 {

// Out-of-line special members so that the unique_ptr<IGameMode> destructor
// sees a complete IGameMode type.
Game::Game() : board_(default_level()) {}
Game::Game(Game&&) noexcept = default;
Game& Game::operator=(Game&&) noexcept = default;
Game::~Game() = default;

namespace {

}  // namespace

Game Game::create(const GameConfig& cfg) {
    if (cfg.numPlayers < 2 || cfg.numPlayers > 6)
        LINIE2_PANIC(std::invalid_argument, "numPlayers must be in [2,6]");
    Game g;
    g.config_ = cfg;
    g.board_ = cfg.shuffleBuildings
        ? Board{shuffled_level(cfg.seed)}
        : Board{default_level()};
    g.deck_ = Deck::standard(cfg.numPlayers, cfg.seed);
    g.rng_.seed(cfg.seed ^ 0x9E3779B97F4A7C15ULL);

    std::uniform_int_distribution<int> pick_variant(0,
        static_cast<int>(default_route_variants().size()) - 1);
    int variantIdx = pick_variant(g.rng_);
    const auto& variant = default_route_variants()[variantIdx];

    std::vector<int> lines = {1, 2, 3, 4, 5, 6};
    std::shuffle(lines.begin(), lines.end(), g.rng_);

    static constexpr int kPresets[6][6] = {
        {0, 1, 2, 3, 4, 5},
        {1, 3, 0, 2, 5, 4},
        {2, 0, 4, 1, 3, 5},
        {3, 5, 1, 4, 0, 2},
        {4, 2, 5, 0, 1, 3},
        {5, 4, 3, 2, 1, 0},
    };
    int preset = std::clamp(cfg.colorPreset, 0, 5);

    g.mode_ = make_game_mode(cfg.gameMode);

    g.players_.resize(cfg.numPlayers);
    for (int i = 0; i < cfg.numPlayers; ++i) {
        Player& p = g.players_[i];
        p.id = i;
        p.color_idx = kPresets[preset][i];
        p.is_ai = (i < cfg.numAI);
        p.name = (p.is_ai ? "CPU " : "Player ") + std::to_string(i + 1);
        p.hand = make_starting_hand();
        p.line = LineCard{lines[i]};
        const auto& src = (cfg.numPlayers >= 5)
            ? variant.routes_5to6[lines[i]]
            : variant.routes_2to4[lines[i]];
        p.route = RouteCard{src};
        p.coins = g.mode_->starting_coins();
    }

    g.enable_market_ = cfg.enableMarket || g.mode_->wants_market();
    g.phase_ = GamePhase::LayingTrack;
    g.active_ = 0;
    g.actions_taken_ = 0;
    if (g.enable_market_) g.refill_market_();
    g.mode_->on_game_start(g);
    return g;
}

void Game::refill_market_() {
    for (auto& slot : market_) {
        if (!slot) {
            auto t = deck_.draw();
            if (t) slot = *t;
        }
    }
}

RuleResult Game::try_market_swap(int handIndex, int marketIndex) {
    if (!enable_market_) return RuleResult::no("Market disabled in this game mode");
    if (economy_mode()) return RuleResult::no("Use Buy/Sell buttons in Economy mode");
    if (phase_ != GamePhase::LayingTrack) return RuleResult::no("Not in laying-track phase");
    if (market_swap_used_) return RuleResult::no("Market swap already used this turn");
    if (marketIndex < 0 || marketIndex >= kMarketSize) return RuleResult::no("Bad market index");
    if (!market_[marketIndex]) return RuleResult::no("Market slot is empty");
    Player& p = active_player();
    if (p.state != PlayerState::LayingTrack) return RuleResult::no("Player is driving");
    if (handIndex < 0 || handIndex >= (int)p.hand.size()) return RuleResult::no("Bad hand index");

    TileType from_hand = p.hand[handIndex];
    p.hand[handIndex] = *market_[marketIndex];
    market_[marketIndex] = TileType{from_hand.shape, 0};
    market_swap_used_ = true;
    log_msg(p.name + " market-swapped " + std::string{shape_info(from_hand.shape).name} +
            " <-> " + std::string{shape_info(market_[marketIndex]->shape).name});
    return RuleResult::yes();
}

int Game::market_tile_price(int marketIndex) const {
    if (marketIndex < 0 || marketIndex >= kMarketSize) return 0;
    if (!market_[marketIndex]) return 0;
    return tile_market_price(*market_[marketIndex]);
}

RuleResult Game::try_market_buy(int marketIndex, int handSlot) {
    if (!economy_mode()) return RuleResult::no("Not in economy mode");
    if (phase_ != GamePhase::LayingTrack && phase_ != GamePhase::Driving)
        return RuleResult::no("Wrong phase");
    Player& p = active_player();
    if (p.state == PlayerState::Finished) return RuleResult::no("Player has finished");
    if (marketIndex < 0 || marketIndex >= kMarketSize) return RuleResult::no("Bad market index");
    if (!market_[marketIndex]) return RuleResult::no("Market slot is empty");

    int price = tile_market_price(*market_[marketIndex]);
    if (p.coins < price)
        return RuleResult::no("Need " + std::to_string(price) + " coins (have " +
                              std::to_string(p.coins) + ")");

    TileType bought = *market_[marketIndex];
    market_[marketIndex] = std::nullopt;
    p.coins -= price;

    if (handSlot >= 0 && handSlot < (int)p.hand.size()) {
        // Replace specified slot: put old tile back in market if space
        TileType old = p.hand[handSlot];
        p.hand[handSlot] = bought;
        for (auto& slot : market_) {
            if (!slot) { slot = TileType{old.shape, 0}; break; }
        }
    } else if ((int)p.hand.size() < kHandLimit) {
        p.hand.push_back(bought);
        refill_market_();
    } else {
        market_[marketIndex] = bought;
        p.coins += price;
        return RuleResult::no("Hand is full — select a tile to replace");
    }
    log_msg(p.name + " bought " + std::string{shape_info(bought.shape).name} +
            " for " + std::to_string(price) + " coins");
    return RuleResult::yes();
}

RuleResult Game::try_market_sell(int handSlot) {
    if (!economy_mode()) return RuleResult::no("Not in economy mode");
    if (phase_ != GamePhase::LayingTrack) return RuleResult::no("Not in laying-track phase");
    Player& p = active_player();
    if (p.state != PlayerState::LayingTrack) return RuleResult::no("Player is driving");
    if (handSlot < 0 || handSlot >= (int)p.hand.size()) return RuleResult::no("Bad hand index");

    TileType sold = p.hand[handSlot];
    int price = tile_market_price(sold);
    int earned = price / 2;

    p.hand.erase(p.hand.begin() + handSlot);
    p.coins += earned;

    for (auto& slot : market_) {
        if (!slot) { slot = TileType{sold.shape, 0}; break; }
    }
    staged_actions_.clear();  // selling invalidates undo
    log_msg(p.name + " sold " + std::string{shape_info(sold.shape).name} +
            " for " + std::to_string(earned) + " coins");
    return RuleResult::yes();
}

std::optional<DieFace> Game::spend_reroll() {
    Player& p = active_player();
    if (p.state != PlayerState::Driving) return std::nullopt;
    if (p.reroll_tokens <= 0) return std::nullopt;
    --p.reroll_tokens;
    DieFace f = roll_die();
    log_msg(p.name + " re-rolled (tokens left: " + std::to_string(p.reroll_tokens) + ")");
    return f;
}

RuleResult Game::try_place(int handIndex, int rotation, Coord c) {
    if (phase_ != GamePhase::LayingTrack) return RuleResult::no("Not laying track");
    Player& p = active_player();
    if (p.state != PlayerState::LayingTrack) return RuleResult::no("Player is driving");
    if (handIndex < 0 || handIndex >= (int)p.hand.size()) return RuleResult::no("Bad hand index");
    if (actions_taken_ >= kMaxActions) return RuleResult::no("No actions left");
    // Disallow restaging a cell already touched this turn.
    for (auto& s : staged_actions_)
        if (s.coord == c) return RuleResult::no("Cell already staged — undo first");
    if (!board_.in_bounds(c) || !board_.playable(c))
        return RuleResult::no("Cell off limits");
    if (board_.at(c).has_value())
        return RuleResult::no("Cell occupied — use exchange");

    TileType orig = p.hand[handIndex];
    TileType t = orig;
    t.rotation = ((rotation % 4) + 4) & 3;

    // Soft validity: connection rules. We allow the stage even if this fails;
    // recompute_staged_validity_ may flip it true after a partner stage.
    auto rr_soft = check_placement(board_, t, c);

    place_tile(board_, t, c).placed_by = p.id;
    char stop_b = 0;
    if (board_.at(c) && board_.at(c)->has_stop_sign) {
        for (Dir d : kAllDirs) {
            auto [dr, dc2] = delta(d);
            Coord nb{c.row + dr, c.col + dc2};
            char b = board_.building_at(nb);
            if (b == 0) continue;
            auto loc = board_.stop_location(b);
            if (loc && *loc == c) { stop_b = b; break; }
        }
    }
    p.hand.erase(p.hand.begin() + handIndex);
    p.consecutive_passes = 0;
    ++p.tiles_placed;
    ++actions_taken_;

    StagedAction s;
    s.kind             = StagedAction::Place;
    s.handIndex        = handIndex;
    s.handTile         = orig;
    s.applied_rotation = t.rotation;
    s.coord            = c;
    s.stop_sign_building = stop_b;
    s.was_empty        = true;
    s.is_valid         = rr_soft.ok;
    staged_actions_.push_back(s);

    mode_->on_tile_placed(*this, active_, c, stop_b);
    log_msg(p.name + " staged " + std::string{shape_info(t.shape).name} +
         " @(" + std::to_string(c.row) + "," + std::to_string(c.col) + ")" +
         (rr_soft.ok ? "" : "  [needs partner]"));
    recompute_staged_validity_();
    return RuleResult::yes();
}

RuleResult Game::try_exchange(int handIndex, int rotation, Coord c) {
    if (phase_ != GamePhase::LayingTrack) return RuleResult::no("Not laying track");
    Player& p = active_player();
    if (p.state != PlayerState::LayingTrack) return RuleResult::no("Player is driving");
    if (handIndex < 0 || handIndex >= (int)p.hand.size()) return RuleResult::no("Bad hand index");
    if (actions_taken_ >= kMaxActions) return RuleResult::no("No actions left");
    for (auto& s : staged_actions_)
        if (s.coord == c) return RuleResult::no("Cell already staged — undo first");
    if (!board_.in_bounds(c) || !board_.playable(c))
        return RuleResult::no("Cell off limits");
    if (!board_.at(c).has_value())
        return RuleResult::no("No tile here to exchange");
    if (board_.at(c)->is_terminal)
        return RuleResult::no("Cannot exchange a terminal tile");

    TileType orig = p.hand[handIndex];
    TileType t = orig;
    t.rotation = ((rotation % 4) + 4) & 3;

    auto rr_soft = check_exchange(board_, t, c);

    PlacedTile old = exchange_tile(board_, t, c);
    board_.at(c)->placed_by = p.id;
    p.hand.erase(p.hand.begin() + handIndex);
    p.hand.push_back(TileType{old.type.shape, 0});
    p.consecutive_passes = 0;
    ++p.tiles_placed;
    ++actions_taken_;

    StagedAction s;
    s.kind             = StagedAction::Exchange;
    s.handIndex        = handIndex;
    s.handTile         = orig;
    s.applied_rotation = t.rotation;
    s.coord            = c;
    s.stop_sign_building = 0;
    s.was_empty        = false;
    s.prev_placed      = old;
    s.is_valid         = rr_soft.ok;
    staged_actions_.push_back(s);

    log_msg(p.name + " staged exchange to " + std::string{shape_info(t.shape).name} +
            (rr_soft.ok ? "" : "  [needs partner]"));
    recompute_staged_validity_();
    return RuleResult::yes();
}

bool Game::try_undo_last() {
    if (staged_actions_.empty()) return false;
    if (phase_ != GamePhase::LayingTrack) return false;
    Player& p = active_player();
    if (p.state != PlayerState::LayingTrack) return false;
    StagedAction la = staged_actions_.back();
    staged_actions_.pop_back();

    if (la.kind == StagedAction::Place) {
        if (la.stop_sign_building) {
            board_.unregister_stop(la.stop_sign_building);
            mode_->on_tile_undone(*this, active_, la.stop_sign_building);
        }
        board_.at(la.coord) = std::nullopt;
        int idx = std::min((int)p.hand.size(), la.handIndex);
        p.hand.insert(p.hand.begin() + idx, la.handTile);
    } else {
        // Exchange undo: pop the tile we put back into hand on the original
        // exchange call (which was placed at hand.back()).
        if (!p.hand.empty() && p.hand.back().shape == la.prev_placed.type.shape)
            p.hand.pop_back();
        board_.at(la.coord) = la.prev_placed;
        int idx = std::min((int)p.hand.size(), la.handIndex);
        p.hand.insert(p.hand.begin() + idx, la.handTile);
    }
    --p.tiles_placed;
    --actions_taken_;
    log_msg(p.name + " unstaged.");
    recompute_staged_validity_();
    return true;
}

void Game::recompute_staged_validity_() {
    // For each staged action, temporarily revert its cell to the pre-stage
    // state (other stages remain applied), validate, then restore. This gives
    // each stage a true "with all OTHER stages present" validity, which is
    // exactly what the multi-tile-swap mechanic needs.
    for (auto& s : staged_actions_) {
        std::optional<PlacedTile> saved = board_.at(s.coord);
        board_.at(s.coord) = s.was_empty ? std::optional<PlacedTile>{}
                                         : std::optional<PlacedTile>{s.prev_placed};
        TileType t = s.handTile;
        t.rotation = s.applied_rotation;
        RuleResult rr = (s.kind == StagedAction::Place)
            ? check_placement(board_, t, s.coord)
            : check_exchange(board_, t, s.coord);
        board_.at(s.coord) = saved;
        s.is_valid = rr.ok;
    }
}

bool Game::has_any_legal_move() const {
    if (phase_ != GamePhase::LayingTrack) return false;
    const Player& p = active_player();
    if (p.state != PlayerState::LayingTrack) return false;
    if (actions_taken_ >= kMaxActions) return false;

    for (const TileType& base : p.hand) {
        TileType t = base;
        for (int rot = 0; rot < 4; ++rot) {
            t.rotation = rot;
            for (int r = kPlayableMin; r <= kPlayableMax; ++r) {
                for (int c = kPlayableMin; c <= kPlayableMax; ++c) {
                    Coord coord{r, c};
                    bool staged = false;
                    for (auto& s : staged_actions_)
                        if (s.coord == coord) { staged = true; break; }
                    if (staged) continue;
                    if (!board_.at(coord).has_value()) {
                        if (check_placement(board_, t, coord).ok) return true;
                    } else if (!board_.at(coord)->is_terminal) {
                        if (check_exchange(board_, t, coord).ok) return true;
                    }
                }
            }
        }
    }
    return false;
}

void Game::end_turn() {
    Player& p = active_player();
    // Refuse end-of-turn if any staged move is still soft-invalid. The UI
    // gates SPACE/click on this, but a defensive check here prevents any path
    // (AI, key shortcut, future scripting) from committing a broken board.
    if (phase_ == GamePhase::LayingTrack && !all_staged_valid()) {
        log_msg("Cannot end turn — staged moves are not yet valid.");
        return;
    }
    staged_actions_.clear();
    int actions_committed = actions_taken_;
    if (p.state == PlayerState::LayingTrack) {
        if (actions_taken_ == 0) {
            ++p.consecutive_passes;
            log_msg(p.name + " passed (no moves, " + std::to_string(p.consecutive_passes) +
                    "/" + std::to_string(kMaxConsecutivePasses) + ")");
            if (p.consecutive_passes >= kMaxConsecutivePasses) {
                p.state = PlayerState::Finished;
                p.eliminated = true;
                log_msg(p.name + " eliminated — too many consecutive passes.");
            }
        }
        mode_->on_turn_committed(*this, active_, actions_committed);

        int max_draw = mode_->free_draws_per_turn();
        for (int i = 0; i < max_draw && (int)p.hand.size() < kHandLimit; ++i) {
            auto t = deck_.draw();
            if (!t) break;
            p.hand.push_back(*t);
        }
    }
    ++turn_count_;
    actions_taken_ = 0;
    market_swap_used_ = false;
    if (enable_market_) refill_market_();

    if (mode_->wants_event_trigger(*this)) {
        mode_->trigger_event(*this);
        if (auction_.active) return;  // scene calls continue_after_auction() when done
    }

    advance_turn_();
}

void Game::advance_turn_() {
    bool any_active = std::any_of(players_.begin(), players_.end(),
        [](const Player& pp) { return pp.state != PlayerState::Finished; });
    if (!any_active) {
        phase_ = GamePhase::GameOver;
        return;
    }

    // Race modes only: last player standing wins on the spot. Round-limited
    // modes (First Class) score by VP — the sole survivor keeps playing to the
    // round limit (driving still converts contracts into VP), and the winner
    // is decided by mode::compute_winner, not survivorship.
    if (!mode_->uses_round_limit()) {
        int non_finished = 0;
        Player* sole = nullptr;
        for (auto& pp : players_) {
            if (pp.state != PlayerState::Finished) { ++non_finished; sole = &pp; }
        }
        bool eligible = sole && (sole->state == PlayerState::Driving ||
                                 sole->consecutive_passes == 0);
        if (non_finished == 1 && eligible) {
            sole->finish_rank = next_finish_rank_++;
            sole->state = PlayerState::Finished;
            log_msg(sole->name + " auto-wins — last player standing.");
            if (!winner_) winner_ = sole->id;
            phase_ = GamePhase::GameOver;
            return;
        }
    }

    int prev_active = active_;
    for (int step = 1; step <= (int)players_.size(); ++step) {
        int next = (prev_active + step) % (int)players_.size();
        if (players_[next].state != PlayerState::Finished) {
            active_ = next;
            break;
        }
    }
    // Round wrap detection: when active_ doesn't strictly increase, we
    // wrapped past the end of the player list — a full round has elapsed.
    if (active_ <= prev_active) {
        ++round_count_;
        mode_->on_round_end(*this, round_count_);
        if (mode_->game_should_end(*this)) {
            int w = mode_->compute_winner(*this);
            if (w >= 0) winner_ = w;
            phase_ = GamePhase::GameOver;
            log_msg("Game ends — round limit reached.");
            return;
        }
    }
    start_turn_();
}

void Game::continue_after_auction() {
    auction_ = AuctionState{};
    phase_ = pre_auction_phase_;
    advance_turn_();
}

void Game::trigger_auction_() {
    auto tile_opt = deck_.draw();
    if (!tile_opt) return;  // deck empty — no auction
    auction_ = AuctionState{};
    auction_.active = true;
    auction_.tile = *tile_opt;
    auction_.current_bid = 0;
    auction_.highest_bidder = -1;
    auction_.passed.assign(players_.size(), false);
    auction_.consecutive_passes = 0;
    // Start bidding from the player after the current active player
    for (int step = 1; step <= (int)players_.size(); ++step) {
        int idx = (active_ + step) % (int)players_.size();
        if (players_[idx].state != PlayerState::Finished) {
            auction_.next_bidder = idx;
            break;
        }
    }
    pre_auction_phase_ = phase_;
    phase_ = GamePhase::Auction;
    log_msg("Auction begins! Tile: " + std::string{shape_info(auction_.tile.shape).name});
}

void Game::advance_auction_bidder_() {
    int n = (int)players_.size();
    int start = auction_.next_bidder;
    for (int step = 1; step <= n; ++step) {
        int idx = (start + step) % n;
        if (players_[idx].state != PlayerState::Finished && !auction_.passed[idx]) {
            auction_.next_bidder = idx;
            return;
        }
    }
    // All remaining players have passed — resolve
    resolve_auction_();
}

RuleResult Game::try_auction_bid(int playerIdx, int amount) {
    if (!auction_.active) return RuleResult::no("No auction in progress");
    if (auction_.next_bidder != playerIdx) return RuleResult::no("Not your turn to bid");
    if (amount <= auction_.current_bid) return RuleResult::no("Bid must exceed current bid");
    if (players_[playerIdx].coins < amount) return RuleResult::no("Insufficient coins");

    auction_.current_bid = amount;
    auction_.highest_bidder = playerIdx;
    auction_.consecutive_passes = 0;
    // Reset other players' passed flags so they get another chance
    for (int i = 0; i < (int)players_.size(); ++i) {
        if (i != playerIdx && players_[i].state != PlayerState::Finished)
            auction_.passed[i] = false;
    }
    advance_auction_bidder_();
    return RuleResult::yes();
}

void Game::try_auction_pass(int playerIdx) {
    if (!auction_.active) return;
    if (auction_.next_bidder != playerIdx) return;
    auction_.passed[playerIdx] = true;
    ++auction_.consecutive_passes;
    advance_auction_bidder_();
}

void Game::resolve_auction_() {
    if (auction_.highest_bidder >= 0) {
        Player& winner = players_[auction_.highest_bidder];
        winner.coins -= auction_.current_bid;
        if ((int)winner.hand.size() < kHandLimit)
            winner.hand.push_back(auction_.tile);
        else {
            for (auto& slot : market_) {
                if (!slot) { slot = auction_.tile; break; }
            }
        }
        log_msg(winner.name + " wins auction for " +
                std::to_string(auction_.current_bid) + " coins");
    } else {
        for (auto& slot : market_) {
            if (!slot) { slot = auction_.tile; break; }
        }
        log_msg("Auction: no bids — tile goes to market");
    }
    // Signal auction is done; game scene will call continue_after_auction()
    auction_.active = false;
}

RuleResult Game::try_initiate_trade(TradeOffer offer) {
    if (!economy_mode()) return RuleResult::no("Not in economy mode");
    if (pending_trade_.pending) return RuleResult::no("Trade already pending");
    if (offer.from_player < 0 || offer.from_player >= (int)players_.size())
        return RuleResult::no("Bad from_player");
    if (offer.to_player < 0 || offer.to_player >= (int)players_.size())
        return RuleResult::no("Bad to_player");
    if (offer.from_player == offer.to_player) return RuleResult::no("Cannot trade with yourself");

    Player& from = players_[offer.from_player];
    const Player& to = players_[offer.to_player];
    if (to.state == PlayerState::Finished) return RuleResult::no("Target player has finished");
    for (int i : offer.offer_hand_indices)
        if (i < 0 || i >= (int)from.hand.size()) return RuleResult::no("Bad offer hand index");
    for (int i : offer.request_hand_indices)
        if (i < 0 || i >= (int)to.hand.size()) return RuleResult::no("Bad request hand index");
    if (offer.offer_coins > from.coins) return RuleResult::no("Insufficient coins to offer");

    // Snapshot the tiles now — hands mutate before the recipient responds.
    offer.offer_tiles.clear();
    offer.request_tiles.clear();
    for (int i : offer.offer_hand_indices)   offer.offer_tiles.push_back(from.hand[i]);
    for (int i : offer.request_hand_indices) offer.request_tiles.push_back(to.hand[i]);

    offer.pending = true;
    pending_trade_ = offer;
    log_msg(from.name + " proposes trade to " + to.name);
    return RuleResult::yes();
}

RuleResult Game::try_accept_trade() {
    if (!pending_trade_.pending) return RuleResult::no("No pending trade");
    Player& from = players_[pending_trade_.from_player];
    Player& to   = players_[pending_trade_.to_player];

    // Re-resolve the snapshotted tiles by shape — the stored indices may be
    // stale because hands mutate between proposal and response.
    auto resolve = [](const Player& pl, const std::vector<TileType>& tiles,
                      std::vector<int>& out) {
        std::vector<bool> used(pl.hand.size(), false);
        for (const TileType& t : tiles) {
            int found = -1;
            for (int i = 0; i < (int)pl.hand.size(); ++i)
                if (!used[i] && pl.hand[i].shape == t.shape) { found = i; break; }
            if (found < 0) return false;
            used[found] = true;
            out.push_back(found);
        }
        return true;
    };
    std::vector<int> offer_idx, request_idx;
    if (!resolve(from, pending_trade_.offer_tiles, offer_idx) ||
        !resolve(to,   pending_trade_.request_tiles, request_idx) ||
        from.coins < pending_trade_.offer_coins ||
        to.coins   < pending_trade_.request_coins) {
        log_msg("Trade fell through — tiles or coins no longer available");
        pending_trade_ = TradeOffer{};
        return RuleResult::no("Trade no longer valid");
    }

    std::vector<TileType> offered, requested;
    for (int i : offer_idx)   offered.push_back(from.hand[i]);
    for (int i : request_idx) requested.push_back(to.hand[i]);

    // Remove in reverse-index order to preserve validity
    {
        std::vector<int> s = offer_idx;
        std::sort(s.rbegin(), s.rend());
        for (int i : s) from.hand.erase(from.hand.begin() + i);
    }
    {
        std::vector<int> s = request_idx;
        std::sort(s.rbegin(), s.rend());
        for (int i : s) to.hand.erase(to.hand.begin() + i);
    }
    for (auto& t : offered)   to.hand.push_back(t);
    for (auto& t : requested) from.hand.push_back(t);

    from.coins -= pending_trade_.offer_coins;
    to.coins   += pending_trade_.offer_coins;
    to.coins   -= pending_trade_.request_coins;
    from.coins += pending_trade_.request_coins;

    log_msg(from.name + " and " + to.name + " completed trade");
    pending_trade_ = TradeOffer{};
    return RuleResult::yes();
}

RuleResult Game::try_counter_trade(TradeOffer counter) {
    pending_trade_ = TradeOffer{};
    counter.counter_made = true;
    return try_initiate_trade(counter);
}

void Game::try_reject_trade() {
    if (!pending_trade_.pending) return;
    log_msg(players_[pending_trade_.from_player].name + "'s trade was rejected");
    pending_trade_ = TradeOffer{};
}

void Game::start_turn_() {
    Player& p = active_player();
    if (p.state == PlayerState::LayingTrack) {
        check_active_player_route_complete();
    }
    // Economy: notify if there's a pending trade for this player to respond to
    if (economy_mode() && pending_trade_.pending &&
        pending_trade_.to_player == active_) {
        log_msg("You have an incoming trade offer — check the Trade panel");
    }
}

bool Game::check_active_player_route_complete() {
    Player& p = active_player();
    if (p.state != PlayerState::LayingTrack) return false;
    auto [a, b] = board_.line_entry_coords(p.line.line);
    std::vector<Coord> seq;
    seq.push_back(a);
    for (char s : p.route.stops) {
        auto loc = board_.stop_location(s);
        if (!loc) return false;
        seq.push_back(*loc);
    }
    seq.push_back(b);

    auto path = find_sequential_route(board_, seq);
    if (!path) {
        std::reverse(seq.begin(), seq.end());
        path = find_sequential_route(board_, seq);
        if (!path) return false;
        p.started_at_side1 = false;
    } else {
        p.started_at_side1 = true;
    }

    p.waypoints.clear();
    p.arrival_dirs.clear();
    for (auto& step : *path) {
        p.waypoints.push_back(step.pos);
        p.arrival_dirs.push_back(step.arrival_dir);
    }
    p.streetcar = p.waypoints.front();
    p.arrival_dir = std::nullopt;
    p.next_required_index = 1;
    p.state = PlayerState::Driving;
    p.visited_buildings.clear();  // fresh trip — First Class contract tracking
    if (phase_ == GamePhase::LayingTrack) phase_ = GamePhase::Driving;
    log_msg(p.name + " completed their route, boarding streetcar!");
    return true;
}

DieFace Game::roll_die() {
    static constexpr DieFace faces[] = {
        DieFace::N1, DieFace::N2, DieFace::N3, DieFace::N4, DieFace::Stop, DieFace::Stop};
    std::uniform_int_distribution<int> d(0, 5);
    return faces[d(rng_)];
}

int Game::drive(DieFace face) {
    Player& p = active_player();
    if (p.state != PlayerState::Driving || p.waypoints.empty()) return 0;
    int idx = p.next_required_index;
    int total = (int)p.waypoints.size();
    int steps = 0;
    if (face == DieFace::Stop) {
        for (int i = idx; i < total; ++i) {
            ++steps;
            const auto& slot = board_.at(p.waypoints[i]);
            if (slot && (slot->has_stop_sign || slot->is_terminal)) break;
        }
    } else {
        steps = std::min((int)face, total - idx);
    }
    int old_idx = idx;
    p.next_required_index += steps;
    if (p.next_required_index > total - 1) p.next_required_index = total - 1;
    p.streetcar = p.waypoints[p.next_required_index];
    if (p.next_required_index < (int)p.arrival_dirs.size())
        p.arrival_dir = p.arrival_dirs[p.next_required_index];

    // Per-stop hook: each cell with a stop sign that we passed/landed on this drive.
    for (int i = old_idx; i <= p.next_required_index && i < total; ++i) {
        const auto& slot = board_.at(p.waypoints[i]);
        if (!slot || !slot->has_stop_sign) continue;
        // Look up which building (if any) this stop belongs to.
        char b = 0;
        for (auto& kv : board_.buildings()) {
            auto loc = board_.stop_location(kv.first);
            if (loc && *loc == p.waypoints[i]) { b = kv.first; break; }
        }
        mode_->on_driver_passed_stop(*this, active_, p.waypoints[i], b);
    }

    if (p.next_required_index >= total - 1) {
        p.state = PlayerState::Finished;
        p.finish_rank = next_finish_rank_++;
        mode_->on_player_finished(*this, active_, p.finish_rank);
        if (!winner_) {
            winner_ = p.id;
            // Race-mode: first finisher wins immediately.
            // Round-limited modes (First Class) keep playing.
            if (!mode_->uses_round_limit()) {
                phase_ = GamePhase::GameOver;
            }
            log_msg(p.name + " completes the inaugural trip!");
        } else {
            log_msg(p.name + " also completes the route (rank " +
                    std::to_string(p.finish_rank) + ")");
        }
    } else {
        log_msg(p.name + " advances " + std::to_string(steps) + " step(s)");
    }
    return steps;
}

}  // namespace linie2
