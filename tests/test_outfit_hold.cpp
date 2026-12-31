/*
 * A raid seat wears a named set of its own pieces for one raid, and gets its
 * former set back (#2003). The rules live in src/overseer_outfit_hold.h; the
 * expected values here are written out by hand, never computed by it.
 */

#include "overseer_outfit_hold.h"

#include <cstdio>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace OverseerOutfit;

namespace
{
int failures = 0;

void Check(char const* what, bool ok)
{
    if (ok)
        return;
    std::printf("FAIL %s\n", what);
    ++failures;
}

bool Has(std::string const& hay, std::string const& needle)
{
    return hay.find(needle) != std::string::npos;
}

// Slot numbers are the client's: head 0, chest 4, rings 10 and 11,
// main hand 15, off hand 16.
Hold FireHold()
{
    Hold hold;
    hold.owner = 77;
    hold.name = "Seat";
    hold.family = "ember";
    hold.pieces = {{0, 500}, {4, 504}};
    hold.former = {{0, 100}, {4, 104}};
    hold.until = 1000 + 21600;
    return hold;
}

WearFacts Ready()
{
    WearFacts facts;
    facts.inWorld = facts.alive = facts.storeReady = true;
    facts.raid = Raid::Stands;
    facts.worn[0] = 100;
    facts.worn[4] = 104;
    facts.carried = {{500, Place::Bags, NO_SLOT, false}, {504, Place::Bags, NO_SLOT, false}};
    return facts;
}

void TheOrdersText()
{
    Order const wear = ParseOrder("wear-outfit 0:500 4:504 for ember");
    Check("a wear order is read", wear.refusal.empty() && wear.verb == Verb::Wear);
    Check("its pieces keep slot and guid",
          wear.pieces == std::vector<Piece>({{0, 500}, {4, 504}}));
    Check("its family is read", wear.family == "ember");
    Check("the main hand is put on before the off hand, however it is written",
          ParseOrder("wear-outfit 16:516 15:515 for ember").pieces ==
              std::vector<Piece>({{15, 515}, {16, 516}}));
    Check("a back order is read",
          ParseOrder("outfit-back").refusal.empty() && ParseOrder("outfit-back").verb == Verb::Back);
    for (char const* bad : {"wear-outfit", "wear-outfit for ember", "wear-outfit 0:500",
                            "wear-outfit 19:500 for ember", "wear-outfit 0:0 for ember",
                            "wear-outfit 0:500 0:501 for ember", "wear-outfit 0:500 4:500 for ember",
                            "wear-outfit 0:5x for ember", "wear-outfit 0:99999999999 for ember",
                            "wear-outfit 0:500 for em'ber", "wear-outfit 0:500 for",
                            "outfit-back now", "outfit"})
        Check(bad, !ParseOrder(bad).refusal.empty());
}

void WhatRefusesAWearOrder()
{
    std::vector<Piece> const pieces = {{0, 500}, {4, 504}};
    Check("a ready seat may wear", WearRefusal(pieces, Ready(), nullptr).empty());
    WearFacts f = Ready();
    f.inCombat = true;
    Check("combat refuses", Has(WearRefusal(pieces, f, nullptr), "combat"));
    f = Ready();
    f.alive = false;
    Check("death refuses", Has(WearRefusal(pieces, f, nullptr), "dead"));
    f = Ready();
    f.person = true;
    Check("a person is never held", Has(WearRefusal(pieces, f, nullptr), "person"));
    f = Ready();
    f.storeReady = false;
    Check("no table, no hold", Has(WearRefusal(pieces, f, nullptr), "table"));
    f = Ready();
    f.raid = Raid::Over;
    Check("no raid order, no hold", Has(WearRefusal(pieces, f, nullptr), "raid"));
    f.raid = Raid::Unknown;
    Check("an unread raid order is no yes", !WearRefusal(pieces, f, nullptr).empty());
    f = Ready();
    f.carried.pop_back();
    std::string const missing = WearRefusal(pieces, f, nullptr);
    Check("a missing piece is named", Has(missing, "504") && !Has(missing, "500"));
    f = Ready();
    f.carried[1].place = Place::Bank;
    Check("a banked piece is named as banked",
          Has(WearRefusal(pieces, f, nullptr), "504") &&
              Has(WearRefusal(pieces, f, nullptr), "bank"));
    Hold hold = FireHold();
    Check("the same order again is allowed", WearRefusal(pieces, Ready(), &hold).empty());
    Check("another set is refused while one stands",
          Has(WearRefusal({{0, 500}}, Ready(), &hold), "outfit-back"));
    hold.returning = true;
    Check("no new order while the former set is on its way back",
          !WearRefusal(pieces, Ready(), &hold).empty());
}

void WhatTheFormerSetHolds()
{
    WearFacts f = Ready();
    Check("the pieces taken off are remembered",
          FormerSet({{0, 500}, {4, 504}}, f) == std::vector<Piece>({{0, 100}, {4, 104}}));
    f.worn[4] = 0;
    Check("an empty slot is remembered as empty",
          FormerSet({{4, 504}}, f) == std::vector<Piece>({{4, 0}}));
    f = Ready();
    f.worn[10] = 110;
    f.worn[11] = 111;
    f.carried = {{111, Place::Worn, 11, false}};
    Check("a ring moved across is remembered in both slots",
          FormerSet({{10, 111}}, f) == std::vector<Piece>({{10, 110}, {11, 111}}));
    f.worn[15] = 115;
    f.worn[16] = 116;
    f.carried = {{600, Place::Bags, NO_SLOT, true}};
    Check("a two-hander is remembered with the off hand it empties",
          FormerSet({{15, 600}}, f) == std::vector<Piece>({{15, 115}, {16, 116}}));
}

void TheWall()
{
    Hold const hold = FireHold();
    MoveFacts move;
    move.slot = 0;
    move.wornGuid = 500;
    Check("a held piece stays on", !MayMove(&hold, move));
    Check("nobody without a hold is refused", MayMove(nullptr, move));
    MoveFacts other = move;
    other.slot = 7;
    other.wornGuid = 107;
    Check("another slot changes as before", MayMove(&hold, other));
    other = move;
    other.wornGuid = 501;
    Check("a slot whose held piece is gone is free", MayMove(&hold, other));
    other = move;
    other.broken = true;
    Check("a broken piece frees its slot", MayMove(&hold, other));
    other = move;
    other.loading = true;
    Check("nothing is refused while loading", MayMove(&hold, other));
    other = move;
    other.person = true;
    Check("a person is never refused", MayMove(&hold, other));

    Register reg;
    reg.Put(hold);
    {
        Pass const pass(77);
        Check("the order's own swap passes", reg.MayMove(77, move));
        Hold second = hold;
        second.owner = 78;
        reg.Put(second);
        Check("a pass is for one character", !reg.MayMove(78, move));
    }
    Check("the hold still stands after the pass", !reg.MayMove(77, move) && reg.Find(77));
    reg.Erase(77);
    reg.Erase(78);
    Check("no hold is left", !reg.Any() && reg.MayMove(77, move));
}

void WhenAHoldEnds()
{
    StepFacts f;
    f.now = 2000;
    f.present = true;
    f.raid = Raid::Stands;
    Hold hold = FireHold();
    Check("a standing raid keeps the hold", StepHold(hold, f).action == Action::Keep);

    hold = FireHold();
    f.raid = Raid::Over;
    Check("one read of a gone order is not the end", StepHold(hold, f).action == Action::Keep);
    f.now = 2061;
    Step const over = StepHold(hold, f);
    Check("the raid's end or a cancel begins the way back",
          over.action == Action::BeginReturn && Has(over.why, "raid"));

    hold = FireHold();
    f.now = 2000;
    StepHold(hold, f);
    f.raid = Raid::Stands;
    f.now = 2030;
    StepHold(hold, f);
    f.raid = Raid::Over;
    f.now = 2070;
    Check("an order that came back starts the count again",
          StepHold(hold, f).action == Action::Keep);

    hold = FireHold();
    f.raid = Raid::Unknown;
    f.now = 22599;
    Check("an unread order keeps the hold", StepHold(hold, f).action == Action::Keep);
    f.now = 22600;
    Step const late = StepHold(hold, f);
    Check("six hours end it, whatever the raid says",
          late.action == Action::BeginReturn && Has(late.why, "limit"));

    hold = FireHold();
    f.now = 90000;
    f.present = false;
    Check("an absent seat keeps its debt", StepHold(hold, f).action == Action::Keep);

    hold = FireHold();
    f.present = true;
    f.raid = Raid::Stands;
    f.now = 2000;
    f.person = true;
    Check("a client that just connected is not yet a person",
          StepHold(hold, f).action == Action::Keep);
    f.now = 2060;
    Check("a person ends the hold", StepHold(hold, f).action == Action::Drop);

    hold = FireHold();
    hold.returning = true;
    f.person = false;
    Check("a seat in combat waits", StepHold(hold, f).action == Action::Keep);
    f.ready = true;
    for (int i = 0; i < 40; ++i)
        Check("a ready seat is given back", StepHold(hold, f).action == Action::Return);
    Check("a way back that never works is let go", StepHold(hold, f).action == Action::Drop);
}

void TheWayBack()
{
    Hold const hold = FireHold();
    Check("the former piece goes back on", NextBack(hold, {0, 100}, 500, true) == Back::PutOn);
    Check("a slot already right is done", NextBack(hold, {0, 100}, 100, true) == Back::Done);
    Check("a former piece that is gone is done", NextBack(hold, {0, 100}, 500, false) == Back::Gone);
    Check("a slot that was empty is emptied", NextBack(hold, {0, 0}, 500, false) == Back::TakeOff);
    Check("a slot that was empty and is empty is done",
          NextBack(hold, {0, 0}, 0, false) == Back::Done);
    Check("a new piece in a slot that was empty stays",
          NextBack(hold, {0, 0}, 900, false) == Back::Done);
}

// A character's slots and bags. Every move out of a worn slot asks the register
// first, as the server does.
struct FakeCharacter
{
    Register& holds;
    Worn worn{};
    std::set<std::uint32_t> bags;
    std::uint32_t twoHander = 0;
    bool bagsFull = false;

