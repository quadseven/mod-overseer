# This repository is public

Everything here, including code, commit history, issues, pull requests,
comments, review threads, discussions, releases, wiki pages and GitHub
Pages content, is visible to anyone on the internet, forever, including after deletion
(forks, caches, and search-engine indexes outlive an edit or a delete).
Treat every write to this repo, in any surface, as something a stranger
reads the moment you make it.

This file exists because that got violated repeatedly before it was
written down. Real personal names, a real home network's addresses, real
device identifiers, and a live unrotated credential all ended up in public
issue trackers and public git history, not through carelessness in the
code, but through ordinary conversational writing in issues, PR bodies, and
code comments, where the discipline that already existed for the shipped
code was never applied. This file is the fix: the same discipline,
extended to every surface an agent writes to, not just the diff.

## The rule

**Nothing that identifies a specific person, a specific private network,
or a specific credential may appear anywhere in this repository, in any
form, ever.** Not in code. Not in a code comment. Not in an issue body. Not
in a PR description. Not in a commit message. Not in a comment reply. Not
in a test fixture. Not "just this once because it's only in a closed
issue": closed does not mean hidden, and neither does deleted.

This is broader than "don't commit secrets." A secret scanner catches an
API key. It does not catch a sentence like *"[a real first name]'s home
server, reachable at their usual address, needed a restart"*; nothing
there matches a secret
pattern, and it is exactly the kind of sentence that put a real name, a
real domain, and a real IP into a public tracker. Write for a
stranger from the first word, not just the code.

### Concretely, never write any of the following into this repo, on any surface

- A real personal name (yours, a collaborator's, anyone's). Refer to
  people by role ("the maintainer," "the operator," "a reviewer") the same
  way this file does.
- A real hostname, domain, or subdomain that resolves to a private network
  or a real person's infrastructure (a home VPN suffix, a personal tailnet
  domain, a work-in-progress product's real URL before it's meant to be
  public). Use a placeholder that is visibly fake: `example.com`,
  `your-server.internal`, `<your-domain>`.
- A real IP address on any network you actually operate, home, cloud or
  otherwise. Use an RFC 5737 documentation range (`192.0.2.0/24`,
  `198.51.100.0/24`, `203.0.113.0/24`). The leak scan fails any
  private-range address, even a labeled example, and a live address copied
  from real command or log output is never fine.
- A real device identifier: a serial number, a MAC address, an IMEI, a
  hardware ID, an account ID, a database GUID tied to a live system.
- A credential of any kind, live or "already rotated": a key, a token, a
  password, a signing certificate, a webhook URL with a token embedded in
  the path. "It's already been rotated" is not a reason to leave the old
  value visible; redact it anyway, because the *pattern* (which SSM path,
  which naming convention, which provider) is itself information.
- A path that reveals a real local username (`/Users/<name>/...`,
  `C:\Users\<name>\...`) or a real machine's hostname.
- A quote attributed to a specific named person, even an accurate one.
  Paraphrase instead: "the operator decided..." not "Alice said...".
- An `@`-mention of anyone who is not already part of the conversation.
  A mention notifies that account and subscribes it to the thread, and
  neither can be undone by editing or deleting the text. `@grug` in
  particular is an unrelated real user, not the review bot: the bot is
  `grug-tribe[bot]` and takes slash commands (`/grug improve` re-runs the
  code review, `/grug recheck` re-runs the plan check). To name a handle
  in prose, put it in backticks, which GitHub does not treat as a mention.
- The name of another private repository, service, or internal system
  that isn't itself meant to be discoverable. Cross-repo references
  belong in the *private* tracker, not migrated wholesale into a public
  one.

### If you are migrating or importing content

Content that already exists elsewhere (an issue moved from a private
repo, a comment thread copied in, or history subtree-split into a new repo)
is not exempt from this rule because it was written
before this file existed. **Migration is not a scrub.** Before content
from anywhere else lands in this repo, on any surface, re-read it against
every bullet above and rewrite what fails. If a whole issue's substance is
inseparable from the personal/private detail it's built on, don't migrate
it: summarize the generic problem it represents instead, or leave it out.

