# Updating documentation

Edit the relevant Markdown file. Keep links to other documentation relative and include the
`.md` extension.

Use standard Markdown and fenced code blocks. Keep screenshots and diagrams in the repository next
to the page that uses them. Avoid site-specific front matter, HTML widgets, and links that depend on
site URL routing.

## Before editing

Read the page that owns the subject and check the relevant game content, code, or data. For a
new page or substantial rewrite, state the intended reader and the question the page will
answer before making the first edit. If several pages are in scope, give each a distinct
question. Use that comparison to decide whether to update an existing page, split the
material, or leave it out. A correction confined to one passage does not need a separate plan.

## Draft

Lead with the answer. Give the reader facts, decisions, or examples they can use. Put audit
findings and migration history in the change description, not in the finished page. Do not
add related-reading lists or link to neighboring pages merely because they exist. A link
should take the reader to a required next step or to evidence for a specific claim.

In design docs, distinguish what the game shows, what an in-world source claims, and what the
design calls for. For example, a containment procedure in a lab record supports writing a local
response to that anomaly. It does not show that the procedure works or that it applies to all
portals. Keep open questions only when the answer would change what someone writes or builds.

## Before handing it back

Review the changed text as the intended reader, including new files that are not in the Git diff.
For each new page or rewritten section, locate the answer to its question. If the answer is
missing, buried, or repeated from another page, revise or cut the section. Remove boilerplate
headings, inventories, speculative lists, and links that do not serve the reader.

Trace consequential claims to their source and verify new links. If a source is only a character
account or a proposal, narrow or qualify the claim. Then run the applicable formatting check.
When moving or adding a developer guide, check that its task can still be found from the
[developer index](../index.md). Search the repository for the old path after a move.
Formatting checks do not replace this review. In the handoff for a substantial change, give
one concrete result of the review, such as a claim you verified or a section you cut, rather
than just saying the docs were reviewed.

## License

- By contributing to Markdown files, you agree to license your contributions under
  [CC-BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0/), the same license as the game.
