/*
 * A member held far from its family walks out of the water before the hold
 * pins it (#1790).
 *
 * THE FINDING. In a rehearsal Molten Core run one family member drowned four
 * times at one spot within 18 minutes while the raid assembled. Every death
 * row reads `liquid water`, fell 0 yards, movement idle, and the fourth came
 * after the catch-up death guard (#697) had logged that at three deaths the
 * member is held rather than walked down the leg again. The hold pins a
 * character where it stands, so a member revived in the water was pinned
 * swimming until it drowned again.
 *
 * THE RULE. A living member under the far hold whose feet are in swim-deep
 * water walks to the nearest shore the lava wade-out's ring search measures,
 * and the hold re-anchors there once that walk lapses.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else. The second
 * half reads src/mod_overseer.cpp as text, because the adapter cannot be
 * compiled without a core: it pins that the drive runs and asks the rule.
 */

#include "overseer_decisions.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

using OverseerDecisions::DecideHeldShoreWalk;
using OverseerDecisions::HeldInWaterFacts;
using OverseerDecisions::HeldShoreWalk;
using OverseerDecisions::HeldMemberWadesOutOfWater;
using OverseerDecisions::PickShoreOutOfWater;
using OverseerDecisions::WadeOutPick;
using OverseerDecisions::WaterIsSwimDeep;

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

bool Has(std::string const& text, char const* needle)
{
    return text.find(needle) != std::string::npos;
}

// A lake: `deep` yards of water inside a disc, a shelving shore of `shallow`
// yards round it out to `shelf`, dry ground beyond. A hole answers unmeasured.
struct Lake
{
    float cx, cy, radius;
    float shelf = 0.f;
    float deep = 6.f;
    float shallow = 0.5f;
    float bedZ = 134.f;
    float shoreZ = 140.f;
    bool hole = false;

    bool operator()(float x, float y, float /*from*/, float& depthYards, float& groundZ) const
    {
        float const r = std::hypot(x - cx, y - cy);
        if (hole && r > radius)
            return false;
        if (r <= radius)
        {
            depthYards = deep;
            groundZ = bedZ;
            return true;
        }
        if (r <= radius + shelf)
        {
            depthYards = shallow;
            groundZ = shoreZ - shallow;
            return true;
        }
        // Where there is no water the core's delta is zero or negative.
        depthYards = 0.f;
        groundZ = shoreZ;
        return true;
    }
};

HeldInWaterFacts HeldSwimming()
{
    HeldInWaterFacts facts;
    facts.farHold = true;
    facts.alive = true;
    facts.feetInSwimDeepWater = true;
    return facts;
}

} // namespace

