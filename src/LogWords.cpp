// The words of Game.log in the languages the game was played in: the phrases of
// its notifications and the blueprints' names, learnt from its language files.
#include "LogWords.h"

#include "BlueprintLibrary.h"
#include "CraftingData.h"
#include "GameFiles.h"
#include "GameTexts.h"
#include "LanguageFile.h"
#include "TextTools.h"
#include "WholeFile.h"

#include <algorithm>
#include <unordered_map>

namespace SCMiner {
namespace {

const LogWords::Phrases& englishPhrases() {
    static const LogWords::Phrases phrases = {"Received Blueprint:", "Contract Accepted:", "Contract Complete:",
                                              "Contract Failed:"};
    return phrases;
}

// The game's text keys of the four, as LanguageFile::bareKey has them
constexpr const char* KEYS[LogWords::NOTES] = {
    "crafting_hud_notification_received_blueprint", "mobiglas_ui_missionevent_activated",
    "mobiglas_ui_missionevent_complete", "mobiglas_ui_missionevent_fail"};

// A component's name without the prefix Bedrock puts before it in the game
// ("Mil/1/D Tundra", GameTexts.h)
std::string withoutPrefix(const std::string& name) {
    for (const char* one : {"Civ/", "Cmp/", "Ind/", "Mil/", "Sth/"}) {
        const size_t blank = name.find(' ');
        if (name.compare(0, 4, one) == 0 && (blank == 7 || blank == 8)) return name.substr(blank + 1);
    }
    return name;
}

// A name the way the log and the file agree on it, whoever has marked it:
// without colours, a [BP] and Bedrock's prefix
std::string plainName(std::string_view name) {
    std::string plain = LanguageFile::withoutMarkup(std::string(name));
    for (size_t at; (at = plain.find("[BP]")) != std::string::npos;) plain.erase(at, 4);
    return withoutPrefix(LanguageFile::trimmed(std::move(plain)));
}

// "Bauplan erhalten:" of "Bauplan erhalten: %s", with the colours a pack may
// put round it ("<EM4>Received Blueprint: %s [BP]</EM4>") taken off. Empty
// where words follow the name, which nothing would part from it, and where no
// colon ends the phrase: a "Plan" would be how any notification may begin.
std::string phraseOf(std::string_view text) {
    const size_t name = text.find("%s");
    if (name == std::string_view::npos || !plainName(text.substr(name + 2)).empty()) return std::string();
    const std::string phrase = plainName(text.substr(0, name));
    const bool colon = TextTools::endsWith(phrase, ":") || TextTools::endsWith(phrase, "\xEF\xBC\x9A");   // or the wide one
    return colon ? phrase : std::string();
}

LogWords::Phrases phrasesOf(const std::string& file) {
    LogWords::Phrases phrases;
    LanguageFile::Line line;
    for (size_t at = LanguageFile::afterBom(file); LanguageFile::nextLine(file, at, line);) {
        if (line.key.empty()) continue;
        const std::string key = LanguageFile::bareKey(line.key);
        for (int n = 0; n < LogWords::NOTES; n++) {
            if (key == KEYS[n]) phrases[n] = phraseOf(line.value);
        }
    }
    return phrases;
}

// The blueprints' names in a language file, each with the English one the
// game's own text has under the same text key
std::map<std::string, std::string> namesOf(const std::string& file, const std::string& english) {
    std::unordered_map<std::string, const char*> blueprints;
    // (the first row of a name, as in the library's index)
    for (const CraftBlueprint& b : CRAFT_BLUEPRINTS) blueprints.emplace(BlueprintLibrary::normalise(b.name), b.name);
    std::unordered_map<std::string, const char*> byKey;
    LanguageFile::Line line;
    for (size_t at = LanguageFile::afterBom(english); LanguageFile::nextLine(english, at, line);) {
        if (line.key.empty()) continue;
        const auto blueprint = blueprints.find(BlueprintLibrary::normalise(std::string(line.value)));
        if (blueprint != blueprints.end()) byKey.emplace(LanguageFile::bareKey(line.key), blueprint->second);
    }
    std::map<std::string, std::string> names;
    for (size_t at = LanguageFile::afterBom(file); LanguageFile::nextLine(file, at, line);) {
        const auto blueprint = line.key.empty() ? byKey.end() : byKey.find(LanguageFile::bareKey(line.key));
        if (blueprint == byKey.end()) continue;
        const std::string name = plainName(line.value);
        if (name.empty()) continue;
        const auto [known, isNew] = names.emplace(name, blueprint->second);
        if (!isNew && known->second != blueprint->second) known->second.clear();
    }
    return names;
}

// A file's size and time, as one text; empty where it is gone
std::string stampOf(const std::filesystem::path& file) {
    std::error_code ec, noTime;
    const auto size = std::filesystem::file_size(file, ec);
    const auto time = std::filesystem::last_write_time(file, noTime);
    if (ec || noTime) return std::string();
    return std::to_string(size) + " " + std::to_string((long long)time.time_since_epoch().count());
}

std::string joined(const LogWords::Phrases& phrases) {
    std::string text;
    for (const std::string& phrase : phrases) text += (text.empty() ? "" : " | ") + phrase;
    return text;
}

}  // namespace

LogWords::LogWords() {
    // The German ones are those of the pack most players take, and of an older
    // one that has no text for a blueprint received (23 Dec 2026)
    const Phrases german = {"Bauplan erhalten:", "Auftrag angenommen:", "Auftrag abgeschlossen:",
                            "Auftrag fehlgeschlagen:"};
    const Phrases older = {"", "Vertrag Akzeptiert:", "Vertrag abgeschlossen:", "Vertrag gescheitert:"};
    for (const Phrases& phrases : {englishPhrases(), german, older}) languages_.push_back(Language{phrases, {}, false});
}

const LogWords& LogWords::builtIn() {
    static const LogWords words;
    return words;
}

bool LogWords::hear(std::string_view line, Heard& heard) const {
    static constexpr std::string_view ADDED = "<SHUDEvent_OnNotification> Added notification \"";
    size_t at = line.find(ADDED);
    if (at == std::string_view::npos) return false;
    at += ADDED.size();
    // a pack may colour the words: "<EM4>Received Blueprint: %s [BP]</EM4>"
    while (line.compare(at, 3, "<EM") == 0) {
        const size_t end = line.find('>', at);
        if (end == std::string_view::npos) return false;
        at = end + 1;
    }
    for (const Language& language : languages_) {
        for (int n = 0; n < NOTES; n++) {
            const std::string& phrase = language.phrases[n];
            if (phrase.empty() || line.compare(at, phrase.size(), phrase) != 0) continue;
            heard = Heard{(Note)n, at + phrase.size(), &language};
            return true;
        }
    }
    return false;
}

std::string LogWords::inEnglish(const Heard& heard, const std::string& name) {
    const auto found = heard.language->names.find(plainName(name));
    return found == heard.language->names.end() || found->second.empty() ? name : found->second;
}

std::string LogWords::inEnglish(const std::string& name) const {
    for (const Language& language : languages_) {
        const std::string english = inEnglish(Heard{RECEIVED, 0, &language}, name);
        if (english != name) return english;
    }
    return name;
}

std::set<std::string> LogWords::learntPhrases() const {
    std::set<std::string> all;
    for (const Language& language : languages_) {
        if (language.learnt) all.insert(joined(language.phrases));
    }
    return all;
}

LogWords::Language LogWords::of(const std::string& file, const std::string& english) {
    Language language{phrasesOf(file), {}, true};
    if (!language.phrases[RECEIVED].empty()) language.names = namesOf(file, english);
    return language;
}

LogWords::Learnt LogWords::look(const std::filesystem::path& channel, const std::map<std::string, std::string>& known) {
    Learnt learnt;
    std::string english;
    // (a pack's copy before the file in its place, which is the newer where they differ)
    for (const std::string name : {std::string("global.ini") + GameTexts::SAVED_PACK, std::string("global.ini")}) {
        for (const auto& file : GameTexts::spellings(channel, {"data", "Localization", "*", name})) {
            const std::string path = GameFiles::textOf(file), stamp = stampOf(file);
            const auto before = known.find(path);
            std::string text;
            if ((before != known.end() && before->second == stamp) || !WholeFile::read(file, text)) continue;
            const Phrases phrases = phrasesOf(text);
            if (phrases != englishPhrases() && phrases != Phrases{}) {
                // (without the game's text, while a patch writes the archive
                // say, the file is left for the next look)
                if (english.empty() && !GameTexts::englishText(channel, english)) continue;
                learnt.languages.push_back(of(text, english));
            }
            learnt.files[path] = stamp;
        }
    }
    return learnt;
}

void LogWords::add(const Language& language) {
    auto known = std::find_if(languages_.begin(), languages_.end(),
                              [&](const Language& one) { return one.phrases == language.phrases; });
    if (known == languages_.end()) known = languages_.insert(languages_.end(), Language{language.phrases, {}, false});
    known->learnt = known->learnt || language.learnt;
    for (const auto& [name, english] : language.names) known->names[name] = english;
}

bool LogWords::take(const Learnt& learnt) {
    for (const auto& [path, stamp] : learnt.files) files_[path] = stamp;
    for (const Language& language : learnt.languages) add(language);
    return !learnt.files.empty();
}

void LogWords::load(const std::filesystem::path& file) {
    std::string text;
    if (!WholeFile::read(file, text)) return;
    Learnt kept;
    for (const std::string& line : TextTools::split(text, '\n')) {
        std::vector<std::string> f = TextTools::split(line, '\t');
        const std::string kind = f.empty() ? std::string() : f[0];
        f.resize(1 + NOTES);   // (an empty field at the end of a line is not in it)
        if (kind == "file") {
            kept.files[f[2]] = f[1];
        } else if (kind == "words") {
            kept.languages.push_back(Language{{f[1], f[2], f[3], f[4]}, {}, true});
        } else if (kind == "name" && !kept.languages.empty()) {
            kept.languages.back().names[f[1]] = f[2];
        }
    }
    take(kept);
}

bool LogWords::save(const std::filesystem::path& file) const {
    std::string text = "# Bedrock - what the game's log calls blueprints and contracts in the languages it was played in.\n"
                       "# Read out of the game's language files, and again when they change.\n";
    for (const auto& [path, stamp] : files_) text += "file\t" + stamp + "\t" + path + "\n";
    for (const Language& language : languages_) {
        if (!language.learnt) continue;
        text += "words";
        for (const std::string& phrase : language.phrases) text += "\t" + phrase;
        text += "\n";
        for (const auto& [name, english] : language.names) text += "name\t" + name + "\t" + english + "\n";
    }
    return WholeFile::replace(file, text);
}

}  // namespace SCMiner
