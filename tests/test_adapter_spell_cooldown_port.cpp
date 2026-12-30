/* Source contract for the spell-cooldown port (infra issue 6512).
 *
 * The heads core moved spell cooldowns into SpellHistory and removed
 * Player::HasSpellCooldown; the trial of that core compiled 21 adapter asks
 * into `no member named 'HasSpellCooldown' in 'Player'` errors. The port
 * routes every ask through OverseerCompat::SpellOnCooldown, whose old branch
 * keeps the pinned core's call. This pins the wiring: no direct ask survives
 * in the adapter, the shim exists and tries the old API first, and the
 * include that completes SpellHistory on the new core is probed, not spelled.
 */

#include <cstdlib>
#include <fstream>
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

std::size_t CountOutsideComments(std::string const& text, char const* needle)
{
    std::size_t hits = 0;
    std::size_t at = 0;
    while ((at = text.find(needle, at)) != std::string::npos)
    {
        std::size_t lineStart = text.rfind('\n', at);
        lineStart = (lineStart == std::string::npos) ? 0 : lineStart + 1;
        std::size_t first = lineStart;
        while (first < at && (text[first] == ' ' || text[first] == '\t'))
            ++first;
        bool commentLine = first < text.size() && text.compare(first, 2, "//") == 0;
        if (!commentLine)
            ++hits;
        at += std::char_traits<char>::length(needle);
    }
    return hits;
}
}  // namespace

int main()
{
    std::ifstream adapter("src/mod_overseer.cpp");
    if (!adapter)
        return Fail("cannot read src/mod_overseer.cpp");
    std::string const adapterText((std::istreambuf_iterator<char>(adapter)),
                                  std::istreambuf_iterator<char>());

    // Every cooldown ask goes through the shim: a direct member ask on a
    // player pointer is the call the heads core refuses to compile.
    if (CountOutsideComments(adapterText, "->HasSpellCooldown(") != 0)
        return Fail("a direct ->HasSpellCooldown( ask survives in src/mod_overseer.cpp; "
                    "route it through OverseerCompat::SpellOnCooldown");
    if (CountOutsideComments(adapterText, "OverseerCompat::SpellOnCooldown(*") == 0)
        return Fail("no call site names OverseerCompat::SpellOnCooldown; the port is missing");

    std::ifstream compat("src/overseer_core_compat.h");
    if (!compat)
        return Fail("cannot read src/overseer_core_compat.h");
    std::string const compatText((std::istreambuf_iterator<char>(compat)),
                                 std::istreambuf_iterator<char>());

    std::size_t const oldAsk = compatText.find("requires { unit.HasSpellCooldown(spellId); }");
    std::size_t const newAsk = compatText.find("unit.GetSpellHistory()->HasCooldown(spellId)");
    if (oldAsk == std::string::npos || newAsk == std::string::npos)
        return Fail("the SpellOnCooldown shim must ask the old API and the SpellHistory API");
    // Old API first: against the pinned core the shim must make exactly the
    // call every site made before the port, never the successor ask.
    if (oldAsk > newAsk)
        return Fail("the shim must try the pinned core's HasSpellCooldown first");

    std::size_t const probe = compatText.find("#if __has_include(\"SpellHistory.h\")");
    std::size_t const include = compatText.find("#include \"SpellHistory.h\"");
    if (probe == std::string::npos || include == std::string::npos || include < probe)
        return Fail("the SpellHistory include must sit behind its __has_include probe");

    return EXIT_SUCCESS;
}
