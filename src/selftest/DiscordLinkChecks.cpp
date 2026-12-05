// The self-test of the Discord link's core (DiscordLink.h): the code as it
// goes and the link's post, every answer of the service read strictly - a
// link made, each refusal, a handle's link with its rep and newest reasons,
// a crew's link in the list - and the words the rep is shown with. The
// answers are the contract's examples (CONTRACT_link.md). Nothing here talks
// to the service.
#include "SelfTestSupport.h"

#include "Crews.h"
#include "DiscordLink.h"

namespace selftest_detail {

void checkDiscordLink(bool& allPassed) {
    namespace L = SCMiner::DiscordLink;
    namespace C = SCMiner::Crews;
    const std::string minus = "\xE2\x88\x92";   // U+2212, the minus sign

    // ---- the code as it goes, and the post ----
    {
        const bool typed = L::code("k7qm-4p") == "K7QM4P" && L::code(" K7Q M4P\r\n") == "K7QM4P" &&
                           L::code("K7Q\xC2\xA0M4P") == "K7QM4P" && L::code("k-7-q-m-4-p") == "K7QM4P";
        const bool refused = L::code("K7QM4").empty() && L::code("K7QM4PX").empty() && L::code("K7QM40").empty() &&
                             L::code("K7QMIP").empty() && L::code("K7QM1P").empty() && L::code("K7QMLP").empty() &&
                             L::code("K7QM4\xC3\x84").empty() && L::code("K7QM.P").empty() && L::code("").empty();
        allPassed &= check(typed && refused,
                           "Discord link: a code goes in upper case without white space and dashes, and only as six "
                           "of its letters - none of 0 O 1 I L, nothing else");
        const std::string body = L::body("k7qm-4p", "Ravaxx", "3.1.0");
        allPassed &= check(body == "{\"code\":\"K7QM4P\",\"handle\":\"Ravaxx\",\"version\":\"3.1.0\"}" &&
                               L::body("K7QM4", "Ravaxx", "3.1.0").empty() && L::body("K7QM4P", "", "3.1.0").empty() &&
                               L::body("K7QM4P", "Rav axx", "3.1.0").empty(),
                           "Discord link: the post carries the code as it goes, the handle off the game and the "
                           "version - nothing without a code or a handle of the game's form (got " + body + ")");
        allPassed &= check(L::statePath("Ravaxx") == "/v1/link/Ravaxx" && L::statePath("Iron_Lark-7") == "/v1/link/Iron_Lark-7" &&
                               L::statePath("../crews").empty() && L::statePath("").empty(),
                           "Discord link: a handle's link is asked at /v1/link/<handle>, for a handle of the game's form alone");
    }
    // ---- what came of a code sent ----
    {
        using O = L::Outcome;
        allPassed &= check(L::outcome(200, "") == O::Linked && L::outcome(404, "code") == O::BadCode &&
                               L::outcome(409, "taken") == O::Taken && L::outcome(429, "limited") == O::Limited &&
                               L::outcome(0, "") == O::NoConnection && L::outcome(502, "") == O::NoConnection &&
                               L::outcome(400, "code") == O::Refused && L::outcome(400, "handle") == O::Refused &&
                               L::outcome(411, "") == O::Refused && L::outcome(413, "") == O::Refused &&
                               L::outcome(415, "") == O::Refused && L::outcome(404, "gone") == O::Refused &&
                               L::outcome(409, "most") == O::Refused,
                           "Discord link: a code sent is linked, a code that does not work, a handle taken, too many "
                           "tries, no connection or turned down - by the status and the refusal's code");
        const L::Sent linked =
            L::sent(200, "{\"ok\": true, \"handle\": \"Ravaxx\", \"discord\": \".ravaxx\", \"rep\": {\"plus\": 12, \"minus\": 1}}");
        allPassed &= check(linked.outcome == O::Linked && linked.link.read && linked.link.handle == "Ravaxx" &&
                               linked.link.discord == ".ravaxx" && linked.link.rep.plus == 12 && linked.link.rep.minus == 1,
                           "Discord link: a link made is read with its handle, the account's name and the rep");
        const L::Sent code = L::sent(404, "{\"ok\": false, \"error\": \"no such code\", \"code\": \"code\"}");
        const L::Sent taken = L::sent(409, "{\"ok\": false, \"error\": \"handle taken\", \"code\": \"taken\"}");
        const L::Sent odd = L::sent(200, "{\"ok\": true, \"handle\": \"Ravaxx\", \"discord\": \"Not A Name\", \"rep\": {\"plus\": 0, \"minus\": 0}}");
        const L::Sent none = L::sent(200, "{\"ok\": true}");
        allPassed &= check(code.outcome == O::BadCode && code.code == "code" && code.status == 404 &&
                               taken.outcome == O::Taken && !taken.link.read && odd.outcome == O::NoConnection &&
                               none.outcome == O::NoConnection,
                           "Discord link: a refusal keeps its status and code, and a 200 whose answer has not the "
                           "contract's form counts as no answer");
    }
    // ---- a handle's link ----
    {
        const L::State unlinked = L::state("{\"ok\": true, \"linked\": false}");
        allPassed &= check(unlinked.read && !unlinked.linked && unlinked.discord.empty() && !L::state("{\"ok\": false}").read &&
                               !L::state("{\"ok\": true, \"linked\": \"no\"}").read && !L::state("not json").read,
                           "Discord link: a handle not linked is read as such, an answer out of form not at all");
        const std::string reason = "{\"value\": 1, \"reason\": \"Steady turret work, stayed till the end.\", "
                                   "\"giver\": \"Keeger Kid\", \"at\": 1796000000}";
        const std::string against = "{\"value\": -1, \"reason\": \"Left halfway through the run.\", "
                                    "\"giver\": \"dustwalker\", \"at\": 1795900000}";
        const std::string head = "{\"ok\": true, \"linked\": true, \"handle\": \"Ravaxx\", \"discord\": \".ravaxx\", "
                                 "\"since\": 1795000000, \"rep\": {\"plus\": 12, \"minus\": 1}, \"recent\": [";
        const L::State linked = L::state(head + reason + ", " + against + "]}");
        allPassed &= check(linked.read && linked.linked && linked.handle == "Ravaxx" && linked.discord == ".ravaxx" &&
                               linked.since == 1795000000 && linked.rep.plus == 12 && linked.rep.minus == 1 &&
                               linked.recent.size() == 2 && linked.recent[0].value == 1 &&
                               linked.recent[0].giver == "Keeger Kid" && linked.recent[0].at == 1796000000 &&
                               linked.recent[1].value == -1 && linked.recent[1].reason == "Left halfway through the run.",
                           "Discord link: a handle's link is read with the account's name, since when, the rep and "
                           "the newest reasons in their order");
        // reasons out of form are left out, the rest kept; no more than five
        const std::string bad = "{\"value\": 2, \"reason\": \"Two at once is no vote.\", \"giver\": \"Orin\", \"at\": 1}, "
                                "{\"value\": 1, \"reason\": \"Short.\", \"giver\": \"Orin\", \"at\": 1}, "
                                "{\"value\": 1, \"reason\": \"A reason of two\\nlines.\", \"giver\": \"Orin\", \"at\": 1}, "
                                "{\"value\": 1, \"reason\": \"No giver named for it.\", \"giver\": \"\", \"at\": 1}, "
                                "{\"value\": 1, \"reason\": \"A giver past his room.\", \"giver\": \"" +
                                std::string(33, 'g') + "\", \"at\": 1}, "
                                "{\"value\": 1, \"reason\": \"No time to it at all.\", \"giver\": \"Orin\"}";
        const L::State sorted = L::state(head + bad + ", " + reason + "]}");
        std::string six = reason;
        for (int k = 0; k < 5; k++) six += ", " + reason;
        const L::State most = L::state(head + six + "]}");
        allPassed &= check(sorted.read && sorted.recent.size() == 1 && sorted.recent[0].giver == "Keeger Kid" &&
                               most.read && most.recent.size() == 5,
                           "Discord link: a reason out of form - its value, its length, a second line, its giver, "
                           "its time - is left out, and no more than five are taken");
        const bool noSince = !L::state("{\"ok\": true, \"linked\": true, \"handle\": \"Ravaxx\", \"discord\": \".ravaxx\", "
                                       "\"rep\": {\"plus\": 1, \"minus\": 0}, \"recent\": []}").read;
        const bool badRep = !L::state("{\"ok\": true, \"linked\": true, \"handle\": \"Ravaxx\", \"discord\": \".ravaxx\", "
                                      "\"since\": 1795000000, \"rep\": {\"plus\": -1, \"minus\": 0}, \"recent\": []}").read;
        allPassed &= check(noSince && badRep, "Discord link: a link without its since, or with a rep below 0, is not read");
    }
    // ---- a crew's link in the list ----
    {
        const std::string crew = "{\"id\": \"3f9c0a7d21b84e65\", \"handle\": \"Ravaxx\", \"discord\": \".ravaxx\", "
                                 "\"text\": \"MOLE run in the Keeger Belt, need 2 turret operators.\", \"ship\": \"Argo MOLE\", "
                                 "\"place\": \"Nyx - Keeger Belt\", \"tz\": 60, \"channel\": \"LIVE\", \"posted\": 1796100000, "
                                 "\"ends\": 1796110800";
        const auto listOf = [&](const std::string& more) {
            return C::list("{\"ok\": true, \"generated\": 1796100100, \"crews\": [" + crew + more + "}]}");
        };
        const C::List linked = listOf(", \"linked\": true, \"rep\": {\"plus\": 12, \"minus\": 1}, \"test\": true");
        const C::List plain = listOf("");
        const C::List unlinked = listOf(", \"linked\": false");
        allPassed &= check(linked.read && linked.crews.size() == 1 && linked.crews[0].linked && linked.crews[0].rep.plus == 12 &&
                               linked.crews[0].rep.minus == 1 && linked.crews[0].test && plain.crews.size() == 1 &&
                               !plain.crews[0].linked && plain.crews[0].rep.plus == 0 && !plain.crews[0].test &&
                               unlinked.crews.size() == 1 && !unlinked.crews[0].linked,
                           "Discord link: a crew in the list carries its link, its rep and whether it is a test crew - "
                           "none of them where a service from before the link lists none");
        const C::List wrong = listOf(", \"linked\": \"yes\"");
        const C::List minusRep = listOf(", \"linked\": true, \"rep\": {\"plus\": 1, \"minus\": -1}");
        const C::List halfRep = listOf(", \"linked\": true, \"rep\": {\"plus\": 1.5, \"minus\": 0}");
        const C::List testWord = listOf(", \"test\": 1");
        allPassed &= check(wrong.read && wrong.crews.empty() && wrong.skipped == 1 && minusRep.crews.empty() &&
                               halfRep.crews.empty() && testWord.crews.empty(),
                           "Discord link: a crew whose link, rep or test mark is out of form is skipped");
        const C::List later = listOf(", \"name\": \"Keeger Belt run\", \"voice\": \"https://discord.gg/abc123\", \"linked\": true");
        allPassed &= check(later.crews.size() == 1 && later.crews[0].linked,
                           "Discord link: a crew with keys the app does not know yet is read all the same");
    }
    // ---- the words ----
    {
        const L::Rep both{12, 1}, plus{3, 0}, against{0, 1}, none{0, 0};
        allPassed &= check(L::repWords(both) == "+12 " + minus + "1" && L::repWords(plus) == "+3" &&
                               L::repWords(against) == minus + "1" && L::repWords(none).empty() && L::repShown(both) &&
                               L::repShown(against) && !L::repShown(none) && L::plusWords(both) == "+12" &&
                               L::minusWords(both) == minus + "1" && L::minusWords(plus).empty(),
                           "Discord link: the rep is written \"+12 " + minus + "1\" (a minus sign), each part only "
                           "above 0, and shown only where one is");
        allPassed &= check(L::valueWords(1) == "+1" && L::valueWords(-1) == minus + "1" && L::ageWords(40) == "just now" &&
                               L::ageWords(25 * 60) == "25 min ago" && L::ageWords(5 * 3600 + 12 * 60) == "5 h 12 min ago" &&
                               L::ageWords(86400) == "1 day ago" && L::ageWords(3 * 86400 + 5) == "3 days ago",
                           "Discord link: a reason's vote is +1 or " + minus + "1, its age as a crew's, from a day on in days");
        allPassed &= check(L::sameHandle("RaVaxx", "ravaxx") && !L::sameHandle("Ravaxx", "Ravaxx2") &&
                               L::handleKey("Iron_Lark-7") == "iron_lark-7",
                           "Discord link: handles are the same one case aside");
    }
}

}  // namespace selftest_detail
