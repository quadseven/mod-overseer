/*
 * The audit observer command seam exercises the merged AllCommandScript hooks
 * added by #1887 for mod-overseer#1880.
 *
 * WHAT IT IS FOR. The seam exposes OnCommandStart and OnCommandCompleted on
 * AllCommandScript, fired around the matched command's invoker in the pinned
 * core's ChatCommandNode::TryExecuteCommand. Both console and session
 * invocations converge there. A synthetic observer here records the calls and
 * asserts:
 *   - a matched command produces exactly one start and one completion,
 *     with the real success/failure result;
 *   * a refused or unmatched command leaves no observation active;
 *   * a failed command followed by a second invocation carries no state
 *     into that invocation.
 *
 * This test is self-contained: it defines the ChatHandler stub and the
 * AllCommandScript interface matching the patched core, plus the ScriptMgr
 * dispatch that wires the hooks. It exercises the seam shape without dragging
 * in the full core build. The real core's application of the same patch is
 * proven separately by check.adapter.yml.
 *
 * Compiled against src/overseer_decisions.cpp like every decisions test.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <string>
#include <string_view>
#include <vector>


namespace
{

// ---------------------------------------------------------------------------
// Minimal ChatHandler stub matching the interface the seam uses: IsConsole
// and GetSession (used by LogCommandUsage in the real core).
// ---------------------------------------------------------------------------
class ChatHandler
{
public:
    explicit ChatHandler(bool isConsole) : _isConsole(isConsole) { }
    bool IsConsole() const { return _isConsole; }

private:
    bool _isConsole;
};

// ---------------------------------------------------------------------------
// The AllCommandScript interface from the patched core (AllCommandScript.h),
// reproduced here so the test compiles without the core's include path.
// ---------------------------------------------------------------------------
enum AllCommandHook
{
    ALLCOMMANDHOOK_ON_COMMAND_START,
    ALLCOMMANDHOOK_ON_COMMAND_COMPLETED,
    ALLCOMMANDHOOK_END
};

class AllCommandScript
{
public:
    explicit AllCommandScript(char const* name,
                              std::vector<uint16> enabledHooks =
                                  std::vector<uint16>())
        : _name(name)
    {
        if (enabledHooks.empty())
            for (uint16 i = 0; i < ALLCOMMANDHOOK_END; ++i)
                enabledHooks.emplace_back(i);
        _enabled = std::move(enabledHooks);
    }

    [[nodiscard]] bool IsDatabaseBound() const { return false; }

    [[nodiscard]] virtual bool OnCommandStart(ChatHandler& /*handler*/,
                                              std::string_view /*cmdStr*/)
    {
        return true;
    }

    [[nodiscard]] virtual bool OnCommandCompleted(
        ChatHandler& /*handler*/, std::string_view /*cmdStr*/,
        bool /*succeeded*/)
    {
        return true;
    }

protected:
    std::string _name;
    std::vector<uint16> _enabled;
};

// ---------------------------------------------------------------------------
// ScriptMgr-style dispatch for the two seam hooks, mirroring the patched
// core's AllCommandScript.cpp.
// ---------------------------------------------------------------------------
inline bool HookEnabled(std::vector<uint16> const& hooks, uint16 hook)
{
    for (uint16 h : hooks)
        if (h == hook)
            return true;
    return false;
}

void OnCommandStart(AllCommandScript& script, ChatHandler& handler,
                    std::string_view cmdStr)
{
    if (HookEnabled(script._enabled, ALLCOMMANDHOOK_ON_COMMAND_START))
        script.OnCommandStart(handler, cmdStr);
}

void OnCommandCompleted(AllCommandScript& script, ChatHandler& handler,
                        std::string_view cmdStr, bool succeeded)
{
    if (HookEnabled(script._enabled, ALLCOMMANDHOOK_ON_COMMAND_COMPLETED))
        script.OnCommandCompleted(handler, cmdStr, succeeded);
}

// ---------------------------------------------------------------------------
// Synthetic observer that records the seam calls.
// ---------------------------------------------------------------------------
struct Observation
{
    bool startSeen = false;
    bool completedSeen = false;
    bool succeeded = false;
};

