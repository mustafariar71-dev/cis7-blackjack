#include <algorithm>
#include <array>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using Chips = std::int64_t;  // Amounts are stored in half-chip units.
using RankCounts = std::array<int, 11>;  // 1 = Ace, 10 = 10/J/Q/K.

struct Card {
    int rank;
    int suit;

    int value() const {
        return std::min(rank, 10);
    }
};

std::string cardName(Card card) {
    const std::array<std::string, 14> ranks{
        "", "A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K"
    };
    const std::array<char, 4> suits{'C', 'D', 'H', 'S'};
    return ranks[card.rank] + suits[card.suit];
}

struct Score {
    int lowTotal = 0;
    int cardCount = 0;
    bool hasAce = false;

    void add(int value) {
        lowTotal += value;
        ++cardCount;
        hasAce = hasAce || value == 1;
    }

    bool soft() const {
        return hasAce && lowTotal <= 11;
    }

    int total() const {
        return lowTotal + (soft() ? 10 : 0);
    }

    bool natural() const {
        return cardCount == 2 && total() == 21;
    }
};

Score scoreCards(const std::vector<Card>& cards) {
    Score score;
    for (Card card : cards) {
        score.add(card.value());
    }
    return score;
}

struct Hand {
    std::vector<Card> cards;
    Chips bet;
    bool fromSplit = false;
    bool doubled = false;
    bool splitAces = false;
};

struct Player {
    Chips balance = 200;  // 100 chips
    std::vector<Hand> hands;
};

std::vector<Card> makeDeck() {
    std::vector<Card> deck;
    for (int suit = 0; suit < 4; ++suit) {
        for (int rank = 1; rank <= 13; ++rank) {
            deck.push_back({rank, suit});
        }
    }
    return deck;
}

Card draw(std::vector<Card>& deck) {
    Card card = deck.back();
    deck.pop_back();
    return card;
}

Card drawVisible(std::vector<Card>& deck, RankCounts& unseen) {
    Card card = draw(deck);
    --unseen[card.value()];
    return card;
}

enum class Result { loss, push, win, blackjack };

Result settle(Score player, bool playerNatural, Score dealer) {
    if (player.total() > 21) {
        return Result::loss;
    }
    if (dealer.natural()) {
        return playerNatural ? Result::push : Result::loss;
    }
    if (playerNatural) {
        return Result::blackjack;
    }
    if (dealer.total() > 21 || player.total() > dealer.total()) {
        return Result::win;
    }
    return player.total() == dealer.total() ? Result::push : Result::loss;
}

struct Odds {
    double win = 0;
    double push = 0;
    double loss = 0;

    void add(Odds other, double weight) {
        win += weight * other.win;
        push += weight * other.push;
        loss += weight * other.loss;
    }
};

Odds terminalOdds(Result result) {
    switch (result) {
        case Result::win:
        case Result::blackjack:
            return {1, 0, 0};
        case Result::push:
            return {0, 1, 0};
        case Result::loss:
            return {0, 0, 1};
    }
    throw std::logic_error("Unknown round result");
}

// Each branch represents all physical cards with the same blackjack value.
Odds dealerOdds(Score player, bool playerNatural, Score dealer, RankCounts& unseen,
                int unseenCount, int dealerDrawsLeft) {
    if (dealer.cardCount >= 2 && (dealer.total() >= 17 || dealerDrawsLeft == 0)) {
        return terminalOdds(settle(player, playerNatural, dealer));
    }

    // The first unknown value is the hole card, which was already dealt.
    int nextDrawsLeft = dealerDrawsLeft;
    if (dealer.cardCount >= 2) {
        --nextDrawsLeft;
    }
    Odds odds;
    for (int value = 1; value <= 10; ++value) {
        int copies = unseen[value];
        if (copies == 0) {
            continue;
        }
        Score nextDealer = dealer;
        nextDealer.add(value);
        --unseen[value];
        odds.add(dealerOdds(player, playerNatural, nextDealer, unseen,
                           unseenCount - 1, nextDrawsLeft),
                 static_cast<double>(copies) / unseenCount);
        ++unseen[value];
    }
    return odds;
}