    std::uint32_t WornIn(std::uint8_t slot) const { return worn[slot]; }
    bool Carries(std::uint32_t guid) const
    {
        for (std::uint32_t const on : worn)
            if (on == guid)
                return true;
        return bags.count(guid) != 0;
    }
    bool MayLeave(std::uint8_t slot) const
    {
        MoveFacts move;
        move.slot = slot;
        move.wornGuid = worn[slot];
        return !worn[slot] || holds.MayMove(77, move);
    }
    void PutOn(std::uint32_t guid, std::uint8_t slot)
    {
        for (std::uint8_t from = 0; from < SLOTS; ++from)
            if (worn[from] == guid)
            {
                if (MayLeave(from) && MayLeave(slot))
                    std::swap(worn[from], worn[slot]);
                return;
            }
        if (!bags.count(guid) || !MayLeave(slot) || (guid == twoHander && !MayLeave(16)))
            return;
        bags.erase(guid);
        if (worn[slot])
            bags.insert(worn[slot]);
        worn[slot] = guid;
        if (guid == twoHander && worn[16])
        {
            bags.insert(worn[16]);
            worn[16] = 0;
        }
    }
    void TakeOff(std::uint8_t slot)
    {
        if (bagsFull || !worn[slot] || !MayLeave(slot))
            return;
        bags.insert(worn[slot]);
        worn[slot] = 0;
    }
};

void AWholeRaidEvening()
{
    // Head, chest, two rings that change places, a two-hander over a pair, and
    // a cloak in a slot that was bare.
    Register holds;
    FakeCharacter who{holds, {}, {}};
    who.worn[0] = 100;
    who.worn[10] = 110;
    who.worn[11] = 111;
    who.worn[15] = 115;
    who.worn[16] = 116;
    who.bags = {500, 514, 600};
    who.twoHander = 600;
    Worn const usual = who.worn;

    WearFacts f;
    f.worn = who.worn;
    f.carried = {{500, Place::Bags, NO_SLOT, false},
                 {111, Place::Worn, 11, false},
                 {514, Place::Bags, NO_SLOT, false},
                 {600, Place::Bags, NO_SLOT, true}};
    Hold hold;
    hold.owner = 77;
    hold.pieces = {{0, 500}, {10, 111}, {14, 514}, {15, 600}};
    hold.former = FormerSet(hold.pieces, f);
    holds.Put(hold);
    WearPieces(who, hold.owner, hold.pieces);
    Check("every named piece is on", AllWorn(hold.pieces, who.worn));

    who.PutOn(100, 0);
    who.PutOn(110, 10);
    who.TakeOff(14);
    who.PutOn(115, 15);
    Check("no other writer gets a held piece off", AllWorn(hold.pieces, who.worn));
    who.bags.insert(107);
    who.PutOn(107, 7);
    Check("a free slot still changes", who.worn[7] == 107);
    who.TakeOff(7);

    who.bagsFull = true;
    hold.returning = true;
    std::vector<Piece> gone = GiveBack(who, hold);
    Check("full bags leave only the slot that must be emptied owed",
          gone.empty() && hold.former == std::vector<Piece>({{14, 0}}));
    who.bagsFull = false;
    gone = GiveBack(who, hold);
    Check("the usual set is back in every slot",
          gone.empty() && hold.former.empty() && who.worn == usual);

    who.bags.erase(500);
    who.worn[0] = 500;
    who.bags.erase(100);
    hold.former = {{0, 100}};
    gone = GiveBack(who, hold);
    Check("a former piece that is gone is said, and owed no longer",
          gone == std::vector<Piece>({{0, 100}}) && hold.former.empty() && who.worn[0] == 500);
}

void ARestart()
{
    std::vector<Piece> const pieces = {{0, 500}, {15, 4294967295u}, {16, 0}};
    std::vector<Piece> read;
    Check("the stored text is plain", EncodePieces(pieces) == "0:500 15:4294967295 16:0");
    Check("it reads back", DecodePieces("0:500 15:4294967295 16:0", read) && read == pieces);
    Check("a damaged text is refused", !DecodePieces("0:500 x", read));

    std::string const sql = UpsertSql(FireHold());
    Check("the row holds the former set and the limit",
          Has(sql, "REPLACE INTO overseer_outfit_hold") && Has(sql, "'0:100 4:104'") &&
              Has(sql, "22600") && Has(sql, "'ember'"));
    Check("the row is taken away by owner",
          DeleteSql(77) == "DELETE FROM overseer_outfit_hold WHERE owner_guid = 77");

    Hold restored = FireHold();
    StepFacts f;
    f.present = true;
    f.raid = Raid::Stands;
    f.now = 5000;
    Check("a hold read back inside its limit stands",
          StepHold(restored, f).action == Action::Keep);
    f.now = 30000;
    Check("a hold read back after its limit goes back",
          StepHold(restored, f).action == Action::BeginReturn);
}

void TheAnswer()
{
    WearFacts f = Ready();
    f.worn[0] = 500;
    Check("piece by piece, what is worn now",
          AnswerJson({{0, 500}, {4, 504}}, f.worn, "partial") ==
              "{\"outcome\":\"partial\",\"slots\":[{\"slot\":0,\"want\":500,\"worn\":500,"
              "\"ok\":true},{\"slot\":4,\"want\":504,\"worn\":104,\"ok\":false}]}");
    Check("one wrong slot is not all worn", !AllWorn({{0, 500}, {4, 504}}, f.worn));
    f.worn[4] = 504;
    Check("all worn is all worn", AllWorn({{0, 500}, {4, 504}}, f.worn));
}
} // namespace

int main()
{
    TheOrdersText();
    WhatRefusesAWearOrder();
    WhatTheFormerSetHolds();
    TheWall();
    WhenAHoldEnds();
    TheWayBack();
    AWholeRaidEvening();
    ARestart();
    TheAnswer();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("ok test_outfit_hold\n");
    return 0;
}
