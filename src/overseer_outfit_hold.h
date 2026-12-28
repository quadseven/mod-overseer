#ifndef OVERSEER_OUTFIT_HOLD_H
#define OVERSEER_OUTFIT_HOLD_H

// THE OUTFIT HOLD (#2003): a raid seat wears a named set of pieces it already
// carries for one raid, and gets its former set back afterwards.
//
// ONE WALL FOR BOTH WRITERS. The gear sweep and the bots' own upgrade pass both
// end in Player::SwapItem, which asks PLAYERHOOK_CAN_UNEQUIP_ITEM before a worn
// piece moves. While a hold stands, that hook refuses a move of a held piece.
//
// - Only a slot that still wears its held piece, unbroken, is refused, so a
//   piece that is gone frees its slot by itself.
// - The order's own swaps carry a Pass for that one call; the hold stands.
// - A person, and a character that is still loading, are never refused.
// - The former set and the time limit are a database row written before the
//   first piece moves, so a restart owes the same gear back.
// - A slot given back is struck from the row at once, so the way back only ever
//   gets shorter, and it is let go after RETURN_TRIES polls that did not end it.
//
// PURE C++17. No AzerothCore include and no clock read: `now` is a parameter,
// so tests/test_outfit_hold.cpp steps time by hand.

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

namespace OverseerOutfit
{

constexpr std::uint8_t SLOTS = 19;  // the equipment slots, head to tabard
constexpr std::uint8_t MAIN_HAND = 15;
constexpr std::uint8_t OFF_HAND = 16;
constexpr std::uint8_t NO_SLOT = 255;
// Longer than one raid evening.
constexpr std::int64_t LIMIT_SECONDS = 6 * 3600;
// A raid order must read as gone for this long: a failed read looks the same.
constexpr std::int64_t RAID_OVER_SECONDS = 60;
// A streaming client connects before its bot AI is attached, and looks like a
// person until then.
constexpr std::int64_t PERSON_SECONDS = 60;
constexpr unsigned RETURN_TRIES = 40;

constexpr char const* WEAR_VERB = "wear-outfit";
constexpr char const* BACK_VERB = "outfit-back";

struct Piece
{
    std::uint8_t slot = 0;
    std::uint32_t guid = 0;  // the item instance; 0 is an empty slot
    bool operator==(Piece const& o) const { return slot == o.slot && guid == o.guid; }
};

using Worn = std::array<std::uint32_t, SLOTS>;

// ---------------------------------------------------------------- the order

enum class Verb
{
    Wear,
    Back
};

struct Order
{
    Verb verb = Verb::Wear;
    std::vector<Piece> pieces;
    std::string family;
    std::string refusal;  // empty when the order was understood
};

inline bool ReadNumber(std::string const& text, std::uint64_t max, std::uint64_t& out)
{
    if (text.empty() || text.size() > 10)
        return false;
    out = 0;
    for (char const c : text)
    {
        if (c < '0' || c > '9')
            return false;
        out = out * 10 + std::uint64_t(c - '0');
    }
    return out <= max;
}

inline bool ReadPiece(std::string const& word, Piece& piece)
{
    std::size_t const colon = word.find(':');
    std::uint64_t slot = 0;
    std::uint64_t guid = 0;
    if (colon == std::string::npos || !ReadNumber(word.substr(0, colon), SLOTS - 1, slot) ||
        !ReadNumber(word.substr(colon + 1), 0xFFFFFFFFu, guid))
        return false;
    piece.slot = std::uint8_t(slot);
    piece.guid = std::uint32_t(guid);
    return true;
}

// `wear-outfit <slot>:<item guid> ... for <family>`, or `outfit-back`.
inline Order ParseOrder(std::string const& command)
{
    std::istringstream in(command);
    std::string word;
    in >> word;
    Order order;
    auto refuse = [&order](std::string const& why)
    {
        order.refusal = why;
        return order;
    };
    if (word == BACK_VERB)
    {
        order.verb = Verb::Back;
        return in >> word ? refuse("outfit-back takes no other word") : order;
    }
    if (word != WEAR_VERB)
        return refuse("not an outfit order");
    bool named = false;
    while (in >> word)
    {
        if (word == "for")
        {
            named = true;
            break;
        }
        Piece piece;
        if (!ReadPiece(word, piece) || !piece.guid)
            return refuse("a piece is written <slot 0-18>:<item guid>");
        for (Piece const& other : order.pieces)
            if (other.slot == piece.slot || other.guid == piece.guid)
                return refuse("a slot or a piece is named twice");
        order.pieces.push_back(piece);
    }
    // The main hand goes on before the off hand: a shield is refused while a
    // two-hander is still worn.
    std::sort(order.pieces.begin(), order.pieces.end(),
              [](Piece const& a, Piece const& b) { return a.slot < b.slot; });
    while (in >> word)
        order.family += (order.family.empty() ? "" : " ") + word;
    if (order.pieces.empty())
        return refuse("no piece is named");
    if (!named || order.family.empty() || order.family.size() > 64)
        return refuse("the order names no family: ... for <family>");
    // The family is stored, so nothing that could end an SQL literal is read.
    for (char const c : order.family)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
              c == ' ' || c == '-' || c == '_'))
            return refuse("the family's name holds a character no family has");
    return order;
}

