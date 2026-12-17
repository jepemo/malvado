---
name: create-release
description: Prepare, verify, publish, and record a Malvado release by following the repository release runbooks. Supports a strictly read-only version proposal.
---

# Create a Malvado release

You orchestrate the existing release process. Do not replace or contradict
these canonical references:

- `docs/development/publishing.md`
- `docs/development/ci.md`
- `docs/development/distribution.md`
- `docs/development/release-notes-template.md`
- `docs/website/README.md`
- `docs/versions/README.md` and the relevant version pages
- `mise.toml`, `AGENTS.md`, the release workflows and scripts

Read the applicable references and workflow/script source before acting. Follow
`AGENTS.md`, including its `mise run clean-builds` rules. Do not treat this
skill as evidence that any check ran.

## Invocation and safety

Accept a target version when the user gives one. If they give no target, offer
a **read-only proposal** based on `AGENTS.md` compatibility policy, version
plans, actual merged scope, existing tags and releases. Do not invent a version
numbering rule or silently select a target. State the evidence and uncertainty
for the proposal, then ask for maintainer confirmation before preparation.

Example prompts: “Use create-release to prepare 2.5.0” or “Use create-release
to propose the next version, read-only.” For a read-only walkthrough or proposal,
inspect and report without changing local files, refs or GitHub state.

This skill does not authorize publication. Never commit, push, tag, dispatch a
workflow, create or edit a GitHub release, upload/promote assets, publish a
registry package, or change external state unless the maintainer explicitly
authorizes that exact action. Ask separately for a tag/release, registry
publication, and any historical release edit. A target version alone is not
authorization. Do not bypass failed, missing, skipped, inaccessible or
unfinished evidence. Never claim permissions failures are green.

Use GitHub CLI for GitHub inspection and operations. Before any mutation,
inspect and report the current state. Preserve existing working-tree changes.
Prefer the existing preparation PR; do not make a parallel duplicate.

## Phase 1: preflight

1. Confirm the repository, active branch, clean/changed worktree, target (if
   supplied), and the requested level of authorization. Inspect before switching
   branches. Preserve local changes.
2. Read the references listed above and inspect the relevant scripts/workflows
   in this checkout. Confirm commands, artifact names, inputs and required
   checks from source; never rely on remembered command names.
3. Inspect remote `main` and its full SHA; all local and remote tags, including
   peeled annotated tag refs; GitHub releases (published and drafts); candidate
   workflows and artifact names/status; open and merged preparation PRs; the
   merged diff since the previous release tag; milestones, version plans and
   blockers. For example, use `git ls-remote origin refs/heads/main`,
   `git ls-remote --tags origin`, `gh release list`, `gh release view vVERSION`,
   and `gh pr list --base main --state all`. Compare the previous release commit
   with the selected SHA using `git log PREVIOUS_TAG..SHA` and `git diff PREVIOUS_TAG SHA`.
4. Compare the observed GitHub state with the version pages, release notes and
   publication catalog. Report disagreements. Do not resolve them by assuming
   either source is correct. For a new release, rule out collisions. For an
   existing target, reuse the matching PR, tag or draft. If the release is
   public, verify or recover it in Phase 5, even if current `main` has moved.
   Treat annotated tags by their peeled commit. Stop on a conflicting tag or
   if you cannot distinguish an absent release from a permissions error.
5. Inventory all actual version-bearing source, tooling, SDK/CLI/Lua companion,
   channel, platform and documentation metadata. Record any intentionally
   separate versions, compatibility limits and unavailable verification. Use
   source and scripted searches to discover version sites; do not infer that a
   single visible version constant is the whole inventory.

If evidence is incomplete or contradictory, continue read-only investigation.
Stop before any mutation that depends on the disputed evidence. Report the
exact blocker and next action if you cannot resolve it.

