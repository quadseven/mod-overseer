/* Source contract for the camera's viewpoint (wow-overseer issue 3807).
 *
 * The decision is tested in test_watch_viewpoint.cpp; this pins what the
 * adapter does with it. An attach asks the decision before it touches the
 * view, drops the old view first (the core refuses a second one silently),
 * and reads the field back rather than trusting a call that returns nothing.
 * The view is released before the target or the camera logs out or teleports
 * to another map, because the core keeps a raw pointer to the target and only
 * an aura would otherwise take it down.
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

    std::string const gm = Between(text, "    char const* DoGmCommand(Player* who", "            case D::ObserveVerb::None:");
    if (gm.empty())
        return Fail("DoGmCommand must still end its switch on ObserveVerb::None");
    if (!InOrder(gm, {"D::ObserveGate(facts)", "case D::ObserveVerb::Watch:"}))
        return Fail("the watch line must sit behind the observer gate");
    std::string const watch = Between(gm, "case D::ObserveVerb::Watch:", "case D::ObserveVerb::Unwatch:");
    if (!InOrder(watch, {"D::DecideWatch(w)", "who->GetViewpoint() == target", "status = \"applied\";",
                         "OverseerWatch::ReleaseView(who)", "who->SetViewpoint(target, true)",
                         "GetGuidValue(PLAYER_FARSIGHT) == target->GetGUID()", "OverseerWatch::Book().Attach("}))
        return Fail("an attach must decide, leave a view already on the target alone, release the "
                    "old view, set, read back, then record");
    std::size_t const setAt = watch.find("who->SetViewpoint(target, true)");
    std::size_t const lockAt = watch.rfind("std::lock_guard<std::mutex> guard(OverseerWatch::Lock());", setAt);
    std::size_t const recordAt = watch.find("OverseerWatch::Book().Attach(", setAt);
    if (lockAt == std::string::npos || lockAt < watch.find("OverseerWatch::ReleaseView(who)") ||
        watch.find('}', lockAt) < recordAt)
        return Fail("the set and the record must sit under one hold of the book's lock");
    if (watch.find("status = \"error\";\n                    return verdict.reason;") == std::string::npos)
        return Fail("a refused attach must answer error with the decision's reason");
    std::size_t const unwatchAt = gm.find("case D::ObserveVerb::Unwatch:");
    if (unwatchAt == std::string::npos)
        return Fail("DoGmCommand must carry the unwatch line");
    std::string const unwatch = gm.substr(unwatchAt);
    if (unwatch.find("OverseerWatch::ReleaseView(who)") == std::string::npos)
        return Fail("unwatch must release the view");

    std::string const drop = Between(text, "inline void DropView(Player* watcher, WorldObject* view)",
                                     "inline bool ReleaseView(Player* watcher)");
    if (!InOrder(drop, {"watcher->SetViewpoint(view, false)", "watcher->GetVehicle()",
                        "RemovePlayerFromVision(watcher)"}))
        return Fail("DropView must release, and take a camera on a vehicle off the shared-vision list");
    std::string const release = Between(text, "inline bool ReleaseView(Player* watcher)", "void ReleaseAround(");
    if (!InOrder(release, {"Book().Release(", "if (!target)", "watcher->GetViewpoint()",
                           "view->GetGUID().GetRawValue() == target", "DropView(watcher, view)",
                           "watcher->SetSeer(watcher)", "SetGuidValue(PLAYER_FARSIGHT, ObjectGuid::Empty)"}))
        return Fail("ReleaseView must release only the view this module set, and never leave a stray seer");
    std::string const around = Between(text, "inline void ReleaseAround(", "}  // namespace OverseerWatch");
    if (!InOrder(around, {"Book().Leave(", "ObjectAccessor::GetPlayer(*leaver", "DropView(watcher, view)"}))
        return Fail("ReleaseAround must find the camera on the leaver's own map and drop the view");

    std::string const hooks = Between(text, "class OverseerWatchScript : public PlayerScript", "void Addmod_overseerScripts()");
    if (hooks.empty())
        return Fail("OverseerWatchScript must sit just before Addmod_overseerScripts, after the door hook the teleport probe test finds first");
    if (!InOrder(hooks, {"PLAYERHOOK_ON_BEFORE_TELEPORT", "PLAYERHOOK_ON_BEFORE_LOGOUT",
                         "mapid != player->GetMapId()", "OverseerWatch::ReleaseAround(player",
                         "OnPlayerBeforeLogout", "OverseerWatch::ReleaseAround(player"}))
        return Fail("a far teleport and a logout must release every watch around the leaver");
    if (hooks.find("return false;") != std::string::npos)
        return Fail("the watch hook must never refuse a teleport");
    if (text.find("    new OverseerWatchScript();") == std::string::npos)
        return Fail("OverseerWatchScript must be registered");
    return EXIT_SUCCESS;
}
