/*
 * The command-kind dispatch vocabulary lives in ONE place, in chain order
 * (#1872).
 *
 * DeliverPendingCommands in src/mod_overseer.cpp is a chain of `kind` tests
 * whose order is load-bearing: a `job` row that is a create-account is tested
 * before the plain `job` row, a `cast` row that is a learn before the plain
 * cast. The Is*Row classifiers it calls were declared in more than twenty
 * scattered places in src/overseer_decisions.h, so the vocabulary could not be
 * read from either end.
 *
 * This test reads both files as text (run from the repo root, like
 * test_command_kind_doc.cpp) and pins the move:
 *   - every classifier the chain calls is declared inside the vocabulary
 *     section, and nowhere else in the header;
 *   - the section lists them in the order the chain first tests them;
 *   - IsRenameRow, tested twice, is listed once.
 *
 * Compiled against src/overseer_decisions.cpp like every test here, though it
 * calls nothing in it.
 */

#include "overseer_decisions.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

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

std::string Read(char const* path)
{
    std::ifstream in(path);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

std::string Between(std::string const& source, std::string const& from, std::string const& to)
{
    std::size_t const begin = source.find(from);
    if (begin == std::string::npos)
        return std::string();
    std::size_t const end = source.find(to, begin + from.size());
    if (end == std::string::npos)
        return std::string();
    return source.substr(begin, end - begin);
}

bool IsName(std::string const& name)
{
    if (name.size() <= 5 || name.compare(0, 2, "Is") != 0)
        return false;
    if (name.compare(name.size() - 3, 3, "Row") != 0)
        return false;
    for (char const c : name)
        if (c == ' ' || c == '\n' || c == '\t' || c == '/')
            return false;
    return true;
}

// Every `OverseerDecisions::Is<Name>Row(` in `text`, in order of appearance,
// with repeats of a name already seen dropped: the chain's vocabulary.
std::vector<std::string> ClassifiersCalled(std::string const& text)
{
    std::vector<std::string> names;
    std::string const prefix = "OverseerDecisions::Is";
    std::size_t pos = 0;
    while ((pos = text.find(prefix, pos)) != std::string::npos)
    {
        std::size_t const start = pos + prefix.size();
        std::size_t const open = text.find('(', start);
        if (open == std::string::npos)
            break;
        std::string const name = "Is" + text.substr(start, open - start);
        pos = open;
        if (!IsName(name))
            continue;
        if (std::find(names.begin(), names.end(), name) == names.end())
            names.push_back(name);
    }
    return names;
}

// The declarations inside the vocabulary section, in the order written.
std::vector<std::string> ClassifiersDeclared(std::string const& header)
{
    std::vector<std::string> names;
    std::string const section =
        Between(header, "// -------------------- the command-kind dispatch vocabulary",
                "// ------------------------- end of the dispatch vocabulary --");
    std::string const prefix = "bool Is";
    std::size_t pos = 0;
    while ((pos = section.find(prefix, pos)) != std::string::npos)
    {
        std::size_t const start = pos + 5;
        std::size_t const open = section.find('(', start);
        if (open == std::string::npos)
            break;
        std::string const name = section.substr(start, open - start);
        pos = open;
        if (!IsName(name))
            continue;
        names.push_back(name);
    }
    return names;
}

int CountIn(std::string const& text, std::string const& needle)
{
    int count = 0;
    std::size_t pos = 0;
    while ((pos = text.find(needle, pos)) != std::string::npos)
    {
        ++count;
        pos += needle.size();
    }
    return count;
}

} // namespace

int main()
{
    std::string const src = Read("src/mod_overseer.cpp");
    std::string const header = Read("src/overseer_decisions.h");
    Check("src/mod_overseer.cpp is readable", !src.empty());
    Check("src/overseer_decisions.h is readable", !header.empty());

    std::string const chain =
        Between(src, "void DeliverPendingCommands(uint32 sincePollMs)",
                "SayHowTheQueueIsDoing(pending, executed, held, oldestPendingAge);");
    Check("DeliverPendingCommands is found", !chain.empty());

    std::vector<std::string> const called = ClassifiersCalled(chain);
    std::vector<std::string> const declared = ClassifiersDeclared(header);

    // Non-vacuity: a chain read as empty, or a section lost, must fail rather
    // than agree with itself.
    Check("the chain calls the whole vocabulary", called.size() >= 20);
    Check("the section declares the whole vocabulary", declared.size() >= 20);
    Check("the chain and the section hold the same number", called.size() == declared.size());

    std::size_t const common = std::min(called.size(), declared.size());
    for (std::size_t i = 0; i < common; ++i)
    {
        if (called[i] == declared[i])
            continue;
        std::printf("FAIL at %zu: the chain tests %s, the section lists %s\n", i,
                    called[i].c_str(), declared[i].c_str());
        ++failures;
    }

    // One declaration each, and it is the one in the section: a second copy
    // elsewhere is exactly the scattering this ticket is about.
    for (std::string const& name : called)
    {
        int const total = CountIn(header, "bool " + name + "(");
        if (total == 1)
            continue;
        std::printf("FAIL %s is declared %d times in the header\n", name.c_str(), total);
        ++failures;
    }

    if (failures)
    {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("ok test_dispatch_vocabulary_source\n");
    return 0;
}
