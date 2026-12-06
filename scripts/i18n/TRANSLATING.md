# Translating Bedrock - a draft guide

DRAFT for the owner's review; not linked from the README yet.

Bedrock's own texts can be shown in another language. A language is one text file, `<code>.tsv`, that
holds every English text with its translation. To translate you need a text editor that saves UTF-8 and
the English list; Bedrock itself shows you the result. To make the list yourself, or to check your file
before you send it, you need python 3 and Bedrock's source (sections 1 and 5).

## 1. Get the English list

The owner hands out the list of every text Bedrock looks up, with its rules at the top. lang/de.tsv in the
repository is such a list with a German translation in it (a draft, without the twelve lines of What's
New that thank a player by name): it shows the form, and a new language can start from it with the
German column emptied.

To make the list from the source (python 3; nothing is built):

    python3 scripts/i18n/trees.py <repository> <commit> <plain folder> <wrapped folder>
    python3 scripts/i18n/catalogue.py <wrapped folder> <somewhere>/english.tsv

The first command writes the commit twice, into two empty folders outside the repository: as it is, and
"wrapped", which is the form the list is read from. (It runs `wrap.py` for you. `wrap.py` rewrites every
source file of the folder it is given, so never run it on the repository itself.) Each text in the list has
a comment above it that names the files and functions it is drawn by - search the source for the words to
see where it appears.

## 2. Name your file

Save a copy as `<code>.tsv`: `de.tsv`, `fr.tsv`, `pt-BR.tsv`, `zh-CN.tsv`, `ja.tsv`, `ko.tsv`.

- The code is the file's name: letters, digits, `-` and `_` only, at most 24 signs. A region may be
  written `zh-CN` or `zh_CN`; Bedrock reads both.
- The ending is `.tsv` in small letters, and the name is written exactly as the code you choose later
  (`de.tsv`, not `DE.tsv` or `de.TSV`).
- Not `en.tsv`: Settings would show a second "English". Not `pseudo.tsv` (a test language of Bedrock's
  own), and not the name of a Windows device (`con`, `nul`, `aux`, `prn`, `com1` ..., `lpt1` ...).
- Do not leave the list itself in a `lang` folder under a name like `english.tsv`: Bedrock would offer it
  as a language called "english".

## 3. The file's rules

- UTF-8, with or without a BOM. Line ends LF or CRLF. At most 4 MB and 20,000 texts - the list has about
  2,000; a larger file is not read, and texts after the 20,000th are not either.
- One text per line: the English text, a TAB, the translation. Lines that start with `#` are comments;
  empty lines are skipped. (A text that itself starts with `#` is written `\u0023` at its start.)
- With three columns the first is a note and is not read (a table of the form `area<TAB>english<TAB>
  translation` loads as it is).
- The English column must stay exactly as it is, byte for byte: it is how Bedrock finds the text. A line
  whose English Bedrock does not know is simply never used.
- An empty translation, or no line at all: the text stays English.
- A text given twice: the first line counts.
- A translation of more than 4096 signs is not used.
- A comment `# Translated by: <your name>` before the first text puts your name in Settings, under the
  languages.
- Written inside a text: `\n` a line break, `\t` a tab, `\\` a backslash, `\s` a space at the very start
  or end of a text, `\uXXXX` a character by its number.
- Spaces at the ends matter. Many texts are pieces that Bedrock joins: `\s ·  grade\s` is put between two
  other words. Keep every `\s`, separator (`·`, `-`, `:`) and double space where the English has it, and
  translate only the words.
- Placeholders stay exactly as written, as many and in the same order: `%d`, `%ls`, `%s`, `%.0f`, `%+.2f`,
  `%lld`, and `%%` for a percent sign. A translation whose placeholders differ in anything - kind, order,
  digits, a flag - is not used: that text stays English. Bedrock prints each number as the English text
  does - write no digit of your own beside a placeholder (`%d` written `1%d` would show 15 for 5).
- A text with `%` placeholders has a fixed room in Bedrock. Keep its translation near the English
  length: one that does not fit is shown in English, whole, so that no number is cut.
