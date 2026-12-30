/*
 * Every cast the module drives at the core under its own hold leaves a form that
 * would refuse the spell, right before the packet, and the hearthstone's row
 * keeps the core's own answer. Reads src/mod_overseer.cpp as text: the wiring
 * lives in the adapter. tests/replay_cast_form.py compiles the way out itself.
 */

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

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

std::string Body(std::string const& src, char const* signature)
{
    std::size_t const at = src.find(signature);
    if (at == std::string::npos)
        return std::string();
    std::size_t const end = src.find("\n    }\n", at);
    return src.substr(at, end == std::string::npos ? std::string::npos : end - at);
}

bool Has(std::string const& hay, char const* needle)
{
    return hay.find(needle) != std::string::npos;
}

// `hold`, then the way out, then the packet, each present.
bool InOrder(std::string const& body, char const* hold, char const* leave, char const* packet)
{
    std::size_t const a = body.find(hold);
    std::size_t const b = a == std::string::npos ? a : body.find(leave, a);
    std::size_t const c = b == std::string::npos ? b : body.find(packet, b);
    return c != std::string::npos;
}
}  // namespace

int main()
{
    std::ifstream in("src/mod_overseer.cpp");
    std::string const src((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

    std::string const hearth = Body(src, "    static char const* DoHearth(Player* who,");
    Check("the hearthstone leaves the form between the hold and the packet",
          InOrder(hearth, "HoldStillAndReport(who, ev.character, \"hearth\", ev.hold);\n"
                          "        ev.leftForm",
                  "LeaveFormFor(who, spell);", "session->HandleUseItemOpcode(raw);"));
    Check("it listens to the core while the packet is driven",
          InOrder(hearth, "LeaveFormFor(who, spell);",
                  "CastAnswerListener const listening(who->GetGUID(), ev.spellId);",
                  "session->HandleUseItemOpcode(raw);") &&
              InOrder(hearth, "CastAnswerListener const listening(",
                      "session->HandleUseItemOpcode(raw);",
                      "ev.coreResult = listening.Heard();"));
    Check("the core's answer is the blocker before the walls",
          Has(hearth, "!ev.coreResult.empty() ? OverseerDecisions::CastWall::CoreRefused"));
    Check("the form is one of the walls", Has(hearth, "gate.formAllows = !FormRefuses(who, spell);"));

    std::string const json = Body(src, "    static std::string HearthJson(");
    Check("the row carries the core's answer and the form it left",
          Has(json, ",\\\"core_result\\\":\" << J(ev.coreResult)") &&
              Has(json, ",\\\"hold_left_form\\\":\" << (ev.leftForm ? \"true\" : \"false\")"));

    std::string const cast = Body(src, "    static char const* DoCast(");
    Check("a cast leaves the form too",
          InOrder(cast, "HoldStillAndReport(who, ev.character, \"cast\", ev.hold);\n\n",
                  "LeaveFormFor(who, spell);", "session->HandleCastSpellOpcode(raw);") &&
              Has(cast, "gate.formAllows = !FormRefuses(who, spell);"));
    Check("so does a recipe",
          InOrder(src, "HoldStillAndReport(who, ev.character, \"learn\", ev.hold);\n"
                       "        LeaveFormFor(",
                  "LeaveFormFor(who, learning);", "session->HandleUseItemOpcode(raw);") &&
              Has(src, "gate.formAllows = !FormRefuses(who, learning);"));
    Check("and a quest use",
          InOrder(src, "HoldStillAndReport(who, ev.character, QUEST_USE_HOLD_VERB, ev.hold);\n"
                       "        LeaveFormFor(",
                  "sSpellMgr->GetSpellInfo(ev.spellId)", "session->HandleCastSpellOpcode(raw);"));

    if (failures)
        return 1;
    std::printf("cast form source: all checks passed\n");
    return 0;
}