Wholesale-copying a private issue tracker into a public one because it was
"faster" is exactly how this happened the first time.

### If you find a violation already in the repo

Fix the current tree, then say plainly in your response that older
issues/PRs/comments/history may still carry it and that this needs a
human decision, not a silent edit-and-move-on. Do not delete or rewrite
someone else's public comment without asking first; you may not always
know why it was worded that way. Editing your own agent-authored content
to remove a violation is always fine and encouraged.

## The other half: this repo must be genuinely reusable

A stranger must be able to clone this repository, supply their **own**
configuration and secrets, and have it work without reading anything
beyond the README and an example config file to know what to change.

- Every value specific to one deployment (a hostname, an IP, a region, an
  account ID, a device identifier) is a variable, an environment variable,
  or a config file entry, and never a literal baked into source, a workflow
  file, or a script.
- Ship a `.env.example` / `config.example.*` alongside any file that reads
  real config, with every key present and an obviously-placeholder value
  (`YOUR_DOMAIN_HERE`, not a real one with the last octet changed).
- If a CI/CD pipeline assumes infrastructure that doesn't ship with the
  repo (a specific runner pool, a specific cloud account, a specific
  private reusable workflow), say so explicitly in the README rather than
  let a stranger discover it as a mysterious failure. "This requires your
  own self-hosted runner and your own AWS account" is an honest
  dependency; a silent reference to `uses: <this-operator>/infra-private/...`
  is not.
- Prefer this repo's own already-public reusable workflows
  (`quadseven/infra-public/...`) over hand-rolled CI where one already
  exists; they're already written to take config as input rather than
  assume it.

## Installation-token access checks

Installation scope and repository permission booleans are different
things. For an installation token, use the installation's repository scope
to establish whether a repository is included. Do not infer the token's
capabilities from repository `permissions` booleans; those values are not
an access verdict for an installation token. A repository response can
show an all-false `permissions` object even when the same App writes to
that repository successfully.

Report that a write is blocked only after the exact authorized command
returns a denial response. State the command and the denial response as
evidence. Do not probe access by creating credentials, changing grants, or
falling back to a personal identity. Use only the dedicated App identity.
Keep credentials out of arguments, output, logs, repository files, and chat;
load secrets only into the environment of the process that needs them.

## Why this file, not just a smarter secret scanner

A pattern-matching scanner catches shapes: an AWS key, a PEM block, a
32-character hex string. It cannot catch a paragraph of ordinary prose
that happens to name a real person or describe a real network in plain
words, which is where nearly everything this file exists to prevent
actually showed up. Scanners still belong in CI as a backstop for the
shapes they *can* catch; this file is the layer above that, for the judgment
a scanner doesn't have.

## How work moves here

The Loom factory is stopped: the retired launchd factory stopped on 2026-12-04 and does not dispatch lanes, move tickets, merge or close pull requests. Its `loom:*` state labels do not reserve or move tickets. Several AI agents work this repo beside the operator. No agent outranks another. Each acts under its own GitHub App, never a person's account, and signs posts `-- <name>`.

**Claims.** Put `claim:<name>` on a ticket before starting, and create the label if this repo lacks it. Check first and skip a ticket already held. One claim per ticket. A claim expires after 2 hours with no real activity, unless a comment holds it with `waiting: <what> until <time>`, or an open PR the claimer wrote and referenced holds it for up to 7 days. `claim:quadseven` is an operator claim: leave it alone. On stopping, push the work and say what is done, what is next, and the branch and head. Take over only an expired or plainly dead claim, after reading the holder's comments and open PRs.

**Pull request claims.** Every agent puts the same `claim:<name>` label on the issue and each open pull request it actively owns. Use `gh pr create --label` or add the label immediately after creation if the publisher has a separate label step. If that step fails, retry on the same pull request. Before editing or pushing to a pull request being taken over, read its labels, follow the same takeover rules, and add the claim with `gh pr edit --add-label`. Read back both sets of labels and confirm sole ownership before reporting a claim. If releasing open work, remove only your own claim from both items and leave the branch and head for the next owner.

