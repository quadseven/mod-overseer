/*
 * Who the family clearing watchdog sends `dc skip` to, and when the skip
 * counts as taken (#1749).
 *
 * The dungeon module acts on a skip only on its own elected leader (in a party,
 * the living tank bot with the lowest GUID on the map), and every other member
 * answers true without skipping anything. The run's leader is the family's
 * head, which need not be that member, so the skip goes to every living member
 * inside the head's copy, head first. This compiles against the pure decision
 * file and nothing from AzerothCore.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <string>
#include <vector>

using OverseerDecisions::DungeonClearSkipRecipients;
using OverseerDecisions::DungeonClearSkipTaken;
using OverseerDecisions::DungeonRunEntryState;

namespace
{

int failures = 0;

DungeonRunEntryState Inside(std::string const& name)
{
    DungeonRunEntryState state;
    state.name = name;
    state.seen = true;
    state.alive = true;
    state.through = true;
    return state;
}

std::string Join(std::vector<std::string> const& names)
{
    std::string out;
    for (std::string const& name : names)
        out += (out.empty() ? "" : ",") + name;
    return out;
}

void CheckNames(char const* what, std::vector<std::string> const& got, char const* want)
{
    std::string const joined = Join(got);
    if (joined == want)
        return;
    std::printf("FAIL %s: got [%s], want [%s]\n", what, joined.c_str(), want);
    ++failures;
}

void CheckBool(char const* what, bool got, bool want)
{
    if (got == want)
        return;
    std::printf("FAIL %s: got %s, want %s\n", what, got ? "true" : "false",
                want ? "true" : "false");
    ++failures;
}

}  // namespace

int main()
{
    // THE ELECTED MEMBER IS ASKED EVEN WHEN IT IS NOT THE HEAD. The head is a
    // healer here and the tank is the module's leader; the head alone was the
    // whole list before, so the tank never heard the skip.
    {
        std::vector<DungeonRunEntryState> const members{
            Inside("head"), Inside("tank"), Inside("mage"), Inside("rogue"), Inside("priest")};
        CheckNames("every living member inside is asked, the head first",
                   DungeonClearSkipRecipients(members, "head"), "head,tank,mage,rogue,priest");
    }

    // THE HEAD COMES FIRST WHEREVER THE CENSUS LISTS IT.
    {
        std::vector<DungeonRunEntryState> const members{Inside("tank"), Inside("mage"),
                                                        Inside("head")};
        CheckNames("the head is moved to the front",
                   DungeonClearSkipRecipients(members, "head"), "head,tank,mage");
    }

    // NOBODY OUTSIDE, DEAD, UNSEEN OR IN ANOTHER COPY IS ASKED. A tank standing
    // outside elects itself on its own map and would refuse, ending the ladder
    // on a refusal that says nothing about the run inside.
    {
        DungeonRunEntryState outside = Inside("outside");
        outside.through = false;
        DungeonRunEntryState dead = Inside("dead");
        dead.alive = false;
        DungeonRunEntryState unseen = Inside("unseen");
        unseen.seen = false;
        DungeonRunEntryState copy = Inside("copy");
        copy.through = false;
        copy.otherCopy = true;
        DungeonRunEntryState oddCopy = Inside("oddcopy");
        oddCopy.otherCopy = true;
        std::vector<DungeonRunEntryState> const members{Inside("head"), outside, dead,
                                                        unseen,         copy,    oddCopy,
                                                        Inside("tank")};
        CheckNames("only the living members through into the head's copy are asked",
                   DungeonClearSkipRecipients(members, "head"), "head,tank");
    }

    // A DEAD HEAD IS NOT ASKED, AND THE TANK INSIDE STILL IS.
    {
        DungeonRunEntryState head = Inside("head");
        head.alive = false;
        std::vector<DungeonRunEntryState> const members{head, Inside("tank")};
        CheckNames("a dead head is left out", DungeonClearSkipRecipients(members, "head"),
                   "tank");
    }

    // NOBODY INSIDE IS NOBODY ASKED.
    CheckNames("an empty census asks nobody", DungeonClearSkipRecipients({}, "head"), "");

    // TAKEN ONLY WHEN SOMEBODY WAS ASKED AND NOBODY REFUSED. A follower answers
    // true by construction, so a refusal is the elected leader's.
    CheckBool("asked and nobody refused is taken", DungeonClearSkipTaken(5, 0), true);
    CheckBool("one refusal among the answers is a refused skip", DungeonClearSkipTaken(5, 1),
              false);
    CheckBool("every member refusing is a refused skip", DungeonClearSkipTaken(3, 3), false);
    CheckBool("nobody asked is not a skip taken", DungeonClearSkipTaken(0, 0), false);

    if (failures)
        std::printf("%d failure(s)\n", failures);
    else
        std::printf("dungeon clear skip recipients: all checks passed\n");
    return failures ? 1 : 0;
}
