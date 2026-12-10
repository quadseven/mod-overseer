"""Execute the real patched command lifecycle, pinned and patched.

mod-overseer#1880's synthetic observer must see a matched command start at
actual invocation and one completion with the real result, while refused and
unmatched commands leave no observation active. The seam lives in the core's
Acore::Impl::ChatCommands::ChatCommandNode::TryExecuteCommand, which the
merged patch 0004-audit-observer-command-seam.patch wires to
ScriptMgr::OnCommandStart / OnCommandCompleted. Both console and session
invocations converge on that one function, so it is the lifecycle this replay
executes.

The fixture preserves src/server/game/Chat/ChatCommands/ChatCommand.cpp
exactly as the realm pin ships it (core SHA
8a4e76eac8c4ccebf547113afe7b51d6c3e91641). The harness applies this
repository's patch to a copy of that fixture, extracts the real
TryExecuteCommand body - plus the real IsInvokerVisible,
HasVisibleSubCommands, IsVisible, FilteredCommandListIterator and tokenize
bodies that the command walk and the refusal decision run through - and
compiles them against a model of the world the body runs in:

- a command is a node with a name, an invoker, permissions and subcommands,
  shaped the way the pinned ChatCommand.h declares them;
- ChatHandler records the messages the body sends and answers console,
  error-flag and security questions;
- ScriptMgr is a recorder for the hook calls the body makes
  (OnTryExecuteCommand, OnBeforeIsInvokerVisible and the seam's start /
  completed pair). The real ScriptMgr definitions fan out through
  CALL_ENABLED_HOOKS macros to registered AllCommandScripts; the patch-shape
  test asserts on the patch text that those definitions exist and pass the
  invoker's result through. That fan-out, LogCommandUsage's world reads,
  SendCommandHelp's text assembly and CommandInvoker's argument parsing are
  the pieces this replay does not execute - none of them decide what fires,
  when, or with what result.

Each scenario prints the exact ordered event log of one invocation, so a
start dispatched after the invoker, a dropped completion, or a result
replaced by a literal cannot pass. The same scenarios run against the
unpatched pinned body record no start and no completion at all, which is
the failure-without-the-fix proof the merge gate asks for.

The event logs were derived from the extracted bodies themselves, not from
intent: the walk's visibility filter calls IsInvokerVisible before the
seam is ever opened (so every before-visible line appears twice around a
matched invocation), and a command this caller cannot see never reaches the
seam branch at all - it behaves as unmatched.

No realm, database or network is used.
"""

import hashlib
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path


HERE = Path(__file__).resolve().parent
PATCH = HERE.parent / "patches/azerothcore-wotlk/0004-audit-observer-command-seam.patch"
PIN_SHA = "8a4e76eac8c4ccebf547113afe7b51d6c3e91641"
FIXTURE_CPP = HERE / "fixtures/audit_observer_seam/ChatCommand.cpp"
FIXTURE_H = HERE / "fixtures/audit_observer_seam/ChatCommand.h"
FIXTURE_HELPERS = HERE / "fixtures/audit_observer_seam/ChatCommandHelpers.h"
PATCHED_RELATIVE = Path("src/server/game/Chat/ChatCommands/ChatCommand.cpp")

# Signatures this replay extracts as real code.
TRY_EXECUTE = (
    "bool Acore::Impl::ChatCommands::ChatCommandNode::TryExecuteCommand("
    "ChatHandler& handler, std::string_view cmdStr)"
)
IS_INVOKER_VISIBLE = (
    "bool Acore::Impl::ChatCommands::ChatCommandNode::IsInvokerVisible("
    "ChatHandler const& who) const"
)
HAS_VISIBLE_SUBCOMMANDS = (
    "bool Acore::Impl::ChatCommands::ChatCommandNode::HasVisibleSubCommands("
    "ChatHandler const& who) const"
)
IS_VISIBLE = "bool IsVisible(ChatHandler const& who) const"
ITERATOR = "struct FilteredCommandListIterator"
TOKENIZE = "inline TokenizeResult tokenize(std::string_view args)"
TOKENIZE_RESULT = "struct TokenizeResult"
DELIMITER_LINE = "static constexpr char COMMAND_DELIMITER = ' ';"