- `{0}`, `{1}`, `{2}` ... are slots for words or numbers Bedrock puts in. They may move anywhere in the
  sentence, to suit the word order, but each of the English text's slots must be there, none added:
  "{0} of a {1} rock" may become "{0} in einem {1}-Gestein". A translation that drops or adds one is
  not used either.
- Where English has a singular and a plural ("1 contract" and "{0} contracts", "%d slot" and
  "%d slots"), they are two texts: translate each as a whole. The first is shown for 1, the second for
  every other number. A language with more than two forms (Polish, Czech, Russian, Ukrainian ...) writes
  in the second text the form for many, or a wording that needs no form ("contracts: {0}"), and tells the
  owner.
- A text Bedrock shows in capitals is written in capitals. Most such texts are capitals in the list
  already; a few are raised by Bedrock as it draws them (the Ore Finder's headings, `\soutposts  ·`), and
  there Bedrock may leave "ä", "é", "ß" or a Cyrillic letter small.
- A word order that needs `%` placeholders in another order cannot be written. Leave such a text English
  and tell the owner which one it is.
- Bedrock tells you nothing about a line it does not use: the text just stays English. `check.py`
  (section 5) lists every such line.

## 4. What not to translate

- Names from the game: ores, ships, places (Stanton, Pyro, Nyx, moons, stations), items, manufacturers,
  missions - the game is English, and players match what Bedrock shows against it. Most of them are not
  in the list; the few that are (a ship's name such as "Argo MOLE") stay empty.
- Bedrock, UEX, Discord, Game.log, file names, units (SCU, aUEC, m), keys like `Ctrl`.
- Texts that are not in the list stay English for now, whatever your file says: the words "planet",
  "moon", "caves" in the Ore Finder's cards, blueprint type names, the names Bedrock gives new note
  folders ("Mining", "Crafting").
- The commodity terminal's stock words (OUT OF STOCK ... MAX INVENTORY) are the game terminal's own, as
  BUY and SELL: leave them empty while the game itself is English.
- The What's New history may stay English.

## 5. Try your file, and check it

1. Close Bedrock. (It reads the list of languages once, as it starts, and writes `region_config.txt`
   anew every time it closes.)
2. Put the file into the `lang` folder of Bedrock's data folder (make the folder):
   - Windows: `%LOCALAPPDATA%\Bedrock\lang\`
   - Linux: `$XDG_DATA_HOME/bedrock/lang/` where that variable is set, else `~/.local/share/bedrock/lang/`
   - a portable install (a file `portable.txt` lies beside the program): the program's own folder,
     `lang\` beside `Bedrock.exe`.

   A file there is read on its own, before the one Bedrock ships: what yours lacks shows English, not
   the shipped translation.
3. Start Bedrock and choose the language in Settings: the General page has a card LANGUAGE when a
   language file was there at the start. The choice takes effect the next time Bedrock starts. (Or, with
   Bedrock closed, put `language=<code>` into `region_config.txt` in the data folder.)
4. Start Bedrock again and look through the windows. A text too long for its place is cut with "..." or
   runs into its neighbour: shorten it.

Check the file before you send it (python 3 and the wrapped folder of section 1):

    python3 scripts/i18n/check.py <wrapped folder> <code>.tsv --list report.txt

It counts the texts that have a translation Bedrock uses and those that stay English, and lists as a
FAULT every line Bedrock would not use (placeholders or {n} slots not the same, a line without a tab), as
LOOK the spaces at the ends that differ from the English, and the texts the code does not have (reworded
since the list was made).

Developers can also run the self-test and the picture run with the language: `BEDROCK_LANG=<code>`
(developer builds, see scripts/i18n/README.md); the text check then reports cut, overlapping and split
texts per window.

## 6. Chinese, Japanese, Korean

Lines in these languages are broken between characters (not before a closing mark like 。，」 nor after
an opening one like 「（); Korean too, between any two syllables. Bedrock picks a face for the language's
own letters where Windows has one (Microsoft YaHei UI, Microsoft JhengHei UI, Yu Gothic UI, Malgun
Gothic); figures stay in Bahnschrift.

## 7. Send it

Send the file to the owner. Say which release's list it was made from.
