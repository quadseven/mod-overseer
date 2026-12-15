/*
 * Source contract for the trade-status witness (mod-overseer#1495).
 *
 * The witness watches only recipients in the trade-watched set, records only
 * the completed status from the trade status enum, and forgets each entry
 * after TRADE_STATUS_FORGET_SECONDS so the book stays bounded. The pre-socket
 * packet hook proves the attempted send (SMSG_TRADE_STATUS emitted), not
 * socket or client delivery, and it runs through OverseerCompat::
 * PacketSentScript for both the old (PlayerbotScript) and the new
 * (ServerScript) core adapters.
 *
 * Compiles against the pure standard library and nothing from AzerothCore.
 */

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace
{
std::string Read(char const* path)
{
    std::ifstream in(path);
    if (!in)
        return std::string();
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// The text without its whole-line // comments, so prose that names the API
// (the history in a comment block) does not count as a call.
std::string Code(std::string const& text)
{
    std::string out;
    out.reserve(text.size());
    std::size_t start = 0;
    while (start < text.size())
    {
        std::size_t end = text.find('\n', start);
        if (end == std::string::npos)
            end = text.size();
        std::size_t const first = text.find_first_not_of(" \t", start);
        bool const comment = first < end && text.compare(first, 2, "//") == 0;
        if (!comment)
            out.append(text, start, end - start);
        out += '\n';
        start = end + 1;
    }
    return out;
}

int failures = 0;

void Check(bool ok, std::string const& what)
{
    if (!ok)
    {
        std::cerr << "FAIL: " << what << "\n";
        ++failures;
    }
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
}  // namespace

int main()
{
    std::string const source = Read("src/mod_overseer.cpp");
    if (source.empty())
    {
        std::cerr << "cannot read src/mod_overseer.cpp (run from the repo root)\n";
        return EXIT_FAILURE;
    }
    std::string const adapter = Code(source);

    Check(adapter.find("SMSG_TRADE_STATUS") != std::string::npos,
          "the packet hook reads the trade-status opcode");
    Check(adapter.find("TRADE_STATUS_TRADE_COMPLETE") != std::string::npos,
          "only the completed status from the trade status enum is recorded");

    // The exact filter: only watched recipients are recorded, before any
    // status is noted, and only the completed status is kept.
    Check(InOrder(adapter, {"opcode == SMSG_TRADE_STATUS",
                            "IsTradeWatched(name)",
                            "TRADE_STATUS_TRADE_COMPLETE",
                            "NoteTradeStatus(name, status)"}),
          "the trade hook filters on watched recipients and records the completed status");

    // The bounded lifetime: entries are forgotten after the bound, and a read
    // rejects an expired entry even when no later packet arrives.
    Check(adapter.find("TRADE_STATUS_FORGET_SECONDS") != std::string::npos,
          "the witness declares a bounded lifetime for each entry");
    Check(adapter.find("ForgetExpiredTradeBook") != std::string::npos,
          "the witness sweeps expired entries to keep the book bounded");
    Check(InOrder(adapter, {"TradeBookEntry TradeBookFor(std::string const& name)",
                            "ForgetExpiredTradeBook(std::time(nullptr))"}),
          "a read of the trade book sweeps expired entries before answering");

    // The watched set is armed: ClearTradeBook erases the book entry and
    // inserts the name into TradeWatched, mirroring ClearFinderBook.
    Check(adapter.find("ClearTradeBook(std::vector<std::string> const& names)") !=
              std::string::npos,
          "ClearTradeBook arms TradeWatched for the watched trade flow");
    Check(InOrder(adapter, {"TradeBook().erase(name)",
                            "TradeWatched().insert(name)"}),
          "ClearTradeBook erases the book entry and arms the watched set");

    // Both core adapters: the hook goes through the selecting adapter.
    Check(adapter.find("public OverseerCompat::PacketSentScript<OverseerFinderPackets>") !=
              std::string::npos,
          "the finder's packet hook goes through OverseerCompat::PacketSentScript");

    // The hook records the attempted send, not delivery.
    Check(source.find("attempted send") != std::string::npos,
          "the witness states it records the attempted send, not delivery");

    // Early opcode gate before GetName: the hook runs on every outgoing packet,
    // so only the three opcodes it cares about reach the name lookup.
    Check(InOrder(adapter, {"uint16 const opcode = packet.GetOpcode();",
                            "std::string const name = player->GetName();"}),
          "the hook gates on opcode before looking up the character name");

    if (failures)
        return EXIT_FAILURE;
    std::cout << "the trade-status witness is scoped to watched recipients, the completed "
                 "status only, and a bounded lifetime, through both core adapters\n";
    return EXIT_SUCCESS;
}
