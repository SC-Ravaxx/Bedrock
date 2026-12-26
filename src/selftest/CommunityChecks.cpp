// The self-test of the Community page's core: Crews (Crews.h) - a crew's post
// and what was typed for it, the service's answers read strictly (its own
// among them, as it gave them run on this PC), what came of a request, the
// words a crew is shown with, the PC's time zone and the handle off a line
// of Game.log. Nothing here talks to the service.
#include "SelfTestSupport.h"

#include "Crews.h"
#include "GameHandle.h"
#include "MinerGUI.h"

namespace selftest_detail {

void checkCommunity(bool& allPassed) {
    namespace C = SCMiner::Crews;
    const std::string minus = "\xE2\x88\x92";   // U+2212, the minus sign
    const std::string dot = "  \xC2\xB7  ";

    // ---- a post, as it goes ----
    {
        // a quote, a backslash, a tab, a line break, a letter beyond ASCII
        // and one beyond the BMP: JSON escapes the first two, the line is
        // made one, the rest goes as UTF-8, not \u
        const std::string text = " MOLE \"run\" \\ in\tthe\r\nKeeger Belt \xC3\xA9 \xF0\x9F\x98\x80 ";
        const std::string want =
            "{\"handle\":\"Ravaxx\",\"discord\":\".ravaxx\",\"name\":\"Keeger \\\"Belt\\\" run\","
            "\"text\":\"MOLE \\\"run\\\" \\\\ in the Keeger Belt "
            "\xC3\xA9 \xF0\x9F\x98\x80\",\"ship\":\"Argo MOLE\",\"place\":\"Nyx - Keeger Belt\",\"tz\":60,"
            "\"channel\":\"LIVE\",\"version\":\"3.1.0\"}";
        const std::string got = C::body("Ravaxx", "  @.RaVaxx ", " Keeger \"Belt\"\trun ", text, "Argo MOLE",
                                        "Nyx - Keeger Belt", 60, "LIVE", "3.1.0");
        allPassed &= check(got == want,
                           "Crews: a post goes as the contract has it - its keys in order, quotes and backslashes "
                           "escaped, line breaks and tabs spaces, the ends trimmed, UTF-8 as it stands (got " + got + ")");
        // what has no room or no form goes as unknown, not refused
        const std::string longShip(41, 'S'), forty(40, 'S');
        const std::string got2 =
            C::body("Ravaxx", "ravaxx", "Monox", "Two Golems", longShip, "Pyro\n- Monox", 900, "live", "3.1.0");
        const std::string got3 = C::body("Ravaxx", "ravaxx", "Monox", "Two Golems", forty, "", -720, "TECH-PREVIEW", "3.1.0");
        allPassed &= check(got2 == "{\"handle\":\"Ravaxx\",\"discord\":\"ravaxx\",\"name\":\"Monox\",\"text\":\"Two Golems\","
                                   "\"ship\":\"\","
                                   "\"place\":\"Pyro - Monox\",\"tz\":0,\"channel\":\"\",\"version\":\"3.1.0\"}" &&
                               got3.find("\"ship\":\"" + forty + "\"") != std::string::npos &&
                               got3.find("\"tz\":-720,\"channel\":\"TECH-PREVIEW\"") != std::string::npos,
                           "Crews: a ship past 40 characters goes as none, a place of two lines as one, a time zone "
                           "past +14 h as UTC, a channel out of form as none - and 40 characters of ship go");
        allPassed &= check(C::body("", "ravaxx", "Monox", "Two Golems", "", "", 0, "LIVE", "3.1.0").empty() &&
                               C::body("Ravaxx", "ravaxx", "Monox", "see crew.gg", "", "", 0, "LIVE", "3.1.0").empty(),
                           "Crews: nothing goes without a handle, nor with a link in the text");
    }
    // ---- what goes along with a post, as the form shows it ----
    {
        const C::Crew with = C::along("Argo MOLE", "Nyx - Keeger Belt", 60, "LIVE");
        const C::Crew odd = C::along(std::string(41, 'S'), "Pyro\n- Monox", 900, "live");
        const C::Crew most = C::along(std::string(40, 'S'), std::string(60, 'P'), -720, "TECH-PREVIEW");
        allPassed &= check(C::metaLine(with) == "Argo MOLE" + dot + "Nyx - Keeger Belt" + dot + "UTC+1" &&
                               odd.ship.empty() && odd.place == "Pyro - Monox" && odd.tz == 0 && odd.channel.empty() &&
                               C::metaLine(odd) == "Pyro - Monox" + dot + "UTC" &&
                               most.ship == std::string(40, 'S') && most.place == std::string(60, 'P') &&
                               most.tz == -720 && most.channel == "TECH-PREVIEW",
                           "Crews: what goes along is shown as it goes - a ship past 40 characters left out, a place "
                           "of two lines made one, a time zone past +14 h as UTC, a channel out of form as none");
        C::Posted answer;
        answer.read = true;
        answer.id = "3f9c0a7d21b84e65";
        answer.token = "0123456789abcdef0123456789abcdef";
        answer.ends = 1796110800;
        const C::Crew mine =
            C::listedAs("Ravaxx", " @.RaVaxx ", " Keeger\nrun ", "  MOLE run\tin the\nKeeger Belt ", with, answer);
        allPassed &= check(mine.id == "3f9c0a7d21b84e65" && mine.handle == "Ravaxx" && mine.discord == ".ravaxx" &&
                               mine.name == "Keeger run" && mine.text == "MOLE run in the Keeger Belt" && mine.ship == "Argo MOLE" &&
                               mine.place == "Nyx - Keeger Belt" && mine.tz == 60 && mine.channel == "LIVE" &&
                               mine.ends == 1796110800 && mine.posted == 1796110800 - 15 * 60,
                           "Crews: the player's crew once its post went is listed as it went - the Discord name, "
                           "the name and the text as sent, what went along, the answer's id and end, posted a "
                           "quarter of an hour before that end (a post is a sign of life)");
        // the player's own on top, not twice; the reported ones off the list
        std::vector<C::Crew> listed(4, mine);
        listed[0].id = "3f9c0a7d21b84e60";
        listed[1].id = "3f9c0a7d21b84e65";   // the player's own
        listed[2].id = "3f9c0a7d21b84e61";
        listed[3].id = "3f9c0a7d21b84e62";
        const std::vector<C::Crew> rest = C::others(listed, {"3f9c0a7d21b84e61"}, "3f9c0a7d21b84e65");
        const std::vector<C::Crew> all = C::others(listed, {}, "");
        allPassed &= check(rest.size() == 2 && rest[0].id == "3f9c0a7d21b84e60" && rest[1].id == "3f9c0a7d21b84e62" &&
                               all.size() == 4 && all[1].id == "3f9c0a7d21b84e65",
                           "Crews: under the player's own crew the list goes on in its order, without it and "
                           "without the crews reported this session");
        // the player's own gone: neither on top nor back as another's, from
        // the list as it last came or one asked for before the Remove
        C::Crew gone = mine;
        gone.id = "3f9c0a7d21b84e65";
        std::set<std::string> off = {"3f9c0a7d21b84e61"};
        C::went(gone, off);
        const std::vector<C::Crew> after = C::others(listed, off, gone.id);
        C::Crew none;
        std::set<std::string> still = off;
        C::went(none, still);
        allPassed &= check(gone.id.empty() && after.size() == 2 && after[0].id == "3f9c0a7d21b84e60" &&
                               after[1].id == "3f9c0a7d21b84e62" && still == off && !still.count(""),
                           "Crews: the player's crew, once removed or ended, is no more on top and does not come "
                           "back in the list as another's");
        using O = C::Outcome;
        using R = C::PostRefusal;
        allPassed &= check(C::postRefusal(O::NoConnection, "") == R::NoConnection &&
                               C::postRefusal(O::Limited, "limited") == R::Limited &&
                               C::postRefusal(O::Refused, "link") == R::Link &&
                               C::postRefusal(O::Refused, "words") == R::Words &&
                               C::postRefusal(O::Refused, "discord") == R::Discord &&
                               C::postRefusal(O::Refused, "text") == R::Text &&
                               C::postRefusal(O::Refused, "json") == R::Other &&
                               C::postRefusal(O::Refused, "") == R::Other &&
                               C::postRefusal(C::outcome(413, "size"), "size") == R::Other &&
                               C::postRefusal(C::outcome(400, "link"), "link") == R::Link,
                           "Crews: a post turned down says why by its code - no connection, too many, a link, a "
                           "blocked word, the Discord name, the text - and anything else as turned down");
    }
    // ---- what is typed ----
    {
        allPassed &= check(C::discordName(" @Ravaxx ") == "ravaxx" && C::discordName("@.Ra_Vaxx") == ".ra_vaxx" &&
                               C::discordName("@@ravaxx") == "@ravaxx" && C::discordName("rav@xx") == "rav@xx" &&
                               C::discordName("") == "",
                           "Crews: a Discord name goes in lower case, the white space and one leading @ off");
        allPassed &= check(C::discordFits("ab") && C::discordFits(".ravaxx") && C::discordFits("halvorsen.sc") &&
                               C::discordFits("tessaly_") && C::discordFits(std::string(32, 'a')) &&
                               !C::discordFits("a") && !C::discordFits(std::string(33, 'a')) &&
                               !C::discordFits("halvorsen..sc") && !C::discordFits("Ravaxx") &&
                               !C::discordFits("rav axx") && !C::discordFits("@ravaxx") &&
                               !C::discordFits("r\xC3\xA4vaxx"),
                           "Crews: a Discord name is 2 to 32 of a-z 0-9 _ . with no .. in it");
        const std::string sixty(60, 'x');
        allPassed &= check(C::handleFits("Ravaxx") && C::handleFits("Iron_Lark-7") && C::handleFits("abc") &&
                               C::handleFits(sixty) && !C::handleFits("ab") && !C::handleFits(sixty + "x") &&
                               !C::handleFits("Rav axx") && !C::handleFits("Rav.axx") && !C::handleFits(""),
                           "Crews: a handle is 3 to 60 of A-Z a-z 0-9 _ -");
        const std::string most(140, 'a');
        std::string wide;   // 140 letters of two bytes each: characters, not bytes, count
        for (int k = 0; k < 140; k++) wide += "\xC3\xA9";
        using F = C::Fault;
        allPassed &= check(C::fault("", "ravaxx", "Monox", "Two Golems") == F::NoHandle &&
                               C::fault("Ra", "ravaxx", "Monox", "Two Golems") == F::NoHandle &&
                               C::fault("Ravaxx", " @ ", "Monox", "Two Golems") == F::NoDiscord &&
                               C::fault("Ravaxx", "ravaxx#1234", "Monox", "Two Golems") == F::DiscordForm &&
                               C::fault("Ravaxx", "ravaxx", "Monox", " \t\r\n ") == F::TextEmpty &&
                               C::fault("Ravaxx", "ravaxx", "Monox", most + "a") == F::TextTooLong &&
                               C::fault("Ravaxx", "ravaxx", "Monox", " " + most + " ") == F::None &&
                               C::fault("Ravaxx", "ravaxx", "Monox", wide) == F::None &&
                               C::fault("Ravaxx", "ravaxx", "Monox", wide + "\xC3\xA9") == F::TextTooLong &&
                               C::fault("Ravaxx", "ravaxx", "Monox", "join www.example.net") == F::Link &&
                               C::fault("Ravaxx", "@RAVAXX", "Monox", "Two Golems on Monox, bring yours.") == F::None,
                           "Crews: what was typed is told before it goes - no handle, no Discord name or one out of "
                           "form, no text, more than 140 characters of it, a link");
        allPassed &= check(C::hasLink("http://x") && C::hasLink("see HTTPS://X") && C::hasLink("www.x") &&
                               C::hasLink("discord.gg/abc") && C::hasLink("DiscordApp.com/invite") &&
                               C::hasLink("join crew.gg now") && C::hasLink("mine-together.COM") &&
                               C::hasLink("x.co.uk") && C::hasLink("(rocks.io)") && C::hasLink("-mole.store") &&
                               C::hasLink("a.b.link"),
                           "Crews: a link as the service sees one - http and https, www., Discord's invites, a word "
                           "like a domain - case aside");
        allPassed &= check(!C::hasLink("3.5 SCU at Monox.") && !C::hasLink("e.g. the MOLE") &&
                               !C::hasLink("ARC-L1, U.S. time") && !C::hasLink("talk on discord") &&
                               !C::hasLink("comet.common") && !C::hasLink("a_b.com") && !C::hasLink("rocks.ioa") &&
                               !C::hasLink("Pyro.IV") && !C::hasLink("\xC3\xA9mail.com") && !C::hasLink(".com"),
                           "Crews: no link in figures, abbreviations, a word only like an ending, an ending glued to "
                           "more letters, nor next to a letter beyond ASCII");
    }
    // ---- the crew's name and its voice channel (CONTRACT_voice.md) ----
    {
        using F = C::Fault;
        const std::string text = "Two Golems on Monox, bring yours.";
        std::string wide;   // 32 letters of two bytes each: characters, not bytes, count
        for (int k = 0; k < 32; k++) wide += "\xC3\xA9";
        allPassed &= check(C::crewName("  Keeger\tBelt\r\nrun  ") == "Keeger Belt run" &&
                               C::fault("Ravaxx", "ravaxx", "", text) == F::NoName &&
                               C::fault("Ravaxx", "ravaxx", " \t ", text) == F::NoName &&
                               C::fault("Ravaxx", "ravaxx", " Ke ", text) == F::NameLength &&
                               C::fault("Ravaxx", "ravaxx", "Kee", text) == F::None &&
                               C::fault("Ravaxx", "ravaxx", std::string(32, 'k'), text) == F::None &&
                               C::fault("Ravaxx", "ravaxx", std::string(33, 'k'), text) == F::NameLength &&
                               C::fault("Ravaxx", "ravaxx", wide, text) == F::None &&
                               C::fault("Ravaxx", "ravaxx", wide + "\xC3\xA9", text) == F::NameLength &&
                               C::fault("Ravaxx", "ravaxx", "crew.gg run", text) == F::NameLink &&
                               C::fault("Ravaxx", "ravaxx", "Join discord.gg/keeger", text) == F::NameLink &&
                               C::fault("Ravaxx", "ravaxx", "Ke", "") == F::NameLength &&
                               C::fault("Ravaxx", "", "Ke", "") == F::NoDiscord,
                           "Crews: a crew's name goes as one line, its ends trimmed - 3 to 32 characters, no link in "
                           "it, told before the text's faults and after the Discord name's");
        allPassed &= check(C::body("Ravaxx", "ravaxx", "", text, "", "", 0, "LIVE", "3.1.0").empty() &&
                               C::body("Ravaxx", "ravaxx", "Ke", text, "", "", 0, "LIVE", "3.1.0").empty() &&
                               C::body("Ravaxx", "ravaxx", "crew.gg run", text, "", "", 0, "LIVE", "3.1.0").empty() &&
                               C::body("Ravaxx", "ravaxx", "Kee", text, "", "", 0, "LIVE", "3.1.0")
                                       .find("\"name\":\"Kee\",") != std::string::npos,
                           "Crews: a post always carries a name - none goes without one of 3 characters or more, nor "
                           "with a link in it");
        using O = C::Outcome;
        using R = C::PostRefusal;
        allPassed &= check(C::postRefusal(O::Refused, "name") == R::Name &&
                               C::postRefusal(C::outcome(400, "name"), "name") == R::Name &&
                               C::postRefusal(C::outcome(400, "link"), "link") == R::Link &&
                               C::postRefusal(C::outcome(400, "words"), "words") == R::Words,
                           "Crews: a post turned down for its name says so by the code name - a link or a word in it "
                           "by the text's codes");
        // a link the service sees and the app's own check does not: put
        // down to the name where the name may hold one
        const std::string middot = "\xC2\xB7";   // U+00B7: beyond ASCII, no letter
        allPassed &= check(!C::hasLink(middot + "crew.gg run") && C::mayHoldLink(middot + "crew.gg run") &&
                               C::mayHoldLink("crew.gg run") && C::mayHoldLink("www.x") &&
                               !C::mayHoldLink("Keeger Belt run") && !C::mayHoldLink("3.5 SCU at Monox.") &&
                               !C::mayHoldLink("talk on discord"),
                           "Crews: a name may hold a link where a character beyond ASCII stands next to a word like a "
                           "domain - the app's own check takes it for a letter, the service may not");
        allPassed &= check(C::voiceFits("https://discord.gg/abc123") && C::voiceFits("https://discord.gg/kV3x-Qm8Z") &&
                               C::voiceFits("https://discord.gg/" + std::string(32, 'a')) &&
                               C::voiceFits("https://discord.gg/ab") && !C::voiceFits("https://discord.gg/a") &&
                               !C::voiceFits("https://discord.gg/" + std::string(33, 'a')) &&
                               !C::voiceFits("https://discord.gg/") && !C::voiceFits("http://discord.gg/abc123") &&
                               !C::voiceFits("HTTPS://discord.gg/abc123") && !C::voiceFits(" https://discord.gg/abc123") &&
                               !C::voiceFits("https://discord.gg/abc/def") &&
                               !C::voiceFits("https://discord.gg/abc?x=1") &&
                               !C::voiceFits("https://discord.gg/abc123\n") &&
                               !C::voiceFits("https://discord.com/invite/abc123") &&
                               !C::voiceFits("https://evil.example/discord.gg/abc123") &&
                               !C::voiceFits("https://discord.gg.evil.example/abc123") && !C::voiceFits(""),
                           "Crews: a voice link is opened only as https://discord.gg/ and an invite's code of 2 to 32 "
                           "of A-Z a-z 0-9 -");
        // the list: a crew as the contract has it, with its name and voice
        // link; one of a service from before them; one without a channel yet
        const std::string crew = "{\"id\": \"3f9c0a7d21b84e65\", \"handle\": \"Ravaxx\", \"discord\": \".ravaxx\", "
                                 "\"text\": \"MOLE run in the Keeger Belt, need 2 turret operators.\", \"ship\": \"Argo MOLE\", "
                                 "\"place\": \"Nyx - Keeger Belt\", \"tz\": 60, \"channel\": \"LIVE\", \"posted\": 1796100000, "
                                 "\"ends\": 1796110800, \"linked\": true, \"rep\": {\"plus\": 12, \"minus\": 1}";
        const auto listOf = [&](const std::string& more) {
            return C::list("{\"ok\": true, \"generated\": 1796100100, \"crews\": [" + crew + more + "}]}");
        };
        const C::List voiced = listOf(", \"name\": \"Keeger Belt run\", \"voice\": \"https://discord.gg/kV3xQm8Z\"");
        const C::List before = listOf("");
        const C::List waiting = listOf(", \"name\": \"Keeger Belt run\", \"voice\": \"\"");
        const C::List nameless = listOf(", \"name\": \"\", \"voice\": \"\"");
        allPassed &= check(voiced.crews.size() == 1 && voiced.crews[0].name == "Keeger Belt run" &&
                               voiced.crews[0].voice == "https://discord.gg/kV3xQm8Z" && voiced.crews[0].linked &&
                               before.crews.size() == 1 && before.crews[0].name.empty() && before.crews[0].voice.empty() &&
                               waiting.crews.size() == 1 && waiting.crews[0].name == "Keeger Belt run" &&
                               waiting.crews[0].voice.empty() && nameless.crews.size() == 1 &&
                               nameless.crews[0].name.empty(),
                           "Crews: a crew in the list carries its name and its voice link - none where a service from "
                           "before them lists none, or the crew has none yet");
        const C::List shortName = listOf(", \"name\": \"Ke\"");
        const C::List longName = listOf(", \"name\": \"" + std::string(33, 'k') + "\"");
        const C::List twoLines = listOf(", \"name\": \"Keeger\\nrun\"");
        const C::List nameFigure = listOf(", \"name\": 7");
        const C::List otherLink = listOf(", \"name\": \"Keeger Belt run\", \"voice\": \"https://example.com/abc123\"");
        const C::List plainLink = listOf(", \"name\": \"Keeger Belt run\", \"voice\": \"http://discord.gg/abc123\"");
        const C::List voiceFigure = listOf(", \"name\": \"Keeger Belt run\", \"voice\": false");
        allPassed &= check(shortName.read && shortName.crews.empty() && shortName.skipped == 1 && longName.crews.empty() &&
                               twoLines.crews.empty() && nameFigure.crews.empty() && otherLink.crews.empty() &&
                               plainLink.crews.empty() && voiceFigure.crews.empty(),
                           "Crews: a crew whose name or voice link is out of form is skipped - no link but Discord's "
                           "invite is ever opened");
    }
    // ---- the service's answers ----
    {
        const std::string good = "{\"id\":\"3f9c0a7d21b84e65\",\"handle\":\"Ravaxx\",\"discord\":\".ravaxx\","
                                 "\"text\":\"MOLE run in the Keeger Belt, need 2 turret operators.\","
                                 "\"ship\":\"Argo MOLE\",\"place\":\"Nyx - Keeger Belt\",\"tz\":60,"
                                 "\"channel\":\"LIVE\",\"posted\":1796100000,\"ends\":1796110800";
        const std::string json =
            "{\"ok\":true,\"generated\":1796100240,\"later\":[1,2],\"crews\":[" + good + ",\"new\":{\"a\":1}}," +
            // the time zone as text: a wrong type
            "{\"id\":\"3f9c0a7d21b84e66\",\"handle\":\"NovaDrift\",\"discord\":\"novadrift\",\"text\":\"x\","
            "\"ship\":\"\",\"place\":\"\",\"tz\":\"60\",\"channel\":\"\",\"posted\":1796100000,\"ends\":1796110800}," +
            // a Discord name in capitals, as the service never lists one
            "{\"id\":\"3f9c0a7d21b84e67\",\"handle\":\"Halvorsen\",\"discord\":\"Halvorsen\",\"text\":\"x\","
            "\"ship\":\"\",\"place\":\"\",\"tz\":-300,\"channel\":\"\",\"posted\":1796100000,\"ends\":1796110800}," +
            // two lines of text
            "{\"id\":\"3f9c0a7d21b84e68\",\"handle\":\"IronLark\",\"discord\":\"ironlark\",\"text\":\"a\\nb\","
            "\"ship\":\"\",\"place\":\"\",\"tz\":600,\"channel\":\"\",\"posted\":1796100000,\"ends\":1796110800}," +
            // a half-minute zone, the PTU, a letter written as \u: kept
            "{\"id\":\"3f9c0a7d21b84e69\",\"handle\":\"Tessaly\",\"discord\":\"tessaly_\",\"text\":\"Caf\\u00e9 \xC3\xA9\","
            "\"ship\":\"MISC Prospector\",\"place\":\"\",\"tz\":330,\"channel\":\"PTU\",\"posted\":1796100000,"
            "\"ends\":1796110800}," +
            // a fractional end, and one before its post
            "{\"id\":\"3f9c0a7d21b84e6a\",\"handle\":\"Quarry\",\"discord\":\"quarry\",\"text\":\"x\",\"ship\":\"\","
            "\"place\":\"\",\"tz\":0,\"channel\":\"\",\"posted\":1796100000,\"ends\":1796110800.5}," +
            "{\"id\":\"3f9c0a7d21b84e6b\",\"handle\":\"Quarry\",\"discord\":\"quarry\",\"text\":\"x\",\"ship\":\"\","
            "\"place\":\"\",\"tz\":0,\"channel\":\"\",\"posted\":1796100000,\"ends\":1796099999},7]}";
        const C::List read = C::list(json);
        const bool first = read.crews.size() == 2 && read.crews[0].id == "3f9c0a7d21b84e65" &&
                           read.crews[0].handle == "Ravaxx" && read.crews[0].discord == ".ravaxx" &&
                           read.crews[0].ship == "Argo MOLE" && read.crews[0].place == "Nyx - Keeger Belt" &&
                           read.crews[0].tz == 60 && read.crews[0].channel == "LIVE" &&
                           read.crews[0].posted == 1796100000 && read.crews[0].ends == 1796110800;
        const bool second = read.crews.size() == 2 && read.crews[1].handle == "Tessaly" && read.crews[1].tz == 330 &&
                            read.crews[1].channel == "PTU" && read.crews[1].text == "Caf\xC3\xA9 \xC3\xA9";
        const std::string seen = std::to_string(read.crews.size()) + " kept, " + std::to_string(read.skipped) + " skipped";
        allPassed &= check(read.read && read.generated == 1796100240 && first && second && read.skipped == 6,
                           "Crews: the list is read strictly - members it does not know passed over, a crew with a "
                           "wrong type, a name, a text or an end out of bounds left out, the rest kept in order (" +
                               seen + ")");
        allPassed &= check(!C::list("{\"ok\":false,\"generated\":1,\"crews\":[]}").read &&
                               !C::list("{\"ok\":true,\"generated\":1,\"crews\":{}}").read &&
                               !C::list("{\"ok\":true,\"crews\":[]}").read &&
                               !C::list("{\"ok\":\"true\",\"generated\":1,\"crews\":[]}").read &&
                               !C::list("[]").read && !C::list("{\"ok\":true,\"generated\":1,\"crews\":[]").read &&
                               C::list("{\"ok\":true,\"generated\":1,\"crews\":[]}").read,
                           "Crews: a list that is not ok, has no crews as a list, no time of its own or is no JSON is "
                           "not read at all - an empty one is");
        std::string many = "{\"ok\":true,\"generated\":1796100240,\"crews\":[";
        for (int k = 0; k < 101; k++) many += std::string(k ? "," : "") + good + "}";
        many += "]}";
        const C::List hundred = C::list(many);
        allPassed &= check(hundred.read && hundred.crews.size() == 100 && hundred.skipped == 1,
                           "Crews: a list takes 100 crews at most");
        const C::Posted p = C::posted("{\"ok\":true,\"id\":\"3f9c0a7d21b84e65\","
                                      "\"token\":\"0123456789abcdef0123456789abcdef\",\"ends\":1796110800}");
        allPassed &= check(p.read && p.id == "3f9c0a7d21b84e65" && p.token == "0123456789abcdef0123456789abcdef" &&
                               p.ends == 1796110800 &&
                               !C::posted("{\"ok\":true,\"id\":\"3f9c0a7d21b84e6\",\"token\":"
                                          "\"0123456789abcdef0123456789abcdef\",\"ends\":1796110800}").read &&
                               !C::posted("{\"ok\":true,\"id\":\"3f9c0a7d21b84e65\",\"token\":"
                                          "\"0123456789ABCDEF0123456789abcdef\",\"ends\":1796110800}").read &&
                               !C::posted("{\"ok\":true,\"id\":\"3f9c0a7d21b84e65\",\"token\":"
                                          "\"0123456789abcdef0123456789abcdef\"}").read &&
                               !C::posted("{\"ok\":false,\"id\":\"3f9c0a7d21b84e65\",\"token\":"
                                          "\"0123456789abcdef0123456789abcdef\",\"ends\":1796110800}").read,
                           "Crews: a post's answer counts only with an id of 16 lowercase hex, a token of 32 and an end");
        allPassed &= check(C::endsOf("{\"ok\":true,\"ends\":1796121600}") == 1796121600 &&
                               C::endsOf("{\"ok\":true}") == 0 && C::endsOf("{\"ok\":false,\"ends\":1}") == 0 &&
                               C::codeOf("{\"ok\":false,\"error\":\"a link\",\"code\":\"link\"}") == "link" &&
                               C::codeOf("{\"ok\":false,\"error\":\"gone\"}").empty() && C::codeOf("gone").empty(),
                           "Crews: an end read off alive, a refusal's code off its answer - never its words");
        using O = C::Outcome;
        allPassed &= check(C::outcome(201, "") == O::Done && C::outcome(200, "") == O::Done &&
                               C::outcome(0, "") == O::NoConnection && C::outcome(503, "") == O::NoConnection &&
                               C::outcome(429, "limited") == O::Limited && C::outcome(404, "gone") == O::Gone &&
                               C::outcome(404, "") == O::Refused && C::outcome(403, "token") == O::NotYours &&
                               C::outcome(409, "most") == O::Refused && C::outcome(409, "own") == O::Own &&
                               C::outcome(400, "link") == O::Refused && C::outcome(413, "") == O::Refused &&
                               C::outcome(415, "") == O::Refused,
                           "Crews: what came of a request goes by its status and code - a 404 is gone only with "
                           "the code gone, a 409 own by its code - no other 409 of its own (no extend)");
        allPassed &= check(C::path("3f9c0a7d21b84e65", "alive") == "/v1/crews/3f9c0a7d21b84e65/alive" &&
                               C::path("3F9C0A7D21B84E65", "alive").empty() && C::path("../stats", "alive").empty() &&
                               C::tokenHeader("0123456789abcdef0123456789abcdef") ==
                                   "X-Bedrock-Crew: 0123456789abcdef0123456789abcdef",
                           "Crews: a crew's requests go to its own path, and only an id of the service's form makes one");
    }
    // ---- the service's own answers ----
    // What the crews service (branch crews-service at 4b58726) answered, run
    // on this PC as its tests run it, to the app's own requests: the first
    // post above, its list, its sign of life, and each refusal the page
    // tells of. The crew the app lists as its own once the post went is the
    // crew the service lists - but for when it was posted: that service
    // still ended a crew 3 hours after its post, and the app now takes a
    // post's end for a sign of life's (CONTRACT.md `ends`).
    {
        const std::string posted =
            "{\"ok\":true,\"id\":\"61ad6d3d30057a64\",\"token\":\"1ee5416971b63e1e8f4e76606644abd9\","
            "\"ends\":1796125831}";
        const std::string listed =
            "{\"ok\":true,\"generated\":1796115031,\"crews\":[{\"id\":\"61ad6d3d30057a64\","
            "\"handle\":\"Ravaxx\",\"discord\":\".ravaxx\","
            "\"text\":\"MOLE \\\"run\\\" \\\\ in the Keeger Belt \xC3\xA9 \xF0\x9F\x98\x80\","
            "\"ship\":\"Argo MOLE\",\"place\":\"Nyx - Keeger Belt\",\"tz\":60,\"channel\":\"LIVE\","
            "\"posted\":1796115031,\"ends\":1796125831}]}";
        const std::string empty = "{\"ok\":true,\"generated\":1796115031,\"crews\":[]}";
        const std::string alive = "{\"ok\":true,\"ends\":1796125831}";
        const std::string typed = " MOLE \"run\" \\ in\tthe\r\nKeeger Belt \xC3\xA9 \xF0\x9F\x98\x80 ";
        const C::Posted answer = C::posted(posted);
        const C::List list = C::list(listed);
        const C::Crew mine =
            C::listedAs("Ravaxx", "  @.RaVaxx ", "", typed, C::along("Argo MOLE", "Nyx - Keeger Belt", 60, "LIVE"), answer);
        const bool same = list.read && list.crews.size() == 1 && list.crews[0].id == mine.id &&
                          list.crews[0].handle == mine.handle && list.crews[0].discord == mine.discord &&
                          list.crews[0].text == mine.text && list.crews[0].ship == mine.ship &&
                          list.crews[0].place == mine.place && list.crews[0].tz == mine.tz &&
                          list.crews[0].channel == mine.channel && list.crews[0].ends == mine.ends;
        allPassed &= check(answer.read && answer.id == "61ad6d3d30057a64" && answer.ends == 1796125831 && same &&
                               C::list(empty).read && C::list(empty).crews.empty() &&
                               C::endsOf(alive) == answer.ends,
                           "Crews: the service's own answers are read - a post's id, token and end, its list with "
                           "the crew as the app lists its own, a sign of life's end");
        const std::string token = "{\"ok\":false,\"error\":\"no token, or not this crew's\",\"code\":\"token\"}";
        const std::string own = "{\"ok\":false,\"error\":\"the sender's own crew\",\"code\":\"own\"}";
        const std::string gone = "{\"ok\":false,\"error\":\"no such live crew\",\"code\":\"gone\"}";
        const std::string ok = "{\"ok\":true}";
        const std::string link = "{\"ok\":false,\"error\":\"text holds a link\",\"code\":\"link\"}";
        const std::string discord =
            "{\"ok\":false,\"error\":\"discord is 2 to 32 characters of a-z, 0-9, _ and ., without ..\","
            "\"code\":\"discord\"}";
        const std::string limited = "{\"ok\":false,\"error\":\"too many crews, try again later\",\"code\":\"limited\"}";
        using O = C::Outcome;
        using R = C::PostRefusal;
        const auto as = [](int status, const std::string& json) { return C::outcome(status, C::codeOf(json)); };
        allPassed &= check(as(403, token) == O::NotYours && as(409, own) == O::Own &&
                               as(404, gone) == O::Gone && as(200, ok) == O::Done && as(201, posted) == O::Done &&
                               C::postRefusal(as(400, link), C::codeOf(link)) == R::Link &&
                               C::postRefusal(as(400, discord), C::codeOf(discord)) == R::Discord &&
                               C::postRefusal(as(429, limited), C::codeOf(limited)) == R::Limited,
                           "Crews: the service's own refusals are told by their codes - another token, the "
                           "sender's own, gone, a link, the Discord name, too many posts");
    }
    // ---- the words a crew is shown with ----
    {
        allPassed &= check(C::zoneWords(60) == "UTC+1" && C::zoneWords(-300) == "UTC" + minus + "5" &&
                               C::zoneWords(330) == "UTC+5:30" && C::zoneWords(0) == "UTC" &&
                               C::zoneWords(345) == "UTC+5:45" && C::zoneWords(-210) == "UTC" + minus + "3:30" &&
                               C::zoneWords(840) == "UTC+14" && C::zoneWords(-720) == "UTC" + minus + "12",
                           "Crews: a time zone reads UTC+1, UTC" + minus + "5 with a minus sign, UTC+5:30 - and UTC");
        allPassed &= check(C::agoWords(4 * 60 + 59) == "4 min ago" && C::agoWords(72 * 60) == "1 h 12 min ago" &&
                               C::agoWords(120 * 60 + 59) == "2 h ago" && C::agoWords(59) == "just now" &&
                               C::agoWords(-30) == "just now" && C::agoWords(60) == "1 min ago",
                           "Crews: a crew's age reads 4 min ago, 1 h 12 min ago, 2 h ago - whole minutes down");
        C::Crew crew;
        crew.ship = "Argo MOLE";
        crew.place = "Nyx - Keeger Belt";
        crew.tz = 60;
        crew.channel = "LIVE";
        const std::string live = C::metaLine(crew);
        crew.ship.clear();
        crew.channel = "PTU";
        crew.tz = -300;
        const std::string ptu = C::metaLine(crew);
        crew.channel.clear();
        crew.place.clear();
        const std::string bare = C::metaLine(crew);
        allPassed &= check(live == "Argo MOLE" + dot + "Nyx - Keeger Belt" + dot + "UTC+1" &&
                               ptu == "Nyx - Keeger Belt" + dot + "UTC" + minus + "5" + dot + "PTU" &&
                               bare == "UTC" + minus + "5",
                           "Crews: the line under a handle is ship, place and time zone, the game's channel where it "
                           "is not LIVE's, empty parts left out");
    }
    // ---- the PC's time zone ----
    {
        const auto at = [](int year, int month, int day, int hour, int minute) {
            std::tm t{};
            t.tm_year = year - 1900;
            t.tm_mon = month - 1;
            t.tm_mday = day;
            t.tm_hour = hour;
            t.tm_min = minute;
            return t;
        };
        allPassed &= check(C::minutesBetween(at(2026, 1, 1, 0, 30), at(2025, 12, 31, 23, 30)) == 60 &&
                               C::minutesBetween(at(2026, 3, 1, 5, 30), at(2026, 3, 1, 0, 0)) == 330 &&
                               C::minutesBetween(at(2026, 6, 30, 20, 0), at(2026, 7, 1, 0, 0)) == -240 &&
                               C::minutesBetween(at(2028, 3, 1, 0, 0), at(2028, 2, 29, 10, 0)) == 840 &&
                               C::minutesBetween(at(2026, 5, 5, 12, 0), at(2026, 5, 5, 12, 0)) == 0,
                           "Crews: the PC's offset is its local time against UTC's, across a year's end, a leap day "
                           "and midnight, both ways");
        const std::time_t now = std::time(nullptr);
        const int offset = C::utcOffsetMinutes(now);
        int system = offset;
        bool asked = false;
#ifdef _WIN32
        // the system's own word, where no TZ variable steers the C library
        if (!std::getenv("TZ")) {
            TIME_ZONE_INFORMATION zone{};
            const DWORD kind = GetTimeZoneInformation(&zone);
            if (kind != TIME_ZONE_ID_INVALID) {
                system = -(int)(zone.Bias + (kind == TIME_ZONE_ID_DAYLIGHT ? zone.DaylightBias : zone.StandardBias));
                asked = true;
            }
        }
#else
        std::tm local{};
        if (localtime_r(&now, &local)) {
            system = (int)(local.tm_gmtoff / 60);
            asked = true;
        }
#endif
        const std::string said = std::to_string(offset) + " min, the system " + (asked ? std::to_string(system) : "not asked");
        allPassed &= check(offset >= C::ZONE_WEST_MOST && offset <= C::ZONE_EAST_MOST && offset % 15 == 0 &&
                               offset == system,
                           "Crews: the PC's offset from UTC is what the system says, whole quarter hours (" + said + ")");
    }
    // ---- where the requests go ----
    {
        const std::string his = "https://the-forsaken.org/bedrock/api";
        allPassed &= check(C::communityAddress("https://127.0.0.1:1/api", his, "https://r/api") == "https://127.0.0.1:1/api" &&
                               C::communityAddress("", his, "https://r/api").empty() &&
                               C::communityAddress(nullptr, his, "https://r/api") == his &&
                               C::communityAddress(nullptr, "", "https://r/api") == "https://r/api" &&
                               C::communityAddress(nullptr, "", "").empty(),
                           "Crews: the community address is the dev switch's where it is set (an empty one: none), "
                           "else the build's own, else the refinery service's");
        const C::Shown dev = C::shownWith(C::communityAddress(nullptr, his, ""), "");
        const C::Shown official = C::shownWith(C::communityAddress(nullptr, "", his), his);
        const C::Shown none = C::shownWith(C::communityAddress(nullptr, "", ""), "");
        allPassed &= check(dev.page && !dev.feedback && official.page && official.feedback && !none.page && !none.feedback,
                           "Crews: a build with a community address alone has the Community page without its Feedback "
                           "tab, one with the refinery service's both, one with neither none");
        const std::vector<std::string> install = {"X-Bedrock-Install: 0123456789abcdef0123456789abcdef"};
        const std::vector<std::string> test = C::headers(install, true), plain = C::headers(install, false);
        const std::vector<std::string> noInstall = C::headers({}, true);
#ifdef BEDROCK_DEV_TOOLS
        const bool testBuild = true;
#else
        const bool testBuild = false;
#endif
        allPassed &= check(test.size() == 2 && test[0] == install[0] && test[1] == "X-Bedrock-Test: 1" && plain == install &&
                               noInstall.size() == 1 && noInstall[0] == "X-Bedrock-Test: 1" && C::TEST_BUILD == testBuild,
                           "Crews: a build with the developer tools sends X-Bedrock-Test: 1 with every crews and link "
                           "request, beside the installation's number - other builds never");
    }
    // ---- the handle off the game ----
    {
        const std::string line = "<2026-10-21T15:12:15.242Z> [Notice] <Legacy login response> [CIG-net] User Login "
                                 "Success - Handle[Ravaxx] - Time[180249479] [Team_GameServices][Login]";
        allPassed &= check(C::handleIn(line) == "Ravaxx" &&
                               C::handleIn("[CIG-net] User Login Success - Handle[Iron_Lark-7]") == "Iron_Lark-7" &&
                               C::handleIn("User Login Success - Handle[]").empty() &&
                               C::handleIn("User Login Success - Handle[Rav axx]").empty() &&
                               C::handleIn("User Login Success - Handle[Ravaxx").empty() &&
                               C::handleIn("User Login Success - Handle[" + std::string(61, 'x') + "]").empty() &&
                               C::handleIn("<2026-10-21T15:12:15.242Z> [Notice] <Join PU> address[1.2.3.4]").empty(),
                           "Crews: the handle is read off Game.log's login line, and only one of the game's form");
        // 5.0 writes no such line; the character line at login, which 4.x
        // writes too, names the handle
        const std::string character = "<2026-12-01T09:42:49.305Z> [Notice] <AccountLoginCharacterStatus_Character> "
                                      "Character: createdAt 1796106309935 - updatedAt 1796106310270 - geid "
                                      "880586513180 - accountId 6143419 - name Ravaxx - state STATE_CURRENT "
                                      "[Team_GameServices][Login]";
        const std::string pre = "<AccountLoginCharacterStatus_Character> Character: createdAt 1 - name ";
        allPassed &= check(C::handleIn(character) == "Ravaxx" &&
                               C::handleIn(pre + "Iron_Lark-7 - state STATE_UNSPECIFIED") == "Iron_Lark-7" &&
                               C::handleIn(pre + "Rav axx - state STATE_CURRENT").empty() &&
                               C::handleIn(pre + " - state STATE_CURRENT").empty() &&
                               C::handleIn(pre + std::string(61, 'x') + " - state STATE_CURRENT").empty() &&
                               C::handleIn(pre + "Ravaxx").empty() &&
                               C::handleIn("<2026-12-01T09:42:49.305Z> [Notice] <AccountLoginCharacterStatus> Received a "
                                           "character status update message with the following characters: "
                                           "[Team_GameServices][Login]").empty() &&
                               C::handleIn("<Expect Incoming Connection> session=5e5a1d nickname=\"Ravaxx\"").empty(),
                           "Crews: the handle is read off the character line at login too, whatever its state, and "
                           "only one of the game's form");
    }
    // ---- the handle off the log the app follows ----
    {
        const TempFolder folder("gamehandle");
        const std::filesystem::path log = folder.path() / "Game.log";
        const std::string before = "<2026-10-21T15:11:58.010Z> Log started on Wed Oct 21 15:11:58 2026\n"
                                   "<2026-10-21T15:12:01.433Z> [Notice] <Something before> not a login yet\n";
        const std::string login = "<2026-10-21T15:12:15.242Z> [Notice] <Legacy login response> [CIG-net] User Login "
                                  "Success - Handle[Ravaxx] - Time[180249479] [Team_GameServices][Login]\n";
        // the login early, and more of the log than one step reads behind it
        std::string bulk;
        const std::string filler = "<2026-10-21T15:12:16.000Z> [Notice] <Something else> nothing of a login\n";
        while (bulk.size() <= SCMiner::GameHandle::STEP_BYTES) bulk += filler;
        writeFile(log, before + login + bulk);
        SCMiner::GameHandle handle;
        const bool none = !handle.poll() && handle.handle().empty();
        handle.follow(log);
        const bool first = handle.poll() && handle.handle() == "Ravaxx" && !handle.caughtUp();
        const bool rest = !handle.poll() && handle.caughtUp() && !handle.poll() && handle.handle() == "Ravaxx";
        allPassed &= check(none && first && rest,
                           "Crews: the handle is read off the log's login with the first step, the rest of a long "
                           "log after it, and nothing told twice");
        // a login line the game is still writing waits for its end
        writeFile(log, before + "<2026-10-21T15:12:15.242Z> [Notice] <Legacy login response> [CIG-net] User Login "
                                "Success - Handle[Rav");
        handle.follow(log);
        const bool half = !handle.poll() && handle.handle().empty();
        {
            std::ofstream more(log, std::ios::binary | std::ios::app);
            more << "axx] - Time[180249479] [Team_GameServices][Login]\n";
        }
        const bool whole = handle.poll() && handle.handle() == "Ravaxx";
        allPassed &= check(half && whole, "Crews: a login line half written is read once the game has ended it");
        // a reconnect under another name, then the game started again
        {
            std::ofstream more(log, std::ios::binary | std::ios::app);
            more << "<2026-10-21T16:40:02.118Z> [Notice] <Legacy login response> [CIG-net] User Login Success - "
                    "Handle[Iron_Lark-7] - Time[180254751] [Team_GameServices][Login]\n";
        }
        const bool again = handle.poll() && handle.handle() == "Iron_Lark-7";
        writeFile(log, before);
        const bool anew = handle.poll() && handle.handle().empty() && !handle.poll();
        allPassed &= check(again && anew,
                           "Crews: a later login's handle is taken, and a log the game began anew has none until "
                           "its own login");
        // 5.0's log: the character line at login and no login line; 4.x's
        // has both, and the handle is told once
        const std::string character = "<2026-12-01T09:42:49.305Z> [Notice] <AccountLoginCharacterStatus_Character> "
                                      "Character: createdAt 1796106309935 - updatedAt 1796106310270 - geid "
                                      "880586513180 - accountId 6143419 - name Ravaxx - state STATE_CURRENT "
                                      "[Team_GameServices][Login]\n";
        writeFile(log, before + character + filler);
        handle.follow(log);
        const bool fifty = handle.poll() && handle.handle() == "Ravaxx" && !handle.poll() && handle.caughtUp();
        writeFile(log, before + character + login + filler);
        handle.follow(log);
        const bool both = handle.poll() && handle.handle() == "Ravaxx" && !handle.poll();
        allPassed &= check(fifty && both,
                           "Crews: 5.0's log, with the character line at login and no login line, gives the handle "
                           "too - and 4.x's, with both, tells it once");
    }
}

// The Community page's layout rules
void checkCommunityPanels(bool& allPassed) {
    using SCMiner::MinerGUI;
    const std::vector<std::wstring> three = MinerGUI::channelNames(L"#crew-finder  \u00B7  #help  \u00B7  #ideas");
    allPassed &= check(three == std::vector<std::wstring>{L"#crew-finder", L"#help", L"#ideas"} &&
                           MinerGUI::channelNames(L"#one two ") == std::vector<std::wstring>{L"#one two"} &&
                           MinerGUI::channelNames(L"").empty(),
                       "the Discord panel's chips are the channel line's names");

    const MinerGUI::CrewPlaces plain = MinerGUI::crewPlaces(false, false, 1, 1, 0);
    const MinerGUI::CrewPlaces more = MinerGUI::crewPlaces(true, false, 2, 3, 0);
    allPassed &= check(plain.height == 118.0f && plain.facts == 51.0f && plain.buttons == 97.0f &&
                           more.height == 118.0f + 20 + 15 + 2 * 16 &&
                           MinerGUI::crewPlaces(false, true, 1, 1, 2).height == 156.0f,
                       "a crew's panel grows with its name and each row of its lines");
    allPassed &= check(MinerGUI::wrappedRows({100, 100, 100}, 16, 216) == std::vector<int>{0, 0, 1} &&
                           MinerGUI::wrappedRows({300, 40}, 16, 200) == std::vector<int>{0, 1},
                       "a crew's fact that does not fit wraps whole");
}

}  // namespace selftest_detail