// ------------------------------------------------------------------ the hold

struct Hold
{
    std::uint32_t owner = 0;  // the character's guid
    std::string name;
    std::string family;
    std::vector<Piece> pieces;
    std::vector<Piece> former;  // what is still owed back
    std::int64_t until = 0;
    bool returning = false;
    // Not stored: a restart starts these counts again.
    std::int64_t overSince = 0;
    std::int64_t personSince = 0;
    unsigned tries = 0;
};

enum class Raid
{
    Unknown,
    Stands,
    Over
};

enum class Place
{
    Bags,
    Worn,
    Bank
};

struct Carried
{
    std::uint32_t guid = 0;
    Place place = Place::Bags;
    std::uint8_t slot = NO_SLOT;  // the slot it is worn in now
    bool emptiesOffHand = false;  // a two-hander this character needs both hands for
};

struct WearFacts
{
    bool inWorld = false;
    bool alive = false;
    bool inCombat = false;
    bool person = false;
    bool storeReady = false;
    Raid raid = Raid::Unknown;
    Worn worn{};
    std::vector<Carried> carried;
};

inline Carried const* FindCarried(WearFacts const& facts, std::uint32_t guid)
{
    for (Carried const& item : facts.carried)
        if (item.guid == guid)
            return &item;
    return nullptr;
}

// Empty when the order may be carried out. Nothing has moved when it is not.
inline std::string WearRefusal(std::vector<Piece> const& pieces, WearFacts const& facts,
                               Hold const* standing)
{
    if (!facts.inWorld)
        return "the character is not in the world";
    if (facts.person)
        return "a person is playing this character";
    if (!facts.storeReady)
        return "the table overseer_outfit_hold is missing, so a restart would forget the former set";
    if (!facts.alive)
        return "the character is dead";
    if (facts.inCombat)
        return "the character is in combat";
    if (standing && standing->returning)
        return "the former set is still on its way back";
    if (standing && !(standing->pieces == pieces))
        return "another set is held; send outfit-back first";
    if (facts.raid != Raid::Stands)
        return "no raid order stands for that family";
    std::string missing;
    for (Piece const& piece : pieces)
    {
        Carried const* item = FindCarried(facts, piece.guid);
        if (item && item->place != Place::Bank)
            continue;
        missing += (missing.empty() ? "" : ", ") + std::string("piece ") +
                   std::to_string(piece.guid) + " for slot " + std::to_string(piece.slot) +
                   (item ? " is in the bank" : " is not carried");
    }
    return missing;
}

// What every slot the order touches wears now: the named slots, the slot a
// named piece is worn in today, and the off hand a two-hander empties.
inline std::vector<Piece> FormerSet(std::vector<Piece> const& pieces, WearFacts const& facts)
{
    std::array<bool, SLOTS> touched{};
    for (Piece const& piece : pieces)
    {
        touched[piece.slot] = true;
        Carried const* item = FindCarried(facts, piece.guid);
        if (!item)
            continue;
        if (item->place == Place::Worn && item->slot < SLOTS)
            touched[item->slot] = true;
        if (piece.slot == MAIN_HAND && item->emptiesOffHand)
            touched[OFF_HAND] = true;
    }
    std::vector<Piece> former;
    for (std::uint8_t slot = 0; slot < SLOTS; ++slot)
        if (touched[slot])
            former.push_back({slot, facts.worn[slot]});
    return former;
}

// ------------------------------------------------------------------ the wall

