/*
 * A leg of a walk runs without the hold's own `stay` (#2023). The default action of
 * `stay` stops a bot it finds moving, so every leg ended at the walker's next thought.
 * `grind` is off with it: `stay` is also what keeps a bot from attacking on its way.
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

std::string Body(std::string const& text, char const* signature)
{
    std::size_t const start = text.find(signature);
    if (start == std::string::npos)
        return std::string();
    std::size_t const end = text.find("\n    }\n", start);
    return end == std::string::npos ? std::string() : text.substr(start, end - start);
}

bool Has(std::string const& body, char const* what)
{
    return body.find(what) != std::string::npos;
}

void WhatALegTakesOff()
{
    WalkLegLease const both = LeaseForWalkLeg(true, true, true);
    Check("the hold's own stay comes off", both.stay);
    Check("and grind with it", both.grind);
    WalkLegLease const calm = LeaseForWalkLeg(true, true, false);
    Check("a walker without grind owes none", calm.stay && !calm.grind);
    WalkLegLease const another = LeaseForWalkLeg(false, true, true);
    Check("a stay somebody else put there is left, and grind with it",
          !another.stay && !another.grind);
    WalkLegLease const none = LeaseForWalkLeg(true, false, true);
    Check("no stay, nothing to take", !none.stay && !none.grind);
}

void WhenItIsOver()
{
    Check("it stands while the leg runs", !WalkLegLeaseIsOver({true, true}, true));
    Check("it is over when no leg follows", WalkLegLeaseIsOver({true, false}, false));
    Check("nothing on lease, nothing to end", !WalkLegLeaseIsOver({}, false));
}

void TheAdapterHandsItBack()
{
    std::ifstream in("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    Check("the adapter was read", !text.empty());

    std::string const leg = Body(text, "    static bool IssueMailWalkLeg(");
    std::size_t const move = leg.find("motion->MovePoint(MAIL_WALK_POINT_ID");
    std::size_t const lease = leg.find("LeaseStayForTheLeg(who, ev.character);", move);
    Check("a leg that starts takes the lease",
          move != std::string::npos && lease != std::string::npos);
    std::size_t const running = leg.find("(!force && walking)");
    std::size_t const again = leg.find("LeaseStayForTheLeg(who, ev.character);", running);
    Check("and a leg that runs on keeps it", again != std::string::npos && again < move);

    std::string const take = Body(text, "    static void LeaseStayForTheLeg(");
    Check("only under the walk's own hold",
          Has(take, "hold->second.verb != MAIL_WALK_HOLD_VERB"));

    std::string const end = Body(text, "    static void EndWalkLegLease(");
    Check("both are handed back", Has(end, "ChangeStrategy(\"+stay\", BOT_STATE_NON_COMBAT)") &&
                                      Has(end, "ChangeStrategy(\"+grind\", BOT_STATE_NON_COMBAT)"));

    std::string const sweep = Body(text, "    static void KeepHeldCharactersStill()");
    std::size_t const lapsed = sweep.find("WalkLegLeaseIsOver(record.legLease, facts.walkingOnPurpose)");
    std::size_t const taxi = sweep.find("if (facts.inFlight)");
    Check("the sweep ends a lease no leg renews, before anything it skips",
          lapsed != std::string::npos && taxi != std::string::npos && lapsed < taxi);

    std::string const hold = Body(text, "    static bool HoldCharacterStill(");
    std::size_t const ended = hold.find("EndWalkLegLease(existing->second, botAI);");
    std::size_t const read = hold.find("facts.hasStay = botAI->HasStrategy(");
    Check("a hold taken again ends it before it reads what is there",
          ended != std::string::npos && read != std::string::npos && ended < read);

    std::string const release = Body(text, "    static void ReleaseHold(");
    Check("a release hands grind back and takes no stay it does not find its own",
          Has(release, "if (record.legLease.grind)") &&
              Has(release, "if (record.addedStay && !record.legLease.stay)"));

    for (char const* arrival : {"    static void HoldAtTheMailbox(",
                                "    static void HoldAtTheObjective("})
    {
        std::string const body = Body(text, arrival);
        Check("at its place it stands under stay again",
              Has(body, "EndWalkLegLease(hold->second, GET_PLAYERBOT_AI(who));"));
    }
}

}  // namespace

int main()
{
    WhatALegTakesOff();
    WhenItIsOver();
    TheAdapterHandsItBack();
    if (failures)
        return 1;
    std::printf("walk leg without stay: all checks passed\n");
    return 0;
}
