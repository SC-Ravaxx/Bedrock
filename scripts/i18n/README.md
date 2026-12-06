# The language layer's tools

English is the key: `tr(L"...")` gives the chosen language's text, or the English one (include/Lang.h).
The calls are not written by hand. `wrap.py` puts them in; its result is a commit of its own that is made
anew at every integration, never merged or picked. A new text is written as a plain wide literal; the
next run wraps it.

What IS written by hand, because wrap.py handles wide literals only (include/Lang.h, src/gui/GuiInternal.h):

- `TR_NOOP("...")` round a narrow text where it is made, and `shownW(text)` in place of `toW(text)` where
  it is drawn: whatever compares, writes or sends the text keeps the English, the screen gets the
  language. The literal is plain ASCII and one piece; wrap.py and catalogue.py end with its file and line
  when it is not. Which narrow texts are marked and which are not: narrow_places.md.
- `englishNote(TR_NOOP("Cannot write to {0}"), {path})` for a narrow note put together round values: it
  gives the bytes the pieces gave (whatever compares, writes or sends the note keeps them) and remembers
  the note's sentence and values, so that `shownW` looks up the whole sentence and fills it in, a value
  that is a note of its own too; notes in a row with "  ·  " between them are looked up one by one.
  A narrow text read back from a file is not remembered: there the drawing place has to know its kinds
  (WalletPage.cpp walletWhatW). `groupNameW` draws an ore's name as it is and looks up the app's own
  words that stand among the ores.
- `fill(L"{0} contracts from {1} outfits", {a, b})` for a sentence whose parts another language puts in
  another order, and two whole texts where a plural differs ("1 contract", "{0} contracts"). wrap.py makes
  it `fill(tr(L"..."), ...)`.
- `printInto(buffer, count, format, ...)` in place of swprintf wherever the format or a value may come
  from a language file: a translation that does not fit is printed again in English, so no number is cut.
- `dialogFilter({{words, pattern}, ...})` for a file dialog's filter: the words are looked up, the
  patterns never.

## At an integration

    python scripts/i18n/wrap.py <tree>             wraps, prints its counts
    python scripts/i18n/wrap.py <tree> --check     exit 1 when a run would change something

wrap.py rewrites the tree it is given. For a proof, work on two exports outside the repository:

    python3 scripts/i18n/trees.py <repo> <commit> <plain dir> <wrapped dir>    the commit, and it wrapped,
                                                       updated file by file; prints all wrap.py says; takes
                                                       only an empty folder or an earlier export

Then the proofs that nothing changed for English and that no key was wrapped (on Linux:
`linux_runs.sh`, its head lists the steps; a machine for it: `linux_setup.sh`; NOTES.md has the whole
run under "This machine"):

    self-test of both:    python3 scripts/i18n/selftest_labels.py <log plain> <log wrapped>
                          exit 0: both logs pass and fail the same checks, each as often; exit 1 otherwise,
                          and for a log without a check
    BEDROCK_LANG=pseudo <self-test of the wrapped build>, then
    python3 scripts/i18n/pseudo_selftest.py <english log> <pseudo log> --known scripts/i18n/pseudo_known.tsv
                          exit 1: a check fails that no list knows, a log holds no check, the two runs
                          differ in their number of checks, or the English run fails one
    shot runs before (twice) and after, BEDROCK_TEXT_CHECK=1 BEDROCK_TEXT_LIST=1, at 100 and 125 %, then
    python3 scripts/i18n/shots_proof.py <before> <after> <before again> <out.md> <crops>
    python3 scripts/i18n/text_proof.py <before.log> <after.log> <out.md>   (and before against before again:
                                                       what differs there is the run's own noise)
    BEDROCK_LANG=pseudo BEDROCK_TEXT_LIST=1 <shot run>, then
    python3 scripts/i18n/drawn.py pseudo <shots.log> <wrapped tree> <out.md>

## For a language

    python scripts/i18n/catalogue.py <wrapped tree> <english.tsv>   the list a translator gets
    python scripts/i18n/check.py <wrapped tree> lang/<code>.tsv [--list <report.txt>]
                                                       the file as Bedrock reads it: which lines it would
                                                       not use, spaces, unknown and missing texts
    python scripts/i18n/count.py <tree> [<table.tsv>]        the literals by class, file and travel

`BEDROCK_LANG=<code>` makes a developer build (BEDROCK_DEV_TOOLS) start in that language, self-test and
shot run included: lang/<code>.tsv from the data folder or from beside the program (linux_runs.sh:
`lang:<file>:<code>`, then `set:BEDROCK_LANG=<code>`). `pseudo` needs no file. A release build does not
read the variable; there the language is the one chosen in Settings.

    python3 scripts/i18n/window_report.py <english shots.log> <language shots.log> [<out.md>]
                                                       the text check's findings per window, the language
                                                       against English; exit 1 when the runs' pictures differ
    python3 scripts/i18n/test_langs.py <catalogue.tsv> <out dir>
                                                       long.tsv and hostile.tsv: two test languages that
                                                       show no language file can harm the app; run as
                                                       BEDROCK_LANG=long and =hostile, the self-test held
                                                       with pseudo_selftest.py ... --known pseudo_known.tsv
                                                       --known long_known.tsv

## The lists

- `never.tsv`: literals that are never wrapped, each with its reason.
- `tables.tsv`: static tables whose texts are drawn - TR_NOOP() in the table, tr() at each read.
- `pseudo_known.tsv`: self-test checks that hold a drawn text against its English wording.
- `long_known.tsv`: self-test checks that fail only with texts three times as long (they measure a text
  in a given room).
- `screen_5120x1440.json`, `slowclock.c`: the shot runs' offscreen screen and steady clock (linux_runs.sh).

## The documents

- `NOTES.md`: what was done and proven, round by round, numbers first; what is the owner's to decide.
- `TRANSLATING.md`: the guide for a translator (a draft).
- `narrow_places.md`: every narrow text of the app that is drawn, by file and line - which of them a
  language reaches and which stay English.

Not for an integration: `texts.py` and `cpplex.py` (the rules and the lexer the tools share),
`eol_test.py` (wrap.py keeps each file's line ends), `frames_probe.py` (puts a frame-time probe into a tree
for a measurement and takes it out again; the probe itself is never committed).