# The event log the patched body must produce for each scenario, in order,
# with the invocation's return and the handler's trailing sent-error state.
# "start" and "completed" are the seam under test; every other line is the
# surrounding lifecycle the same body also drives.
EXPECTED = {
    # Success: the walk sees the command, the seam opens, the invoker runs,
    # the completion carries the invoker's real true result, and a session
    # invocation is logged.
    "success": (
        ["before-visible heal", "try-execute heal allow", "before-visible heal",
         "start heal", "invoker ", "completed heal true", "log-usage heal"],
        1, 0,
    ),
    # A console invocation takes the same seam; the usage log must not run,
    # because LogCommandUsage is session-only.
    "success-console": (
        ["before-visible heal", "try-execute heal allow", "before-visible heal",
         "start heal", "invoker ", "completed heal true"],
        1, 0,
    ),
    # Failure: the completion carries the real false result, and usage help
    # fires because the handler sent no error of its own.
    "failure": (
        ["before-visible heal", "try-execute heal allow", "before-visible heal",
         "start heal", "invoker ", "completed heal false", "help heal"],
        1, 1,
    ),
    # Failure with the error already sent by the handler: the completion
    # still carries false, and no help is sent on top of it.
    "failure-error-sent": (
        ["before-visible heal", "try-execute heal allow", "before-visible heal",
         "start heal", "invoker ", "completed heal false"],
        1, 1,
    ),
    # A command matched by the walk but carrying no invoker of its own (a
    # grouping node): IsVisible passes through its subcommands, so the seam
    # branch is entered and refused there - usage help, no observation. With
    # no invoker, IsInvokerVisible returns before the hook, so this path
    # records no before-visible for tele itself.
    "refused-branch": (
        ["before-visible tele name", "try-execute tele allow", "help tele"],
        1, 1,
    ),
    # A command the module vetoed: the walk matched, but OnTryExecuteCommand
    # denies the invocation before the seam is ever opened.
    "veto": (
        ["before-visible heal", "try-execute heal veto"],
        1, 0,
    ),
    # Unmatched: nothing matched, no observation is active, and the caller
    # learns the command was not handled.
    "unmatched": (
        ["try-execute zzznope allow"],
        0, 0,
    ),
    # Ambiguous partial match: the ambiguous message goes out first, then
    # the possibilities. Listing tele re-runs its subcommand visibility
    # check, which fires the hook again and picks the ellipsis entry. The
    # invocation ends before the veto and the seam are reached.
    "ambiguous": (
        ["before-visible tele name", "before-visible tell", "psend 194 args=1",
         "before-visible tele name", "psend 192 args=1", "psend 191 args=1"],
        1, 0,
    ),
    # A subcommand descends through the real walk: the seam reports the
    # whole trimmed command string while the invoker receives the tail.
    "subcommand": (
        ["before-visible heal", "before-visible heal full",
         "try-execute heal full allow", "before-visible heal full",
         "start heal full", "invoker ", "completed heal full true",
         "log-usage heal full"],
        1, 0,
    ),
    # Refused by security: the walk's visibility filter hides the command
    # from this caller entirely, so it behaves as unmatched - no seam, and
    # the caller is told the command was not handled. Hiding heal also
    # checks its subcommand's visibility, which fires the hook for it.
    "refused-permission": (
        ["before-visible heal", "before-visible heal full", "try-execute heal allow"],
        0, 0,
    ),
    # Refused because console use is not allowed: from a console handler
    # the command is invisible, with the same unmatched shape.
    "refused-console": (
        ["before-visible gmonly", "try-execute gmonly allow"],
        0, 0,
    ),
}

FAIL_THEN_SUCCESS = (
    # A failed invocation followed by a second one: the second start and
    # completion must carry the second result and nothing from the first.
    ["before-visible heal", "try-execute heal allow", "before-visible heal",
     "start heal", "invoker ", "completed heal false", "help heal",
     "before-visible heal", "try-execute heal allow", "before-visible heal",
     "start heal", "invoker ", "completed heal true", "log-usage heal"],
    1, 0,
)


def function(source, signature):
    """The brace-balanced body of signature in source, textually exact."""
    start = source.index(signature)
    brace = source.index("{", start)
    depth, end = 1, brace + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


def git_blob_id(data):
    """The git blob id data would carry in a tree, for pin verification."""
    return hashlib.sha1(b"blob %d\x00" % len(data) + data).hexdigest()