struct MoveFacts
{
    std::uint8_t slot = NO_SLOT;
    std::uint32_t wornGuid = 0;
    bool broken = false;
    bool loading = false;
    bool person = false;
};

inline bool Holds(Hold const& hold, std::uint8_t slot, std::uint32_t wornGuid)
{
    for (Piece const& piece : hold.pieces)
        if (piece.slot == slot)
            return piece.guid == wornGuid;
    return false;
}

inline bool MayMove(Hold const* hold, MoveFacts const& move)
{
    return !hold || move.loading || move.person || move.broken ||
           !Holds(*hold, move.slot, move.wornGuid);
}

// Lets one character's own order through for as long as it lives, on this
// thread only. SwapItem asks the hook on the thread that called it.
class Pass
{
public:
    explicit Pass(std::uint32_t owner) : _before(Current()) { Current() = owner; }
    ~Pass() { Current() = _before; }
    Pass(Pass const&) = delete;
    Pass& operator=(Pass const&) = delete;
    static std::uint32_t& Current()
    {
        static thread_local std::uint32_t owner = 0;
        return owner;
    }

private:
    std::uint32_t _before;
};

// Written by the world thread, asked by the map threads.
class Register
{
public:
    // Lock-free, so a world without a hold pays one read per question.
    bool Any() const { return _count.load(std::memory_order_acquire) != 0; }

    bool MayMove(std::uint32_t owner, MoveFacts const& move) const
    {
        if (!Any() || Pass::Current() == owner)
            return true;
        std::lock_guard<std::mutex> guard(_lock);
        auto const it = _holds.find(owner);
        return OverseerOutfit::MayMove(it == _holds.end() ? nullptr : &it->second, move);
    }

    void Put(Hold const& hold)
    {
        std::lock_guard<std::mutex> guard(_lock);
        _holds[hold.owner] = hold;
        _count.store(_holds.size(), std::memory_order_release);
    }

    void Erase(std::uint32_t owner)
    {
        std::lock_guard<std::mutex> guard(_lock);
        _holds.erase(owner);
        _count.store(_holds.size(), std::memory_order_release);
    }

    bool Find(std::uint32_t owner, Hold* out = nullptr) const
    {
        std::lock_guard<std::mutex> guard(_lock);
        auto const it = _holds.find(owner);
        if (it == _holds.end())
            return false;
        if (out)
            *out = it->second;
        return true;
    }

    std::vector<Hold> All() const
    {
        std::lock_guard<std::mutex> guard(_lock);
        std::vector<Hold> all;
        for (auto const& entry : _holds)
            all.push_back(entry.second);
        return all;
    }

private:
    mutable std::mutex _lock;
    std::map<std::uint32_t, Hold> _holds;
    std::atomic<std::size_t> _count{0};
};

// -------------------------------------------------------------- when it ends

enum class Action
{
    Keep,
    BeginReturn,  // mark it returning, store that, then return
    Return,       // try to give back what is still owed
    Drop          // forget it; nothing more is moved
};

struct StepFacts
{
    std::int64_t now = 0;
    bool present = false;  // in the world
    bool ready = false;    // alive and out of combat
    bool person = false;
    Raid raid = Raid::Unknown;
};

struct Step
{
    Action action = Action::Keep;
    std::string why;
};

inline Step StepHold(Hold& hold, StepFacts const& facts)
{
    if (facts.raid != Raid::Over)
        hold.overSince = 0;
    else if (!hold.overSince)
        hold.overSince = facts.now;
    if (!facts.present)
        return {};
    if (!facts.person)
        hold.personSince = 0;
    else
    {
        if (!hold.personSince)
            hold.personSince = facts.now;
        if (facts.now - hold.personSince >= PERSON_SECONDS)
            return {Action::Drop, "a person is playing"};
        return {};
    }
    if (hold.returning)
    {
        if (!facts.ready)
            return {};
        if (hold.tries >= RETURN_TRIES)
            return {Action::Drop, "the former set could not be put back"};
        ++hold.tries;
        return {Action::Return, ""};
    }
    if (facts.now >= hold.until)
        return {Action::BeginReturn, "the time limit passed"};
    if (hold.overSince && facts.now - hold.overSince >= RAID_OVER_SECONDS)
        return {Action::BeginReturn, "the raid is over or was cancelled"};
    return {};
}

enum class Back
{
    Done,
    Gone,  // the former piece is no longer carried
    PutOn,
    TakeOff
};

