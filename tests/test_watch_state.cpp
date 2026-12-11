/*
 * The camera's confirmed viewpoint as rows of overseer_watch_state (#1889).
 *
 * The site's Watcher card says "Now watching" only from a row whose
 * `attached` is 1. This pins what the board records on an attach, a refusal
 * and a release, which rows it hands the world thread to write, and the
 * statement it writes them with: the columns the site reads, every text
 * escaped and cut to its column.
 *
 * Compiles against the pure decision file and nothing from AzerothCore.
 */

#include "overseer_decisions.h"

#include <cstdio>
#include <string>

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

bool Has(std::string const& text, std::string const& needle)
{
    return text.find(needle) != std::string::npos;
}

constexpr std::uint64_t CAMERA = 7;

D::WatchStateTarget Target(char const* name)
{
    D::WatchStateTarget t;
    t.name = name;
    t.guild = "Example Guild";
    t.zone = "Un'Goro Crater";
    t.subzone = "Fire Plume Ridge";
    t.map = 1;
    t.instance = 0;
    return t;
}

D::WatchStateRow Only(std::vector<D::WatchStateRow> const& rows)
{
    return rows.size() == 1 ? rows.front() : D::WatchStateRow{};
}

void AttachWritesAConfirmedRow()
{
    D::WatchStateBoard board;
    board.Attached(CAMERA, "Watcher", Target("Alpha"), 1000);
    D::WatchStateRow const row = Only(board.TakeChanged());
    Check("an attach is one changed row for the camera", row.watcher == "Watcher");
    Check("an attach is attached", row.attached);
    Check("an attach names the target", row.target == "Alpha");
    Check("an attach names the guild and place",
          row.targetGuild == "Example Guild" && row.zone == "Un'Goro Crater" &&
              row.subzone == "Fire Plume Ridge" && row.map == 1);
    Check("an attach starts its clock", row.attachedSince == 1000);
    Check("an attach carries no refusal", row.refusalReason.empty());
    Check("a row is handed over once", board.TakeChanged().empty());

    board.Attached(CAMERA, "Watcher", Target("Alpha"), 1300);
    D::WatchStateRow const again = Only(board.TakeChanged());
    Check("the same target again keeps the clock", again.attachedSince == 1000);

    board.Attached(CAMERA, "Watcher", Target("Bravo"), 1600);
    D::WatchStateRow const moved = Only(board.TakeChanged());
    Check("another target restarts the clock", moved.attachedSince == 1600);
    Check("another target says what it replaced",
          moved.target == "Bravo" && moved.lastReplaceReason == "moved from Alpha to Bravo");
}

void DetachMarksTheRowUnconfirmed()
{
    D::WatchStateBoard board;
    board.Attached(CAMERA, "Watcher", Target("Alpha"), 1000);
    board.TakeChanged();
    board.Detached(CAMERA, "", "Alpha is leaving the map");
    D::WatchStateRow const row = Only(board.TakeChanged());
    Check("a release with the camera out of reach still finds its row", row.watcher == "Watcher");
    Check("a release is not attached", !row.attached);
    Check("a release clears the target and place",
          row.target.empty() && row.zone.empty() && row.map == 0 && row.attachedSince == 0);
    Check("a release says why", row.lastReplaceReason == "Alpha is leaving the map");

    D::WatchStateBoard empty;
    empty.Detached(CAMERA, "", "Alpha is logging out");
    Check("a camera never seen and not at hand writes nothing", empty.TakeChanged().empty());
}