def seamless(events):
    """The same log with the seam's own events removed - what the unpatched
    pinned body produces, because the seam does not exist there."""
    return [
        event for event in events
        if event.split(" ", 1)[0] not in ("start", "completed")
    ]


HARNESS = r"""
#include <algorithm>
#include <cassert>
#include <cctype>
#include <cstdint>
#include <iostream>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using uint32 = uint32_t;

// Model of the core ASSERT macro.
#define ASSERT(cond, ...) assert(cond)

// The ordered record of everything one invocation did.
static std::vector<std::string> EVENTS;
static void EV(std::string const& what) { EVENTS.push_back(what); }
static std::string SV(std::string_view value) { return std::string(value); }

// Language ids with their real values from the pinned Language.h; the seam's
// contract does not read the message text, only that the path fired.
enum
{
    LANG_SUBCMD_AMBIGUOUS = 7,
    LANG_SUBCMDS_LIST_ENTRY = 191,
    LANG_SUBCMDS_LIST_ENTRY_ELLIPSIS = 192,
    LANG_CMD_AMBIGUOUS = 194
};

// src/server/game/Accounts/RBAC.h at the pin: the boundary above which a
// permission check goes through RBAC instead of the security level.
namespace rbac
{
constexpr uint32 RBAC_PERM_COMMAND_RBAC = 200;
}

// Transcribed from the pinned ChatCommand.h.
namespace Acore::ChatCommands
{
enum class Console : bool
{
    No = false,
    Yes = true
};
}

// Transcribed from the pinned ChatCommand.h (CommandPermissions).
struct CommandPermissions
{
    CommandPermissions() : RequiredLevel{}, AllowConsole{} { }
    CommandPermissions(uint32 securityLevel, Acore::ChatCommands::Console console)
        : RequiredLevel{ securityLevel }, AllowConsole{ console } { }
    uint32 RequiredLevel;
    Acore::ChatCommands::Console AllowConsole;
};

class ChatHandler;

// Opaque stand-in for the session: the body only passes it through to
// LogCommandUsage, which is modelled below.
struct WorldSession { };

// Model of ScriptMgr's AllCommandScript dispatch. The real definitions fan
// out through CALL_ENABLED_HOOKS to every registered script; the patch-shape
// test asserts on the patch text that those definitions exist and pass the
// invoker's result through. This recorder holds what the lifecycle body
// called, in what order, with what arguments.
struct ScriptMgr
{
    bool vetoTryExecute = false;

    bool OnTryExecuteCommand(ChatHandler&, std::string_view cmdStr)
    {
        EV("try-execute " + SV(cmdStr) + (vetoTryExecute ? " veto" : " allow"));
        return !vetoTryExecute;
    }
    bool OnBeforeIsInvokerVisible(std::string const& name,
                                  CommandPermissions const&, ChatHandler const&)
    {
        EV("before-visible " + name);
        return true;
    }
    void OnCommandStart(ChatHandler&, std::string_view cmdStr)
    {
        EV("start " + SV(cmdStr));
    }
    void OnCommandCompleted(ChatHandler&, std::string_view cmdStr, bool succeeded)
    {
        EV("completed " + SV(cmdStr) + (succeeded ? " true" : " false"));
    }
};
static ScriptMgr scriptMgrInstance;
ScriptMgr* const sScriptMgr = &scriptMgrInstance;

// Model of ChatHandler: the parts the extracted bodies touch.
class ChatHandler
{
public:
    explicit ChatHandler(bool isConsole, WorldSession* session = nullptr)
        : _isConsole{ isConsole }, _session{ session } { }

    bool IsConsole() const { return _isConsole; }
    WorldSession* GetSession() const { return _session; }
    void SetSentErrorMessage(bool value) { _sentErrorMessage = value; }
    bool HasSentErrorMessage() const { return _sentErrorMessage; }
    // Security model: a session answers whether its account clears a plain
    // security level. The RBAC path above the boundary is not exercised by
    // these scenarios.
    bool IsAvailable(uint32 securityLevel) const { return security >= securityLevel; }
    bool HasPermission(uint32) const { return true; }

    template <typename... Args>
    void PSendSysMessage(uint32 entry, Args&&... /*args*/)
    {
        EV("psend " + std::to_string(entry) + " args=" +
           std::to_string(sizeof...(Args)));
    }

    uint32 security = 1;

private:
    bool _isConsole;
    WorldSession* _session;
    bool _sentErrorMessage = false;
};

// Model of CommandInvoker: the same call signature and bool conversion as
// the real wrapper, which parses arguments through ConsumeFromOffset before
// reaching the handler - peripheral to what the seam does with the result.
struct CommandInvoker
{
    CommandInvoker() = default;
    CommandInvoker(bool (&handler)(ChatHandler*, std::string_view))
        : _fn{ &handler } { }
    explicit operator bool() const { return _fn != nullptr; }
    bool operator()(ChatHandler* chatHandler, std::string_view args) const
    {
        ASSERT(_fn);
        return _fn(chatHandler, args);
    }

private:
    bool (*_fn)(ChatHandler*, std::string_view) = nullptr;
};

// Transcribed from the pinned src/common/Utilities/Util.h and Util.cpp.
inline bool StringEqualI(std::string_view a, std::string_view b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(),
        [](char c1, char c2) { return std::tolower(c1) == std::tolower(c2); });
}
inline bool StringStartsWithI(std::string_view haystack, std::string_view needle)
{
    return StringEqualI(haystack.substr(0, needle.length()), needle);
}
inline bool StringCompareLessI(std::string_view a, std::string_view b)
{
    return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(),
        [](char c1, char c2) { return std::tolower(c1) < std::tolower(c2); });
}
struct StringCompareLessI_T
{
    bool operator()(std::string_view a, std::string_view b) const
    {
        return StringCompareLessI(a, b);
    }
};

// The command node, shaped as the pinned ChatCommand.h declares it. The
// real class keeps its members private behind builder machinery
// (LoadFromBuilder, ResolveNames) that this model omits; the scenarios
// build the tree directly.
namespace Acore::Impl::ChatCommands
{
    class ChatCommandNode
    {
        friend struct FilteredCommandListIterator;

        public:
            static bool TryExecuteCommand(ChatHandler& handler, std::string_view cmd);
            static std::map<std::string_view, ChatCommandNode, StringCompareLessI_T> const& GetTopLevelMap();

            bool IsVisible(ChatHandler const& who) const;
            bool IsInvokerVisible(ChatHandler const& who) const;
            bool HasVisibleSubCommands(ChatHandler const& who) const;
            // The real SendCommandHelp assembles help text from the
            // DB-backed _help field; the seam only cares that the usage
            // path fired.
            void SendCommandHelp(ChatHandler&) const { EV("help " + _name); }

            std::string _name;
            CommandInvoker _invoker;
            CommandPermissions _permission;
            std::map<std::string_view, ChatCommandNode, StringCompareLessI_T> _subCommands;
    };
}

// ChatCommand.cpp defines this alias at file scope.
using ChatSubCommandMap = std::map<std::string_view, Acore::Impl::ChatCommands::ChatCommandNode, StringCompareLessI_T>;

// The scenarios build the tree by name the way ChatCommand.cpp's own
// definitions do.
using Acore::Impl::ChatCommands::ChatCommandNode;

static ChatSubCommandMap topLevelMap;  // the scenarios load this directly

ChatSubCommandMap const& Acore::Impl::ChatCommands::ChatCommandNode::GetTopLevelMap()
{
    return topLevelMap;
}

namespace Acore::Impl::ChatCommands
{
// TOKENIZE_HELPERS

// FILTERED_ITERATOR

// IS_VISIBLE_BODY
}

// Model of ChatCommand.cpp's static LogCommandUsage: the real one reads
// player, area and zone state out of the world; the seam only decides
// whether to call it, and only for non-console sessions.
static void LogCommandUsage(WorldSession const&, std::string_view cmdStr)
{
    EV("log-usage " + SV(cmdStr));
}

// The one invoker every invoker-carrying command in the tree shares, with
// knobs the scenarios set.
static bool invokerResult = true;
static bool invokerSendsError = false;
static bool testInvoker(ChatHandler* handler, std::string_view args)
{
    EV("invoker " + SV(args));
    if (invokerSendsError && handler)
        handler->SetSentErrorMessage(true);
    return invokerResult;
}

// IS_INVOKER_VISIBLE_BODY

// HAS_VISIBLE_SUBCOMMANDS_BODY

// TRY_EXECUTE_BODY

struct Scenario
{
    char const* name;
    char const* cmdStr;
    bool console;
    bool invokerResult;
    bool invokerSendsError;
    bool veto;
    uint32 security;
};

static void buildCommandTree()
{
    topLevelMap.clear();

    ChatCommandNode& heal = topLevelMap["heal"];
    heal._name = "heal";
    heal._invoker = CommandInvoker{ testInvoker };
    heal._permission = CommandPermissions(1, Acore::ChatCommands::Console::Yes);
    ChatCommandNode& full = heal._subCommands["full"];
    full._name = "heal full";
    full._invoker = CommandInvoker{ testInvoker };
    full._permission = CommandPermissions(1, Acore::ChatCommands::Console::Yes);

    ChatCommandNode& gmonly = topLevelMap["gmonly"];
    gmonly._name = "gmonly";
    gmonly._invoker = CommandInvoker{ testInvoker };
    gmonly._permission = CommandPermissions(2, Acore::ChatCommands::Console::No);

    // A grouping node with no invoker of its own, visible through its
    // subcommand: the one shape that reaches the seam branch and is
    // refused there.
    ChatCommandNode& tele = topLevelMap["tele"];
    tele._name = "tele";
    tele._permission = CommandPermissions(1, Acore::ChatCommands::Console::Yes);
    ChatCommandNode& teleName = tele._subCommands["name"];
    teleName._name = "tele name";
    teleName._invoker = CommandInvoker{ testInvoker };
    teleName._permission = CommandPermissions(1, Acore::ChatCommands::Console::Yes);

    ChatCommandNode& tell = topLevelMap["tell"];
    tell._name = "tell";
    tell._invoker = CommandInvoker{ testInvoker };
    tell._permission = CommandPermissions(1, Acore::ChatCommands::Console::Yes);
}

static void printScenario(char const* name, bool ret, bool sentError)
{
    std::cout << "scenario " << name << "\n";
    for (std::string const& event : EVENTS)
        std::cout << "event " << event << "\n";
    std::cout << "ret " << (ret ? 1 : 0) << "\n";
    std::cout << "sent-error " << (sentError ? 1 : 0) << "\n";
}

static WorldSession theSession;

static void runScenario(Scenario const& s)
{
    EVENTS.clear();
    invokerResult = s.invokerResult;
    invokerSendsError = s.invokerSendsError;
    scriptMgrInstance.vetoTryExecute = s.veto;
    buildCommandTree();
    ChatHandler handler{ s.console, &theSession };
    handler.security = s.security;
    bool const ret = Acore::Impl::ChatCommands::ChatCommandNode::TryExecuteCommand(
        handler, s.cmdStr);
    printScenario(s.name, ret, handler.HasSentErrorMessage());
}

int main()
{
    for (Scenario const& s : {
             Scenario{"success", "heal", false, true, false, false, 1},
             Scenario{"success-console", "heal", true, true, false, false, 1},
             Scenario{"failure", "heal", false, false, false, false, 1},
             Scenario{"failure-error-sent", "heal", false, false, true, false, 1},
             Scenario{"refused-branch", "tele", false, true, false, false, 1},
             Scenario{"veto", "heal", false, true, false, true, 1},
             Scenario{"unmatched", "zzznope", false, true, false, false, 1},
             Scenario{"ambiguous", "te", false, true, false, false, 1},
             Scenario{"subcommand", "heal full", false, true, false, false, 1},
             Scenario{"refused-permission", "heal", false, true, false, false, 0},
             Scenario{"refused-console", "gmonly", true, true, false, false, 3},
         })
    {
        runScenario(s);
    }

    // Failure then a second invocation: the second start/completion pair
    // must carry the second result and nothing from the first.
    EVENTS.clear();
    invokerResult = false;
    invokerSendsError = false;
    scriptMgrInstance.vetoTryExecute = false;
    buildCommandTree();
    ChatHandler first{ false, &theSession };
    first.security = 1;
    ChatHandler second{ false, &theSession };
    second.security = 1;
    (void)Acore::Impl::ChatCommands::ChatCommandNode::TryExecuteCommand(first, "heal");
    invokerResult = true;
    bool const secondRet = Acore::Impl::ChatCommands::ChatCommandNode::TryExecuteCommand(second, "heal");
    printScenario("fail-then-success", secondRet, second.HasSentErrorMessage());
}
"""


