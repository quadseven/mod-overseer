/*
 * A character standing in lava wades out, and no hold keeps it there.
 *
 * THE FINDING (a public tracker ticket on repeated deaths at the Blackrock
 * Mountain graveyard exit in Burning Steppes). Over seven days one patch of
 * lava beside that graveyard held 118 of the zone's lava deaths across ten
 * characters. Every one of the 118 points lies over a polygon the navmesh
 * tags MAGMA, which a bot's path filter excludes, so the walk did not route
 * through the lava. And the death rows say the character did not walk into it
 * either: the position sampled seconds before each death equals the death
 * position, and the movement generator on every row is idle. A character
 * that is placed in lava, or revived in it, and then stands still burns to
 * death in about seven seconds; the revival hold stands a character still for
 * twenty, and the hold register pins it where it is on every tick.
 *
 * THE RULE. A hold never pins a character whose feet are in lethal liquid,
 * the revival hold is not taken there, and a living character in lethal
 * liquid walks to the nearest dry ground it can measure.
 *
 * THE REPEAT (#1638). The nearest dry sample can be a rock inside the lava
 * field. A character was sent to one, stood in lava again seconds later, and
 * was sent to the next, five times in 80 seconds, 4 and 8 yards at a time. A
 * wade that follows another within a minute searches further out and asks for
 * dry ground round the point, and every point is read once more from its own
 * height before it is chosen.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else. The second
 * half reads src/mod_overseer.cpp as text, because the adapter cannot be
 * compiled without a core: it pins that each place a character can be held
 * asks the rule.
 */

#include "overseer_decisions.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using OverseerDecisions::ActiveWadeRepeats;
using OverseerDecisions::HeldStillFacts;
using OverseerDecisions::LegCrossesLethalLiquid;
using OverseerDecisions::LegLineCrossesLethalLiquid;
using OverseerDecisions::MayResumeAfterWade;
using OverseerDecisions::PickWadeOut;
using OverseerDecisions::GUILD_WADE_CAP;
using OverseerDecisions::GUILD_WADE_WINDOW_SECONDS;
using OverseerDecisions::GuildLavaCapFacts;
using OverseerDecisions::GuildLavaCapNext;
using OverseerDecisions::GuildLavaCapStep;
using OverseerDecisions::PickWadeOutRepeat;
using OverseerDecisions::PruneGuildWadeWindow;
using OverseerDecisions::MoveGenerator;
using OverseerDecisions::RetakeTheHold;
using OverseerDecisions::SayWadeMover;
using OverseerDecisions::WadeMoverFacts;
using OverseerDecisions::WadeMoverLine;
using OverseerDecisions::WadeMoverName;
using OverseerDecisions::WadeOutPick;
using OverseerDecisions::WadeRepeats;

namespace
{

int failures = 0;

void Check(char const* what, bool got, bool want)
{
    if (got == want)
        return;
    std::printf("FAIL %s: got %s, wanted %s\n", what, got ? "true" : "false",
                want ? "true" : "false");
    ++failures;
}

void CheckNear(char const* what, float got, float want, float tolerance)
{
    if (std::fabs(got - want) <= tolerance)
        return;
    std::printf("FAIL %s: got %.2f, wanted %.2f\n", what, got, want);
    ++failures;
}

bool Has(std::string const& text, char const* needle, std::size_t from = 0)
{
    return text.find(needle, from) != std::string::npos;
}

// A lake: lava inside a disc, dry ground outside it. `shoreZ` is the dry
// surface, `lavaZ` the lava's. A point with no ground in reach answers false.
struct Lake
{
    float cx, cy, radius;
    float lavaZ = 128.f;
    float shoreZ = 134.f;
    // A hole in the world where nothing can be measured.
    bool hole = false;
    float holeX = 0.f, holeY = 0.f, holeRadius = 0.f;

