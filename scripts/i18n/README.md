# The language layer's tools

English is the key: `tr(L"...")` gives the chosen language's text, or the English one (include/Lang.h).
The calls are not written by hand. `wrap.py` puts them in; its result is a commit of its own that is made
anew at every integration, never merged or picked. A new text is written as a plain wide literal; the
next run wraps it.

## At an integration

    python scripts/i18n/wrap.py <tree>             wraps, prints its counts
    python scripts/i18n/wrap.py <tree> --check     exit 1 when a run would change something

Then the proofs that nothing changed for English and that no key was wrapped:

    self-test: the same checks pass as before the wrapping (selftest_labels_diff.py)
    BEDROCK_LANG=pseudo <self-test>, then
    python scripts/i18n/pseudo_selftest.py <english log> <pseudo log> --known scripts/i18n/pseudo_known.tsv
    shot run before and after (WSL, BEDROCK_TEXT_CHECK=1), the old binary once more, then
    python scripts/i18n/shots_proof.py <before> <after> <before again> <out.md> <crops>
    BEDROCK_LANG=pseudo BEDROCK_TEXT_LIST=1 <shot run>, then
    python scripts/i18n/drawn.py pseudo <shots.log> <tree> <out.md>

## For a language

    python scripts/i18n/catalogue.py <tree> <english.tsv>    the list a translator gets
    python scripts/i18n/check.py <tree> lang/<code>.tsv      placeholders, spaces, unknown and missing texts
    python scripts/i18n/count.py <tree> [<table.tsv>]        the literals by class, file and travel

## The lists

- `never.tsv`: literals that are never wrapped, each with its reason.
- `tables.tsv`: static tables whose texts are drawn - TR_NOOP() in the table, tr() at each read.
- `pseudo_known.tsv`: self-test checks that hold a drawn text against its English wording.