Odds standOdds(Score player, bool natural, Card upCard, RankCounts& unseen,
               int unseenCount, int drawable) {
    if (player.total() > 21) {
        return terminalOdds(Result::loss);
    }
    Score dealer;
    dealer.add(upCard.value());
    return dealerOdds(player, natural, dealer, unseen, unseenCount, drawable);
}

struct HitOdds {
    Odds result;
    double bust = 0;
};

HitOdds hitOnceOdds(Score player, Card upCard, RankCounts& unseen,
                    int unseenCount, int drawable) {
    HitOdds odds;
    for (int value = 1; value <= 10; ++value) {
        int copies = unseen[value];
        if (copies == 0) {
            continue;
        }
        double weight = static_cast<double>(copies) / unseenCount;
        Score nextPlayer = player;
        nextPlayer.add(value);
        --unseen[value];
        odds.result.add(standOdds(nextPlayer, false, upCard, unseen,
                                  unseenCount - 1, drawable - 1), weight);
        ++unseen[value];
        if (nextPlayer.total() > 21) {
            odds.bust += weight;
        }
    }
    return odds;
}

std::string chipText(Chips units) {
    return std::to_string(units / 2) + (units % 2 == 0 ? "" : ".5");
}

void showCards(const std::vector<Card>& cards) {
    for (Card card : cards) {
        std::cout << cardName(card) << ' ';
    }
    Score score = scoreCards(cards);
    std::cout << '(' << score.total();
    if (score.soft()) {
        std::cout << ", soft";
    }
    std::cout << ')';
}

void showOdds(const Hand& hand, Card upCard, RankCounts& unseen, int drawable,
              bool canHit) {
    int unseenCount = 0;
    for (int copies : unseen) {
        unseenCount += copies;
    }
    Score player = scoreCards(hand.cards);
    Odds stand = standOdds(player, player.natural() && !hand.fromSplit, upCard,
                           unseen, unseenCount, drawable);
    std::cout << std::fixed << std::setprecision(2)
              << "Stand now         | win " << 100 * stand.win
              << "% | push " << 100 * stand.push << "% | loss "
              << 100 * stand.loss << "%\n";
    if (canHit) {
        HitOdds hit = hitOnceOdds(player, upCard, unseen, unseenCount, drawable);
        std::cout << "Hit once, stand   | win " << 100 * hit.result.win
                  << "% | bust " << 100 * hit.bust << "%\n";
    }
}

bool takeBet(Player& player, std::size_t number) {
    std::cout << "\nPlayer " << number << " has " << chipText(player.balance)
              << " chips.\n";
    if (player.balance < 2) {
        std::cout << "Sitting out this round (minimum bet is 1 chip).\n";
        return true;
    }
    while (true) {
        std::cout << "Bet whole chips, or Q to quit: ";
        std::string line;
        if (!std::getline(std::cin, line)) {
            return false;
        }
        std::istringstream input(line);
        char extra;
        Chips bet;
        if (!(input >> bet)) {
            std::istringstream command(line);
            char choice;
            if (command >> choice && !(command >> extra) &&
                (choice == 'q' || choice == 'Q')) {
                return false;
            }
        } else if (!(input >> extra) && bet >= 1 && bet <= player.balance / 2) {
            player.balance -= 2 * bet;
            player.hands.push_back({{}, 2 * bet});
            return true;
        }
        std::cout << "Enter a whole number from 1 to " << player.balance / 2
                  << ", or Q.\n";
    }
}

