"""Replay the actual IDLE hearth handler with lightweight core stand-ins."""

from pathlib import Path
import os
import shutil
import subprocess
import tempfile
root = Path(__file__).resolve().parents[1]
src = (root / 'src/mod_overseer.cpp').read_text()
# AI-REVIEW 2026-09-29 [deepseek-v4.1-flash] reviewer pass one (bot review, PR #801):
# Diagnose stale extraction anchors separately from handler failures.
if "episode.run = coord;" not in src:
    raise SystemExit("EXIT must preserve the original coordinator")
try:
    start = src.index("            {\n                auto const episode = _exitHearths.find(family);")
    end = src.index("\n\n            if (!IsDungeonJob(leaderJob)", start)
except ValueError as exc:
    raise SystemExit("IDLE hearth handler block not found; update the replay anchors") from exc
block=src[start:end]
prefix=r'''
#include <cassert>
#include <map>
#include <string>
#include <vector>
#include <utility>
#define LOG_WARN(...)
using uint32 = unsigned;
struct DungeonRunCoordinatorState { unsigned campaignId=0,runNumber=0,runId=0,runsWanted=0; bool capKnown=false,provedComplete=false,evacuated=false,leaderClientLostOutcome=false; std::string portalKeyword,stalledReason; };
struct ExitHearthEpisode {unsigned mapId=0,runId=0; DungeonRunCoordinatorState run;};
struct Player {unsigned map; bool inWorld=true; unsigned GetMapId(){return map;} bool IsInWorld(){return inWorld;}};
Player outside{11},inside{777};
// AI-REVIEW 2026-09-29 [deepseek-v4.1-flash] reviewer pass two (bot review, PR #801):
// Resolve each member independently so one unseen or inside member blocks finalization.
std::map<std::string,Player*> seen{{"Leader",&outside},{"Member",&outside}};
namespace ObjectAccessor { Player* FindPlayerByName(std::string const& name){auto p=seen.find(name);return p==seen.end()?nullptr:p->second;} }
struct DungeonPortal{}; DungeonPortal portal;
DungeonPortal const* FindDungeonPortal(std::string const&){return &portal;}
bool IsDungeonJob(std::string const&){return true;}
namespace OverseerDecisions { const char* DungeonRunExitOutcome(bool complete,bool stalled,bool evacuated){return evacuated?"evacuated":complete?"complete":stalled?"stalled":"left";} }
namespace OverseerDecisions { struct ExitFinalizedMember { std::string name; bool outside=false; }; struct ExitFinalizationReading { std::vector<ExitFinalizedMember> members; bool provedComplete=false, stalled=false, evacuated=false, leaderClientLost=false; std::string stalledReason; }; struct ExitFinalizationEffect { bool complete=false; std::string outcome; std::string reason; }; ExitFinalizationEffect ExitFinalized(ExitFinalizationReading const& reading){ ExitFinalizationEffect effect; bool allOutside = !reading.members.empty(); for (ExitFinalizedMember const& m : reading.members) allOutside = allOutside && m.outside; effect.complete = allOutside; if (!allOutside) return effect; effect.outcome = reading.leaderClientLost ? "client_lost" : DungeonRunExitOutcome(reading.provedComplete, reading.stalled, reading.evacuated); effect.reason = reading.stalled ? reading.stalledReason : "the failed exit recovered by hearth; every member is outside"; return effect; } }
std::map<std::string,ExitHearthEpisode> _exitHearths;
DungeonRunCoordinatorState coord; int finalized=0; std::string outcome, endedReason;
bool hearthInPlay=true, hearthedOut=false; struct RunOverMark{unsigned mapId; std::string reason; bool provedComplete;}; std::map<std::string,RunOverMark> _runOver;
bool DriveExitHearths(std::string const&,std::string const&,std::vector<std::string> const&,ExitHearthEpisode&,const char*,const char*){return hearthInPlay;}
bool EpisodeHearthedSomebodyOut(ExitHearthEpisode const&,std::vector<std::string> const&){return hearthedOut;}
void EndRunAndDecide(DungeonRunCoordinatorState& c,std::string const&,DungeonPortal const&,unsigned id,const char* o,std::string const& r,bool,std::vector<std::string> const*){endedReason=r; assert(id==7); assert(c.campaignId==9001 && c.runNumber==1 && c.runsWanted==50 && c.capKnown); finalized++; outcome=o;}
void Poll(Player* activeInside){std::string family="Leader",leaderName="Leader",leaderJob="dungeon:ragefire"; std::vector<std::string> members{"Leader","Member"};
'''
suffix=r'''
}
int main(){ExitHearthEpisode e; e.mapId=777;e.runId=7;e.run.campaignId=9001;e.run.runNumber=1;e.run.runId=7;e.run.runsWanted=50;e.run.capKnown=true;e.run.provedComplete=true;e.run.portalKeyword="test-dungeon";
_exitHearths["Leader"]=e;Poll(nullptr);assert(finalized==1 && outcome=="complete");assert(_exitHearths.empty());Poll(nullptr);assert(finalized==1);
_exitHearths["Leader"]=e;seen["Member"]=&inside;Poll(&inside);assert(finalized==1 && _exitHearths.size()==1);
seen.erase("Member");Poll(nullptr);assert(finalized==1 && _exitHearths.size()==1);
seen["Member"]=&outside;_exitHearths["Leader"].run.provedComplete=false;_exitHearths["Leader"].run.stalledReason="lost progress";Poll(nullptr);assert(finalized==2 && outcome=="stalled");
assert(endedReason=="lost progress");
_exitHearths["Leader"]=e;_exitHearths["Leader"].run.provedComplete=false;_exitHearths["Leader"].run.stalledReason="dungeon clear stopped: the party never became ready after 180s, waiting on Uzza (low mana)";Poll(nullptr);assert(finalized==3 && outcome=="stalled");
assert(endedReason.rfind("dungeon clear stopped:",0)==0 && endedReason.find("waiting on Uzza (low mana)")!=std::string::npos && endedReason.rfind("the failed exit",0)!=0);
_exitHearths["Leader"]=e;Poll(nullptr);assert(finalized==4 && endedReason=="the failed exit recovered by hearth; every member is outside");
_exitHearths["Leader"]=e;seen["Member"]=&inside;hearthInPlay=false;hearthedOut=true;Poll(&inside);assert(finalized==4 && _exitHearths.empty() && _runOver.at("Leader").mapId==777 && !_runOver.at("Leader").reason.empty());
_runOver.clear();_exitHearths["Leader"]=e;hearthedOut=false;Poll(&inside);assert(_exitHearths.empty() && _runOver.empty());
}
'''
with tempfile.TemporaryDirectory() as directory:
    source = Path(directory) / "replay.cpp"
    binary = Path(directory) / "replay"
    source.write_text(prefix + block + suffix)
    # AI-REVIEW 2026-09-29 [deepseek-v4.1-flash] reviewer pass three (bot review, PR #801):
    # Bound both subprocesses so a wedged compiler or replay fails promptly.
    compiler = shutil.which(os.environ.get("CXX", "c++"))
    subprocess.run([compiler, "-std=c++17", str(source), "-o", str(binary)],
                   check=True, timeout=30)
    subprocess.run([str(binary)], check=True, timeout=5)
print("PASS: completed, stalled, still-inside, unseen, and once-only finalization, and the module's stop reason leading a stalled run's ended_reason")