For a new release with no tag or draft, the candidate must match current remote
`main`. If a tag or draft already exists, skip this new-release gate and use
the recovery rules below. Inspect runs with `gh run list --branch main --commit SHA`
and jobs with `gh run view RUN_ID --json jobs`. Watch pending runs with
`gh run watch RUN_ID --exit-status`. Check applicable required checks. Require
the complete CI, Windows, and Android workflows described in `docs/development/ci.md`,
including their full-platform jobs. Check that the selected attempts finished,
all required jobs passed, and the expected artifacts exist for that SHA.

- Pending: wait and recheck; do not proceed.
- Failed: diagnose logs and artifacts. If a source fix is warranted, make a
  narrowly scoped fix on a branch/PR, get normal review and merge it. Then
  restart preflight at the new exact `main` SHA. Inspect failed logs with
  `gh run view RUN_ID --log-failed`. For an infrastructure failure, rerun
  through the normal workflow and recheck all jobs. Never bypass a check.
- Missing, expired, skipped, inaccessible, or permission-denied evidence:
  report it as unavailable, not passed. Obtain a valid complete run through
  the normal process and recheck.

Also inspect milestone scope and unresolved checklist items, issue blockers,
platform limitations, and whether the full version outcome is actually
complete. Do not start release editing while required work remains open.

## Phase 2: editorial notes and candidate documentation

Review the exact diff from the previous release tag through candidate `main`,
the merged PRs and their user-facing effects. Base notes on delivered behavior,
not issue titles or commit messages. Compare with `docs/changelog/unreleased.md`
and the template. Group related entries, remove duplicates, and cover missing
user-facing changes. Write clear English for game developers: “Set fullscreen
mode in your game configuration” instead of “Add fullscreen field to runtime
configuration struct,” if the verified behavior supports it. Leave out routine
CI, formatting and internal refactors. Put relevant internal details separately.
Use the template's applicable categories and write concise highlights. Link to
feature references or a runnable example where
appropriate. Preserve every relevant breaking/API change, verified migration
step, platform/channel limit and known limitation. Never invent upgrade advice.

Finalize the canonical `docs/changelog/VERSION.md`, version page and version
plan/checklist for the selected candidate, along with release version-bearing
source/tooling and documentation discovered in preflight. Keep later
or out-of-candidate entries in Unreleased; preserve historical notes and do not
rewrite history. Do not update `docs/changelog/publications.json` before the
release and assets are publicly verified. Run the existing note checks and
render the candidate body with `python3 tools/release_notes.py candidate VERSION SHA`.
Use a commit that contains the notes so you can verify links at that revision.

## Phase 3: preparation PR, candidate and bundle

Use the existing focused preparation PR if one exists. Otherwise prepare a
focused branch and PR through the repository's normal process; do not include
unrelated changes. Preview the website and GitHub release body. Run the
relevant local build and test tasks from `mise.toml`, including `mise run test-docs`.
Check site links, API references, and the generated downloads. Check example IDs
against `tests/docs_examples.py` and run the documented example checks for affected
downloads. Follow the site commands in `docs/website/README.md` and the
corresponding CI workflow. Clean ignored build outputs as required by `AGENTS.md`.

Get review and normal required CI for the preparation PR. Merge only with
explicit maintainer authorization. After merge, check remote `main` again.
If it moved, re-evaluate the diff, notes and all evidence; obtain passing full
platform runs for the new exact SHA. Never carry old-SHA green checks forward.

For the finalized candidate SHA, use the complete passing CI, Windows and
Android run IDs for that SHA. With dispatch authorization:

```sh
gh workflow run platform-candidate.yml --repo jepemo/malvado --ref main \
  -f sha=FULL_COMMIT_SHA -f ci=CI_RUN_ID -f windows=WINDOWS_RUN_ID \
  -f android=ANDROID_RUN_ID -f version=VERSION
```