def assemble(try_execute_source):
    """The replay translation unit: real extracted bodies in a model of
    their world. try_execute_source is the patched lifecycle text to pin
    under test (the patch never touches the other extracted bodies)."""
    helpers = FIXTURE_HELPERS.read_text()
    harness = HARNESS
    # function() returns up to a struct's closing brace; the declaration
    # needs its semicolon back.
    harness = harness.replace(
        "// TOKENIZE_HELPERS",
        "    %s\n    %s;\n    %s" % (
            DELIMITER_LINE, function(helpers, TOKENIZE_RESULT), function(helpers, TOKENIZE)
        ),
    )
    harness = harness.replace(
        "// FILTERED_ITERATOR", function(FIXTURE_CPP.read_text(), ITERATOR) + ";"
    )
    harness = harness.replace(
        "// IS_VISIBLE_BODY",
        function(FIXTURE_H.read_text(), IS_VISIBLE).replace(
            "bool IsVisible(", "bool ChatCommandNode::IsVisible("
        ),
    )
    harness = harness.replace(
        "// IS_INVOKER_VISIBLE_BODY", function(FIXTURE_CPP.read_text(), IS_INVOKER_VISIBLE)
    )
    harness = harness.replace(
        "// HAS_VISIBLE_SUBCOMMANDS_BODY",
        function(FIXTURE_CPP.read_text(), HAS_VISIBLE_SUBCOMMANDS),
    )
    harness = harness.replace("// TRY_EXECUTE_BODY", function(try_execute_source, TRY_EXECUTE))
    for placeholder in (
        "// TOKENIZE_HELPERS", "// FILTERED_ITERATOR", "// IS_VISIBLE_BODY",
        "// IS_INVOKER_VISIBLE_BODY", "// HAS_VISIBLE_SUBCOMMANDS_BODY",
        "// TRY_EXECUTE_BODY",
    ):
        if placeholder in harness:
            raise RuntimeError("extraction failed for %s" % placeholder)
    return harness