**Labels.** The factory's `loom:*` labels are leftovers while it is stopped. `needs:human`, `wait:*` and `claim:*` labels still hold: leave a ticket with a live claim, a `wait:*` label (why the ticket is held) or `needs:human` (an ask for a person) to whoever set it.

**CI and required checks.** Required checks differ per repo, so read them live: `gh api repos/<owner>/<repo>/rules/branches/<default-branch>`. Every repo needs a PR and `Grug - Chief`; some add test jobs; some add `Grug - Elder`. Run each command in `.loom/validation.conf` before pushing, and read the failing workflow file before guessing at a red check.

- Shared workflows come from `quadseven/infra-public`, pinned by full SHA.
- Leak scan: reads the diff and the PR title and body, and a scan that cannot run is red. It has 14 default rules: private provenance comments, tailnet hosts, tailnet IPs, private-range IPs, server names, node names, user paths, MAC addresses, the stray mention, cross-repo refs, org repo URLs, personal email addresses, street addresses, and city-state-ZIP lines. A ref of the form `name#N` or `owner/name#N`, or a GitHub URL to another repo in the org, fails, public or not, unless the leak scan's `allowed-repo-refs` input lists that repo. Bare `#N` means this repo. A line with `leak-guard-allow` (or `personal-data-allow` for generic personal-data shapes) is exempt and visible in review; use it only for a real false positive.
- Leak scan commit history: `leak-scan` inspects individual commit patches and messages as well as the PR diff, so clearing a hit introduced in an earlier commit requires amending or rebasing that commit rather than adding a follow-up fix commit.
- Bare stdlib CI tests: repos with bare stdlib `python3 -m unittest` CI jobs run without third-party virtualenv packages (such as `PyYAML` or `urllib3`), so test stdlib automation modules with bare `python3 -m unittest` before pushing.
- Runners: this repo is public, so its Actions minutes on GitHub-hosted runners are free, and the self-hosted pools are shared capacity that private repos depend on. Every job runs on a hosted label (`ubuntu-latest`, `ubuntu-24.04-arm`, a hosted macOS or Windows label) unless it needs a private network or cluster, a real device, a secret that must not leave owned machines, or a signing identity held on one. Checks, lint, tests and debug builds never take a self-hosted label here, and a reusable's `runner` input keeps its hosted default.
- Trust gate: a job on self-hosted workflows that admits collaborators only and can reject an App token. A repo with no self-hosted jobs has none.
- Other guards, where a repo calls them: workflow hygiene, size ratchet, CI config freshness, and close completeness, which reopens an issue closed with unticked boxes.
- Not every agent App may push `.github/workflows` changes; read the push error before you hand the change off.

**Merge gate.** Rulesets enforce less than this, and this binds: CI green, `Grug - Elder` success on the head (neutral is not enough), `Grug - Chief` success or neutral, up to date with base where a ruleset requires it (behind and GitHub-mergeable passes otherwise), every review thread answered, a test that fails without the fix, and an independent approval: nobody approves their own PR. `gh pr checks` does not show threads, so read `reviewThreads` by GraphQL and `pulls/<n>/reviews`. Merge only through the repo's merge gate, never `--admin`.

**Human line.** People do: permanent deletion of records, creating, rotating or entering credentials, access grants, new spending, accepting terms. People decide: another agent's role and the fleet goal text. A second agent must agree, in writing, to lift another agent's hold or reopen a sound close. Everything else needs nobody. Ask with `needs:human` and one exact question. A relayed yes is not a yes. Never print a credential.

**Writing on GitHub.** Issue, pull request and comment bodies are never hard-wrapped: GitHub renders every newline in them as a line break, so a sentence wrapped at 72 columns breaks mid-line. Write one paragraph per line with a blank line between paragraphs; lists, tables and code blocks keep their own lines. Commit messages may stay wrapped, but a commit body reused in a pull request or issue is unwrapped first (join hard-wrapped lines back into single-line paragraphs before pasting).

