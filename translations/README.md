# Translate Bedrock

Bedrock's own texts can be shown in another language. A language is one text file: on each line the
English text, a TAB, and its translation. Bedrock ships German and Simplified Chinese
([lang/](../lang)); to add your language:

1. Get [template.tsv](template.tsv): open it, then *Download raw file*. It holds every text of
   Bedrock 3.1 with an empty place for the translation.
2. Save it as `<code>.tsv`, UTF-8, with the code of your language: `fr.tsv`, `es.tsv`, `pt-BR.tsv`,
   `ja.tsv` (letters, digits, `-` and `_`).
3. Write your translation after the TAB on each line, and keep the English part exactly as it is.
   A line you leave empty stays English, so a file that is half done already works. The rules
   (`\s`, `%d`, `{0}` and what stays English) are at the top of the file. Your name after
   `# Translated by:` shows in Bedrock's Settings beside the language.
4. Close Bedrock and put the file into the `lang` folder of Bedrock's data folder (make the `lang`
   folder if it isn't there):
   - Windows: `%LOCALAPPDATA%\Bedrock\lang\`
   - Linux: `~/.local/share/bedrock/lang/` (`$XDG_DATA_HOME/bedrock/lang/` where that is set)
   - portable (a file `portable.txt` beside the program): `lang\` beside `Bedrock.exe`
5. Start Bedrock, choose your language under Settings › General › LANGUAGE, and start Bedrock again:
   a language applies from the next start. Look through the windows - a text too long for its place
   is cut off or runs into the next one: shorten it.
6. Send the file as a pull request on GitHub that adds it as `lang/<code>.tsv`: fork Bedrock, add
   the file to your fork's `lang` folder (*Add file › Upload files*), and open the pull request
   ([GitHub's help](https://docs.github.com/en/pull-requests/how-tos/create-pull-requests/creating-a-pull-request-from-a-fork)).
   Say which version of Bedrock you translated.

Settings names a language in its own words (Deutsch, Français, 日本語). A language missing from
Bedrock's list of names shows there as its code (`sv`): say its name in the pull request.

Bedrock reads a file in the data folder on its own, before the one it ships. To improve German or
Chinese, start from [lang/de.tsv](../lang/de.tsv) or [lang/zh-CN.tsv](../lang/zh-CN.tsv) instead,
under the same name.