    bool operator()(float x, float y, float /*from*/, float& out, bool& lethal) const
    {
        lethal = false;
        if (hole && std::hypot(x - holeX, y - holeY) <= holeRadius)
            return false;
        if (std::hypot(x - cx, y - cy) <= radius)
        {
            out = lavaZ;
            lethal = true;
            return true;
        }
        out = shoreZ;
        return true;
    }
};

// A lava field with dry rocks standing in it: lava inside the disc except on
// a rock, dry ground outside the disc.
struct Rock
{
    float x, y, radius;
};
struct RockyField
{
    float radius;
    Rock rocks[3];
    float lavaZ = 128.f;
    float rockZ = 128.5f;
    float shoreZ = 129.f;

    bool OnRock(float x, float y, float slack = 0.f) const
    {
        for (Rock const& rock : rocks)
            if (std::hypot(x - rock.x, y - rock.y) <= rock.radius + slack)
                return true;
        return false;
    }

    bool operator()(float x, float y, float /*from*/, float& out, bool& lethal) const
    {
        lethal = false;
        if (std::hypot(x, y) > radius)
        {
            out = shoreZ;
            return true;
        }
        if (OnRock(x, y))
        {
            out = rockZ;
            return true;
        }
        out = lavaZ;
        lethal = true;
        return true;
    }
};

// A lake with a shelf over its east side: read from the feet the shelf is the
// first surface found and it is dry, read from above the shelf a second lava
// flow lies over it. Everything else is the lake.
struct ShelfLake
{
    Lake lake;
    float shelfZ = 136.f;
    mutable int readsFromAboveTheShelf = 0;

    bool operator()(float x, float y, float from, float& out, bool& lethal) const
    {
        if (std::hypot(x - 4.f, y) <= 1.f)
        {
            if (from > shelfZ + 5.f)
            {
                ++readsFromAboveTheShelf;
                out = shelfZ + 8.f;
                lethal = true;
                return true;
            }
            lethal = false;
            out = shelfZ;
            return true;
        }
        return lake(x, y, from, out, lethal);
    }
};

HeldStillFacts Held(bool inLava)
{
    HeldStillFacts f;
    f.present = true;
    f.pastDeadline = false;
    f.walkingOnPurpose = false;
    f.inCombat = false;
    f.inFlight = false;
    f.driftYards = 30.f;
    f.feetInLethalLiquid = inLava;
    return f;
}

}  // namespace