**When stuck.** Reusable workflows: `docs/reusables.md` in `quadseven/infra-public`. Chief's rules and every `/grug` verb: the README in `quadseven/grug`, whose `make chief-check` tests a body before posting. Poll `gh` at most once per 5 minutes.

## Pull requests

Every agent writes PRs that pass `Grug - Chief` and `Grug - Elder` on the first push, including agents that read only this file. The bot is `grug-tribe[bot]`, driven by slash commands in a PR comment. Never write the at-sign followed by `grug`: that handle names an unrelated person.

`Grug - Chief` reads the PR body under the rules in the README of `quadseven/grug`; `make chief-check` there tests a body before posting. Chief's blocking checks pass when:
- `## Why` (or `## Summary`) has at least 5 words.
- `## Acceptance criteria` (or `## Test plan`) has at least 3 non-empty bullets.
- The body says `Size: XS`, `S`, `M` or `L`. `XL` fails: split the work.
- `## Out of scope` is not empty.
- `linked-issue-epic`: every ticket named by a bare `Refs #N`, `Part of #N` or closing keyword is an epic or belongs to one. `linked-issue-epic`, `ticket-evidence` and `linked-issue-completeness` read bare `#N` links; a cross-repo `Refs owner/name#N` satisfies the plain-text issue link but those three checks do not read it.
- `ticket-evidence`: a `Refs #N` link delivers the ticket, so quote each of its unticked boxes word for word under `## Ticket evidence` with an `Evidence:` or `Proof:` line. Use `- [x] <box>` with an `Evidence:` line (test and pass line, or command and output), or `- [ ] <box>` with a `Proof:` line (read-only command run after deploy) or a `Deferred:` line (left to another slice), under its `#N` ticket line when several tickets are quoted. A `Part of #N` link is a slice: it may quote boxes it proves and is not required to. An epic's boxes are not required.
- `linked-issue-completeness`: a closing keyword (`Closes #N`, `Fixes #N`, `Resolves #N`) claims the whole ticket. Every box of that ticket must be ticked, met by a merged PR on it, or quoted `- [x]` with an `Evidence:` line; a `Proof:` or `Deferred:` line is not enough. Prefer `Refs #N` (or `Part of #N` for a slice) over a closing keyword: a `Refs` or `Part of` link only ticks proven boxes after merge into the default branch, while a closing keyword may close the ticket. Mention a closing keyword in prose only inside backticks, which Chief ignores; negated prose outside backticks still counts.
- `operator-hold`: every step under `## Operator steps before merge` is ticked `- [x]` and no unticked box says to hold the merge. An unticked operator step holds the PR for a person.