Review `release-candidate-VERSION-SHA`, including
the platform report and draft bundle. Verify the pinned toolchain and matching
host authoring CLI/private Lua companion, the source archive, docs and notes
digest/metadata, all expected architectures, SDK versions, checksums and
notices. Validate every bundle checksum with the platform-appropriate command
documented in `docs/development/ci.md`. The standalone Pages preview in
`docs/development/publishing.md` is optional. The verified bundle includes the
snapshot to publish. Follow the runbook's **Prepare the public upload files**
section for the full inventory and durable retention. Check the retained files
before `mise run clean-builds`. A missing artifact or mismatch blocks progress.

## Phase 4: authorized publication

Report the immutable candidate version, full source SHA, peeled tag target
(if present), exact workflow run IDs/attempts, artifact names and digests,
checks passed, rendered notes, limitations, and any remaining blockers. Ask for
explicit maintainer authorization before creating a tag, a draft/public release, or
publishing any package. Obtain separate authorization for a registry. If
authorization is absent, stop with the verified candidate ready for an
authorized maintainer; do not create a draft as a “safe” step.

Before acting, refresh remote `main`, tag, draft and release state. For an
untagged candidate, recheck required checks and selected run attempts. A rerun
requires a fresh platform gate and bundle. If `main` moved, verify the new
candidate and obtain authorization for it. For an existing tag or draft, use
the recovery rules below. Verify the remote tag resolves to the tested SHA
before upload. Prefer an authorized draft. Compare every uploaded file with
the retained name and digest manifest before publishing. Use the bundle's
`RELEASE-NOTES.md` as the release body. Mark alpha, beta and RC as prereleases.
Do not rebuild, replace or attach unverified files. Use the same version, tag
and source revision for separately authorized registry publication.

## Phase 5: verify public state and record it

Use `gh release view vVERSION --json tagName,isDraft,isPrerelease,publishedAt,assets,url`
to check the public record. Verify the remote tag SHA and compare the public
downloads and checksums to the verified bundle. Where feasible, install from a
clean prefix with the explicit target version as described in the runbook,
check `malvado --version`, and run a minimal game. Report platform
limits and verify installer availability before advertising it.
Report actual availability for each separately authorized registry.

Only after public release and assets are verified, update the actual UTC date
and docs availability in `docs/changelog/publications.json` as the runbook
describes. Reuse an existing entry for the version. Reconcile the target's
version page and version index with the public status and actual evidence.
Update `docs/website/scripts/release.mjs` only after verifying the corresponding
installer and assets. Report unrelated historical mismatches separately.
Run `python3 tools/release_notes.py index`, `mise run test-docs`, and
`python3 tools/release_notes.py check --verify-tags`. Use a normal follow-up PR
if records need changes. Verify the Pages deployment, the live changelog and
versioned docs on `malvado.dev/docs/changelog/` and `malvado.dev/VERSION/docs/`,
and the installer links and downloads. Confirm that the next Unreleased draft
is ready and still contains later entries.

## Recovery and final report

On restart, inspect GitHub and the retained manifest before retrying anything.
Resume at the first incomplete step. Never move a tag or overwrite verified assets.

- **Untagged and no draft:** recheck current `main`. Changed source or notes
  require a new verified candidate.
- **Existing tag or draft, not public:** confirm the original SHA, authorization
  and evidence with the maintainer, especially if `main` advanced. Resume only
  for the original verified SHA if repository policy permits and the retained
  reports, manifest and files still match. Check any existing tag by its peeled
  SHA. Upload only missing files. If evidence expired and no verified copy
  exists, or the tag or draft conflicts, stop. Ask the maintainer to recover the
  original evidence or plan a separate release under a new version. Do not
  rebuild replacements or point the existing tag or draft at newer `main`.
- **Public:** verify or finish the original uploads with authorization, even
  if newer `main` is red. If only Pages failed, retry Pages with the same
  catalog entry and verified bundle.

Report progress using the outputs of each phase: (1) version, SHA and blockers;
(2) canonical notes; (3) PR, run IDs and durable artifact location; (4) tag and
release or authorization needed; (5) public assets, registry and Pages status,
with links. Give actual check results, limits and the next action.
Report completion only after publication and all required verification.
