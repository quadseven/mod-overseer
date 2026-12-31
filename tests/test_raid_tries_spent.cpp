/*
 * A raid whose tries at the bosses are spent ends its order (wow-overseer#2571).
 *
 * The dungeon module stops such a raid and names who still stands. Nothing here
 * read that: the raid stood in the instance, regrouped and skipped, until the
 * order's own ceiling hours later.
 *
 * WHAT THIS FILE PROTECTS:
 *
 *   1. THE ORDER ENDS once the raid has stood RAID_TRIES_SPENT_SECONDS with those
 *      words, and is not formed again until it is given anew.
 *   2. NOTHING ELSE ENDS IT: no other stop, no fight, no raid that walks on or
 *      credits a boss, and not the old words of a tank who led another raid.
 *   3. THE BRIDGE CAN READ IT. It ends an order whose last IDLE row closes with
 *      "the order ends", also when the living inside hold the release up.
 *
 * It compiles src/overseer_decisions.cpp and this file and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <utility>
#include <vector>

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

char const* const SPENT =
    "The raid stops, its tries are spent. Still standing: Garr, Golemagg the Incinerator";

bool EndsTheOrder(std::string const& why)
{
    std::string const words = "the order ends";
    return why.size() >= words.size() &&
           why.compare(why.size() - words.size(), words.size(), words) == 0;
}

RaidRunFacts Clearing(long spentSeconds)
{
    RaidRunFacts facts;
    facts.ordered = true;
    facts.headStreaming = true;
    facts.headInside = true;
    facts.headAlive = true;
    facts.raidFormed = true;
    facts.inWorld = 40;
    facts.inside = 40;
    facts.insideAlive = 40;
    facts.triesSpentSeconds = spentSeconds;
    return facts;
}

void TheWords()
{
    Check("the module's words are known", RaidStopIsTriesSpent(SPENT));
    Check("no words", !RaidStopIsTriesSpent(""));
    Check("a cleared raid", !RaidStopIsTriesSpent("All bosses cleared!"));
    Check("a party wait",
          !RaidStopIsTriesSpent("Dungeon clear stopped: the party never became ready after 180s"));
    Check("they are no party wait, so nothing arms the brain again", !RaidStopIsPartyWait(SPENT));
}

void TheClock()
{
    RaidTriesSpentFacts facts;
    facts.stopReason = SPENT;
    facts.now = 1000000;
    Check("the first sight starts it", RaidTriesSpentSince(facts) == facts.now);
    facts.since = facts.now - 90;
    facts.advancedAt = facts.now - 600;
    Check("a raid that stands keeps it", RaidTriesSpentSince(facts) == facts.now - 90);
    facts.advancedAt = facts.now - 30;
    Check("a way walked since then starts it anew", RaidTriesSpentSince(facts) == facts.now);
    facts.advancedAt = facts.now - 600;
    facts.insideCombat = true;
    Check("a fight ends it", RaidTriesSpentSince(facts) == 0);
    facts.insideCombat = false;
    facts.stopReason.clear();
    Check("a brain that runs ends it", RaidTriesSpentSince(facts) == 0);
    facts.stopReason = SPENT;
    facts.since = facts.now + 5;
    Check("a clock that ran backwards starts anew", RaidTriesSpentSince(facts) == facts.now);
}

void TheOrderEnds()
{
    RaidRunStep const early = StepRaidRun(RaidRunPhase::Clear, Clearing(RAID_TRIES_SPENT_SECONDS - 1));
    Check("a second short of the wait clears on",
          early.phase == RaidRunPhase::Clear && !early.release);

    RaidRunFacts facts = Clearing(RAID_TRIES_SPENT_SECONDS);
    RaidRunStep step = StepRaidRun(RaidRunPhase::Clear, facts);
    Check("the order ends", step.phase == RaidRunPhase::Idle && step.release && step.triesSpentEnds);
    Check("the bridge reads its end", EndsTheOrder(step.why));

    facts.stallRegroup = true;
    Check("a regroup due on the same poll does not keep it",
          StepRaidRun(RaidRunPhase::Clear, facts).triesSpentEnds);

    facts = Clearing(RAID_TRIES_SPENT_SECONDS);
    facts.cleared = true;
    Check("a raid with every boss down is no spent one",
          !StepRaidRun(RaidRunPhase::Clear, facts).triesSpentEnds);
    Check("HOLD does not end it",
          !StepRaidRun(RaidRunPhase::Hold, Clearing(RAID_TRIES_SPENT_SECONDS)).release);
}

void TheReleaseWaitsAndTheOrderStaysEnded()
{
    RaidRunFacts facts = Clearing(0);
    facts.attemptEnding = true;
    facts.triesSpentEnded = true;
    RaidRunStep const waits = StepRaidRun(RaidRunPhase::Clear, facts);
    Check("the release goes on while the living are inside",
          waits.release && waits.phase == RaidRunPhase::Idle);
    Check("its last poll still writes the order's end", EndsTheOrder(waits.why));

    facts.triesSpentEnded = false;
    Check("an attempt ended by wipes says no such thing",
          !EndsTheOrder(StepRaidRun(RaidRunPhase::Clear, facts).why));

    RaidRunFacts idle;
    idle.ordered = true;
    idle.headStreaming = true;
    idle.headAlive = true;
    idle.inWorld = 40;
    idle.addable = 39;
    Check("an order that stands forms",
          StepRaidRun(RaidRunPhase::Idle, idle).phase == RaidRunPhase::Form);
    idle.triesSpentEnded = true;
    RaidRunStep const holds = StepRaidRun(RaidRunPhase::Idle, idle);
    Check("an ended one is not formed again",
          holds.phase == RaidRunPhase::Idle && !holds.form && !holds.release);
}

void TheAdapter(std::string const& text)
{
    std::size_t const drive = text.find("void DriveRaidRun()");
    Check("DriveRaidRun exists", drive != std::string::npos);
    if (drive == std::string::npos)
        return;
    auto at = [&](char const* words) { return text.find(words, drive); };
    std::size_t const step = at("OverseerDecisions::StepRaidRun(run.phase, facts)");
    std::size_t const read = at("OverseerDecisions::RaidTriesSpentSince(spent)");
    std::size_t const kept = at("facts.triesSpentEnded = run.triesSpentEnded;");
    Check("the words are read before the step", read < step && step != std::string::npos);
    Check("the ended order is told to the step", kept < step);
    Check("a new order starts clean", at("run.triesSpentEnded = false;") < kept);
    std::size_t const mark = at("run.triesSpentEnded = true;");
    std::size_t const release = at("if (ReleaseRaidRun(roster.family");
    Check("the end is on the book before the release", step < mark && mark < release);
    std::size_t const armed = text.find("botAI->DoSpecificAction(\"dc on\", Event(\"dc\", raidWing, issuer), true);");
    std::size_t const cleared = text.find("RaidTriesSpentSaid({{name, DungeonBrainStopReason(bot)}},", armed);
    Check("the armed one's text is read right after the arming",
          armed != std::string::npos && cleared != std::string::npos && cleared - armed < 1400);
    Check("a new order knows nobody yet", at("run.seenWithoutSpentWords.clear();") < kept);
    Check("whose words count is asked", text.find("RaidTriesSpentSaid(said, run.seenWithoutSpentWords)") !=
                                            std::string::npos);
    Check("the memory is carried across the release",
          text.find("run.seenWithoutSpentWords = seenWithoutSpentWords;", release) != std::string::npos);
    std::size_t const wiped = text.find("run = RaidRunState();", release);
    std::size_t const back = text.find("run.triesSpentEnded = triesSpentEnded;", release);
    Check("and is carried across it", wiped != std::string::npos && back != std::string::npos &&
                                          wiped < back && back - wiped < 200);
}
// The words of the members inside at one poll, and what the raid says by them.
void AnotherTanksOldWords()
{
    using Said = std::vector<std::pair<std::string, std::string>>;
    std::string const wait = "Dungeon clear stopped: the party never became ready after 180s";
    std::set<std::string> without;

    // Abel led the last raid and still carries its words; Bert leads this one. The raid drinks for
    // three minutes, which is longer than the two an order waits.
    RaidTriesSpentFacts facts;
    facts.advancedAt = 990;
    for (std::time_t now = 1000; now <= 1180; now += 5)
    {
        facts.stopReason = RaidTriesSpentSaid(Said{{"Abel", SPENT}, {"Bert", ""}}, without);
        facts.now = now;
        facts.since = RaidTriesSpentSince(facts);
        Check("another tank's old words, the raid drinks for three minutes, the order stands",
              facts.since == 0);
    }

    // Bert was seen without them, so Bert's own words count.
    Check("the words of a tank who came in without them count",
          RaidTriesSpentSaid(Said{{"Abel", SPENT}, {"Bert", SPENT}}, without) == SPENT);

    // Abel is armed, which clears the text, and says it anew.
    Check("an armed tank carries none", RaidTriesSpentSaid(Said{{"Abel", ""}}, without).empty());
    Check("and its new words count", RaidTriesSpentSaid(Said{{"Abel", SPENT}}, without) == SPENT);

    // A tank of the last raid who comes in late was never seen without them.
    Check("a late comer's old words do not count",
          RaidTriesSpentSaid(Said{{"Cora", SPENT}}, without).empty());
    Check("another stop is no old word of this kind",
          RaidTriesSpentSaid(Said{{"Cora", wait}}, without).empty() && without.count("Cora"));
}

// A second order into the same instance under the same tank: every boss is tried out there, so the
// module says the same words again before the first poll.
void TheSameTankArmedByThisOrder()
{
    using Said = std::vector<std::pair<std::string, std::string>>;
    std::set<std::string> without;

    // Each of the family is asked at the arming. It clears the text of Abel, who leads; Bert, who
    // led an earlier raid, only follows and keeps the old one.
    RaidTriesSpentSaid(Said{{"Abel", ""}}, without);
    RaidTriesSpentSaid(Said{{"Bert", SPENT}}, without);
    Check("a follower's old words are not new by an arming",
          RaidTriesSpentSaid(Said{{"Abel", ""}, {"Bert", SPENT}}, without).empty());

    RaidTriesSpentFacts facts;
    facts.advancedAt = 990;
    for (std::time_t now = 1000; now <= 1000 + RAID_TRIES_SPENT_SECONDS; now += 5)
    {
        facts.stopReason = RaidTriesSpentSaid(Said{{"Abel", SPENT}, {"Bert", SPENT}}, without);
        facts.now = now;
        facts.since = RaidTriesSpentSince(facts);
    }
    Check("same tank, armed by this order, the same words at the first poll: two minutes count",
          facts.since == 1000);
    Check("and the order ends",
          StepRaidRun(RaidRunPhase::Clear, Clearing(facts.now - facts.since)).triesSpentEnds);
}
}  // namespace

int main()
{
    TheWords();
    AnotherTanksOldWords();
    TheSameTankArmedByThisOrder();
    TheClock();
    TheOrderEnds();
    TheReleaseWaitsAndTheOrderStaysEnded();

    std::ifstream source("src/mod_overseer.cpp");
    if (!source)
    {
        std::printf("cannot read src/mod_overseer.cpp\n");
        return EXIT_FAILURE;
    }
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());
    TheAdapter(text);

    if (failures)
        return EXIT_FAILURE;
    std::printf("a raid whose tries are spent ends its order\n");
    return EXIT_SUCCESS;
}