int main()
{
    // THE DEPTH LINE. A shore a character stands in is not water to leave.
    Check("six yards of water is swim-deep", WaterIsSwimDeep(6.f), true);
    Check("half a yard of water is a shore", WaterIsSwimDeep(0.5f), false);
    Check("no water is dry", WaterIsSwimDeep(0.f), false);
    Check("the core's negative delta is dry", WaterIsSwimDeep(-3.f), false);

    // THE DECISION. The measured case: a member held after its third catch-up
    // death, revived where it drowned, still in the lake.
    Check("a held member revived in the water walks out of it",
          HeldMemberWadesOutOfWater(HeldSwimming()), true);
    {
        HeldInWaterFacts facts = HeldSwimming();
        facts.feetInSwimDeepWater = false;
        Check("a held member on the shore is held where it stands",
              HeldMemberWadesOutOfWater(facts), false);
    }
    {
        HeldInWaterFacts facts = HeldSwimming();
        facts.alive = false;
        Check("a corpse in the water is not walked", HeldMemberWadesOutOfWater(facts), false);
    }
    {
        HeldInWaterFacts facts = HeldSwimming();
        facts.farHold = false;
        Check("another verb's hold is that verb's to move", HeldMemberWadesOutOfWater(facts),
              false);
    }
    {
        HeldInWaterFacts facts = HeldSwimming();
        facts.walkingOnPurpose = true;
        Check("a member already on its walk out is not sent again",
              HeldMemberWadesOutOfWater(facts), false);
    }
    {
        HeldInWaterFacts facts = HeldSwimming();
        facts.inFlightOrOnTransport = true;
        Check("a member on a boat over the water is not in it", HeldMemberWadesOutOfWater(facts),
              false);
    }

    // THE SHORE. A member 10 yards inside a 30-yard lake walks to dry ground on
    // the near side, 20 yards out, at the shore's height.
    {
        Lake const lake{0.f, 0.f, 30.f};
        WadeOutPick const pick = PickShoreOutOfWater(10.f, 0.f, 134.f, 60.f, 4.f, 16, lake);
        Check("a shore is found", pick.found, true);
        Check("the shore is out of the swim-deep water",
              std::hypot(pick.x, pick.y) > 30.f, true);
        Check("on the near side", pick.x > 0.f, true);
        Check("at the shore's height", std::fabs(pick.z - 140.f) < 0.01f, true);
        Check("no further than the ring that left the water", pick.yards <= 24.f, true);
    }
    // A shelving shore of half a yard of water is reached at the shelf, not
    // past it.
    {
        Lake lake{0.f, 0.f, 30.f};
        lake.shelf = 10.f;
        WadeOutPick const pick = PickShoreOutOfWater(10.f, 0.f, 134.f, 60.f, 4.f, 16, lake);
        Check("the shallows count as shore", pick.found, true);
        float const r = std::hypot(pick.x, pick.y);
        Check("the shore picked is the shelf", r > 30.f && r <= 40.f, true);
    }
    // A lake wider than the search: no shore, and the caller never walks to a
    // point nobody measured.
    {
        Lake const lake{0.f, 0.f, 500.f};
        WadeOutPick const pick = PickShoreOutOfWater(0.f, 0.f, 134.f, 60.f, 4.f, 16, lake);
        Check("a lake wider than the search has no shore", pick.found, false);
    }
    {
        Lake lake{0.f, 0.f, 30.f};
        lake.hole = true;
        WadeOutPick const pick = PickShoreOutOfWater(10.f, 0.f, 134.f, 60.f, 4.f, 16, lake);
        Check("unmeasured ground is not a shore", pick.found, false);
    }

    // THE MEASURED CASE, END TO END THROUGH THE STEP THE DRIVE TAKES. A member
    // held after its catch-up deaths, all of them drownings at one spot, is
    // revived there, 12 yards inside a 40-yard lake with a shelving shore. It
    // walks to dry ground before the hold pins it; held where it stood, it
    // would be pinned in six yards of water.
    {
        Lake lake{0.f, 0.f, 40.f};
        lake.shelf = 6.f;
        float const drownX = 28.f;
        float const drownY = 0.f;
        float depthHere = 0.f;
        float bedHere = 0.f;
        lake(drownX, drownY, 0.f, depthHere, bedHere);
        HeldInWaterFacts facts = HeldSwimming();
        facts.feetInSwimDeepWater = WaterIsSwimDeep(depthHere);
        Check("the drowning spot reads swim-deep", facts.feetInSwimDeepWater, true);
        HeldShoreWalk const step =
            DecideHeldShoreWalk(facts, drownX, drownY, bedHere, 60.f, 4.f, 16, lake);
        Check("the held member walks", step.walk, true);
        Check("and is not reported shoreless", step.noShore, false);
        float landDepth = 99.f;
        float landZ = 0.f;
        lake(step.pick.x, step.pick.y, 0.f, landDepth, landZ);
        Check("it walks to ground that is not swim-deep", WaterIsSwimDeep(landDepth), false);
        Check("the shore it walks to is past the drowning water",
              std::hypot(step.pick.x, step.pick.y) > 40.f, true);
        Check("it walks toward the near shore, not across the lake", step.pick.x > drownX, true);

        // Once it stands there the same step holds it where it stands.
        HeldInWaterFacts ashore = facts;
        ashore.feetInSwimDeepWater = WaterIsSwimDeep(landDepth);
        HeldShoreWalk const after = DecideHeldShoreWalk(ashore, step.pick.x, step.pick.y,
                                                        landZ, 60.f, 4.f, 16, lake);
        Check("on the shore it is held, not walked again", after.walk || after.noShore, false);
    }
    // Swim-deep water with no shore in reach: the step says so and walks nowhere.
    {
        Lake const lake{0.f, 0.f, 500.f};
        HeldShoreWalk const step =
            DecideHeldShoreWalk(HeldSwimming(), 0.f, 0.f, 134.f, 60.f, 4.f, 16, lake);
        Check("no shore: no walk", step.walk, false);
        Check("no shore: reported", step.noShore, true);
    }

    // THE ADAPTER, READ AS TEXT.
    std::ifstream source("src/mod_overseer.cpp");
    if (!source)
    {
        std::printf("FAIL cannot read src/mod_overseer.cpp\n");
        return EXIT_FAILURE;
    }
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());
    Check("the terrain poll runs the drive",
          Has(text, "DriveWadeOutOfLava();\n            DriveHeldOutOfWater();"), true);
    std::size_t const start = text.find("void DriveHeldOutOfWater()");
    std::size_t const end = text.find("static void KeepHeldCharactersStill()", start);
    Check("the drive is defined", start != std::string::npos && end != std::string::npos,
          true);
    std::string const body = start != std::string::npos && end != std::string::npos
                                 ? text.substr(start, end - start)
                                 : std::string();
    Check("the drive asks the shared decision",
          Has(body, "OverseerDecisions::HeldMemberWadesOutOfWater(facts)"), true);
    Check("the drive takes the far hold, the catch-up death guard's",
          Has(body, "record.verb == FAR_HOLD_VERB"), true);
    Check("the drive takes the step this test runs",
          Has(body, "OverseerDecisions::DecideHeldShoreWalk("), true);
    Check("and walks only when that step says so", Has(body, "if (!step.walk)"), true);
    Check("the walk is said to the register before it starts",
          body.find("LetHeldCharacterWalk(name, SHORE_WALK_SECONDS);") <
              body.find("->MovePoint(SHORE_POINT_ID"),
          true);
    Check("the catch-up death guard's hold is the far hold",
          Has(text, "HoldCharacterStill(member, botAI, name, FAR_HOLD_VERB,"), true);

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("held out of water: all checks passed\n");
    return EXIT_SUCCESS;
}