inline Back NextBack(Hold const& hold, Piece const& former, std::uint32_t wornGuid,
                     bool formerCarried)
{
    if (former.guid == wornGuid)
        return Back::Done;
    if (former.guid)
        return formerCarried ? Back::PutOn : Back::Gone;
    // The slot was empty. Only a piece the order put on comes off.
    for (Piece const& piece : hold.pieces)
        if (piece.guid == wornGuid)
            return Back::TakeOff;
    return Back::Done;
}

// The two loops that move gear, over a character that can say WornIn(slot) and
// Carries(guid), and is asked to PutOn(guid, slot) and TakeOff(slot). The server
// returns nothing for a swap, so a slot is always read again, never believed.
template <class Character>
void WearPieces(Character& who, std::uint32_t owner, std::vector<Piece> const& pieces)
{
    Pass const pass(owner);
    for (Piece const& piece : pieces)
        if (who.WornIn(piece.slot) != piece.guid)
            who.PutOn(piece.guid, piece.slot);
}

// One round. Strikes each slot that is right again from `hold.former` and
// returns the former pieces that are no longer carried, struck as well.
template <class Character>
std::vector<Piece> GiveBack(Character& who, Hold& hold)
{
    Pass const pass(hold.owner);
    std::vector<Piece> owed;
    std::vector<Piece> gone;
    for (Piece const& former : hold.former)
    {
        Back const next = NextBack(hold, former, who.WornIn(former.slot),
                                   former.guid && who.Carries(former.guid));
        if (next == Back::PutOn)
            who.PutOn(former.guid, former.slot);
        else if (next == Back::TakeOff)
            who.TakeOff(former.slot);
        else if (next == Back::Gone)
            gone.push_back(former);
        if ((next == Back::PutOn || next == Back::TakeOff) &&
            who.WornIn(former.slot) != former.guid)
            owed.push_back(former);
    }
    hold.former = owed;
    return gone;
}

// ------------------------------------------------------------------ the row

inline std::string EncodePieces(std::vector<Piece> const& pieces)
{
    std::string text;
    for (Piece const& piece : pieces)
        text += (text.empty() ? "" : " ") + std::to_string(piece.slot) + ":" +
                std::to_string(piece.guid);
    return text;
}

inline bool DecodePieces(std::string const& text, std::vector<Piece>& out)
{
    out.clear();
    std::istringstream in(text);
    std::string word;
    while (in >> word)
    {
        Piece piece;
        if (!ReadPiece(word, piece))
            return false;
        out.push_back(piece);
    }
    return true;
}

// Names are letters only by the server's rule, and ParseOrder read the family.
inline std::string UpsertSql(Hold const& hold)
{
    std::ostringstream sql;
    sql << "REPLACE INTO overseer_outfit_hold "
           "(owner_guid, name, family, pieces, former, hold_until, returning_gear) VALUES ("
        << hold.owner << ", '" << hold.name << "', '" << hold.family << "', '"
        << EncodePieces(hold.pieces) << "', '" << EncodePieces(hold.former) << "', "
        << hold.until << ", " << (hold.returning ? 1 : 0) << ")";
    return sql.str();
}

inline std::string DeleteSql(std::uint32_t owner)
{
    return "DELETE FROM overseer_outfit_hold WHERE owner_guid = " + std::to_string(owner);
}

// ---------------------------------------------------------------- the answer

inline bool AllWorn(std::vector<Piece> const& pieces, Worn const& worn)
{
    for (Piece const& piece : pieces)
        if (worn[piece.slot] != piece.guid)
            return false;
    return true;
}

// At most 19 slots of under 60 characters.
inline std::string AnswerJson(std::vector<Piece> const& pieces, Worn const& worn,
                              std::string const& outcome)
{
    std::ostringstream json;
    json << "{\"outcome\":\"" << outcome << "\",\"slots\":[";
    for (std::size_t i = 0; i < pieces.size(); ++i)
        json << (i ? "," : "") << "{\"slot\":" << unsigned(pieces[i].slot)
             << ",\"want\":" << pieces[i].guid << ",\"worn\":" << worn[pieces[i].slot]
             << ",\"ok\":" << (worn[pieces[i].slot] == pieces[i].guid ? "true" : "false") << "}";
    json << "]}";
    return json.str();
}

}  // namespace OverseerOutfit

#endif