void RefusalKeepsAHeldView()
{
    D::WatchStateBoard board;
    board.Attached(CAMERA, "Watcher", Target("Alpha"), 1000);
    board.TakeChanged();
    board.Refused(CAMERA, "Watcher", "Bravo", D::WatchRefusal::TargetOffline, false);
    D::WatchStateRow const kept = Only(board.TakeChanged());
    Check("a refusal that released nothing leaves the view attached",
          kept.attached && kept.target == "Alpha" && kept.attachedSince == 1000);
    Check("and records the refusal", kept.refusalReason == D::WatchRefusal::TargetOffline);

    board.Refused(CAMERA, "Watcher", "Bravo", D::WatchRefusal::DidNotTake, true);
    D::WatchStateRow const lost = Only(board.TakeChanged());
    Check("an attach that did not take, after the release, is not attached", !lost.attached);
    Check("it names the target it could not watch", lost.target == "Bravo");
    Check("and why", lost.refusalReason == D::WatchRefusal::DidNotTake);
    Check("and what it let go of", lost.lastReplaceReason == "let go of Alpha to watch Bravo");

    board.Attached(CAMERA, "Watcher", Target("Bravo"), 2000);
    Check("a later attach clears the refusal", Only(board.TakeChanged()).refusalReason.empty());
}

void TheStatementCarriesTheSiteColumns()
{
    D::WatchStateRow row;
    row.watcher = "Watcher";
    row.target = "Alpha";
    row.targetGuild = "Example Guild";
    row.zone = "Un'Goro Crater";
    row.subzone = "C:\\path";
    row.map = 1;
    row.instance = 3;
    row.attached = true;
    row.attachedSince = 1000;
    std::string const sql = D::WatchStateUpsertSql(row);
    Check("the statement replaces the camera's row",
          Has(sql, "REPLACE INTO overseer_watch_state (watcher, target, target_guild, zone, "
                   "subzone, map_id, instance_id, attached, attached_since, "
                   "last_replace_reason, refusal_reason) VALUES ("));
    Check("a quote in a zone is escaped", Has(sql, "'Un\\'Goro Crater'"));
    Check("a backslash is escaped", Has(sql, "'C:\\\\path'"));
    Check("an attached row carries its flag and clock", Has(sql, ", 1, 3, 1, 1000, "));

    row.attached = false;
    Check("a detached row has no clock", Has(D::WatchStateUpsertSql(row), ", 1, 3, 0, NULL, "));

    row.target = std::string(70, 'x');
    Check("a long name is cut to its column",
          Has(D::WatchStateUpsertSql(row), "'" + std::string(64, 'x') + "'") &&
              !Has(D::WatchStateUpsertSql(row), std::string(65, 'x')));
    row.target = std::string(63, 'x') + "\xC3\xA9";
    Check("a cut never splits a character",
          Has(D::WatchStateUpsertSql(row), "'" + std::string(63, 'x') + "'"));

    std::string const reset = D::WatchStateResetSql();
    Check("startup clears every row the last process left",
          Has(reset, "UPDATE overseer_watch_state SET target = ''") &&
              Has(reset, "attached = 0, attached_since = NULL") &&
              Has(reset, "last_replace_reason = 'the worldserver restarted', refusal_reason = ''") &&
              !Has(reset, "WHERE"));
}

// `sql`: the statements of one camera's day, one per line, for the MySQL
// replay (tests/replay_watch_state.py), which runs them against the table's
// own base SQL file and reads each row back with the site's query.
int EmitSql()
{
    D::WatchStateBoard board;
    auto const emit = [&board]
    {
        for (D::WatchStateRow const& row : board.TakeChanged())
            std::printf("%s\n", D::WatchStateUpsertSql(row).c_str());
    };
    board.Attached(CAMERA, "Watcher", Target("Alpha"), 1000);
    emit();
    board.Refused(CAMERA, "Watcher", "Bravo", D::WatchRefusal::TargetOffline, false);
    emit();
    board.Detached(CAMERA, "", "Alpha is leaving the map");
    emit();
    board.Attached(CAMERA, "Watcher", Target("Alpha"), 2000);
    emit();
    std::printf("%s\n", D::WatchStateResetSql().c_str());
    return 0;
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc == 2 && std::string(argv[1]) == "sql")
        return EmitSql();
    AttachWritesAConfirmedRow();
    DetachMarksTheRowUnconfirmed();
    RefusalKeepsAHeldView();
    TheStatementCarriesTheSiteColumns();
    if (failures)
        return 1;
    std::printf("PASS: the camera's watch state rows\n");
    return 0;
}
