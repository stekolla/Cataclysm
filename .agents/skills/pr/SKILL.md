---
name: pr
description: Create or update Cataclysm PRs with validated titles, terse bodies, related links, and reviewer-useful evidence.
compatibility: git, gh, conventional-prs
---

# PR

Use before `gh pr create`, `gh pr edit`, PR body edits, or PR title edits.

## Sources

- `.github/pull_request_template.md`
- <https://github.com/scarf005/conventional-prs>

## Title gate

- Must pass `conventional-prs --input '<title>'`.
- Use the smallest valid scope; do not invent scopes.
- Required scopes: ports → `port`; Lua API → `lua`; balance → `balance`; interface → `UI`.
- For `feat`/`fix`, describe the visible player/reviewer impact, not implementation details.

## Body gate

- Read the diff, PR template, and existing PR body before writing or editing.
- Search related issues/PRs. Also link known source PRs, commits, reports, or regressions even if search misses them.
- Keep the body terse. Include only reviewer-useful context.
- Purpose: state the bug/need and the relevant evidence. Paste the key log/screenshot/result snippet when it proves the issue.
- Solution: concise bullets for what changed.
- Testing: state what ran and the result, and note relevant checks that were not run. Include exact commands when the template requests them or they help reproduce the result.
- Preserve human content, artifacts, screenshots, checklist state, and generated artifact blocks when editing.
- Preserve the template's headings, comments, checklist items, and order. Replace placeholders with concrete details.

## Workflow

For an issue link, fetch the issue with `gh` and use `git gtr new <type>/<issue-id>/<slug>`
before starting work (`feat`, `fix`, `refactor`, `chore`, `build`, or `ci`).
Use atomic Conventional Commits; omit the body and footer unless critical.

1. Inspect the diff and current branch status.
2. Read the PR template and current PR body if editing.
3. Run targeted `gh search issues` / `gh search prs`; inspect known source PRs from context or `git log`.
4. Draft the title and run `conventional-prs --input '<title>'`.
5. Draft or patch the body using the body gate.
6. Use explicit title/body arguments or `--body-file`; do not rely on unchecked `--fill`.
7. Prefer ASD-STE100 Simplified Technical English. Track `gh pr checks` until done. Fix
   branch-owned failures; rerun or report transient failures with the failing job.

## Port an upstream change

Identify the upstream PR or commits and check whether this repository already implements the
behavior. Inspect dependencies before bringing anything over. Reuse the `upstream` remote for
Bright Nights and `dda` for Dark Days Ahead where configured. For a self-contained commit, use
`git cherry-pick -x <commit>` to preserve attribution; check parent order before choosing a
merge commit's mainline. Adapt incompatible changes, credit the source in the PR, and verify
the behavior with the [local test runner](../../../tests/README.md).

## Repairs

- `feat: rebalancing some rifles` → `feat(balance): nerf jam chance of m16 and m4`
- `fix: update vehicle cache invalidation` → `fix: update vehicle visibility after part changes`
- `fix: UI bug` → `fix(UI): prevent item repair menu from hiding refittable items`
- Testing command dump → `Added regression coverage for X; reproduced Y before the fix; confirmed Z after the fix.`
- Missing proof → include the one log line, screenshot, or before/after table that explains why the change exists.
