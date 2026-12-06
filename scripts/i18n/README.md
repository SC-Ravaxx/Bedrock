# The language layer's tools

English is the key: `tr(L"...")` gives the chosen language's text, or the English one (include/Lang.h).
The calls are not written by hand. `wrap.py` puts them in; its result is a commit of its own that is made
anew at every integration, never merged or picked. A new text is written as a plain wide literal; the
next run wraps it.

## At an integration

    python scripts/i18n/wrap.py <tree>             wraps, prints its counts
    python scripts/i18n/wrap.py <tree> --check     exit 1 when a run would change something

Then the proofs that nothing changed for English and that no key was wrapped (on Linux:
`linux_runs.sh`, its head lists the steps; a machine for it: `linux_setup.sh`; NOTES.md has the whole
run under "This machine"):

    python3 scripts/i18n/trees.py <repo> <commit> <plain dir> <wrapped dir>    the commit, and it wrapped,
                                                       outside the repository, updated file by file
    self-test of both:    python3 scripts/i18n/selftest_labels.py <log plain> <log wrapped>   (exit 0: same checks)
    BEDROCK_LANG=pseudo <self-test of the wrapped build>, then
    python3 scripts/i18n/pseudo_selftest.py <english log> <pseudo log> --known scripts/i18n/pseudo_known.tsv
    shot runs before (twice) and after, BEDROCK_TEXT_CHECK=1 BEDROCK_TEXT_LIST=1, at 100 and 125 %, then
    python3 scripts/i18n/shots_proof.py <before> <after> <before again> <out.md> <crops>
    python3 scripts/i18n/text_proof.py <before.log> <after.log> <out.md>   (and before against before again:
                                                       what differs there is the run's own noise)
    BEDROCK_LANG=pseudo BEDROCK_TEXT_LIST=1 <shot run>, then
    python3 scripts/i18n/drawn.py pseudo <shots.log> <wrapped tree> <out.md>

## For a language

    python scripts/i18n/catalogue.py <tree> <english.tsv>    the list a translator gets
    python scripts/i18n/check.py <tree> lang/<code>.tsv      placeholders, spaces, unknown and missing texts
    python scripts/i18n/count.py <tree> [<table.tsv>]        the literals by class, file and travel

## The lists

- `never.tsv`: literals that are never wrapped, each with its reason.
- `tables.tsv`: static tables whose texts are drawn - TR_NOOP() in the table, tr() at each read.
- `pseudo_known.tsv`: self-test checks that hold a drawn text against its English wording.
- `screen_5120x1440.json`, `slowclock.c`: the shot runs' offscreen screen and steady clock (linux_runs.sh).
