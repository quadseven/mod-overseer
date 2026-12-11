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
 * The catalogue is read once, but a first read that finds a map or navmesh
 * tile unavailable must not persist a berthless stop for it: the stop is left
 * un-finalized, the catalogue is marked incomplete, and `read` is only set
 * once every stop could be probed, so the catalogue is rebuilt until the tile
 * loads.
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

    // A stop whose tile has not loaded is left un-finalized: the catalogue is
    // incomplete and `read` is not set, so the next read rebuilds it instead of
    // persisting a berthless result.
    Check("the catalogue looks at the map before probing",
          Has(catalogue, "Map* const probeMap = sMapMgr->FindBaseMap(stop.mapId);"));
    Check("the catalogue refuses to probe an unavailable tile",
          Has(catalogue, "if (!probeMap || !probeMesh)"));
    Check("the catalogue checks the mooring's tile, not just the mesh",
          Has(catalogue, "probeMesh->getTileAt(") || Has(catalogue, "calcTileLoc("));
    Check("the catalogue marks itself incomplete when a tile is unavailable",
          Has(catalogue, "incomplete = true;"));
    Check("the catalogue clears itself before a rebuild",
          Has(catalogue, "catalogue.clear();"));
    Check("read is only set once the catalogue is complete",
          Has(catalogue, "if (!incomplete)") && Has(catalogue, "read = true;"));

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