int main()
{
    // THE HOLD REGISTER. A drifted character is normally pinned back to where
    // it was held; in lava it is not, or the pin is what kills it.
    Check("a drifted character on dry ground is re-taken", RetakeTheHold(Held(false), 3.f), true);
    Check("a character in lava is never re-taken", RetakeTheHold(Held(true), 3.f), false);
    Check("a character in lava is not re-taken at zero slack either",
          RetakeTheHold(Held(true), 0.f), false);

    // THE WADE. A character 25 yards inside a lake of radius 40 walks to the
    // nearest shore, and the pick is dry, outside the lake, and no farther
    // than one stride past the shore.
    Lake const lake{0.f, 0.f, 40.f};
    WadeOutPick const pick = PickWadeOut(15.f, 20.f, 128.f, 60.f, 4.f, 16, lake);
    Check("a character in a lake finds dry ground", pick.found, true);
    float const fromCentre = std::hypot(pick.x, pick.y);
    Check("the pick is outside the lava", fromCentre > 40.f, true);
    float const shore = 40.f - std::hypot(15.f, 20.f);   // 15 yards to the shore
    CheckNear("the pick is about as far as the shore", pick.yards, shore, 4.5f);
    CheckNear("the pick carries the dry surface's height", pick.z, 134.f, 0.01f);

    // The nearest dry ground wins over a farther one: a character 5 yards from
    // the west shore is not sent across the lake.
    WadeOutPick const nearShore = PickWadeOut(-35.f, 0.f, 128.f, 60.f, 4.f, 16, lake);
    Check("a character near the shore finds dry ground", nearShore.found, true);
    Check("it is sent to the near shore, not across the lake", nearShore.x < -39.f, true);
    CheckNear("and the walk is short", nearShore.yards, 8.f, 4.1f);

    // Nothing within reach: reported as not found, never a made-up point.
    Lake const wide{0.f, 0.f, 500.f};
    Check("a lake wider than the search yields no pick",
          PickWadeOut(0.f, 0.f, 128.f, 60.f, 4.f, 16, wide).found, false);

    // Ground that cannot be measured is not dry ground.
    Lake holey{0.f, 0.f, 40.f};
    holey.hole = true;
    holey.holeX = 0.f;
    holey.holeY = 0.f;
    holey.holeRadius = 500.f;
    Check("unmeasurable points are not chosen",
          PickWadeOut(0.f, 0.f, 128.f, 60.f, 4.f, 16, holey).found, false);

    // Already dry: the first ring answers, and a caller never asks this of a
    // dry character, but the answer is still well formed.
    Check("a dry point has a pick within the first stride",
          PickWadeOut(100.f, 0.f, 134.f, 60.f, 4.f, 16, lake).found, true);

    // Degenerate settings answer not found rather than looping or dividing.
    Check("zero bearings finds nothing",
          PickWadeOut(0.f, 0.f, 128.f, 60.f, 4.f, 0, lake).found, false);
    Check("a zero stride finds nothing",
          PickWadeOut(0.f, 0.f, 128.f, 60.f, 0.f, 16, lake).found, false);

    // THE RE-CHECK (#1638). A point is read once more from above its own
    // height, the way the feet check reads a character standing on it. A point
    // that is lava on that read is passed over for the next dry one.
    ShelfLake const shelf{Lake{0.f, 0.f, 40.f}};
    WadeOutPick const pastShelf = PickWadeOut(0.f, 0.f, 128.f, 60.f, 4.f, 16, shelf);
    Check("the shelf was read again from above its own height",
          shelf.readsFromAboveTheShelf > 0, true);
    Check("a lake with a shelf that is lava on re-check still finds dry ground",
          pastShelf.found, true);
    Check("and the pick is the shore, not the shelf",
          std::hypot(pastShelf.x, pastShelf.y) > 40.f, true);

    // THE REPEAT WINDOW (#1638).
    Check("a first wade is no repeat", WadeRepeats(false, 0, 60, 0, 3) == 0, true);
    Check("a wade 12 s after the last is one repeat", WadeRepeats(true, 12, 60, 0, 3) == 1, true);
    Check("a wade on the window's last second still counts",
          WadeRepeats(true, 60, 60, 0, 3) == 1, true);
    Check("each repeat inside the window adds one", WadeRepeats(true, 12, 60, 1, 3) == 2, true);
    Check("the count stops at the cap", WadeRepeats(true, 12, 60, 3, 3) == 3, true);
    Check("a wade after the window starts over", WadeRepeats(true, 61, 60, 2, 3) == 0, true);
    Check("a clock that ran backwards starts over", WadeRepeats(true, -5, 60, 2, 3) == 0, true);

    // TWO WADES FROM ONE FIELD (#1638). The field is 40 yards across with
    // rocks in it, one of them a stride from the character and two more on the
    // rings the second search starts from. The first wade may take the near
    // rock: it is the nearest dry ground measured. The character stands in
    // lava again 12 seconds later, a yard or two away, and the second wade
    // must not be sent to a rock: its aim is outside the field.
    RockyField const field{40.f, {{4.f, 0.f, 1.5f}, {11.f, 1.f, 1.5f}, {3.f, 13.f, 1.5f}}};
    unsigned const firstRepeats = WadeRepeats(false, 0, 60, 0, 3);
    WadeOutPick const first =
        PickWadeOutRepeat(0.f, 0.f, 128.f, 60.f, 4.f, 16, firstRepeats, field);
    Check("the first wade finds dry ground", first.found, true);
    CheckNear("the first wade is the plain nearest pick", first.yards, 4.f, 0.01f);
    unsigned const secondRepeats = WadeRepeats(true, 12, 60, firstRepeats, 3);
    WadeOutPick const second =
        PickWadeOutRepeat(3.f, 1.f, 128.f, 60.f, 4.f, 16, secondRepeats, field);
    Check("the second wade finds dry ground", second.found, true);
    Check("the second wade's aim is outside the lava field",
          std::hypot(second.x, second.y) > 40.f, true);
    Check("the second wade's aim is not a rock in the field",
          field.OnRock(second.x, second.y, 2.f), false);
    Check("the second wade starts its search further out", second.yards >= 8.f, true);
    CheckNear("and its aim has a stride of dry ground measured round it", second.clearYards, 4.f,
              0.01f);
    // The stateless pick is what repeated: from the second standing point it
    // answers a rock in the field again, which is the finding.
    WadeOutPick const stateless = PickWadeOut(3.f, 1.f, 128.f, 60.f, 4.f, 16, field);
    Check("without the repeat the same point is sent to dry ground inside the field",
          stateless.found && std::hypot(stateless.x, stateless.y) < 40.f, true);

    // A third wade in the window asks for more room still, and still lands
    // outside the field.
    WadeOutPick const third = PickWadeOutRepeat(
        3.f, 1.f, 128.f, 60.f, 4.f, 16, WadeRepeats(true, 9, 60, secondRepeats, 3), field);
    Check("a third wade finds dry ground outside the field",
          third.found && std::hypot(third.x, third.y) > 40.f, true);
    CheckNear("with two strides of dry ground round it", third.clearYards, 8.f, 0.01f);

    // No shore in reach: a repeat steps back down to the nearest dry point
    // rather than leaving the character standing in lava.
    RockyField const sea{500.f, {{4.f, 0.f, 1.5f}, {4.f, 0.f, 1.5f}, {4.f, 0.f, 1.5f}}};
    WadeOutPick const onlyRock = PickWadeOutRepeat(0.f, 0.f, 128.f, 60.f, 4.f, 16, 2, sea);
    Check("a repeat with no shore in reach still takes the one rock", onlyRock.found, true);
    CheckNear("and says no dry ground was measured round it", onlyRock.clearYards, 0.f, 0.01f);
    Check("a repeat with nothing dry in reach finds nothing",
          PickWadeOutRepeat(0.f, 0.f, 128.f, 60.f, 4.f, 16, 3, wide).found, false);
    Check("a repeat with a zero stride finds nothing",
          PickWadeOutRepeat(0.f, 0.f, 128.f, 60.f, 0.f, 16, 3, lake).found, false);

    // RESUMING A TRAVEL LEG AFTER WADE-OUT REPEATS (#1834).
    Check("no earlier wade carries zero active repeats",
          ActiveWadeRepeats(false, 0, 60, 3) == 0, true);
    Check("active repeats are kept inside the window",
          ActiveWadeRepeats(true, 20, 60, 3) == 3, true);
    Check("active repeats are kept on the window boundary",
          ActiveWadeRepeats(true, 60, 60, 3) == 3, true);
    Check("active repeats expire after the window",
          ActiveWadeRepeats(true, 61, 60, 3) == 0, true);
    Check("active repeats clear on a backwards clock",
          ActiveWadeRepeats(true, -1, 60, 3) == 0, true);

    Check("empty sample list does not cross lethal liquid",
          LegCrossesLethalLiquid(std::vector<bool>{}), false);
    Check("all-dry samples do not cross lethal liquid",
          LegCrossesLethalLiquid(std::vector<bool>{false, false, false}), false);
    Check("any lethal sample marks the leg as crossing lethal liquid",
          LegCrossesLethalLiquid(std::vector<bool>{false, true, false}), true);

    // Straight-line sampling across a lava lake vs along dry ground.
    Check("a straight leg across the lake crosses lethal liquid",
          LegLineCrossesLethalLiquid(-50.f, 0.f, 134.f, 50.f, 0.f, 134.f, 4.f, 10.f, 250.f, lake),
          true);
    Check("a straight leg on dry ground outside the lake does not cross lethal liquid",
          LegLineCrossesLethalLiquid(-50.f, 50.f, 134.f, 50.f, 50.f, 134.f, 4.f, 10.f, 250.f, lake),
          false);
    Check("a zero-span leg does not cross lethal liquid",
          LegLineCrossesLethalLiquid(50.f, 0.f, 134.f, 50.f, 0.f, 134.f, 4.f, 10.f, 250.f, lake),
          false);
    Check("a zero sample stride refuses nothing",
          LegLineCrossesLethalLiquid(-50.f, 0.f, 134.f, 50.f, 0.f, 134.f, 0.f, 10.f, 250.f, lake),
          false);
    Check("an unmeasurable hole is not called lethal",
          LegLineCrossesLethalLiquid(-50.f, 0.f, 134.f, 50.f, 0.f, 134.f, 4.f, 10.f, 250.f, holey),
          false);
    Check("maxSpanYards bounds how far ahead the straight leg is sampled",
          LegLineCrossesLethalLiquid(-100.f, 0.f, 134.f, 100.f, 0.f, 134.f, 4.f, 10.f, 40.f, lake),
          false);
    Check("a longer maxSpanYards reaches the lake and flags it",
          LegLineCrossesLethalLiquid(-100.f, 0.f, 134.f, 100.f, 0.f, 134.f, 4.f, 10.f, 80.f, lake),
          true);

    // At the repeat cap (3), a lava-crossing leg is refused and a dry leg is allowed;
    // below the cap, behaviour is unchanged.
    Check("at the cap a lava-crossing leg is not resumed",
          MayResumeAfterWade(3, 3, true), false);
    Check("above the cap a lava-crossing leg is not resumed",
          MayResumeAfterWade(4, 3, true), false);
    Check("at the cap a dry leg is allowed",
          MayResumeAfterWade(3, 3, false), true);
    Check("below the cap (0) a lava-crossing leg is unchanged",
          MayResumeAfterWade(0, 3, true), true);
    Check("below the cap (2) a lava-crossing leg is unchanged",
          MayResumeAfterWade(2, 3, true), true);
    Check("below the cap (2) a dry leg is allowed",
          MayResumeAfterWade(2, 3, false), true);
    Check("a zero cap leaves behaviour unchanged",
          MayResumeAfterWade(3, 0, true), true);

    // Combined scenario: character on dry ground west of the lake after repeat 3.
    bool const acrossLake = LegLineCrossesLethalLiquid(
        -50.f, 0.f, 134.f, 50.f, 0.f, 134.f, 4.f, 10.f, 250.f, lake);
    bool const alongShore = LegLineCrossesLethalLiquid(
        -50.f, 0.f, 134.f, -50.f, 60.f, 134.f, 4.f, 10.f, 250.f, lake);
    Check("at repeat 3 the leg back across the lake is refused",
          MayResumeAfterWade(3, 3, acrossLake), false);
    Check("at repeat 3 a dry leg along the shore is resumed",
          MayResumeAfterWade(3, 3, alongShore), true);
    Check("at repeat 2 the same leg across the lake is not blocked yet",
          MayResumeAfterWade(2, 3, acrossLake), true);

    // WHO WALKS A CHARACTER BACK INTO THE LAVA (#1834). Two characters went in
    // about every seven seconds for ten minutes at the cap, and no line said
    // which mover took them there.
    {
        WadeMoverFacts facts;
        facts.controller = "a playerbot on 'new rpg'";
        Check("no errand and no flight: whoever holds the character is named",
              WadeMoverName(facts) == "a playerbot on 'new rpg'", true);
        facts.errand = "vendor";
        facts.generator = MoveGenerator::Point;
        Check("an errand outranks the strategy",
              WadeMoverName(facts) == "the errand to 'vendor'", true);
        facts.generator = MoveGenerator::Follow;
        Check("a follow in force is not called an errand", WadeMoverName(facts) == "follow", true);
        facts.flightLeg = true;
        facts.generator = MoveGenerator::Point;
        Check("the walk to a flight master outranks the errand it serves",
              WadeMoverName(facts) == "the walk to a flight master for the errand to 'vendor'",
              true);
        facts.errand.clear();
        Check("a flight the game chose itself has no errand to name",
              WadeMoverName(facts) == "the walk to a flight master", true);

        facts.hasAim = true;
        facts.aimX = -7504.1f;
        facts.aimY = -2190.8f;
        facts.aimZ = 165.3f;
        facts.lastOrder = "sell:walk-to-vendor any max:20000";
        facts.lastOrderAgeSeconds = 660;
        std::string const line = WadeMoverLine("Tester", 3, facts);
        Check("the line names the character", Has(line, "'Tester'"), true);
        Check("the line names the mover", Has(line, "the walk to a flight master"), true);
        Check("the line names the aim", Has(line, "(-7504.1, -2190.8, 165.3)"), true);
        Check("the line names the generator", Has(line, "point generator"), true);
        Check("the line names the last order and age",
              Has(line, "last order 'sell:walk-to-vendor any max:20000' (660s ago)"), true);
        facts.hasAim = false;
        facts.lastOrder.clear();
        facts.lastOrderAgeSeconds = -1;
        Check("no aim is said, not printed as the origin",
              Has(WadeMoverLine("Tester", 3, facts), "no aim it can name"), true);
        Check("no last order is said explicitly",
              Has(WadeMoverLine("Tester", 3, facts), "last order none"), true);

        // Guild per-character lava wade-out cap: 3 in 5 minutes -> over the cap
        // in lava wades out quietly (never casts hearthstone while burning in
        // lava), and once on dry ground with a ready hearthstone tries DoHearth
        // once per 5m window (#1573).
        {
            GuildLavaCapFacts gf;
            gf.wadesInWindow = 0;
            gf.hearthReady = true;
            gf.inLava = true;
            Check("first guild lava wade-out walks out with logging",
                  GuildLavaCapNext(gf) == GuildLavaCapStep::Wade, true);
            gf.wadesInWindow = GUILD_WADE_CAP - 1;
            Check("third guild lava wade-out still walks out with logging",
                  GuildLavaCapNext(gf) == GuildLavaCapStep::Wade, true);
            gf.wadesInWindow = GUILD_WADE_CAP;
            Check("over the cap in lava wades out quietly first, never hearths in lava",
                  GuildLavaCapNext(gf) == GuildLavaCapStep::WadeQuietly, true);
            Check("second pass in lava over the cap still wades quietly",
                  GuildLavaCapNext(gf) == GuildLavaCapStep::WadeQuietly, true);
            gf.inLava = false;
            Check("dry ground over the cap with ready hearthstone casts hearthstone",
                  GuildLavaCapNext(gf) == GuildLavaCapStep::Hearth, true);
            gf.hearthTriedInWindow = true;
            Check("hearthstone is tried once per 5m window on dry ground, then none",
                  GuildLavaCapNext(gf) == GuildLavaCapStep::None, true);
            gf.hearthTriedInWindow = false;
            gf.hearthReady = false;
            Check("dry ground over the cap without ready hearthstone does nothing",
                  GuildLavaCapNext(gf) == GuildLavaCapStep::None, true);
            gf.wadesInWindow = GUILD_WADE_CAP - 1;
            gf.hearthReady = true;
            Check("dry ground below the cap does not hearth",
                  GuildLavaCapNext(gf) == GuildLavaCapStep::None, true);

            std::vector<int64_t> stamps{1000, 1200, 1290, 1450};
            PruneGuildWadeWindow(stamps, 1400, GUILD_WADE_WINDOW_SECONDS);
            Check("prune drops stamps older than 5m and future stamps",
                  stamps.size() == 2 && stamps[0] == 1200 && stamps[1] == 1290, true);
        }

        Check("below the cap nothing is said", SayWadeMover(2, 3, "", "follow"), false);
        Check("at the cap the mover is said", SayWadeMover(3, 3, "", "follow"), true);
        Check("the same mover is said once", SayWadeMover(3, 3, "follow", "follow"), false);
        Check("another mover is said again", SayWadeMover(3, 3, "follow", "the errand"), true);
    }

    // THE RECORDED POINTS, REPLAYED (#1834). From the dry point a character
    // was sent to, it entered the lava again at (-7836, -1278). That heading is
    // the flight master's its errand had been turned to, not the errand's own
    // aim; and the check the travel drive makes at the cap refuses that very
    // leg, so the walk was one the check is never asked about. The shore is
    // drawn between the recorded dry points and the recorded lava points.
    {
        float const dry[3] = {-7842.1f, -1263.1f, 138.7f};
        float const entered[2] = {-7836.0f, -1278.0f};
        float const flightMaster[3] = {-7504.1f, -2190.8f, 165.3f};
        float const errand[3] = {-6634.2f, -2179.0f, 244.1f};
        auto const heading = [&dry](float x, float y)
        { return std::atan2(y - dry[1], x - dry[0]) * 180.f / 3.14159265f; };
        float const walked = heading(entered[0], entered[1]);
        Check("the character walks toward the flight master",
              std::fabs(walked - heading(flightMaster[0], flightMaster[1])) < 5.f, true);
        Check("and not toward its errand",
              std::fabs(walked - heading(errand[0], errand[1])) > 25.f, true);
        auto const shore = [](float, float y, float, float& out, bool& lethal)
        {
            lethal = y < -1270.f;
            out = lethal ? 130.f : 138.f;
            return true;
        };
        bool const crosses = LegLineCrossesLethalLiquid(
            dry[0], dry[1], dry[2], flightMaster[0], flightMaster[1], flightMaster[2], 4.f, 6.f,
            60.f, shore);
        Check("the leg to the flight master crosses the lava", crosses, true);
        Check("so the check at the cap refuses it, had it been asked",
              MayResumeAfterWade(3, 3, crosses), false);
    }

    // THE ADAPTER ASKS THE RULE, from each place that can hold a character.
    std::ifstream source("src/mod_overseer.cpp");
    if (!source)
    {
        std::printf("FAIL cannot read src/mod_overseer.cpp\n");
        return EXIT_FAILURE;
    }
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());

    std::size_t const hold = text.find("void HoldAfterRevival(Player* bot, PlayerbotAI* botAI");
    std::size_t const holdEnd = text.find("void ReleaseRevivalHold(", hold);
    if (hold == std::string::npos || holdEnd == std::string::npos)
    {
        std::printf("FAIL HoldAfterRevival is not where the test expects it\n");
        return EXIT_FAILURE;
    }
    std::string const holdBody = text.substr(hold, holdEnd - hold);
    std::size_t const lavaAsk = holdBody.find("FeetInLethalLiquid(bot)");
    std::size_t const stay = holdBody.find("+stay");
    Check("the revival hold asks whether the feet are in lava", lavaAsk != std::string::npos, true);
    Check("the revival hold still takes the character's mover", stay != std::string::npos, true);
    Check("and asks before it takes the character's mover", lavaAsk < stay, true);

    std::size_t const sweep = text.find("static void KeepHeldCharactersStill()");
    std::size_t const sweepEnd = text.find("RetakeTheHold(facts", sweep);
    std::string const sweepBody = sweep == std::string::npos || sweepEnd == std::string::npos
                                      ? std::string()
                                      : text.substr(sweep, sweepEnd - sweep);
    Check("the hold sweep reads the feet before it re-takes a hold",
          Has(sweepBody, "facts.feetInLethalLiquid = "), true);

    Check("the wade-out drive exists", Has(text, "void DriveWadeOutOfLava()"), true);
    Check("and runs on the one-second terrain poll",
          Has(text, "DriveBelowTerrainRecovery();\n            DriveWadeOutOfLava();"), true);

    std::size_t const drive = text.find("void DriveWadeOutOfLava()");
    std::size_t const driveEnd = drive == std::string::npos ? drive : text.find("\n    }\n", drive);
    std::string const driveBody =
        drive == std::string::npos ? std::string() : text.substr(drive, driveEnd - drive);
    Check("the drive walks without a generated path, which would cross lava again",
          Has(driveBody, "/*generatePath*/ false"), true);
    Check("the drive picks through the shared decision",
          Has(driveBody, "OverseerDecisions::PickWadeOutRepeat("), true);
    // THE REPEAT MEMORY (#1638) outlives the wade: it is written when the
    // character is sent, read through the shared decision, and dropped only
    // once the window has passed, not the moment the feet read dry.
    Check("the drive counts repeats through the shared decision",
          Has(driveBody, "OverseerDecisions::WadeRepeats("), true);
    Check("the drive remembers each wade it issues",
          Has(driveBody, "_wadeLast[name] = {now, repeats};"), true);
    Check("the drive keeps that memory for the repeat window after the feet read dry",
          Has(driveBody, "now - last->second.first > WADE_REPEAT_WINDOW_SECONDS)\n"
                         "                    _wadeLast.erase(last);"),
          true);
    Check("and drops it nowhere else", driveBody.find("_wadeLast.erase(") ==
                                           driveBody.rfind("_wadeLast.erase("), true);

    // The mover is read BEFORE the wade-out is issued, which replaces it.
    std::size_t const mover = driveBody.find("ReadWadeMover(name, bot)");
    Check("the drive reads who walked the character in", mover != std::string::npos, true);
    Check("before its own walk replaces that mover",
          mover < driveBody.find("->MovePoint(WADE_POINT_ID"), true);
    Check("the drive says it through the shared decision",
          Has(driveBody, "OverseerDecisions::SayWadeMover("), true);
    Check("the drive covers open-world natural guild members from memory (#1573)",
          Has(driveBody, "NaturalGuilds()") && Has(driveBody, "ObjectAccessor::GetPlayers()") &&
              Has(driveBody, "bot->GetMap()->Instanceable()"),
          true);
    Check("the drive applies the guild 3-in-5m cap through the shared decision (#1573)",
          Has(driveBody, "OverseerDecisions::GuildLavaCapNext(") &&
              Has(driveBody, "OverseerDecisions::PruneGuildWadeWindow(") &&
              Has(driveBody, "OverseerDecisions::GuildLavaCapStep::WadeQuietly"),
          true);
    Check("the drive hearths a capped guild member through DoHearth (#1573)",
          Has(driveBody, "DoHearth(bot, \"use\", status, evidence, _pendingHearths, 0)"), true);

    // THE TRAVEL DRIVE GATES RESUMPTION AT THE WADE REPEAT CAP (#1834).
    std::size_t const travel = text.find("void DriveTravel()");
    std::size_t const travelEnd =
        travel == std::string::npos ? travel : text.find("EndTravelPoll(stillAimed);", travel);
    std::string const travelBody =
        travel == std::string::npos || travelEnd == std::string::npos
            ? std::string()
            : text.substr(travel, travelEnd - travel);
    Check("the travel drive reads active wade repeats through the shared decision",
          Has(travelBody, "OverseerDecisions::ActiveWadeRepeats("), true);
    Check("the travel drive asks MayResumeAfterWade before resuming a leg",
          Has(travelBody, "OverseerDecisions::MayResumeAfterWade("), true);
    Check("the travel drive samples the leg with LegLineCrossesLethalLiquid",
          Has(travelBody, "OverseerDecisions::LegLineCrossesLethalLiquid("), true);
    // AND A FLIGHT LEG IS ASKED TOO (#1834). The leg to a flight master leaves
    // the poll before the check above, for up to ten minutes.
    std::size_t const leg = travelBody.find("if (state.flightSince)");
    std::size_t const legHeld =
        travelBody.find("std::time(nullptr) - state.flightSince <=", leg);
    std::string const legBody = leg == std::string::npos || legHeld == std::string::npos
                                    ? std::string()
                                    : travelBody.substr(leg, legHeld - leg);
    Check("a flight leg asks the same rule before it holds the poll",
          Has(legBody, "OverseerDecisions::MayResumeAfterWade("), true);
    Check("a character already in the air is left alone", 
          Has(legBody, "!bot->IsInFlight() &&\n"
                       "                    !OverseerDecisions::MayResumeAfterWade("),
          true);
    Check("the refused flight master is remembered",
          Has(legBody, "state.lavaMasters.insert("), true);
    Check("for that errand only", Has(travelBody, "state.lavaMasters.clear();"), true);
    std::size_t const consider = text.find("bool ConsiderFlight(");
    std::size_t const issue = text.find("ChangeToTravelFlight(", consider);
    Check("and no flight is issued from it again",
          consider != std::string::npos && issue != std::string::npos &&
              Has(text.substr(consider, issue - consider), "state.lavaMasters.count(fmEntry)"),
          true);
    Check("the travel drive holds on dry ground without interrupting an active wade-out",
          Has(travelBody, "if (!FeetInLethalLiquid(bot) && !_wadeIssuedAt.count(name))\n"
                          "                                StopRefusedWalk(bot, botAI);"),
          true);

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("lava wade-out: all checks passed\n");
    return EXIT_SUCCESS;
}
