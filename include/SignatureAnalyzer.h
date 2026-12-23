#pragma once

#include <vector>
#include <string>
#include "GamePlaces.h"
#include "MiningData.h"
#include "OCREngine.h"

namespace SCMiner {

class SignatureAnalyzer;

// The domain knowledge the OCR vote uses: repair misreads against the
// signature table, reward exact hits, and reject values no signature can
// produce. Shared so the app, the self-test and the --ocr tool all judge
// readings the same way.
OCREngine::ReadingPolicy makeReadingPolicy(SignatureAnalyzer& analyzer);

// Matches a scanned radar signature against the per-mineral signature table
// (signature = mineral base value x cluster size, see MiningData.h).
class SignatureAnalyzer {
public:
    SignatureAnalyzer();

    // Restricts ship-mining matches to one system ("STANTON", "PYRO", "NYX").
    // Pass an empty string to disable filtering.
    void setSystemFilter(const std::string& system);
    std::string getSystemFilter() const;
    // Narrower still: only the ores the tables list for one location
    // ("Pyro II (Monox)", a `location` of ORE_LOCATIONS) - where the
    // player is, read off the game log. A candidate the place does not
    // have is marked out of scope exactly like one outside the system,
    // and the mixes are built without it. Empty, or a location the tables
    // do not know, lifts it. A place with ship rocks of its own
    // (PLACE_SIGNATURES: Nyx I) reads by those alone.
    void setPlaceFilter(const std::string& oreLocation);
    const std::string& placeFilter() const { return placeName_; }
    // Where the ship stands, as far as the ground goes. On a planet or moon
    // the 2,000 family reads "Harvestable/Salvage" (there is no salvage on
    // a body today, and harvestables share the value); out in space it
    // stays "Salvage", and there are no ROC deposits and no hand minables,
    // so those are out of scope there the way an ore of another system is.
    enum class Ground { Unknown, Space, Surface };
    void setGround(Ground ground) { ground_ = ground; chooseTable(); }
    Ground ground() const { return ground_; }
    // A station or city that stands in a place of the tables (GamePlaces'
    // oreLocationAround): that place's ore location - "Glaciem Ring" at
    // Levski - or "". Levski has no rocks and no ore location of its own:
    // in Nyx off open space both tables would count there, and every
    // signature show twice - 7,200 two Bexalite or four, 50 % each (17 Nov
    // 2026). The table follows the place around it instead, as a rock found
    // from there is sent with it (rockPlace): at Levski the usual rocks
    // alone, until the log names another place.
    void setRocksAround(const std::string& oreLocation) {
        around_ = oreLocation;
        usualProved_ = false;
        chooseTable();
    }
    // Which game the log is of: 4 for 4.10, 5 for 5.0, 0 while the log has
    // not said (the app sets it from the log's header). A place's own rocks
    // (PLACE_SIGNATURES: Nyx I) came with 5.0. In 4.10 Nyx I has none, and
    // their halved signatures doubled every match in Nyx off open space:
    // 7,200 read as two Bexalite or four, 50 % each (17 Nov 2026). So a game
    // before 5.0 reads by the usual table alone, as Bedrock 3.0.3 did.
    void setGameGeneration(int generation) { generation_ = generation; chooseTable(); }
    int gameGeneration() const { return generation_; }
    // What a candidate out of scope is out of: "NYX", "Pyro II (Monox)",
    // or "open space"
    std::string scopeName() const {
        if (!placeName_.empty() && !usualProved_) return placeName_;
        return spaceHere() ? std::string("open space") : systemFilter_;
    }
    // True when the last analysis found nothing the place can explain, and
    // handed back what it had anyway - see the note in analyzeSignature
    bool outOfPlace() const { return outOfPlace_; }

