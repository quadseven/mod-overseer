/*
 * A raid seat's walk to the door is timed by the way it has to walk, not by the
 * straight line (wow-overseer ticket 2571).
 *
 * Expected values come from the stored road: from the foot of the ramp to the
 * Upper Blackrock Spire door it is 210 yards of way for 80 in a straight line,
 * and 150 for 70 half way up.
 *
 * Compiled against src/overseer_decisions.cpp.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

using namespace OverseerDecisions;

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

void CheckNumber(char const* what, unsigned got, unsigned want)
{
    if (got == want)
        return;
    std::printf("FAIL %s: got %u, want %u\n", what, got, want);
    ++failures;
}

std::string Read(char const* path)
{
    std::ifstream in(path);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

std::string Body(std::string const& text, char const* signature)
{
    std::size_t const start = text.find(signature);
    if (start == std::string::npos)
        return std::string();
    std::size_t const end = text.find("\n    }\n", start);
    return end == std::string::npos ? std::string() : text.substr(start, end - start);
}

void TheFirstClockReadsTheWay()
{
    // 60 s and 80 yards at 3.5 a second against 60 s and 210 at 5.
    CheckNumber("the straight line's clock", FarWalkTimeoutSeconds(80.f), 82);
    CheckNumber("the way's clock", RaidWalkClockSeconds(80.f, 210.f), 102);
    CheckNumber("a way nobody knows leaves the clock", RaidWalkClockSeconds(80.f, -1.f), 82);
    CheckNumber("a straight way takes no time away", RaidWalkClockSeconds(300.f, 300.f),
                FarWalkTimeoutSeconds(300.f));
}

void AClimberGetsMoreTime()
{
    // 210 yards of way left at the start, 150 when the clock ran out.
    CheckNumber("a climber gets the clock of the way left", RaidWalkMoreSeconds(210.f, 150.f, 0),
                90);
    CheckNumber("exactly the least gain", RaidWalkMoreSeconds(210.f, 195.f, 0), 99);
}

void WhoGetsNone()
{
    CheckNumber("one that stands still", RaidWalkMoreSeconds(210.f, 210.f, 0), 0);
    CheckNumber("a gain below the least", RaidWalkMoreSeconds(210.f, 196.f, 0), 0);
    CheckNumber("one that went the wrong way", RaidWalkMoreSeconds(210.f, 243.f, 0), 0);
    CheckNumber("no way known at the start", RaidWalkMoreSeconds(-1.f, 150.f, 0), 0);
    CheckNumber("no way known now", RaidWalkMoreSeconds(210.f, -1.f, 0), 0);
}

void ItEnds()
{
    Check("the last extension is given",
          RaidWalkMoreSeconds(210.f, 150.f, RAID_WALK_MORE_TIMES - 1) > 0);
    CheckNumber("and none after it", RaidWalkMoreSeconds(210.f, 150.f, RAID_WALK_MORE_TIMES), 0);

    // Today's pace, half a yard a second, from the foot of the ramp: one walk
    // arrives where three walks did not.
    float left = 210.f;
    unsigned seconds = RaidWalkClockSeconds(80.f, left);
    unsigned total = seconds;
    unsigned times = 0;
    for (;;)
    {
        float const now = left - 0.5f * static_cast<float>(seconds);
        if (now <= 0.f)
        {
            left = 0.f;
            break;
        }
        seconds = RaidWalkMoreSeconds(left, now, times);
        if (!seconds)
            break;
        ++times;
        total += seconds;
        left = now;
    }
    Check("the slow climber stands at the door in one walk", left <= 0.f);
    Check("in under ten minutes", total < 600);
}

void ItIsWired()
{
    std::string const module = Read("src/mod_overseer.cpp");
    Check("the module's source is read", !module.empty());

    std::string const start = Body(module, "char const* StartRaidSeatWalk(");
    Check("the first clock reads the way",
          start.find("ev.wayAtClock = RaidWalkWayLeft(member, ev);") != std::string::npos &&
              start.find("D::RaidWalkClockSeconds(ev.startYards, ev.wayAtClock)") !=
                  std::string::npos);

    std::string const poll = Body(module, "void ResolveMailWalks(uint32 elapsedMs)");
    std::size_t const more = poll.find("GiveRaidWalkMoreTime(bot, check);");
    std::size_t const read = poll.find("facts.timeoutMs = ev.timeoutMs;");
    Check("more time is asked before the walk is judged",
          more != std::string::npos && read != std::string::npos && more < read);
    std::string const guard = more == std::string::npos ? std::string()
                                                        : poll.substr(more - 420, 420);
    Check("for a raid's walk alone, when its clock has run out",
          guard.find("check.id == D::RAID_SEAT_WALK_ROW") != std::string::npos &&
              guard.find("ev.waitedMs >= ev.timeoutMs") != std::string::npos);
    Check("and not in a fight, on a flight or at the door",
          guard.find("!fighting") != std::string::npos &&
              guard.find("!facts.onFlightLeg") != std::string::npos &&
              guard.find("!facts.mailboxInReach") != std::string::npos);

    std::string const way = Body(module, "static float NavmeshWayYards(");
    Check("a path that is cut short has no length",
          way.find("PATHFIND_INCOMPLETE") != std::string::npos &&
              way.find("PATHFIND_SHORT") != std::string::npos);
}
}  // namespace

int main()
{
    TheFirstClockReadsTheWay();
    AClimberGetsMoreTime();
    WhoGetsNone();
    ItEnds();
    ItIsWired();
    if (failures)
        return 1;
    std::printf("all checks passed\n");
    return 0;
}