bool playHands(Player& player, std::size_t number, Card upCard,
               std::vector<Card>& deck, RankCounts& unseen) {
    for (std::size_t index = 0; index < player.hands.size(); ++index) {
        while (true) {
            Hand& hand = player.hands[index];
            Score score = scoreCards(hand.cards);
            bool canHit = score.total() < 21 && !hand.splitAces && !deck.empty();
            bool afterInitialDeal = hand.cards.size() == 2;
            bool canDouble = canHit && afterInitialDeal && !hand.fromSplit &&
                             player.balance >= hand.bet;
            bool canSplit = canDouble && deck.size() >= 2 &&
                            hand.cards[0].rank == hand.cards[1].rank;

            std::cout << "\nPlayer " << number << ", hand " << index + 1 << ": ";
            showCards(hand.cards);
            std::cout << "\nDealer shows " << cardName(upCard) << " [hidden]\n";
            showOdds(hand, upCard, unseen, static_cast<int>(deck.size()), canHit);
            if (!canHit) {
                if (score.total() > 21) {
                    std::cout << "Bust.\n";
                } else if (score.natural() && !hand.fromSplit) {
                    std::cout << "Blackjack.\n";
                } else {
                    std::cout << "Hand stands.\n";
                }
                break;
            }

            std::cout << "[H]it  [S]tand";
            if (canDouble) {
                std::cout << "  [D]ouble";
            }
            if (canSplit) {
                std::cout << "  [P]air split";
            }
            std::cout << ": ";
            std::string line;
            if (!std::getline(std::cin, line)) {
                return false;
            }
            std::istringstream input(line);
            char choice;
            char extra;
            if (!(input >> choice) || input >> extra) {
                std::cout << "Enter one of the displayed choices.\n";
                continue;
            }
            if (choice == 's' || choice == 'S') {
                break;
            }
            if (choice == 'h' || choice == 'H') {
                hand.cards.push_back(drawVisible(deck, unseen));
            } else if (canDouble && (choice == 'd' || choice == 'D')) {
                player.balance -= hand.bet;
                hand.bet *= 2;
                hand.doubled = true;
                hand.cards.push_back(draw(deck));  // Face down until settlement.
                std::cout << "Doubled. One face-down card dealt. Hand stands.\n";
                break;
            } else if (canSplit && (choice == 'p' || choice == 'P')) {
                player.balance -= hand.bet;
                hand.fromSplit = true;
                hand.splitAces = hand.cards[0].rank == 1;
                Hand second{{hand.cards.back()}, hand.bet, true, false, hand.splitAces};
                hand.cards.pop_back();
                hand.cards.push_back(drawVisible(deck, unseen));
                second.cards.push_back(drawVisible(deck, unseen));
                player.hands.push_back(second);
                std::cout << "Split hand 1: ";
                showCards(player.hands[0].cards);
                std::cout << "\nSplit hand 2: ";
                showCards(player.hands[1].cards);
                std::cout << '\n';
            } else {
                std::cout << "Enter one of the displayed choices.\n";
            }
        }
    }
    return true;
}

