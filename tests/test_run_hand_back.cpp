/*
 * A hold that ends inside a dungeon run hands back no wander.
 *
 * Seen on a realm: a guild healer was held for Resurrection Sickness with `new
 * rpg` on, the guild run formed and went in under that hold, and the hold ended
 * inside the dungeon handing `new rpg` back and no `follow`. The healer wandered
 * off alone and the run ended waiting for it. The rule covers every hand-back
 * of `new rpg`, for a guild run and a family run, and what is kept off is given
 * back once the run is over.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else, and reads
 * src/mod_overseer.cpp to pin the wiring (run from the repo root).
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

// The body of the function that opens with `start`, to its closing brace.
std::string Body(std::string const& source, std::string const& start)
{
    std::size_t const at = source.find(start);
    if (at == std::string::npos)
        return std::string();
    std::size_t const end = source.find("\n    }\n", at);
    return end == std::string::npos ? std::string() : source.substr(at, end - at);
}

bool Has(std::string const& text, char const* needle)
{
    return text.find(needle) != std::string::npos;
}

void TheHoldsEnd()
{
    // The measured case: the hold took `new rpg`, took `follow` off a second
    // time without recording it, and ends inside the run.
    RunHandBackFacts healer;
    healer.tookNewRpg = true;
    healer.runHoldsTheWander = true;
    healer.followsAnother = true;
    RunHandBack back = HandBackAtHoldEnd(healer);
    Check("inside a run `new rpg` is not handed back", !back.giveNewRpg);
    Check("...and it is owed", back.oweNewRpg);
    Check("...and `follow` is back on, though the hold never recorded it", back.giveFollow);

    // A hold that ends while the one after a revival still stands gives no
    // `follow` it did not take: the revival hold's own end does.
    RunHandBackFacts revived = healer;
    revived.heldAfterRevival = true;
    back = HandBackAtHoldEnd(revived);
    Check("under the revival hold an untaken `follow` waits for that hold's end", !back.giveFollow);
    Check("...and `new rpg` is owed all the same", back.oweNewRpg && !back.giveNewRpg);
    revived.tookFollow = true;
    Check("under the revival hold a taken `follow` is given as before",
          HandBackAtHoldEnd(revived).giveFollow);

    // Outside a run every hold ends exactly as it did before.
    RunHandBackFacts outside = healer;
    outside.runHoldsTheWander = false;
    back = HandBackAtHoldEnd(outside);
    Check("outside a run `new rpg` is handed back at once", back.giveNewRpg && !back.oweNewRpg);
    Check("outside a run a `follow` that was not taken is not given", !back.giveFollow);
    outside.tookFollow = true;
    Check("outside a run a taken `follow` is given", HandBackAtHoldEnd(outside).giveFollow);

    // The tank is its own master and follows nobody.
    RunHandBackFacts tank = healer;
    tank.followsAnother = false;
    back = HandBackAtHoldEnd(tank);
    Check("the tank is not set to follow itself", !back.giveFollow);
    Check("the tank's `new rpg` is owed too", back.oweNewRpg && !back.giveNewRpg);

    // A hold that took nothing owes nothing.
    RunHandBackFacts clean;
    clean.runHoldsTheWander = true;
    clean.followsAnother = true;
    clean.carriesFollow = true;
    back = HandBackAtHoldEnd(clean);
    Check("a member that follows and lost nothing is left alone",
          !back.giveFollow && !back.giveNewRpg && !back.oweNewRpg);
}

void TheDebt()
{
    using S = RunWanderDebtStep;
    RunWanderDebtFacts free;
    free.online = true;
    free.inWorld = true;
    Check("the run is over: given back", RunWanderDebtNext(free) == S::GiveBack);

    RunWanderDebtFacts f = free;
    f.runHoldsTheWander = true;
    Check("the run still stands: wait", RunWanderDebtNext(f) == S::Wait);
    f.carriesNewRpg = true;
    Check("the run still stands and something granted it: the debt is kept",
          RunWanderDebtNext(f) == S::Wait);
    f = free;
    f.heldElsewhere = true;
    Check("another hold has it: wait", RunWanderDebtNext(f) == S::Wait);
    f = free;
    f.followsInAGroup = true;
    Check("it still follows in a group: wait", RunWanderDebtNext(f) == S::Wait);
    f = free;
    f.inWorld = false;
    Check("between maps: wait", RunWanderDebtNext(f) == S::Wait);
    f = free;
    f.carriesNewRpg = true;
    Check("it carries it again: forget", RunWanderDebtNext(f) == S::Forget);
    Check("logged out: forget", RunWanderDebtNext(RunWanderDebtFacts{}) == S::Forget);
}

void TheWiring()
{
    std::ifstream file("src/mod_overseer.cpp");
    Check("src/mod_overseer.cpp is readable (run from the repo root)", file.good());
    std::string const source((std::istreambuf_iterator<char>(file)),
                             std::istreambuf_iterator<char>());

    std::string const asks = Body(source, "static bool RunHoldsTheWander(");
    Check("the question covers a guild run", Has(asks, "_self->InAGuildRun(name)"));
    Check("the question covers a family run", Has(asks, "_self->RunHoldsNewRpgOff(who)"));
    Check("the script object is known to the static releases",
          Has(source, "WorldScript(\"OverseerWorldScript\") { _self = this; }"));
    Check("a stand-in guest is asked by its group's head",
          Has(Body(source, "bool RunHoldsNewRpgOff(Player* p) const"),
              "FamilyOfCharacter(p->GetGroup()->GetLeaderName())"));

    // The two hold registers.
    for (char const* start : {"static void ReleaseHold(", "void ReleaseRevivalHold("})
    {
        std::string const body = Body(source, start);
        Check(start, Has(body, "HandBackNow(") && Has(body, "if (back.giveNewRpg)") &&
                         Has(body, "if (back.giveFollow)"));
    }
    std::string const now = Body(source, "HandBackNow(Player* who");
    Check("the reading asks the decision", Has(now, "OverseerDecisions::HandBackAtHoldEnd(facts)"));
    Check("the reading asks for the revival hold", Has(now, "_self->HeldAfterRevival(name)"));
    // Its own end has let go of it before it reads, or it would wait for itself.
    std::string const revival = Body(source, "void ReleaseRevivalHold(");
    Check("the revival hold is off its book before its end gives `follow`",
          revival.find("_revivalHoldUntil.erase(hold);") < revival.find("HandBackNow("));
    Check("the reading writes the debt down", Has(now, "OwedNewRpgAfterRun().insert(name)"));

    // Everything else that gives back what it took.
    for (char const* start :
         {"static void GiveLeaderItsMoverBack(", "    void EndQuestParty(QuestParty& party",
          "static void HuntHandBack(", "    void SweepLeavingGuests()"})
    {
        std::string const body = Body(source, start);
        std::size_t const owed = body.find("!OwedUntilTheRunIsOver(");
        std::size_t const gives = body.find("ChangeStrategy(\"+new rpg\"");
        Check(start, owed != std::string::npos && gives != std::string::npos && owed < gives);
    }
    std::string const loop = Body(source, "    void ApplyDeathLoopHolds()");
    std::size_t const other = loop.find("bool const otherHold =");
    std::size_t const run = loop.find("RunHoldsTheWander(p, name);");
    std::size_t const step = loop.find("D::DeathLoopHoldStepFor(");
    Check("the death loop hold waits for the run",
          other != std::string::npos && run != std::string::npos && other < run && run < step);

    std::string const settle = Body(source, "    void SettleRunWanderDebts()");
    Check("the debt asks the decision", Has(settle, "OverseerDecisions::RunWanderDebtNext(facts)"));
    Check("the debt is paid", Has(settle, "ChangeStrategy(\"+new rpg\""));
    std::size_t const runs = source.find("        DriveGuildFinderRuns();\n");
    Check("the debts are settled each poll, after the runs were driven",
          runs != std::string::npos &&
              source.find("        SettleRunWanderDebts();\n", runs) != std::string::npos);
}

}  // namespace

int main()
{
    TheHoldsEnd();
    TheDebt();
    TheWiring();
    if (failures)
    {
        std::printf("%d check(s) failed\n", failures);
        return 1;
    }
    std::printf("run hand back: all checks passed\n");
    return 0;
}
