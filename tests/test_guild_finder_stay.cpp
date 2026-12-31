/*
 * A cleared guild finder run whose row names a member to stay ends by
 * disbanding the group. Nobody is teleported out. A run that names nobody,
 * a wipe and a run that is given up still leave by the finder's teleport.
 *
 * The new word is an optional pair after the six-word head, the way pug and
 * carry are. A row without it parses as it does today.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <string>

using OverseerDecisions::GuildFinderRefusal;
using OverseerDecisions::GuildFinderRefusalWord;
using OverseerDecisions::GuildFinderRequest;
using OverseerDecisions::GuildRunDeparture;
using OverseerDecisions::GuildRunDepartureFacts;
using OverseerDecisions::GuildRunDepartureOf;
using OverseerDecisions::ParseGuildFinderRequest;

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

void Depart(char const* what, bool cleared, bool namesStay, GuildRunDeparture want)
{
    GuildRunDepartureFacts facts;
    facts.cleared = cleared;
    facts.namesStay = namesStay;
    Check(what, GuildRunDepartureOf(facts) == want);
}

void AClearedStayDisbandsAndTheOtherEndsTeleport()
{
    // A wipe and a run that is given up are both an end that is not a clear.
    // The ticket names each, and both still leave by the teleport.
    Depart("a cleared run that names a member to stay disbands, with no teleport",
           true, true, GuildRunDeparture::DisbandInPlace);
    Depart("a cleared run that names nobody still teleports out",
           true, false, GuildRunDeparture::TeleportOut);
    Depart("a wiped run still teleports out",
           false, true, GuildRunDeparture::TeleportOut);
    Depart("an abandoned run still teleports out",
           false, true, GuildRunDeparture::TeleportOut);
    Depart("a run that names nobody and is not cleared teleports out",
           false, false, GuildRunDeparture::TeleportOut);
}

void ARowWithoutTheWordParsesAsToday()
{
    GuildFinderRequest const legacy =
        ParseGuildFinderRequest("finder-run deadmines Ann Bo Cy Di", "Tank");
    Check("an older row still parses", legacy.error == GuildFinderRefusal::None);
    Check("an older row names nobody to stay", legacy.stay.empty());
    Check("the seats are unchanged",
          legacy.keyword == "deadmines" && legacy.healer == "Ann" &&
              legacy.damage.size() == 3 && legacy.damage[0] == "Bo" &&
              legacy.damage[2] == "Di" && legacy.pugs.empty() && legacy.carried.empty());

    GuildFinderRequest const stayed =
        ParseGuildFinderRequest("finder-run deadmines Ann Bo Cy Di stay Bo", "Tank");
    Check("a stay pair parses", stayed.error == GuildFinderRefusal::None);
    Check("the named member is the one who stays",
          stayed.stay.size() == 1 && stayed.stay[0] == "Bo");
    Check("a stay is not a pug and not a carry",
          stayed.pugs.empty() && stayed.carried.empty());

    GuildFinderRequest const several = ParseGuildFinderRequest(
        "finder-run deadmines Ann Bo Cy Di stay Bo stay Tank pug Bo", "Tank");
    Check("several stays parse, and a pug beside them still does",
          several.error == GuildFinderRefusal::None && several.stay.size() == 2 &&
              several.stay[0] == "Bo" && several.stay[1] == "Tank" &&
              several.pugs.size() == 1);

    GuildFinderRequest const spelled =
        ParseGuildFinderRequest("finder-run deadmines Ann Bo Cy Di stay bo", "Tank");
    Check("a stay name matches a seat without case",
          spelled.error == GuildFinderRefusal::None && spelled.stay.size() == 1);
}

void AMalformedStayIsRefusedByName()
{
    GuildFinderRequest const stranger =
        ParseGuildFinderRequest("finder-run deadmines Ann Bo Cy Di stay Stranger", "Tank");
    Check("a stay of somebody not seated is refused",
          stranger.error == GuildFinderRefusal::Malformed);
    Check("the refusal names the row",
          std::string(GuildFinderRefusalWord(stranger.error)).find("stay") != std::string::npos);

    GuildFinderRequest const bare =
        ParseGuildFinderRequest("finder-run deadmines Ann Bo Cy Di stay", "Tank");
    Check("a stay with no name is refused", bare.error == GuildFinderRefusal::Malformed);

    GuildFinderRequest const other =
        ParseGuildFinderRequest("finder-run deadmines Ann Bo Cy Di remain Bo", "Tank");
    Check("a word that is not stay is refused", other.error == GuildFinderRefusal::Malformed);

    GuildFinderRequest const twice = ParseGuildFinderRequest(
        "finder-run deadmines Ann Bo Cy Di stay Bo stay Bo", "Tank");
    Check("the same member named twice is refused by name",
          twice.error == GuildFinderRefusal::SameNameTwice &&
              std::string(GuildFinderRefusalWord(twice.error)).find("twice") != std::string::npos);
}

}  // namespace

int main()
{
    AClearedStayDisbandsAndTheOtherEndsTeleport();
    ARowWithoutTheWordParsesAsToday();
    AMalformedStayIsRefusedByName();
    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("ok guild finder stay\n");
    return 0;
}