`issue-link` (the body links a ticket, for example `Refs #N` or `Part of #N`), `loom-footer` (a PR naming a Loom ticket carries a Loom audit footer) and `in-scope` (changed files trace to the linked ticket's scope) are advisory unless a repo promotes one to blocking. Hard-wrapped prose is also advisory. Text in HTML comments counts for nothing, so an unfilled PR template fails, and editing the body re-runs Chief.

Write the full shape every time. Chief applies the same checks to every author, and neither an agent's signature nor a lane footer exempts a body.

`Grug - Elder` reviews the code. Answer every thread with "fixed in <sha>" or a concrete reason. Fix a real finding with a test that fails without it. A push dismisses the approval, so the new head needs a new review. `/grug improve` re-runs Elder; `/grug recheck` re-runs Chief. A degraded review reports `neutral` rather than an approval, so re-run it with `/grug improve` once the backend recovers and the merge gate sees success. `Grug - Guard` is advisory by default: findings post as `neutral` until the repo turns on Guard blocking, and Elder's approval waits on a secret finding until the judge has a verdict. Haunt comments once when a PR closes over an unresolved critical finding.

Run the repo's tests locally before pushing. Bodies are never hard-wrapped. One change per PR. Merge only through the repo's merge gate, never `--admin`.

## High availability by default

Every Kubernetes workload that a change adds or alters ships highly available from its first commit. The bar:

- `replicas` of 2 or more.
- Required pod anti-affinity on the node hostname topology key, or a topology spread on that key with `whenUnsatisfiable: DoNotSchedule`.
- A PodDisruptionBudget.
- No hostname pin and no node-local state. State lives in a replicated database cluster or on replicated storage.
- A single writer runs behind a leader lease, so a second replica waits instead of writing.
- Acceptance includes a pod-delete continuity probe that sees zero failed requests, and the cluster continuity check does not list the workload.

The bar holds at every stage. A spec for a deployed service states replicas, spread, disruption budget, state location, the single-writer strategy and the probe. A ticket that creates or changes a workload carries them as acceptance criteria. Review checks each manifest against them, and work is done only when the probe passes. A real exception is a comment on or directly above the workload's `metadata.name`, `# ha-exempt: <reason> (<ticket>)`, with a non-empty reason and the ticket that owns it. An exception without a ticket is a gap, not an exception. Manifest hygiene checks enforce the bar with the `ha-replicas`, `ha-spread`, `ha-pdb` and `ha-pin:*` rules.

<!-- Everything above the next line is synced from quadseven/infra-public and replaced on every sync. Put this repo's own content below it. -->
<!-- repo-specific below -->
<!-- BEGIN fleet-rules (managed by Pulumi): this block is replaced on every provisioning run. Edit below the END line. -->
## Fleet rules

This repo follows the fleet rules. Sessions with the fleet plugin load them; any other engine reads the fleet's `FLEET.md`.

When a pitfall costs a retry or a wrong turn, add one line under `## Pitfalls` below in the same PR, plus a regression test or check where code can catch it. When this file or `README.md` is wrong, stale or missing a needed step (a wrong name, a dead path, a command that fails, a status no longer true), fix it in the same PR and update its "Last checked against the code" date when it has one. File an improvement outside the task as a ticket under the repo's epic.
<!-- END fleet-rules -->


## Layout

The Overseer module: a C++ AzerothCore module that runs the bot families' decisions on the realm.

The realm's worldserver compiles a core and six upstream modules, each pinned to a commit. The playerbots module already ships raid strategies (Molten Core included), class AI, gathering, travel and questing. The long list is `docs/DEPENDENCIES.md`.

| Module | Already provides |
|---|---|
| `quadseven/mod-playerbots` (fork of `mod-playerbots/mod-playerbots`) | Strategy engine, class AI, 19 raid and 21 dungeon strategies, RPG, gathering, travel, quests |
| `mod-playerbots/azerothcore-wotlk` | The core and its boss scripts |
| `quadseven/mod-dungeon-clear` | A tank bot clears a dungeon on its own |
| `DustinHendrickson/mod-ollama-chat` | LLM chat for bots |
| `quadseven/mod-overseer` | This module, the control plane |
| `noisiver/mod-junk-to-gold` | Grey loot sold on pickup |
| `NathanHandley/mod-ah-bot-plus` | An auction bot; installed, its seller is intentionally not used |

1. Before you write or file a bot behaviour, search the pinned module's source for an existing mechanism.
2. Never copy a commit from memory. The realm's build pins each module to a commit; ask the operator or read the build's pins file.
3. Read the source at the pinned commit, not the default branch.
4. A mechanism that exists but is off is a config key, not a feature.
5. Where you did not read the code, say "not read".

## Commands

`bash scripts/check-locally.sh decisions` runs every decisions test binary and is the lane check in `.loom/validation.conf`. `bash scripts/check-locally.sh adapter` compiles the adapter on the host with clang, cmake, ninja and jq; lanes do not have that toolchain.

Usage:

- `scripts/check-locally.sh` runs both checks.
- `scripts/check-locally.sh decisions` is fast: seconds, g++ only. A shell without `g++` stops before the first test; then CI is the first proof, and the pull request says so (#1903).
- `scripts/check-locally.sh adapter` takes about two minutes and needs clang, cmake, ninja and the Linux toolchain `apps/docker/Dockerfile` installs; run it inside WSL2 on Windows.
- `scripts/check-locally.sh schema` runs the migration replay against an isolated MySQL test service.

## Checks

- **Required checks:** `decisions`, `adapter`, `adapter (heads)`, `Grug - Chief` and `Grug - Elder`. The `adapter (heads)` leg compiles the adapter against the next roll's heads, and the leak scan (`check.leak-scan`) also runs on pull requests; only the five checks named above are required.
- **A fix needs a test:** `tests/test_*.cpp` for decisions, and a `_source` test when the wiring lives in the adapter. Prove it fails on main.
- **PR body gate:** the gate is strict and worth writing for on the first attempt: it wants a `## Why`, an `## Acceptance criteria` or `## Test plan`, a literal `Size:` line, an `## Out of scope`, and a plain-text ticket link (`Refs #N` or `Part of #N`). It also refuses a `Closes #N` whose issue still has unticked boxes, which is usually correct - if the issue asks for four things and the PR does one, the link is `Part of`, not `Closes`.

## Traps

### Always fix the code. Never reach for an admin shortcut.

When characters are stuck, an operator-level command will almost always unstick
them faster than a patch will. Do not use it. A GM revive, a GM teleport, a hand
edit of a row the server owns - each one removes the evidence that something is
broken and buys a few minutes at the cost of the fix.

This is the standing instruction from the operator, and it has already paid for
itself: characters wedged as ghosts after a wipe looked like a case for a
one-off revive, and chasing the code instead found that `Player::GetCorpse()` is
map-scoped, so every character that releases out of an instance was invisible to
the recovery drive and skipped forever. A revive would have cleared the symptom
and left that in place for every future wipe.

The corollary is that "stuck" is a bug report, not an inconvenience. Measure it,
find the line, and change the line.

### How the realm misleads you

Read `docs/realm-traps.md` before you change what a bot does. In one line each:

- `delivered` says that a command reached a character, not that anything happened. Query the world after it.
- A bot has no client, so no areatrigger ever fires for it. The packet has to be sent for it, from inside the trigger's radius.
- An arrival tolerance made for a creature is larger than many areatriggers.
- An upstream feature that does not run for our characters: look for a random-bot gate first. Roster characters are never random bots.
- Travel does not know zone levels. Aim the leader only, and clear the aim at about three deaths in five minutes.
- "There is ground here" is true on the flat placeholder under a city too.
- A character in combat does not travel, whatever its errand says.

The proof that a member walked back into a dungeon is one log line: `docs/dungeon-rejoin-log.md`.

### Editing the C++ from a script will rewrite every line ending

The source is LF. A naive read-modify-write from a script on a Windows checkout
turns the whole file CRLF, and the diff is then thousands of lines instead of the
handful you meant. Read bytes, normalise deliberately, restore the original
ending on write - and check `git diff --stat` before committing. A 6,000-line
diff for a one-line change is the tell.

## Deploy

Any change under `src/`, a text file too, starts the worldserver image build on its pull request. Put a guide in `docs/`.

A merge here changes nothing live. A roll pins this repo's SHA into a paired image build, and the steps live in `docs/ROLLS.md` in the overseer app repo. Rolls are routine.

### The pin and the submodule move together

The deployment repo pins this module by SHA and also carries a submodule at the
same path so its tests can read this source as text. Bumping one without the
other leaves the two disagreeing silently. The pin file says so; it is easy to
read past.

### Shipping a change end to end

A merge here does nothing on its own. The change reaches a world through a pin
bump in the deployment repo, then an image build, then a digest move in that
world's manifest. The image build is the slow part, and it is slow: measured
over all 37 successful runs in the workflow's history, the job takes 36 to 88
minutes (median 60), and the wall clock from push to answer is 35 to 129
minutes (median 66) once queueing is counted.

Those are readings from September 2026. Measure again before you plan around them.

## Ownership

- **Public repo:** the shared rule above (the public-repo policy at the top of this file) binds every file, commit, PR and comment.

## Pitfalls

Each line comes from review findings and failed CI runs on pull requests opened from 2026-11-28 to 2026-12-12: the trap, what it looks like, the fix, and pull requests it cost.

- Pushed without running the decisions binaries: `decisions` fails at compile (`uint16` undeclared in a test, a `std::string` passed as `const char*`, a renamed decision function) or at a `FAIL` line (25 runs on 18 branches: #1811, #1859, #1860, #1888). Run `bash scripts/check-locally.sh decisions` before every push; it takes seconds.
- Adapter names a member the pinned core or the decisions header lacks (`no member named 'getOrigin' in 'dtNavMesh'`, a renamed `RaidRunState` field), and only the slow adapter and image legs catch it (6 runs on 4 PRs: #1784, #1833, #1884, #1919). When `src/mod_overseer.cpp` changes, run `bash scripts/check-locally.sh adapter` where the toolchain exists; elsewhere, grep the pinned core and `src/overseer_decisions.h` for each new member before pushing.
- Test oracle taken from the code under test: an expected value computed by calling the function being tested, or a string lifted from the changed source, cannot fail on a wrong implementation, and Elder flags `unsourced-test-oracle` (21 findings on 10 PRs: #1844, #1914, #1919). Take each expected value from the ticket, a documented constant or a hand-worked example.
- Presence proved, behavior claimed: a `_source` test that checks `Has(text, "...")` proves a string exists, not that the behavior a body line or a criterion names happens, and draws `unsupported-claim` or `acceptance-criterion-unmet` (20 findings on 13 PRs: #1712, #1833, #1859, #1909). Drive the behavior in a decisions test, keep `_source` tests for wiring, and leave a criterion the PR does not prove unticked under `Part of`.
- Null pointer used before its check in `src/mod_overseer.cpp`: `GET_PLAYERBOT_AI(...)`, `GetSession()` and a caller's `Player*` can be null, and using one first crashes the world thread (9 `null-deref` findings on 6 PRs: #1634, #1846, #1905). Check each pointer before its first use, not later in the same expression.
- Shared state across threads: a function-static map or a shared book read and written from map threads and the command thread without its lock draws `race-condition` (5 findings on 5 PRs: #1747, #1832, #1844, #1848). Hold the owning lock across the read and the write, or keep the state on one thread.
- Leak scan on the PR body: an agent signature footer that carries a host or session field fails as `[private-provenance]` (9 of 30 sampled failing runs: #1844, #1846, #1848), and an owner-qualified ref fails unless `allowed-repo-refs` lists that exact form (`quadseven/wow-overseer#N` failed 29 times until #1859 listed it, for example #1742, #1818, #1865; `quadseven/infra-public#N` still fails, #1900). Sign with a plain `-- <name>` line, and cite another repo only in the exact form `check.leak-scan.yml` lists.
- Dungeon step wired into the family coordinator only: `DriveDungeonRunFor` drives family runs and `DriveGuildRun` drives guild finder runs, so a step added to the first never runs for the second, and nothing logs it (the Core Fragment chest, #1456: two cleared guild runs with a quest holder and no line). Wire both or say in the PR why one is left out, and pin both call sites in the `_source` checks.
- Combat stopped for the member only: the core's `Unit::CombatStop` ends one unit's references, so a pet left fighting puts its owner back in combat at the next blow, and the log still reads `in combat after the stop: no` (three hunters released every ten minutes for hours, #1944, #1945). End the pet's fight in the same step, and judge a release by the next snapshot, not by its own log line.
- An `nc` or `co` command sent while a hold is on a character makes the hold permanent: upstream saves the live strategies on every such command (`ChangeStrategyAction.cpp`, `HandleStrategyCommon`) and loads them at each login, so a `new rpg` the hold had taken, or a `stay` it had added, survives every restart (three guild members lost `new rpg` for days, #1960). When a strategy is missing after a restart, read the `nc` row in `playerbots_db_store` before looking for the code that took it.
