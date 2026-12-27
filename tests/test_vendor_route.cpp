/*
 * The weapon drive's pick asks the ground before it sends anybody walking
 * (#1992): a vendor whose straight walk the footing read refuses stands down
 * for whatever the walk can hold behind it, a vendor this poll did not pay a
 * read for never wins, and a member with no vendor its walk can hold does not
 * walk at all. What is read is remembered, so the world thread pays for a
 * refused walk once, not every poll.
 *
 * Compiled against src/overseer_decisions.cpp and nothing else.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <vector>

using namespace OverseerDecisions;

namespace
{
int failures = 0;
void Check(bool ok, char const* what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what);
        ++failures;
    }
}

VendorRouteRefusal Refusal(uint32_t spawnId, int64_t until, float x, float y)
{
    VendorRouteRefusal refusal;
    refusal.spawnId = spawnId;
    refusal.refusedUntil = until;
    refusal.x = x;
    refusal.y = y;
    return refusal;
}

// THE TICKET'S OWN SHAPE, at the decisions level: candidate 0 is the near
// vendor across the water, candidate 1 the farther vendor on the same land.
// The adapter's footing read is what refuses the sea; this test plays the
// adapter - Refused where the walk refused, Reached where it held - and holds
// the decisions to the rest: what gets read, in what order, what is
// remembered, and who wins.
void ANearVendorAcrossWaterLosesToTheFarVendorOnLand()
{
    std::vector<uint32_t> const spawns = {25032, 900};
    int64_t const now = 1000;
    std::vector<VendorRouteRefusal> refusals;

    // A fresh poll pays for both reads, best candidate first.
    std::vector<std::size_t> const probes =
        VendorRouteProbes(spawns.size(), spawns, refusals, now, 0.f, 0.f, VENDOR_ROUTE_PROBES_PER_POLL);
    Check((probes == std::vector<std::size_t>{0, 1}),
          "with nothing remembered both candidates are read, best first");

    // The footing read refuses the sea walk and holds the land walk: the
    // farther vendor on the same land wins, the near one across the water
    // does not.
    std::vector<VendorRouteVerdict> verdict(spawns.size(), VendorRouteVerdict::Unasked);
    verdict[probes[0]] = VendorRouteVerdict::Refused;
    verdict[probes[1]] = VendorRouteVerdict::Reached;
    Check(ChooseReachedCandidate(verdict) == 1,
          "the near vendor across the water loses to the farther one on the same land");

    // The refused walk is remembered about the place it was read from, so the
    // next poll pays for one read, not two - and the refused vendor never
    // wins without a read.
    refusals.push_back(Refusal(25032, now + VENDOR_ROUTE_REFUSAL_SECONDS, 0.f, 0.f));
    std::vector<std::size_t> const next =
        VendorRouteProbes(spawns.size(), spawns, refusals, now + 60, 0.f, 0.f, VENDOR_ROUTE_PROBES_PER_POLL);
    Check((next == std::vector<std::size_t>{1}),
          "a fresh refusal about the same place is not read again");
    std::vector<VendorRouteVerdict> remembered(spawns.size(), VendorRouteVerdict::Unasked);
    remembered[1] = VendorRouteVerdict::Reached;
    Check(ChooseReachedCandidate(remembered) == 1,
          "the refused vendor stays out of the running without a read");
}

// NO VENDOR THE WALK CAN HOLD MEANS NO WALK - exactly as if no offer had
// ranked. The adapter's part is in the source test: the drive erases the
// member from its shopping book and returns without starting anything.
void NoReachableVendorMeansNoWalk()
{
    std::vector<VendorRouteVerdict> const allRefused(3, VendorRouteVerdict::Refused);
    Check(ChooseReachedCandidate(allRefused) == -1, "every candidate refused, no walk");

    std::vector<VendorRouteVerdict> const allUnasked(3, VendorRouteVerdict::Unasked);
    Check(ChooseReachedCandidate(allUnasked) == -1, "nothing asked this poll, no walk");

    Check(ChooseReachedCandidate({}) == -1, "no candidates at all, no walk");

    // Unasked never wins, wherever it sits: walking blind is the walk that
    // sent a member into the sea.
    Check(ChooseReachedCandidate({VendorRouteVerdict::Unasked, VendorRouteVerdict::Refused,
                                 VendorRouteVerdict::Reached}) == 2,
          "an Unasked candidate behind a Reached one does not win");
    Check(ChooseReachedCandidate({VendorRouteVerdict::Unasked, VendorRouteVerdict::Reached,
                                 VendorRouteVerdict::Refused}) == 1,
          "an Unasked candidate ahead of a Reached one does not win either");
    Check(ChooseReachedCandidate({VendorRouteVerdict::Refused, VendorRouteVerdict::Unasked}) == -1,
          "an Unasked candidate ahead of only refusals does not win");
}

void ARefusalIsRememberedForAWhileAndAboutAPlace()
{
    std::vector<VendorRouteRefusal> const refusals = {Refusal(7, 2000, 0.f, 0.f)};

    Check(VendorRouteProbes(1, {7}, refusals, 1999, 0.f, 0.f, 3).empty(),
          "a refusal holds until the second it expires");
    Check((VendorRouteProbes(1, {7}, refusals, 2000, 0.f, 0.f, 3) == std::vector<std::size_t>{0}),
          "an expired refusal is asked again");

    // The refusal is about the straight walk FROM WHERE THE READER STOOD, so
    // it speaks for a reader that has drifted, but not for one that walked
    // away: the bound is twice the footing walk's own stride.
    Check(VendorRouteProbes(1, {7}, refusals, 1000, 60.f, 0.f, 3).empty(),
          "a reader inside the drift bound does not pay for the read again");
    Check((VendorRouteProbes(1, {7}, refusals, 1000, 61.f, 0.f, 3) == std::vector<std::size_t>{0}),
          "a reader past the drift bound asks again");

    // A refusal names ONE SPAWN, not every vendor of the entry.
    Check((VendorRouteProbes(2, {7, 8}, refusals, 1000, 0.f, 0.f, 3) == std::vector<std::size_t>{1}),
          "another spawn of the running is read even while this one is refused");

    // Two offers on one vendor are one walk and one read, taken at the best
    // candidate; a refusal about that vendor stands for both.
    Check((VendorRouteProbes(2, {7, 7}, {}, 1000, 0.f, 0.f, 3) == std::vector<std::size_t>{0}),
          "two offers on one spawn are read once, at their best candidate");
    Check(VendorRouteProbes(2, {7, 7}, refusals, 1000, 0.f, 0.f, 3).empty(),
          "and one refusal about that spawn answers both");

    // The budget is the few best: a poll reads at most its first candidates
    // without a live refusal, and one that pays for nothing reads nothing.
    Check((VendorRouteProbes(5, {1, 2, 3, 4, 5}, {}, 1000, 0.f, 0.f, 2) ==
           std::vector<std::size_t>{0, 1}),
          "a poll reads at most the budget says");
    Check(VendorRouteProbes(5, {1, 2, 3, 4, 5}, {}, 1000, 0.f, 0.f, 3).size() == 3,
          "a bigger budget reads more, still from the best first");
    Check(VendorRouteProbes(3, {1, 2, 3}, refusals, 1000, 0.f, 0.f, 0).empty(),
          "a poll that pays for nothing reads nothing");

    // The candidate list, not the spawn list, says how many are in the
    // running.
    Check((VendorRouteProbes(1, {7, 8}, {}, 1000, 0.f, 0.f, 3) == std::vector<std::size_t>{0}),
          "a candidate without a spawn named is still in the running until the count says otherwise");
}

// THE RANKED ORDER IS THE OLD PICK AND THEN ITS FALLBACKS: the drive falls
// down it when the best vendor is one the walk cannot hold.
void RankedWeaponOffersIsChooseWeaponOffersOrder()
{
    std::vector<WeaponOffer> const offers = {
        {9, 900, 300.f},    // 0: a level-9 sword, 9 silver
        {13, 2400, 800.f},  // 1: better, 24 silver, far
        {13, 2100, 900.f},  // 2: same level, cheaper, further
        {20, 90000, 50.f},  // 3: far beyond the purse
        {5, 100, 10.f},     // 4: no better than a starting weapon
    };
    std::vector<std::size_t> const ranked = RankedWeaponOffers(offers, 4, 4000, 500, 3);
    Check((ranked == std::vector<std::size_t>{2, 1, 0}),
          "best item level first, cheaper on a tie, then nearer");
    Check(ChooseWeaponOffer(offers, 4, 4000, 500, 3) == static_cast<int>(ranked.front()),
          "the head of the ranked order is the pick the drive has always made");

    std::vector<std::size_t> const thin = RankedWeaponOffers(offers, 4, 1500, 500, 3);
    Check(thin.size() == 1 && thin[0] == 0, "a thinner purse ranks only what it can afford");
    Check(ChooseWeaponOffer(offers, 4, 1500, 500, 3) == static_cast<int>(thin.front()),
          "and its head is still the old pick");
    Check(RankedWeaponOffers(offers, 4, 400, 500, 3).empty(), "the reserve is never spent");
    Check(RankedWeaponOffers(offers, 12, 4000, 500, 3).empty(), "a worn weapon within the gain keeps them out");

    // A vendor with no skill for the weapon is out of the running, and its
    // neighbours keep their order.
    std::vector<WeaponOffer> unskilled = offers;
    unskilled[2].wearable = false;
    std::vector<std::size_t> const withoutIt = RankedWeaponOffers(unskilled, 4, 4000, 500, 3);
    Check((withoutIt == std::vector<std::size_t>{1, 0}), "an offer with no skill for it never ranks");
    Check(ChooseWeaponOffer(unskilled, 4, 4000, 500, 3) == static_cast<int>(withoutIt.front()),
          "and the old pick agrees");

    // Ties that tie all the way down keep the offers' own order, which is the
    // answer the old strict-improvement loop gave too.
    std::vector<WeaponOffer> const tied = {{13, 2100, 900.f}, {13, 2100, 900.f}};
    Check((RankedWeaponOffers(tied, 4, 4000, 500, 3) == std::vector<std::size_t>{0, 1}),
          "a full tie keeps the earlier offer first");

    std::vector<WeaponOffer> const nearer = {{13, 2100, 100.f}, {13, 2100, 50.f}};
    Check((RankedWeaponOffers(nearer, 4, 4000, 500, 3) == std::vector<std::size_t>{1, 0}),
          "on a price tie the nearer vendor ranks first");

    Check(RankedWeaponOffers({}, 4, 4000, 500, 3).empty(), "no offers, no order, no walk");
}
}  // namespace

int main()
{
    ANearVendorAcrossWaterLosesToTheFarVendorOnLand();
    NoReachableVendorMeansNoWalk();
    ARefusalIsRememberedForAWhileAndAboutAPlace();
    RankedWeaponOffersIsChooseWeaponOffersOrder();

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("vendor route: all checks passed\n");
    return 0;
}