def apply_patch_to_fixture(destination, git):
    """The pinned fixture with this repository's patch applied. Raises when
    the patch no longer applies to the pinned file - the pinned core must
    accept the patch for the seam to exist at all."""
    target = destination / PATCHED_RELATIVE
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(FIXTURE_CPP, target)
    applied = subprocess.run(  # noqa: S603 - repository patch onto temporary fixtures
        [git, "apply", "--include=" + str(PATCHED_RELATIVE), str(PATCH.resolve())],
        cwd=destination,
        check=False,
        capture_output=True,
        text=True,
        timeout=15,
    )
    if applied.returncode != 0:
        raise RuntimeError(
            "patch does not apply to the pinned ChatCommand.cpp fixture:\n" + applied.stderr
        )
    return target.read_text()


def compile_replay(root, text, name):
    compiler = shutil.which(os.environ.get("CXX", "c++"))
    if compiler is None:
        raise RuntimeError("C++ compiler required for the audit observer seam replay")
    root.mkdir(parents=True, exist_ok=True)
    source = root / (name + ".cpp")
    binary = root / name
    source.write_text(text)
    built = subprocess.run(  # noqa: S603 - fixed compiler invocation on harness text
        [compiler, "-std=c++17", "-o", str(binary), str(source)],
        check=False,
        capture_output=True,
        text=True,
        timeout=120,
    )
    if built.returncode != 0:
        raise RuntimeError("harness failed to compile:\n" + built.stderr)
    return binary