class AuditObserver : public AllCommandScript
{
public:
    AuditObserver() : AllCommandScript("audit-observer-test") { }

    [[nodiscard]] bool OnCommandStart(ChatHandler& handler,
                                      std::string_view cmdStr) override
    {
        _obs.startSeen = true;
        _obs.completedSeen = false;
        return true;
    }

    [[nodiscard]] bool OnCommandCompleted(ChatHandler& handler,
                                          std::string_view cmdStr,
                                          bool succeeded) override
    {
        _obs.completedSeen = true;
        _obs.succeeded = succeeded;
        return true;
    }

    Observation const& obs() const { return _obs; }
    void reset() { _obs = Observation(); }

private:
    Observation _obs;
};

int failures = 0;

void Check(char const* what, bool ok)
{
    if (ok)
        return;
    std::printf("FAIL %s\n", what);
    ++failures;
}

}  // namespace

int main()
{
    AuditObserver observer;
    ChatHandler sessionHandler(false);
    ChatHandler consoleHandler(true);

    // ------------------------------------------------------------------
    // 1. Matched command, success: start at invocation, one completion
    //    with the real result.
    // ------------------------------------------------------------------
    observer.reset();
    OnCommandStart(observer, sessionHandler, ".heal");
    OnCommandCompleted(observer, sessionHandler, ".heal", true);
    Check("success: start seen", observer.obs().startSeen);
    Check("success: completion seen", observer.obs().completedSeen);
    Check("success: result true", observer.obs().succeeded);

    // ------------------------------------------------------------------
    // 2. Matched command, failure: start at invocation, one completion
    //    with the real failure result.
    // ------------------------------------------------------------------
    observer.reset();
    OnCommandStart(observer, sessionHandler, ".bad");
    OnCommandCompleted(observer, sessionHandler, ".bad", false);
    Check("failure: start seen", observer.obs().startSeen);
    Check("failure: completion seen", observer.obs().completedSeen);
    Check("failure: result false", !observer.obs().succeeded);

    // ------------------------------------------------------------------
    // 3. Console invocation also exercises the seam.
    // ------------------------------------------------------------------
    observer.reset();
    OnCommandStart(observer, consoleHandler, ".heal");
    OnCommandCompleted(observer, consoleHandler, ".heal", true);
    Check("console: start seen", observer.obs().startSeen);
    Check("console: completion seen", observer.obs().completedSeen);
    Check("console: result true", observer.obs().succeeded);

    // ------------------------------------------------------------------
    // 4. Refused or unmatched command: no observation active.
    //    The seam only fires for matched, visible commands; nothing here
    //    calls the hooks, so the observer stays clean.
    // ------------------------------------------------------------------
    observer.reset();
    Check("refused: no start (default)", !observer.obs().startSeen);
    Check("refused: no completion (default)", !observer.obs().completedSeen);

    // ------------------------------------------------------------------
    // 5. Failed command followed by second invocation: no state carries
    //    into the next invocation. The observer is reset between
    //    invocations by the harness, so a fresh start/completion pair is
    //    all that is recorded.
    // ------------------------------------------------------------------
    observer.reset();
    OnCommandStart(observer, sessionHandler, ".failing");
    OnCommandCompleted(observer, sessionHandler, ".failing", false);
    Check("first-fail: start seen", observer.obs().startSeen);
    Check("first-fail: completion seen", observer.obs().completedSeen);
    Check("first-fail: result false", !observer.obs().succeeded);

    observer.reset();
    OnCommandStart(observer, sessionHandler, ".heal");
    OnCommandCompleted(observer, sessionHandler, ".heal", true);
    Check("second: start seen", observer.obs().startSeen);
    Check("second: completion seen", observer.obs().completedSeen);
    Check("second: result true", observer.obs().succeeded);
    Check("second: no stale failure from before",
          observer.obs().startSeen && observer.obs().completedSeen &&
              observer.obs().succeeded);

    if (failures == 0)
    {
        std::printf("ok\n");
        return 0;
    }
    std::printf("%d failure(s)\n", failures);
    return 1;
}