    // Which ship rocks are around, by the rule the table follows
    // (chooseTable): a place's own alone (Nyx I's, made of the 5.0 numbers -
    // RockModel in MiningAdvice.h), the usual ones, or either of the two
    enum class Rocks { Usual, Own, Either };
    Rocks rocksHere() const;
    // What two looks of a rock here proved by its figures alone (RockScans::judgeLook): Nyx I's numbers (`own`) or
    // the usual ones. At a place with rocks of its own the usual kind says the ship is off its ground - in an asteroid
    // field beside Nyx I, which the log names Nyx I until another place line (22 December 2026: four asteroids of
    // the usual numbers, the labels by Nyx I's table: Savrilium x2 for one Savrilium) - and the place reads by
    // the usual table, its ores and ground lifted as in open space, its rocks Either (ownRock); Nyx I's numbers proved
    // again bring its own back. Forgotten when the place changes.
    void rocksProved(bool own);
    // Whether a rock is made of Nyx I's numbers (RockScans): where only those rocks are around, or where either may
    // be and its figures fit only those (`fitsOnlyOwn`, RockScans::v5Fits)
    bool ownRock(bool fitsOnlyOwn) const;

    // Analyzes a scanned signature and returns matching candidates,
    // sorted by: available-in-system first, then probability (highest first).
    std::vector<AnalysisResult> analyzeSignature(int scannedSignature);

    // Returns only the most likely result
    AnalysisResult getMostLikely(int scannedSignature);

    // Sets the full-probability window in signature units (default: 30).
    // Deviations beyond ~2x this window score close to zero.
    void setTolerance(int tolerance);

    // Returns a formatted plain-text report of the analysis (console mode)
    std::string generateReport(int scannedSignature);

    // Checks whether a signature is an exact base x cluster match
    bool isExactMatch(int scannedSignature, std::string& outName, int& outClusterSize);

    // True for any value the game can actually show: a single signature, or
    // a sum of two that can be explained in exactly ONE way. A marker over a
    // spot holding two minables carries their sum (39,350 in game is Iron x5
    // plus harvestables x6); without sums the reader could not repair a
    // hesitant digit towards such a value and the scan would not accept it.
    // Uniqueness keeps it honest: with several splits the arithmetic fits
    // almost anything.
    bool isKnownSignature(int scannedSignature);
    // The stricter tier: a single signature, or one ore beside one ground
    // field. A reading may be REPAIRED towards these - one hesitant digit
    // swapped, a stray end glyph dropped - but never towards a two-ore sum:
    // those are accepted only as read. Measured on 1,646 live frames: with
    // sums in the plain table a "6" read as "8" gave 18,960 where 16,960
    // stood; with sums excluded altogether a real 61,620 (a sum) was
    // "repaired" to 81,620 in six frames. Read plainly, both kinds count;
    // repaired, only the single ones.
    bool isSingleSignature(int scannedSignature);
    // Anything the analysis explains to the unit: a single signature, a
    // pair, or the three-ore sums the pair test leaves out. The second
    // reader's test (TextLineReader): on the labelled frames a real 86,000 -
    // three ores and nothing less - is only reachable this way.
    bool explainsExactly(int scannedSignature);

    // Every value a single signature can show where the analyzer stands
    // (Nyx I's own rocks read other values than all the rest), for readers
    // that need to ENUMERATE rather than test: the grid reader scores each
    // of these against the picture and keeps the one that explains it best.
    std::vector<int> knownSignatures() const;

    struct Combination {
        std::string first;    // "4x Silicon"
        std::string second;   // "1x Riccite"
        // ...and the same, taken apart, for building a result row
        std::string firstName, secondName;
        int firstCount = 0, secondCount = 0;
        bool firstIsMineral = false, secondIsMineral = false;
        Rarity rarity = Rarity::None;   // the rarer of two ores
        bool inSelectedSystem = true;   // both parts spawn in the filtered system
    };

    // Ways to explain a value as TWO signatures at the same spot. A marker
    // over a rock holding more than one minable carries their sum - 39,350
    // read in game turned out to be Iron x5 (21,350) plus harvestables x6
    // (18,000). The arithmetic alone rarely settles it (39,350 also splits
    // three other ways), so every possibility is offered and the player, who
    // can see what the rock holds, picks. Empty when the value needs no
    // explaining or when so many splits fit that they explain nothing.
    std::vector<Combination> decomposePairs(int scannedSignature, size_t maxResults = 4);

