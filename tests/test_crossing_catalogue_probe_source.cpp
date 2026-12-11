/*
 * The berthless stop probes the map's own navmesh, admitted through the
 * unit-tested `BerthFromGroundProbe` (#1833).
 *
 * The nav constants the probe searches with are scoped to
 * `OverseerDecisions::MoltenCoreWalkway`, not to `OverseerDecisions` itself
 * (#1833's adapter compile failure). This pins the scoping: the probe builds
 * its thread-local query with `W::QUERY_NODES`, filters with `W::NAV_GROUND`,
 * and the `MoltenCoreWalkwayLeg` leg does the same.
 *
 * The catalogue is read once only when complete. A missing map or mesh, or a
 * failed nearest-ground probe with no center-cell layer, leaves the already-
 * stored stop unknown so the next call rebuilds it. The probe still runs when
 * the center cell is absent, because an adjacent loaded layer can hold valid
 * ground. A failed probe with a loaded center cell is a final no-berth result.
 *
 * Compiles against nothing: it reads src/mod_overseer.cpp as text, the same
 * way tests/test_walkway_query_pool_source.cpp does.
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

std::string ReadSource()
{
    std::ifstream file("src/mod_overseer.cpp");
    return std::string(std::istreambuf_iterator<char>(file),
                       std::istreambuf_iterator<char>());
}

std::string Between(std::string const& source, std::string const& start,
                    std::string const& end)
{
    std::string::size_type first = source.find(start);
    if (first == std::string::npos)
        return {};
    first += start.size();
    std::string::size_type last = source.find(end, first);
    return last == std::string::npos ? std::string() : source.substr(first, last - first);
}

bool Has(std::string const& text, std::string const& needle)
{
    return text.find(needle) != std::string::npos;
}
}  // namespace

int main()
{
    std::string const source = ReadSource();
    Check("source is readable", !source.empty());

    std::string const probe =
        Between(source, "static bool ProbeStopBerth(Map* map, float mooringX, float mooringY,",
                  "static std::vector<CrossingTransportInfo> const& ReadCrossingCatalogue()");
    Check("the navmesh probe is found", !probe.empty());

    // The probe follows the MoltenCoreWalkwayLeg pattern: its own thread-local
    // query, namespaced to MoltenCoreWalkway.
    Check("the probe builds its own query with W::QUERY_NODES",
          Has(probe, "init(mesh, W::QUERY_NODES)"));
    Check("the probe namespaces the walkway constants",
          Has(probe, "namespace W = OverseerDecisions::MoltenCoreWalkway;"));
    Check("the probe's ground filter is namespaced", Has(probe, "setIncludeFlags(W::NAV_GROUND)"));
    Check("the probe's exclude flags are namespaced",
          Has(probe, "W::NAV_WATER | W::NAV_SLIME |") &&
              Has(probe, "W::NAV_MAGMA | W::NAV_GROUND_STEEP"));
    // The tested predicate admits the probed point; nothing new is decided here.
    Check("the probe admits through BerthFromGroundProbe",
          Has(probe, "OverseerDecisions::BerthFromGroundProbe("));

    std::string const catalogue =
        Between(source, "static std::vector<CrossingTransportInfo> const& ReadCrossingCatalogue()",
                  "static CrossingTransportInfo const* CatalogueEntry(uint32 entry)");
    Check("the catalogue reader is found", !catalogue.empty());
    Check("an admitted ground probe is stored on its stop",
          Has(catalogue,
              "stop.levelBerths.push_back(\n                            OverseerDecisions::BerthCandidate{probeX, probeY, probeZ});"));

    // Issue #1481 requires retaining the stop and retrying only after a failed
    // probe with no center tile; an adjacent loaded tile may still supply ground.
    Check("the catalogue looks at the map before probing",
          Has(catalogue, "Map* const probeMap = sMapMgr->FindBaseMap(stop.mapId);"));
    Check("the catalogue refuses to probe an unavailable map or mesh",
          Has(catalogue, "if (!probeMap || !probeMesh)"));
    Check("the catalogue maps world Y, Z, X to Detour axes",
          Has(catalogue, "float const mooringDetour[3] = {stop.mooringY, stop.mooringZ,") &&
              Has(catalogue, "stop.mooringX};"));
    Check("the catalogue uses Detour's supported tile locator",
          Has(catalogue, "probeMesh->calcTileLoc(mooringDetour, &tileX, &tileY);"));
    Check("the catalogue checks any tile layer with one output slot",
          Has(catalogue, "dtMeshTile const* tileAtMooring = nullptr;") &&
              Has(catalogue,
                  "probeMesh->getTilesAt(tileX, tileY, &tileAtMooring, 1) > 0;"));
    std::string::size_type const probeAttempt = catalogue.find("if (ProbeStopBerth(");
    std::string::size_type const probeConditionEnd =
        probeAttempt == std::string::npos ? std::string::npos : catalogue.find("))", probeAttempt);
    std::string::size_type const absentCenterRetry =
        catalogue.find("else if (!mooringTileLoaded)");
    std::string const acceptedProbeCondition =
        probeConditionEnd == std::string::npos
            ? std::string()
            : catalogue.substr(probeAttempt, probeConditionEnd - probeAttempt);
    std::string const acceptedProbeBody =
        probeConditionEnd == std::string::npos || absentCenterRetry == std::string::npos ||
                probeConditionEnd + 2 > absentCenterRetry
            ? std::string()
            : catalogue.substr(probeConditionEnd + 2,
                               absentCenterRetry - (probeConditionEnd + 2));
    Check("a valid ground probe is not gated on the center tile",
          !acceptedProbeCondition.empty() && !Has(acceptedProbeCondition, "mooringTileLoaded"));
    Check("an accepted neighboring-cell probe is stored before the retry branch",
          Has(acceptedProbeBody, "stop.levelBerths.push_back(") &&
              Has(acceptedProbeBody, "stop.berthProbed = true;") &&
              probeConditionEnd < absentCenterRetry &&
              Has(catalogue,
                  "else if (!mooringTileLoaded)\n                    {\n                        // No admissible ground and no center-cell layer:"));
    Check("a failed probe with a loaded center tile is a final refusal",
          Has(catalogue,
              "else\n                        // A loaded center cell with no admissible ground is a\n") &&
              Has(catalogue, "This continue advances only stop loop.\n                        continue;"));
    Check("the catalogue clears itself before a rebuild",
          Has(catalogue, "catalogue.clear();"));
    Check("read is only set once the catalogue is complete",
          Has(catalogue, "if (!incomplete)\n            read = true;"));
    std::string::size_type const storedStop = catalogue.find("info.stops.push_back(stop);");
    std::string::size_type const stopLoop = catalogue.find("for (CrossingStopInfo& stop : info.stops)");
    std::string::size_type const storedTransport =
        catalogue.find("catalogue.push_back(std::move(info));");
    Check("the stop is stored before probing and its transport is stored afterward",
          storedStop != std::string::npos && stopLoop != std::string::npos &&
              storedTransport != std::string::npos && storedStop < stopLoop &&
              stopLoop < storedTransport);

    std::string const leg =
        Between(source, "enum class MoltenCoreWalkwayLegResult",
                "THE WAY ROUND AN OBSTACLE (#316)");
    Check("the walkway leg is found", !leg.empty());
    Check("the walkway leg namespaces its constants the same way",
          Has(leg, "init(mesh, W::QUERY_NODES)"));

    if (failures == 0)
        std::printf("test_crossing_catalogue_probe_source: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
