#pragma once
#include <array>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace SCMiner {

// What Star Citizen's Game.log calls the things Bedrock reads out of it, in
// the languages the game has been played in. The log carries the player's
// notifications as they were shown - "Received Blueprint: Tundra" -, so a game
// with a translation writes them in that one's words. Each stands in its
// global.ini under a text key of the game: the notification, and the names of
// the blueprints, which lead back to the game's English ones that way.
//
// The phrases of English and German are built in. Every other's, and the
// names, are learnt from the language files below the game's
// data\Localization - packs, Bedrock's own, the copies beside them - and kept
// in log_words.tsv in Bedrock's data folder: a player changes the language or
// the pack, and his older logs stay as they are.
class LogWords {
public:
    static constexpr const char* FILE_NAME = "log_words.tsv";

    // The notifications Bedrock reads
    enum Note { RECEIVED, ACCEPTED, COMPLETE, FAILED, NOTES };
    // What each says before the name or the title, "Bauplan erhalten:"; empty
    // where the file does not have it
    using Phrases = std::array<std::string, NOTES>;

    // One language file's words
    struct Language {
        Phrases phrases;
        // A blueprint's name there -> its English one; empty where several
        // blueprints have it, which is not guessed at
        std::map<std::string, std::string> names;
        bool learnt = false;   // from a file, not only built in
    };

    // A line that is one of the notifications
    struct Heard {
        Note note = NOTES;
        size_t at = 0;         // where the name or the title begins
        const Language* language = nullptr;
    };

    LogWords();
    static const LogWords& builtIn();
    // False for every line that is none of the four in a language known
    bool hear(std::string_view line, Heard& heard) const;
    // A blueprint's name as the log has it, in the game's English where the
    // language's file says which it is, else as it is
    static std::string inEnglish(const Heard& heard, const std::string& name);
    // ...of any language known, for a name kept without its line
    std::string inEnglish(const std::string& name) const;
    // The phrases learnt from files, one text a language: what the logs have
    // been read with (BlueprintLibrary)
    std::set<std::string> learntPhrases() const;

    // What a look at a game's language files brought
    struct Learnt {
        std::map<std::string, std::string> files;   // path -> size and time, of each file read
        std::vector<Language> languages;
    };
    // Reads the language files of this channel that are not in `known`, or
    // are others by now: ten megabytes each, so off the UI thread. An English
    // one is only noted; for the names of another the game's English text is
    // needed, out of Data.p4k the first time per build.
    static Learnt look(const std::filesystem::path& channel, const std::map<std::string, std::string>& known);
    // ...takes it in; a name already known goes by the newer file. True where
    // there was anything in it.
    bool take(const Learnt& learnt);
    const std::map<std::string, std::string>& files() const { return files_; }

    void load(const std::filesystem::path& file);   // on top of what is known
    bool save(const std::filesystem::path& file) const;

    // The words of a global.ini, by the game's English text of the build.
    // Public for the self-test.
    static Language of(const std::string& file, const std::string& english);

private:
    void add(const Language& language);
    std::vector<Language> languages_;
    std::map<std::string, std::string> files_;
};

}  // namespace SCMiner
