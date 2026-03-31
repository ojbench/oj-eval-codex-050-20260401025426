#pragma once

#include <exception>
#include <optional>

class InvalidOperation : public std::exception {
public:
    const char* what() const noexcept override { return "invalid operation"; }
};

struct PlayInfo {
    int dummyCount = 0;
    int magnifierCount = 0;
    int converterCount = 0;
    int cageCount = 0;
};

class GameState {
public:
    enum class BulletType { Live, Blank };
    enum class ItemType { Dummy, Magnifier, Converter, Cage };

    GameState()
        : currentPlayer_(0), hp_{5, 5}, liveCount_(0), blankCount_(0) {
        cageUsedThisTurn_[0] = false;
        cageUsedThisTurn_[1] = false;
        cageEffectActive_[0] = false;
        cageEffectActive_[1] = false;
    }

    // Actions
    void fireAtOpponent(BulletType topBulletBeforeAction) {
        consumeTopKnowledgeConsistency(topBulletBeforeAction);

        // Apply damage depending on bullet
        if (topBulletBeforeAction == BulletType::Live) {
            hp_[opponent()] -= 1;
        }

        // Consume bullet
        consumeBullet(topBulletBeforeAction);

        // End of turn due to a shot; handle cage effect
        endTurnDueToShot();
    }

    void fireAtSelf(BulletType topBulletBeforeAction) {
        consumeTopKnowledgeConsistency(topBulletBeforeAction);

        bool endsTurn = false;
        if (topBulletBeforeAction == BulletType::Live) {
            hp_[currentPlayer_] -= 1;
            endsTurn = true;
        }

        consumeBullet(topBulletBeforeAction);

        if (endsTurn) {
            endTurnDueToShot();
        }
        // else: continue turn
    }

    void useDummy(BulletType topBulletBeforeUse) {
        // Must own dummy
        if (players_[currentPlayer_].dummyCount <= 0) {
            throw InvalidOperation();
        }
        players_[currentPlayer_].dummyCount -= 1;

        // Reveal and consume the bullet
        consumeTopKnowledgeConsistency(topBulletBeforeUse);
        consumeBullet(topBulletBeforeUse);
        // Does not end turn
    }

    void useMagnifier(BulletType topBulletBeforeUse) {
        if (players_[currentPlayer_].magnifierCount <= 0) {
            throw InvalidOperation();
        }
        players_[currentPlayer_].magnifierCount -= 1;

        // Everyone learns the next bullet type
        topKnown_ = topBulletBeforeUse;
    }

    void useConverter(BulletType topBulletBeforeUse) {
        if (players_[currentPlayer_].converterCount <= 0) {
            throw InvalidOperation();
        }
        players_[currentPlayer_].converterCount -= 1;

        // Reveal and flip the next bullet
        BulletType flipped = (topBulletBeforeUse == BulletType::Live) ? BulletType::Blank : BulletType::Live;

        // Adjust counts to reflect the flip (bullet not consumed yet)
        if (topBulletBeforeUse == BulletType::Live) {
            // Live becomes Blank
            if (liveCount_ > 0) {
                --liveCount_;
                ++blankCount_;
            }
        } else {
            // Blank becomes Live
            if (blankCount_ > 0) {
                --blankCount_;
                ++liveCount_;
            }
        }

        topKnown_ = flipped;
    }

    void useCage() {
        // Disallow using more than once in the same turn
        if (cageUsedThisTurn_[currentPlayer_]) {
            throw InvalidOperation();
        }
        if (players_[currentPlayer_].cageCount <= 0) {
            throw InvalidOperation();
        }
        players_[currentPlayer_].cageCount -= 1;
        cageUsedThisTurn_[currentPlayer_] = true;
        cageEffectActive_[currentPlayer_] = true; // activate once effect
    }

    // Supply
    void reloadBullets(int liveCount, int blankCount) {
        liveCount_ = liveCount;
        blankCount_ = blankCount;
        // New cylinder; top is unknown
        topKnown_.reset();
    }

    void reloadItem(int playerId, ItemType item) {
        if (playerId != 0 && playerId != 1) return;
        switch (item) {
            case ItemType::Dummy:
                players_[playerId].dummyCount += 1;
                break;
            case ItemType::Magnifier:
                players_[playerId].magnifierCount += 1;
                break;
            case ItemType::Converter:
                players_[playerId].converterCount += 1;
                break;
            case ItemType::Cage:
                players_[playerId].cageCount += 1;
                break;
        }
    }

    // Query
    double nextLiveBulletProbability() const {
        if (topKnown_.has_value()) {
            return (*topKnown_ == BulletType::Live) ? 1.0 : 0.0;
        }
        const int total = liveCount_ + blankCount_;
        if (total <= 0) return 0.0;
        return static_cast<double>(liveCount_) / static_cast<double>(total);
    }

    double nextBlankBulletProbability() const {
        if (topKnown_.has_value()) {
            return (*topKnown_ == BulletType::Blank) ? 1.0 : 0.0;
        }
        const int total = liveCount_ + blankCount_;
        if (total <= 0) return 0.0;
        return static_cast<double>(blankCount_) / static_cast<double>(total);
    }

    int winnerId() const {
        if (hp_[0] <= 0 && hp_[1] <= 0) {
            // In practice, game should end immediately on first death; tie shouldn't happen.
            // Choose the other as winner deterministically; here return current opponent as survivor
            if (hp_[0] <= 0 && hp_[1] > 0) return 1;
            if (hp_[1] <= 0 && hp_[0] > 0) return 0;
            return currentPlayer_ ^ 1;
        }
        if (hp_[0] <= 0) return 1;
        if (hp_[1] <= 0) return 0;
        return -1;
    }

private:
    int currentPlayer_;
    int hp_[2];
    PlayInfo players_[2];

    int liveCount_;
    int blankCount_;
    std::optional<BulletType> topKnown_{};

    bool cageUsedThisTurn_[2]{};
    bool cageEffectActive_[2]{}; // once effect to prevent next turn end due to a shot

    int opponent() const { return currentPlayer_ ^ 1; }

    void consumeBullet(BulletType t) {
        // Clear known top since it is consumed
        if (t == BulletType::Live) {
            if (liveCount_ > 0) --liveCount_;
        } else {
            if (blankCount_ > 0) --blankCount_;
        }
        topKnown_.reset();
    }

    void endTurnDueToShot() {
        if (cageEffectActive_[currentPlayer_]) {
            // Consume cage effect and keep the turn
            cageEffectActive_[currentPlayer_] = false;
            return;
        }
        // Switch to the other player; reset their per-turn flag if starting a new turn
        currentPlayer_ ^= 1;
        // New player's turn begins; ensure their per-turn state is clean
        cageUsedThisTurn_[currentPlayer_] = false;
        // cageEffectActive_ for the new player remains whatever they had (should be false at turn start)
    }

    void consumeTopKnowledgeConsistency(BulletType actualTop) {
        // If we had knowledge of the top, it should match; we do not enforce beyond clearing.
        // Keep as a no-op to avoid throwing for unspecified invalid cases.
        (void)actualTop;
    }
};

