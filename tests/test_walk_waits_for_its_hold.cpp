/*
 * A walk whose hold cannot be placed yet keeps its row (#1970). A hold is
 * put off while the walker crosses ground that is not there; the guild walks read that
 * as "held by another verb" and ended, and the counter said "held there" and let go of
 * the aim.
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

void TheThreeAnswers()
{
    Check("another verb's hold is another's", ReadWalkHoldRetake(true, true) ==
                                                  WalkHoldRetake::HeldByAnother);
    Check("a hold that stands is the walk's",
          ReadWalkHoldRetake(false, true) == WalkHoldRetake::Taken);
    Check("no hold at all is asked for again",
          ReadWalkHoldRetake(false, false) == WalkHoldRetake::NotYet);
}

void TheRowsOwnTimeStillEndsIt()
{
    MailWalkFacts facts;
    facts.present = true;
    facts.alive = true;
    facts.sameMap = true;
    facts.timeoutMs = 60000;
    facts.stallMs = 90000;
    facts.waitedMs = 59999;
    Check("a waiting walk goes on", JudgeMailWalk(facts) == MailWalkState::Walking);
    facts.waitedMs = 60000;
    Check("until its time is up", JudgeMailWalk(facts) == MailWalkState::TimedOut);
}

void TheAdapterAsksAgain()
{
    // The adapter cannot be compiled without the whole core, so its wiring is read as
    // text: only the other verb's hold ends a row, and an aim goes only after a hold.
    std::ifstream in("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    Check("the adapter was read", !text.empty());

    std::string const retake =
        Body(text, "    static OverseerDecisions::WalkHoldRetake RetakeWalkHold(");
    std::size_t const notYet = retake.find("if (retake == D::WalkHoldRetake::NotYet)");
    Check("a walk without its hold is paused, so the next poll asks again",
          notYet != std::string::npos && retake.find("ev.paused = true;", notYet) !=
                                             std::string::npos);

    std::string const resolve = Body(text, "    void ResolveMailWalks(uint32 elapsedMs)");
    std::size_t const fight = resolve.find("if (retake == D::WalkHoldRetake::NotYet)");
    std::size_t const ends = resolve.find("came out of its fight held by ");
    Check("after a fight the row is kept before it is ended",
          fight != std::string::npos && ends != std::string::npos && fight < ends &&
              resolve.substr(fight, ends - fight).find("still.push_back(check);") !=
                  std::string::npos);
    Check("after a flight only another verb ends it",
          resolve.find("if (RetakeWalkHold(bot, ev) == D::WalkHoldRetake::HeldByAnother)") !=
              std::string::npos);
    Check("and an offered flight leaves it waiting",
          resolve.find("if (turn == FlightTurn::WaitsForHold)") != std::string::npos);

    std::size_t const asks = text.find("bool const waitsForItsHold =");
    std::size_t const waits = text.find("if (waitsForItsHold)", asks);
    std::size_t const says = text.find("is at the '{}' it was sent to", asks);
    Check("the counter's aim goes only after its hold stands",
          asks != std::string::npos && waits < says && says != std::string::npos);
    Check("the counter's hold answers whether it stands",
          Body(text, "    static bool HoldAtTheCounter(").find("return HeldStill(name);") !=
              std::string::npos);
}
}  // namespace

int main()
{
    TheThreeAnswers();
    TheRowsOwnTimeStillEndsIt();
    TheAdapterAsksAgain();
    if (failures == 0)
        std::printf("ok\n");
    return failures ? 1 : 0;
}
