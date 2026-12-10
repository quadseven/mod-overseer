/* Source contract for below-world travel and recovery health reporting. */

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace
{
bool Has(std::string const& text, char const* needle, std::size_t from = 0)
{
    return text.find(needle, from) != std::string::npos;
}

int Fail(char const* what)
{
    std::cerr << what << "\n";
    return EXIT_FAILURE;
}
}  // namespace

int main()
{
    std::ifstream source("src/mod_overseer.cpp");
    if (!source)
        return Fail("cannot read src/mod_overseer.cpp");
    std::string const text((std::istreambuf_iterator<char>(source)),
                           std::istreambuf_iterator<char>());

    std::size_t const observation =
        text.find("OverseerDecisions::ObserveTerrainMismatch(");
    if (observation == std::string::npos)
        return Fail("terrain recovery must observe sustained raw-terrain mismatches");
    std::size_t const mismatchLog = text.find("remained below raw terrain", observation);
    if (mismatchLog == std::string::npos ||
        !Has(text, "last movement step", mismatchLog) ||
        !Has(text, "recovery reason", mismatchLog))
        return Fail("the sustained mismatch log must name its movement step and recovery reason");
    // THE READINGS BEHIND THE LINE (#1604). The old sentence stays whole and
    // in front, so a search for it still matches; the readings are appended.
    // Anything probed only for the line goes into a copy, never into the
    // reading the recovery decides on, so the line changes no decision.
    std::size_t const reportStart = text.find("if (mismatch.report)", observation);
    std::size_t const reportEnd = text.find("bool const groundOnRecord", reportStart);
    if (reportStart == std::string::npos || reportEnd == std::string::npos ||
        mismatchLog < reportStart || mismatchLog > reportEnd)
        return Fail("cannot find the sustained mismatch report block");
    std::string const report = text.substr(reportStart, reportEnd - reportStart);
    if (!Has(report, "recovery reason: {} (#1482). readings: {} (#1604)\"") ||
        !Has(report, "OverseerDecisions::TerrainMismatchReadings(reported, gapCouldMatter)"))
        return Fail("the sustained mismatch log must append the readings behind it");
    if (!Has(report, "OverseerDecisions::TerrainReading reported = reading;") ||
        !Has(report, "if (!gapCouldMatter)") ||
        !Has(report, "reported.hasLocalNavmesh = HasLocalNavmesh(bot);") ||
        !Has(report, "reported.floorBelowValid = SurfaceAt("))
        return Fail("the mismatch log must probe what the recovery gate skipped, into a copy");
    if (Has(report, " reading.hasLocalNavmesh =") ||
        Has(report, " reading.floorBelowValid =") ||
        Has(report, " reading.footingHolds =") ||
        Has(report, "reading.floorBelowZ)"))
        return Fail("the mismatch log must not write to the reading the recovery decides on");
    // THE REPORT IS ONLY SAID FOR A CHARACTER NO INSTRUMENT FOUND GROUND UNDER
    // (#1604). The probes the gate skipped are taken into the copy first, and
    // the pure rule reads the copy: a floor under a ridge is not below the
    // world. The line carries the copy's readings, so it says what was asked.
    std::size_t const probeAt = report.find("reported.floorBelowValid = SurfaceAt(");
    std::size_t const warrantedAt = report.find(
        "OverseerDecisions::TerrainMismatchReportIsWarranted(");
    std::size_t const logAt = report.find("LOG_ERROR(\"module.overseer\"");
    if (probeAt == std::string::npos || warrantedAt == std::string::npos ||
        logAt == std::string::npos || !(probeAt < warrantedAt) ||
        !(warrantedAt < logAt) ||
        !Has(report, "TERRAIN_RECOVERY_LIMITS.footingReach", warrantedAt))
        return Fail("the mismatch report must be dropped, after probing, when a floor or polygon is found");
    std::size_t const reasonSwitch = text.find("switch (verdict.remedy)", observation);
    std::size_t const reasonEnd = text.find("std::string const lastMovementStep", reasonSwitch);
    if (reasonSwitch == std::string::npos || reasonEnd == std::string::npos)
        return Fail("the sustained mismatch log must explain each recovery outcome");
    std::string const reasons = text.substr(reasonSwitch, reasonEnd - reasonSwitch);
    if (!Has(reasons, "TerrainRemedy::Nothing") ||
        !Has(reasons, "TerrainRemedy::LiftToSurface") ||
        !Has(reasons, "TerrainRemedy::GiveUp") ||
        !Has(reasons, "TerrainRemedy::NotFalling") ||
        !Has(reasons, "TerrainRemedy::ReturnToLastGround") ||
        !Has(reasons, "TerrainRemedy::SetDown"))
        return Fail("the sustained mismatch log must explain each recovery outcome");

    std::size_t const liftStart = text.find(
        "if (verdict.remedy == OverseerDecisions::TerrainRemedy::LiftToSurface)", observation);
    std::size_t const liftEnd = text.find("// NOTHING BELOW THIS POINT", liftStart);
    if (liftStart == std::string::npos || liftEnd == std::string::npos)
        return Fail("cannot find the below-world catch branch");
    std::string const lift = text.substr(liftStart, liftEnd - liftStart);
    if (!Has(lift, "if (!travelTarget.empty())") ||
        !Has(lift, "_travelAims.Refuse(name, travelTarget,"))
        return Fail("a caught fall must refuse the failed travel aim so it is not retried");

    if (!Has(text, "std::string CurrentTerrainMovementStep(") ||
        !Has(text, "FoldMovementGenerator(motion->GetCurrentMovementGeneratorType())") ||
        !Has(text, "g_aimSnapshot.find(LowerName(name))") ||
        !Has(text, "mismatchMemory.lastMovementStep"))
        return Fail("the mismatch log must retain the sampled movement generator and aim step");

    std::size_t const catchUp = text.find("bool CatchUpToward(");
    std::size_t const catchUpEnd = text.find("    // WHAT STANDS ON THE LINE", catchUp);
    if (catchUp == std::string::npos || catchUpEnd == std::string::npos)
        return Fail("cannot find CatchUpToward");
    std::string const aim = text.substr(catchUp, catchUpEnd - catchUp);
    if (!Has(aim, "MoveAimToShore(leader, ax, ay, az)"))
        return Fail("catch-up aim must measure ground and replace the raw z");
    if (!Has(aim, "AimShore::NoGround"))
        return Fail("catch-up aim must refuse when ground cannot be measured");
    if (!Has(text, "z = ground;"))
        return Fail("catch-up aim must write the measured surface height");

    if (!Has(text, "most recently '{}' at level {} \"\n                 \"in zone {} at map {} position"))
        return Fail("death log must include the coordinates stored in overseer_death");

    std::size_t const probe = text.find("static std::string ProbeState(Player* bot)");
    std::size_t const probeEnd = text.find("static ", probe + 1);
    if (probe == std::string::npos || probeEnd == std::string::npos)
        return Fail("cannot find ProbeState");
    std::string const health = text.substr(probe, probeEnd - probe);
    if (!Has(health, "recoveries_per_hour"))
        return Fail("health state must expose the recoveries-per-hour metric");
    if (!Has(text, "OverseerDecisions::RecoveriesPerHour(times, now)"))
        return Fail("health state must calculate recoveries over the last hour");

    std::cout << "below-world travel and health observability are wired\n";
    return EXIT_SUCCESS;
}
