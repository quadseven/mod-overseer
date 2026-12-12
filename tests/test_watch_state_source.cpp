/* Source contract for publishing the camera's viewpoint (#1889).
 *
 * The board is tested in test_watch_state.cpp; this pins what the adapter does
 * with it. A confirmed attach is recorded only after the PLAYER_FARSIGHT
 * read-back, a refusal and an attach that did not take are recorded as such,
 * `unwatch` and the release hooks mark the row detached, all under the watch
 * lock and in memory, and only the world thread writes the rows, after marking
 * every row the last process left attached as detached at startup.
 */

#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <iterator>
#include <string>

namespace
{
int Fail(char const* what)
{
    std::cerr << what << "\n";
    return EXIT_FAILURE;
}

bool InOrder(std::string const& text, std::initializer_list<char const*> needles)
{
    std::size_t at = 0;
    for (char const* needle : needles)
    {
        at = text.find(needle, at);
        if (at == std::string::npos)
            return false;
        ++at;
    }
    return true;
}

std::string Between(std::string const& text, char const* from, char const* to)
{
    std::size_t const start = text.find(from);
    if (start == std::string::npos)
        return "";
    std::size_t const end = text.find(to, start);
    if (end == std::string::npos)
        return "";
    return text.substr(start, end - start);
}
}  // namespace

int main()
{
    std::ifstream source("src/mod_overseer.cpp");
    if (!source)
        return Fail("cannot read src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)), std::istreambuf_iterator<char>());

    std::string const watch = Between(text, "            case D::ObserveVerb::Watch:", "            case D::ObserveVerb::Unwatch:");
    if (watch.empty())
        return Fail("DoGmCommand must still carry the watch line before unwatch");
    if (!InOrder(watch, {"D::DecideWatch(w)", "OverseerWatch::Lock()",
                         "OverseerWatch::State().Refused(", "verdict.reason, false)",
                         "return verdict.reason;"}))
        return Fail("a refused watch line must record its refusal, keeping a held view");
    if (!InOrder(watch, {"who->GetViewpoint() == target", "OverseerWatch::Book().Attach(",
                         "OverseerWatch::State().Attached(", "\\\"already\\\":true"}))
        return Fail("a watch already on its target must stay recorded as attached");
    if (!InOrder(watch, {"who->SetViewpoint(target, true)",
                         "took = who->GetGuidValue(PLAYER_FARSIGHT) == target->GetGUID();",
                         "if (took)", "OverseerWatch::Book().Attach(", "OverseerWatch::State().Attached(",
                         "else", "OverseerWatch::State().Refused(", "D::WatchRefusal::DidNotTake, true)"}))
        return Fail("only the read-back may record an attach; one that did not take is a refusal "
                    "with nothing held");

    std::string const unwatch = Between(text, "            case D::ObserveVerb::Unwatch:", "            case D::ObserveVerb::None:");
    if (!InOrder(unwatch, {"OverseerWatch::ReleaseView(who)", "OverseerWatch::Lock()",
                           "OverseerWatch::State().Detached("}))
        return Fail("unwatch must release the view and mark the row detached");

    std::string const around = Between(text, "inline void ReleaseAround(", "}  // namespace OverseerWatch");
    if (!InOrder(around, {"Book().Leave(", "std::lock_guard<std::mutex> guard(Lock());",
                          "State().Detached(watcherRaw", "if (!watcher)"}))
        return Fail("a release hook must mark the row detached, even with the camera out of reach");
    if (around.find("CharacterDatabase") != std::string::npos)
        return Fail("a release hook can run on a map thread and must do no database work");

    std::string const flush = Between(text, "    void FlushWatchState()", "    // ");
    if (!InOrder(flush, {"OverseerWatch::Lock()", "OverseerWatch::State().TakeChanged()",
                         "WatchStateTablePresent()", "CharacterDatabase.Execute(OverseerDecisions::WatchStateUpsertSql(row))"}))
        return Fail("the world thread must take the changed rows under the lock and write each");
    if (!InOrder(text, {"if (_chatFlushTimer >= CHAT_FLUSH_MS)", "FlushChat();", "FlushWatchState();"}))
        return Fail("the rows must be written on the world thread's flush timer");
    if (!InOrder(Between(text, "    void OnStartup() override", "    // THE CAMERA'S CONFIRMED VIEW"),
                 {"ResetWatchState();"}))
        return Fail("startup must mark every row the last process left attached as detached");
    if (!InOrder(text, {"void ResetWatchState()", "WatchStateTablePresent()",
                        "CharacterDatabase.Execute(OverseerDecisions::WatchStateResetSql())"}))
        return Fail("the reset must run the decisions' statement");
    return EXIT_SUCCESS;
}
