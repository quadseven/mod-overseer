/*
 * The Watcher's camera attached to a character by viewpoint (wow-overseer
 * issue 3807).
 *
 * Two observer lines on kind='gm': `watch <name>` points the Watcher's view at
 * a character, the mechanism Mind Vision and Far Sight use, and `unwatch` gives
 * it back. This pins which lines they are, when an attach is refused and why,
 * and the book that says whose view must be released when either side of a
 * watch leaves the map.
 *
 * Compiles against the pure decision file and nothing from AzerothCore.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <cstring>

namespace D = OverseerDecisions;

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

D::ObserveVerb Verb(char const* line, std::string* name = nullptr)
{
    D::ObserveRow row;
    if (!D::ParseObserveRow(line, row))
        return D::ObserveVerb::None;
    if (name)
        *name = row.name;
    return row.verb;
}

// A camera on a game master account, standing on the target's map and
// instance, with the target online.
D::WatchFacts Ready()
{
    D::WatchFacts w;
    w.watcher.gameMasterAccount = true;
    w.targetInWorld = true;
    w.watcherMap = 0;
    w.watcherInstance = 0;
    w.targetMap = 0;
    w.targetInstance = 0;
    return w;
}

bool RefusedFor(D::WatchFacts const& facts, char const* reason)
{
    D::WatchVerdict const v = D::DecideWatch(facts);
    return v.action == D::WatchAction::Refuse && std::strcmp(v.reason, reason) == 0;
}

}  // namespace

int main()
{
    std::string name;
    Check("watch names its target", Verb("watch Crag", &name) == D::ObserveVerb::Watch && name == "Crag");
    Check("watch with a dot", Verb(".watch Crag") == D::ObserveVerb::Watch);
    Check("watch in capitals and spaces", Verb("  WATCH   Crag ") == D::ObserveVerb::Watch);
    Check("watch with no name is not a line", Verb("watch") == D::ObserveVerb::None);
    Check("watch with two names is not a line", Verb("watch Crag Krog") == D::ObserveVerb::None);
    Check("watch with a digit is not a line", Verb("watch Cr4g") == D::ObserveVerb::None);
    Check("watch with a 13 letter name is not a line", Verb("watch Abcdefghijklm") == D::ObserveVerb::None);
    Check("unwatch", Verb("unwatch") == D::ObserveVerb::Unwatch);
    Check("unwatch with a dot", Verb(".unwatch") == D::ObserveVerb::Unwatch);
    Check("unwatch with a name is not a line", Verb("unwatch Crag") == D::ObserveVerb::None);
    Check("a prefix is not the line", Verb("watchful Crag") == D::ObserveVerb::None);
    Check("the verbs are the words the bridge writes",
          std::strcmp(D::WATCH_VERB, "watch") == 0 && std::strcmp(D::UNWATCH_VERB, "unwatch") == 0);

    // An online target on the camera's own map and instance: attach.
    Check("same map and instance attaches", D::DecideWatch(Ready()).action == D::WatchAction::Attach);
    {
        D::WatchFacts dungeon = Ready();
        dungeon.watcherMap = dungeon.targetMap = 36;
        dungeon.watcherInstance = dungeon.targetInstance = 7;
        Check("the same dungeon copy attaches", D::DecideWatch(dungeon).action == D::WatchAction::Attach);
    }

    {
        D::WatchFacts f = Ready();
        f.targetInWorld = false;
        Check("an offline target is refused by name", RefusedFor(f, D::WatchRefusal::TargetOffline));
    }
    {
        D::WatchFacts f = Ready();
        f.targetInArena = true;
        Check("a target in an arena is refused by name", RefusedFor(f, D::WatchRefusal::Arena));
    }
    {
        D::WatchFacts f = Ready();
        f.watcher.gameMasterAccount = false;
        Check("a Watcher on a player account is refused by name",
              RefusedFor(f, D::ObserveRefusal::NotAGameMaster));
    }
    {
        D::WatchFacts f = Ready();
        f.watcher.isBot = true;
        Check("a bot is refused by name", RefusedFor(f, D::ObserveRefusal::NotAClient));
    }
    {
        D::WatchFacts f = Ready();
        f.targetIsWatcher = true;
        Check("the camera itself is refused", RefusedFor(f, D::WatchRefusal::TargetIsWatcher));
    }
    {
        D::WatchFacts f = Ready();
        f.targetMap = 36;
        f.targetInstance = 7;
        Check("a target on another map is refused", RefusedFor(f, D::WatchRefusal::OtherMap));
    }
    {
        D::WatchFacts f = Ready();
        f.watcherMap = 36;
        f.watcherInstance = 7;
        f.targetMap = 36;
        f.targetInstance = 8;
        Check("another copy of the same dungeon is refused", RefusedFor(f, D::WatchRefusal::OtherMap));
    }
    {
        D::WatchFacts f = Ready();
        f.watcherOnVehicle = true;
        Check("a Watcher on a vehicle is refused", RefusedFor(f, D::WatchRefusal::OnVehicle));
    }
    {
        // The gate speaks first: a player account asking after an offline
        // character hears that it is not a game master.
        D::WatchFacts f = Ready();
        f.watcher.gameMasterAccount = false;
        f.targetInWorld = false;
        Check("the gate is named before the target", RefusedFor(f, D::ObserveRefusal::NotAGameMaster));
    }

    // The book: whose view is released when somebody leaves the map.
    D::WatchBook book;
    Check("a first attach replaces nobody", book.Attach(100, 7) == 0);
    Check("a second attach names the one it replaces", book.Attach(100, 8) == 7);
    book.Attach(101, 8);
    Check("the target leaving releases every camera on it", book.Leave(8).size() == 2);
    Check("and they are gone from the book", book.Leave(8).empty());
    book.Attach(100, 9);
    {
        auto const pairs = book.Leave(100);
        Check("the camera leaving releases its own watch",
              pairs.size() == 1 && pairs[0].first == 100 && pairs[0].second == 9);
    }
    Check("a stranger leaving releases nothing", book.Leave(555).empty());
    book.Attach(100, 9);
    Check("unwatch names the target it let go", book.Release(100) == 9);
    Check("unwatch twice lets go of nothing", book.Release(100) == 0);

    if (failures)
        return 1;
    std::printf("ok\n");
    return 0;
}
