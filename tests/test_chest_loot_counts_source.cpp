/*
 * Source contract for the loot of a chest a quest use opened (wow-overseer#4431).
 *
 * The verdict is proved in test_quest_use.cpp. What only the adapter can get
 * wrong is pinned here as text: the opener's count is kept with the chest it was
 * taken from, a new use starts it at none, and the row is judged by it before it
 * is forgotten.
 */

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace
{
int failures = 0;

// The text of the member function that starts at `signature`, up to the next
// line that closes a member function at the class's indentation.
std::string Body(std::string const& text, char const* signature)
{
    std::size_t const start = text.find(signature);
    if (start == std::string::npos)
        return std::string();
    std::size_t const end = text.find("\n    }\n", start);
    return end == std::string::npos ? std::string() : text.substr(start, end - start);
}

void Expect(bool condition, char const* what)
{
    if (!condition)
    {
        std::cerr << "FAIL: " << what << "\n";
        ++failures;
    }
}

bool Has(std::string const& hay, char const* needle)
{
    return hay.find(needle) != std::string::npos;
}
}  // namespace

int main()
{
    std::ifstream source("src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());
    Expect(!text.empty(), "src/mod_overseer.cpp is readable");

    Expect(Has(Body(text, "static void NoteChestOpen("), "= {chest.GetRawValue(), 0};"),
           "a new use starts with nothing taken");
    std::string const take = Body(text, "static void TakeChestLoot(");
    Expect(Has(take, "it->second.chest == opened"), "the count belongs to the chest it came from");
    Expect(Has(take, "it->second.taken += taken;"), "the opener's count is kept");

    std::string const judge = Body(text, "void ResolveQuestUseChecks(");
    std::size_t const read = judge.find("read.lootTaken = check.ev.gameObject && ChestItemsTaken(");
    std::size_t const verdict = judge.find("D::JudgeQuestUse(read)");
    std::size_t const forget = judge.rfind("ForgetChestOpen(check.targetName);");
    Expect(read != std::string::npos && verdict != std::string::npos && read < verdict,
           "the row is judged by what the opener took");
    Expect(read != std::string::npos && forget != std::string::npos && read < forget,
           "the count is read before it is forgotten");

    if (failures)
        return EXIT_FAILURE;
    std::cout << "chest loot counts: ok\n";
    return EXIT_SUCCESS;
}