def run(binary):
    done = subprocess.run(  # noqa: S603 - the replay binary built just above
        [str(binary)],
        check=False,
        capture_output=True,
        text=True,
        timeout=15,
    )
    if done.returncode != 0:
        raise RuntimeError("replay binary failed: %s\n%s" % (done.returncode, done.stderr))
    return parse_run(done.stdout)


def parse_run(stdout):
    """scenario name -> (event list, ret, sent-error)."""
    scenarios = {}
    current = None
    for line in stdout.splitlines():
        if line.startswith("scenario "):
            current = line[len("scenario "):]
            scenarios[current] = ([], None, None)
        elif line.startswith("event ") and current is not None:
            scenarios[current][0].append(line[len("event "):])
        elif line.startswith("ret ") and current is not None:
            scenarios[current] = (scenarios[current][0], int(line[4:]), scenarios[current][2])
        elif line.startswith("sent-error ") and current is not None:
            scenarios[current] = (scenarios[current][0], scenarios[current][1], int(line[11:]))
    return scenarios


class AuditObserverSeamReplay(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        for fixture in (PATCH, FIXTURE_CPP, FIXTURE_H, FIXTURE_HELPERS):
            if not fixture.exists():
                raise RuntimeError("required file is missing: %s" % fixture)

        # The patch must still apply to the pinned file: the pinned core
        # accepting the patch is acceptance box three, and every behavioral
        # assertion below is meaningless without it.
        git = shutil.which("git")
        if git is None:
            raise RuntimeError("git required to apply the repository patch")
        cls.temp = tempfile.TemporaryDirectory(prefix="audit-observer-seam-")
        cls.addClassCleanup(cls.temp.cleanup)
        root = Path(cls.temp.name)
        patched_source = apply_patch_to_fixture(root / "patched", git)

        # Where a lane has no C++ compiler the patch-shape test below still
        # runs; the behavioral tests report the missing tool rather than
        # passing vacuously.
        try:
            cls.patched = compile_replay(root / "patched", assemble(patched_source), "patched_replay")
            cls.pinned = compile_replay(
                root / "pinned", assemble(FIXTURE_CPP.read_text()), "pinned_replay"
            )
        except RuntimeError as error:
            cls.patched = None
            cls.pinned = None
            cls.build_error = error
        else:
            cls.build_error = None

    def require_binaries(self):
        if self.build_error is not None:
            self.fail(str(self.build_error))

    def test_patch_shape_and_fixture_pin(self):
        patch_text = PATCH.read_text()
        match = re.search(
            r"diff --git a/src/server/game/Chat/ChatCommands/ChatCommand\.cpp "
            r"b/[^\n]+\nindex ([0-9a-f]+)\.\.",
            patch_text,
        )
        self.assertIsNotNone(match, "patch carries no ChatCommand.cpp diff")
        fixture_blob = git_blob_id(FIXTURE_CPP.read_bytes())
        self.assertTrue(
            fixture_blob.startswith(match.group(1)),
            "ChatCommand.cpp fixture blob %s is not the pinned blob %s the patch "
            "was cut against; refresh the fixture when the pin moves"
            % (fixture_blob, match.group(1)),
        )
        self.assertIn(
            "APPLIES TO\n    mod-playerbots/azerothcore-wotlk @ %s" % PIN_SHA,
            patch_text,
        )

        # Each file's hunk, classified by path so the order the patch lists
        # its diffs in does not matter.
        sections = {}
        for section in patch_text.split("diff --git ")[1:]:
            sections[section.split(" b/", 1)[0]] = section
        chat_hunk = sections["a/src/server/game/Chat/ChatCommands/ChatCommand.cpp"]
        allcommand_header = sections[
            "a/src/server/game/Scripting/ScriptDefines/AllCommandScript.h"
        ]
        allcommand_dispatch = sections[
            "a/src/server/game/Scripting/ScriptDefines/AllCommandScript.cpp"
        ]
        scriptmgr_hunk = sections["a/src/server/game/Scripting/ScriptMgr.h"]

        # AllCommandScript.h declares the two hooks and their virtuals.
        self.assertIn("ALLCOMMANDHOOK_ON_COMMAND_START,", allcommand_header)
        self.assertIn("ALLCOMMANDHOOK_ON_COMMAND_COMPLETED,", allcommand_header)
        self.assertIn(
            "[[nodiscard]] virtual bool OnCommandStart(ChatHandler& /*handler*/, "
            "std::string_view /*cmdStr*/) { return true; }",
            allcommand_header,
        )
        self.assertIn(
            "[[nodiscard]] virtual bool OnCommandCompleted(ChatHandler& /*handler*/, "
            "std::string_view /*cmdStr*/, bool /*succeeded*/) { return true; }",
            allcommand_header,
        )
        # AllCommandScript.cpp defines the ScriptMgr dispatch for both hooks.
        self.assertIn(
            "void ScriptMgr::OnCommandStart(ChatHandler& handler, "
            "std::string_view cmdStr)",
            allcommand_dispatch,
        )
        self.assertIn(
            "CALL_ENABLED_HOOKS(AllCommandScript, ALLCOMMANDHOOK_ON_COMMAND_START, "
            "script->OnCommandStart(handler, cmdStr));",
            allcommand_dispatch,
        )
        self.assertIn(
            "void ScriptMgr::OnCommandCompleted(ChatHandler& handler, "
            "std::string_view cmdStr, bool succeeded)",
            allcommand_dispatch,
        )
        self.assertIn(
            "CALL_ENABLED_HOOKS(AllCommandScript, ALLCOMMANDHOOK_ON_COMMAND_COMPLETED, "
            "script->OnCommandCompleted(handler, cmdStr, succeeded));",
            allcommand_dispatch,
        )
        # ScriptMgr.h declares the dispatch the lifecycle body calls.
        self.assertIn(
            "void OnCommandStart(ChatHandler& handler, std::string_view cmdStr);",
            scriptmgr_hunk,
        )
        self.assertIn(
            "void OnCommandCompleted(ChatHandler& handler, std::string_view cmdStr, "
            "bool succeeded);",
            scriptmgr_hunk,
        )

        # The lifecycle body: dispatch present, in order, carrying the
        # invoker's own result - not a literal, and not behind the old
        # combined condition that would open the seam only after a
        # successful invocation. Read off the hunk's added lines, so the
        # removed pre-patch code the hunk carries for context cannot count.
        added = "".join(
            line[1:] + "\n"
            for line in chat_hunk.splitlines()
            if line.startswith("+") and not line.startswith("+++")
        )
        self.assertIn("sScriptMgr->OnCommandStart(handler, cmdStr);", added)
        self.assertIn(
            "sScriptMgr->OnCommandCompleted(handler, cmdStr, succeeded);", added
        )
        start_at = added.index("sScriptMgr->OnCommandStart(handler, cmdStr);")
        invoker_at = added.index("cmd->_invoker(&handler, oldTail)")
        completed_at = added.index(
            "sScriptMgr->OnCommandCompleted(handler, cmdStr, succeeded);"
        )
        self.assertLess(start_at, invoker_at, "start must fire before the invoker")
        self.assertLess(invoker_at, completed_at, "completion must fire after the invoker")
        self.assertNotIn("OnCommandCompleted(handler, cmdStr, true)", added)
        self.assertNotIn(
            "if (cmd->IsInvokerVisible(handler) && cmd->_invoker(&handler, oldTail))",
            added,
        )

    def test_every_scenario_matches_the_seam_contract(self):
        self.require_binaries()
        results = run(self.patched)
        for name, (events, ret, sent_error) in EXPECTED.items():
            with self.subTest(scenario=name):
                self.assertIn(name, results, "scenario %s did not run" % name)
                actual = results[name]
                self.assertEqual(actual[0], events, "event log of %s" % name)
                self.assertEqual(actual[1], ret, "return of %s" % name)
                self.assertEqual(actual[2], sent_error, "sent-error of %s" % name)
        self.assertEqual(
            sorted(results),
            sorted(list(EXPECTED) + ["fail-then-success"]),
            "the binary's scenario set drifted from the replay's expectations",
        )

    def test_failure_then_second_invocation_carries_nothing(self):
        self.require_binaries()
        events, ret, sent_error = FAIL_THEN_SUCCESS
        actual = run(self.patched)["fail-then-success"]
        self.assertEqual(actual[0], events, "event log of fail-then-success")
        self.assertEqual(actual[1], ret, "return of fail-then-success")
        self.assertEqual(actual[2], sent_error, "sent-error of fail-then-success")

    def test_pinned_body_has_no_seam_to_observe(self):
        """The merge gate wants a test that fails without the fix: the same
        scenarios against the unpatched pinned body must show no start and
        no completion, and otherwise the identical lifecycle."""
        self.require_binaries()
        pinned_results = run(self.pinned)
        patched_results = run(self.patched)
        self.assertEqual(
            sorted(pinned_results),
            sorted(patched_results),
            "pinned and patched runs executed different scenario sets",
        )
        for name in patched_results:
            patched_events, ret, sent_error = patched_results[name]
            with self.subTest(scenario=name):
                self.assertEqual(
                    pinned_results[name],
                    (seamless(patched_events), ret, sent_error),
                    "unpatched pinned run of %s differs from the same "
                    "lifecycle without the seam events" % name,
                )


if __name__ == "__main__":
    unittest.main()