bool playRound(std::vector<Player>& players, std::vector<Card>& deck) {
    RankCounts unseen{};
    for (Card card : deck) {
        ++unseen[card.value()];
    }
    for (Player& player : players) {
        if (!player.hands.empty()) {
            player.hands.front().cards.push_back(drawVisible(deck, unseen));
        }
    }
    Card upCard = drawVisible(deck, unseen);
    for (Player& player : players) {
        if (!player.hands.empty()) {
            player.hands.front().cards.push_back(drawVisible(deck, unseen));
        }
    }
    std::vector<Card> dealer{upCard, draw(deck)};
    std::cout << "\nOpening deal\n";
    for (std::size_t index = 0; index < players.size(); ++index) {
        if (!players[index].hands.empty()) {
            std::cout << "Player " << index + 1 << ": ";
            showCards(players[index].hands.front().cards);
            std::cout << '\n';
        }
    }
    for (std::size_t index = 0; index < players.size(); ++index) {
        if (!playHands(players[index], index + 1, upCard, deck, unseen)) {
            return false;
        }
    }

    std::cout << "\nDealer reveals ";
    showCards(dealer);
    std::cout << '\n';
    Score dealerScore = scoreCards(dealer);
    while (dealerScore.total() <= 16 && !deck.empty()) {
        Card next = draw(deck);
        dealer.push_back(next);
        dealerScore.add(next.value());
        std::cout << "Dealer hits: ";
        showCards(dealer);
        std::cout << '\n';
    }
    if (dealerScore.total() > 21) {
        std::cout << "Dealer busts.\n";
    } else if (dealerScore.natural()) {
        std::cout << "Dealer has blackjack.\n";
    } else {
        std::cout << "Dealer stands.\n";
    }

    for (std::size_t index = 0; index < players.size(); ++index) {
        Player& player = players[index];
        for (std::size_t h = 0; h < player.hands.size(); ++h) {
            const Hand& hand = player.hands[h];
            Score score = scoreCards(hand.cards);
            Result result = settle(score, score.natural() && !hand.fromSplit, dealerScore);
            std::cout << "Player " << index + 1 << ", hand " << h + 1;
            if (hand.doubled) {
                std::cout << " (doubled)";
            }
            std::cout << ": ";
            showCards(hand.cards);
            switch (result) {
                case Result::blackjack:
                    player.balance += 5 * hand.bet / 2;
                    std::cout << " - Blackjack win (+"
                              << chipText(3 * hand.bet / 2) << " chips).\n";
                    break;
                case Result::win:
                    player.balance += 2 * hand.bet;
                    std::cout << " - Win (+" << chipText(hand.bet) << " chips).\n";
                    break;
                case Result::push:
                    player.balance += hand.bet;
                    std::cout << " - Push (bet returned).\n";
                    break;
                case Result::loss:
                    std::cout << " - Loss (-" << chipText(hand.bet) << " chips).\n";
                    break;
            }
        }
        if (!player.hands.empty()) {
            std::cout << "Player " << index + 1 << " balance: "
                      << chipText(player.balance) << " chips.\n";
        }
    }
    return true;
}

int main() {
    std::cout << "Casino Blackjack | CIS7\n"
              << "Single 52-card deck, practice chips, dealer stands on soft 17.\n"
              << "Card suits: C = Clubs, D = Diamonds, H = Hearts, S = Spades.\n";
    int playerCount;
    while (true) {
        std::cout << "Number of players (1-4): ";
        std::string line;
        if (!std::getline(std::cin, line)) {
            return 0;
        }
        std::istringstream input(line);
        char extra;
        if (input >> playerCount && !(input >> extra) &&
            playerCount >= 1 && playerCount <= 4) {
            break;
        }
        std::cout << "Enter 1, 2, 3, or 4.\n";
    }

    std::vector<Player> players(playerCount);
    std::mt19937 generator(std::random_device{}());
    int round = 1;
    while (true) {
        std::cout << "\nRound " << round << '\n';
        for (std::size_t index = 0; index < players.size(); ++index) {
            players[index].hands.clear();
            if (!takeBet(players[index], index + 1)) {
                std::cout << "Game ended.\n";
                return 0;
            }
        }
        std::vector<Card> deck = makeDeck();
        std::shuffle(deck.begin(), deck.end(), generator);
        if (!playRound(players, deck)) {
            std::cout << "\nGame ended.\n";
            return 0;
        }
        if (std::none_of(players.begin(), players.end(),
                         [](const Player& player) { return player.balance >= 2; })) {
            std::cout << "No player has enough chips to bet again. Game ended.\n";
            return 0;
        }
        ++round;
    }
}

struct Player {
    Chips balance = 200;  // 100 chips
    std::vector<Hand> hands;
};

std::vector<Card> makeDeck() {
    std::vector<Card> deck;
    for (int suit = 0; suit < 4; ++suit) {
        for (int rank = 1; rank <= 13; ++rank) {
            deck.push_back({rank, suit});
        }
    }
    return deck;
}

Card draw(std::vector<Card>& deck) {
    Card card = deck.back();
    deck.pop_back();
    return card;
}

Card drawVisible(std::vector<Card>& deck, RankCounts& unseen) {
    Card card = draw(deck);
    --unseen[card.value()];
    return card;