    // One deposit in a constellation: an ore cluster or a ground field
    struct Term {
        std::string name;
        int count = 0;
        bool isMineral = false;
        Rarity rarity = Rarity::None;
    };
    struct Decomposition {
        std::vector<Term> terms;      // their signatures sum to the value
        double weight = 0.0;          // plausibility, relative within one call
        bool inSelectedSystem = true;
    };
    // Every constellation of deposits whose signatures add up to the value:
    // one ore cluster, two different ores, an ore beside a ground field,
    // three different ores, two ores beside a field. A plausible number - a
    // multiple of 5 in range - is never left unexplained; the player, who
    // sees the rock, picks. Ranked by plausibility: fewer deposits, common
    // ores, cluster sizes the game spawns. This is for SHOWING; it does not
    // change what the reader accepts.
    std::vector<Decomposition> decomposeAll(int scannedSignature, size_t maxResults = 6);

    // In-game values are always exact table entries, so a read that misses
    // can often be repaired by substituting visually confusable digits
    // (6/8, 1/7, 0/8, ...). Tries one substitution first, then two; succeeds
    // only when exactly one candidate lands on a table value, which keeps
    // the correction unambiguous.
    bool snapToExact(int scannedSignature, int& outCorrected);

    // Returns the repaired value, or the input when it is already exact or
    // cannot be repaired unambiguously.
    int canonicalize(int scannedSignature);

    // The signatures that can show where the analyzer stands: the usual
    // table, a place's own rocks alone, or both (see chooseTable)
    struct Table;

private:
    std::string systemFilter_;  // empty = no filter
    std::string placeName_;     // the place filter, "" when none
    std::vector<std::string> placeMinerals_;   // the ores listed at that place
    std::string around_;        // see setRocksAround
    // The place whose rocks the table follows: the place filter's, else the
    // one around a station or city
    const std::string& rocksAt() const { return placeName_.empty() ? around_ : placeName_; }
    bool atPlace(const std::string& mineral) const;
    Ground ground_ = Ground::Unknown;
    int generation_ = 0;        // see setGameGeneration
    // Whether a place's own rocks count: not in a game known to be older
    // than 5.0
    bool ownRocks() const { return generation_ == 0 || generation_ >= 5; }
    // ...and whether the place stood at has rocks of its own
    bool ownRocksHere() const;
    bool usualProved_ = false;  // see rocksProved
    // Off any ground: open space, or a place whose rocks proved the usual kind (rocksProved)
    bool spaceHere() const { return ground_ == Ground::Space || usualProved_; }
    bool outOfPlace_ = false;
    // Chosen by the setters; the first use chooses when none has run
    mutable const Table* table_ = nullptr;
    void chooseTable() const;
    const Table& signatures() const;
    // Whether a ground family can be where the ship stands - see setGround
    bool familyPossible(SignalCategory family) const {
        return !(spaceHere() && (family == SignalCategory::ROCMining || family == SignalCategory::FPSMining));
    }
    // The name a special family is shown under here - see setGround
    std::string shownName(const std::string& name) const {
        return (ground_ == Ground::Surface && !usualProved_ && name == "Salvage") ? "Harvestable/Salvage" : name;
    }
    double tolerance_ = 30.0;

    // Score for one candidate given its deviation (0..100, not normalized)
    double scoreCandidate(double difference, int expectedSignature) const;

    static uint8_t systemMask(const std::string& system);
};

// Where the log puts the ship - or the player, by hand - as the analyzer
// needs it: the place's ores, the rocks around a station or city, and the
// ground (a body, open space, or no idea; a station or a belt the tables
// know counts as space). `place` is placeByLogName's, `inSpace` what the
// log said when it named no place. Application::applyGameState calls it
// on every new place.
inline void standAt(SignatureAnalyzer& analyzer, const GamePlace& place, bool inSpace) {
    using Ground = SignatureAnalyzer::Ground;
    analyzer.setPlaceFilter(place.known() ? place.oreLocation : std::string());
    analyzer.setRocksAround(place.known() ? oreLocationAround(place.name) : std::string());
    analyzer.setGround(!place.known()       ? (inSpace ? Ground::Space : Ground::Unknown)
                       : place.surface == 1 ? Ground::Surface
                       : place.surface == 0 ? Ground::Space
                                            : Ground::Unknown);
}

} // namespace SCMiner
