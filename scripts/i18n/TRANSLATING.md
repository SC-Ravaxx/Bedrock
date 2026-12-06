# Translating Bedrock - a draft guide

DRAFT for the owner's review; not linked from the README yet.

Bedrock's own texts can be shown in another language. A language is one text file, `<code>.tsv`, that
holds every English text with its translation. You need no build and no programming: a text editor that
saves UTF-8 is enough, and Bedrock itself shows you the result.

## 1. Get the English list

The list of every text Bedrock looks up comes from the source, with its rules at the top:

    python3 scripts/i18n/catalogue.py <the source folder, wrapped> english.tsv

(`<the source folder, wrapped>` is the source after `scripts/i18n/wrap.py` has run on it; the owner
hands out the list with each release, so most translators never run this.) Each text has a comment above
it that names the files and functions it is drawn by - search the source for the words to see where it
appears.

lang/de.tsv in the repository is such a list with a German translation in it (a draft): it shows the
form, and a new language can start from it with the German column emptied.

Save a copy as `<code>.tsv`: `de.tsv`, `fr.tsv`, `zh-CN.tsv`, `pt-BR.tsv`. The code is the file's name:
letters, digits, `-` and `_` only.

## 2. The file's rules

- UTF-8, with or without a BOM. Line ends LF or CRLF.
- One text per line: the English text, a TAB, the translation. Lines that start with `#` are comments;
  empty lines are skipped. (A text that itself starts with `#` is written `\u0023` at its start.)
- With three columns the first is a note and is not read (a table of the form `area<TAB>english<TAB>
  translation` loads as it is).
- The English column must stay exactly as it is, byte for byte: it is how Bedrock finds the text. A line
  whose English Bedrock does not know is simply never used.
- An empty translation, or no line at all: the text stays English.
- A text given twice: the first line counts.
- Written inside a text: `\n` a line break, `\t` a tab, `\\` a backslash, `\s` a space at the very start
  or end of a text, `\uXXXX` a character by its number.
- Spaces at the ends matter. Many texts are pieces that Bedrock joins: `\s ·  grade\s` is put between two
  other words. Keep every `\s`, separator (`·`, `-`, `:`) and double space where the English has it, and
  translate only the words.
- Placeholders stay exactly as written, as many and in the same order: `%d`, `%ls`, `%s`, `%.0f`, `%+.2f`,
  `%lld`, and `%%` for a percent sign. A translation whose placeholders differ in anything - kind, order,
  digits, a flag - is not used: that text stays English. (So a number on screen always keeps its digits.)
- `{0}`, `{1}`, `{2}` ... are slots for words or numbers Bedrock puts in. They may move anywhere in the
  sentence, to suit the word order, but each of the English text's slots must be there, none added:
  "{0} of a {1} rock" may become "{0} in einem {1}-Gestein". A translation that drops or adds one is
  not used either.
- Where English has a singular and a plural ("1 contract" and "{0} contracts", "%d slot" and
  "%d slots"), they are two texts: translate each as a whole.
- A word order that needs `%` placeholders in another order cannot be written. Leave such a text English
  and tell the owner which one it is.

## 3. What not to translate

- Names from the game: ores, ships, places (Stanton, Pyro, Nyx, moons, stations), items, manufacturers,
  missions - the game is English, and players match what Bedrock shows against it. These are not in the
  list anyway.
- Bedrock, UEX, Discord, Game.log, file names, units (SCU, aUEC, m), keys like `Ctrl`.
- Texts that are not in the list: some of the app's texts are not reached yet (the Wallet's lines, a few
  status lines); they stay English for now.
- The What's New history may stay English.

## 4. Try your file

1. Put it into the `lang` folder of Bedrock's data folder - on Windows `%LOCALAPPDATA%\Bedrock\lang\`,
   on Linux `~/.local/share/bedrock/lang/` (make the folder). A file there is read on its own, before
   the one Bedrock ships: what yours lacks shows English, not the shipped translation.
2. Choose the language in Settings: the General page has a card LANGUAGE once there is a language file.
   The choice takes effect the next time Bedrock starts. (Or put `language=<code>` into
   `region_config.txt` in the data folder.)
3. Look through the windows. A text too long for its place is cut with "..." or runs into its neighbour:
   shorten it.

Check the file before you send it:

    python3 scripts/i18n/check.py <the source folder, wrapped> <code>.tsv

It lists faults (placeholders or {n} slots not the same, a line without a tab), spaces at the ends that differ from
the English, texts the code does not have (reworded since the list was made), and how many stay English.

Developers can also run the self-test and the picture run with the language: `BEDROCK_LANG=<code>`
(developer builds, see scripts/i18n/README.md); the text check then reports cut, overlapping and split
texts per window.

## 5. Chinese, Japanese, Korean

Lines in these languages are broken between characters (not before a closing mark like 。，」 nor after
an opening one like 「（). Bedrock picks a face for the language's own letters where Windows has one
(Microsoft YaHei UI, Microsoft JhengHei UI, Yu Gothic UI, Malgun Gothic); figures stay in Bahnschrift.

## 6. Send it

Send the file to the owner. Say which release's list it was made from.
