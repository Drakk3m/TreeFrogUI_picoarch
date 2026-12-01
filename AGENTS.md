# TreeFrogUI_picoarch - Agent Instructions

---

<!-- BEGIN R36SX-GIT-GOVERNANCE -->

# Mandatory Git Governance v1.0

These rules are mandatory for all developers and coding agents,
including Codex, working on:

- R36SX-Studio
- TreeFrogUI-Enhanced
- TreeFrogUI_picoarch

## GIT-01 - Permanent branch policy

- main is the only permanent branch.
- main is the canonical integration baseline.
- Never create permanent develop, stable or backup branches.
- Use tags for historical checkpoints and backups.
- All implementation branches are temporary.

Allowed temporary branch prefixes:

- feature/
- fix/
- refactor/
- hotfix/
- docs/
- chore/

## GIT-02 - Mandatory preflight

Before starting any iteration:

1. Inspect the current branch and working tree.
2. Fetch remote references and prune obsolete references.
3. Inspect remote branches and open pull requests.
4. Verify that local main matches origin/main.
5. Detect unpublished commits and unfinished work.
6. Report unexpected divergence or orphaned branches.
7. Confirm that the previous iteration is closed.

Never discard existing user changes to satisfy preflight.

Do not proceed when repository state is uncertain.

## GIT-03 - Work in progress limits

Each repository may have at most:

- One active implementation branch.
- One open implementation pull request.

Exceptions require explicit user authorization.

Cross-repository iterations are allowed when required by
the Studio, Enhanced and PicoArch integration contract.

Never start a new iteration from an unmerged feature branch.

Every new iteration must start from synchronized main.

## GIT-04 - Implementation lifecycle

Every iteration must follow this sequence:

1. Synchronize main.
2. Create a temporary branch from main.
3. Implement the agreed scope.
4. Execute relevant tests.
5. Update documentation.
6. Commit and push the temporary branch.
7. Create a pull request targeting main.
8. Obtain the required review and approval.
9. Merge the pull request.
10. Delete the merged remote branch.
11. Synchronize local main.
12. Safely clean up the local implementation branch.
13. Verify repository hygiene.
14. Report iteration completion.

Do not start the next iteration before completing this lifecycle.

## GIT-05 - Pull request requirements

Every pull request must contain:

- Iteration identifier.
- Scope and implementation summary.
- Changed components.
- Compatibility implications.
- Tests executed and their actual results.
- Failed and deferred tests.
- Known limitations.
- Remaining work.

Squash merge is preferred for ordinary iterations.

History-preserving merges are permitted when required.

Do not merge without the required approval.

## GIT-06 - Mandatory post-merge cleanup

A merged pull request is not a completed iteration.

After merging:

- Verify the PR is actually merged.
- Verify its changes are integrated into main.
- Delete its remote source branch.
- Fetch and prune remote-tracking references.
- Switch to main when safe.
- Synchronize main using fast-forward-only operations.
- Verify no unique local work will be lost.
- Safely delete the local implementation branch.
- Verify the final working tree is clean.

For squash merges, commit ancestry alone does not prove
whether all branch changes were integrated.

Use PR merge metadata and content verification before
deleting a squash-merged local branch.

Never delete a branch simply because its PR is closed.

Closed and merged pull requests are different states.

## GIT-07 - Definition of Done

An iteration is complete only when:

- The agreed implementation is complete.
- Required validation has passed or been explicitly deferred.
- Documentation is updated.
- Compatibility requirements are respected.
- The pull request is merged into main.
- The temporary remote branch is deleted.
- The local implementation branch is safely cleaned up.
- Local main and origin/main are synchronized.
- The working tree is clean.
- No unrelated open implementation PR remains.
- No abandoned merged branch remains.
- The backlog reflects the actual implementation status.

Deferred tests must never be reported as passed.

Repository integration does not imply production acceptance.

## GIT-08 - Prohibited operations

Without explicit user authorization, never:

- Force-push main.
- Rewrite shared history.
- Delete unmerged branches.
- Discard unpublished commits.
- Discard user working tree changes.
- Reset a repository destructively.
- Delete backup or release tags.
- Merge unrelated iterations together.
- Start work on stale branches.
- Bypass branch protection.
- Publish an unvalidated production release.

Never commit:

- Credentials or authentication tokens.
- Personal user profiles.
- Machine-specific agent settings.
- Unauthorized RetroAchievements definitions.
- Unnecessary generated binaries or build artifacts.

## GIT-09 - Repository hygiene

Expected repository state between iterations:

- One remote branch: main.
- Zero open implementation pull requests.
- Zero abandoned merged branches.
- Zero unresolved merge conflicts.
- Clean working tree.
- Local main synchronized with origin/main.

Unexpected branches must be investigated, not blindly deleted.

Use GitHub PR metadata when identifying merged branches,
especially when squash merging is enabled.

## GIT-10 - Cross-repository compatibility

Preserve the established architecture:

- Studio owns canonical library data in SQLite.
- Enhanced owns frontend presentation.
- PicoArch owns runtime execution and achievement evaluation.
- SD interoperability uses versioned contracts.

Never introduce incompatible contract changes silently.

Cross-repository changes must document affected repositories,
dependency order and integration acceptance requirements.

## GIT-11 - Iteration completion report

Every iteration must conclude with:

- Repository name.
- Iteration identifier.
- Pull request number and merge status.
- Final main commit SHA.
- Tests passed, failed and deferred.
- Remote branch cleanup status.
- Local branch cleanup status.
- Local and remote synchronization status.
- Remaining limitations.
- Next planned iteration.

If cleanup cannot be completed, report the iteration as:

MERGED - CLEANUP PENDING

Do not report it as COMPLETE.

## GIT-12 - Enforcement

These rules are operational requirements, not suggestions.

When a requested action conflicts with these rules,
report the conflict before proceeding.

An explicit user-authorized exception must be documented.

Never silently bypass the mandatory closing procedure.

<!-- END R36SX-GIT-GOVERNANCE -->
