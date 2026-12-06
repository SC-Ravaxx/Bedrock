// What a ship's hold really takes (CargoPack.h): each grid packed in layers
// - k layers of tall boxes, lanes two wide along it, then flat layers -, the
// best of every k and both ways round kept; then as much of it as is
// wanted, each box's room filled with what fits in it, fewest boxes first.
#include "CargoPack.h"

#include "CargoGridData.h"
#include "TextTools.h"
#include "UexVehicles.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <climits>

namespace SCMiner {
namespace CargoPack {

namespace {

// a box: its footprint (a across, b along) and how high
struct Shape {
    int size, a, b, h;
};
constexpr std::array<Shape, 7> SHAPES = {{{1, 1, 1, 1},
                                          {2, 1, 2, 1},
                                          {4, 2, 2, 1},
                                          {8, 2, 2, 2},
                                          {16, 2, 4, 2},
                                          {24, 2, 6, 2},
                                          {32, 2, 8, 2}}};

const Shape* shapeOf(int size) {
    for (const Shape& s : SHAPES) {
        if (s.size == size) return &s;
    }
    return nullptr;
}

// Whether the grid takes the box at all: its sides against the biggest box's
bool takes(const Grid& g, const Shape& s) {
    std::array<int, 3> d = {s.a, s.b, s.h};
    std::sort(d.begin(), d.end());
    return d[0] <= g.small && d[1] <= g.mid && d[2] <= g.big;
}

struct Packed {
    int scu = 0, count = 0;
    std::map<int, int> boxes;
    void add(int size, int n) {
        if (n <= 0) return;
        boxes[size] += n;
        scu += size * n;
        count += n;
    }
    void add(const Packed& o, int times = 1) {
        for (const auto& [size, n] : o.boxes) add(size, n * times);
    }
    bool better(const Packed& o) const { return scu != o.scu ? scu > o.scu : count < o.count; }
};

// A strip one wide and n long, flat: 2s along it, then 1s
Packed strip(int n, bool two, bool one) {
    Packed p;
    if (n <= 0) return p;
    const int twos = two ? n / 2 : 0;
    p.add(2, twos);
    if (one) p.add(1, n - 2 * twos);
    return p;
}

// A flat layer A x B, one high: 2 x 2s, then the strips left
Packed flat(int A, int B, bool four, bool two, bool one) {
    Packed best;
    for (int turn = 0; turn < 2; turn++) {
        const int a = turn ? B : A, b = turn ? A : B;
        Packed p;
        if (four) {
            p.add(4, (a / 2) * (b / 2));
            p.add(strip(b, two, one), a % 2);               // the odd column, b long
            p.add(strip(a - a % 2, two, one), b % 2);       // the odd row
        } else if (two) {
            // 2s in rows along b, then the odd cells
            const int perRow = b / 2;
            p.add(2, perRow * a);
            if (b % 2) p.add(strip(a, true, one), 1);       // the last column, dominoes across
        } else if (one) {
            p.add(1, a * b);
        }
        if (p.better(best)) best = p;
    }
    return best;
}

// The best lane of length L, two wide and two high: tall boxes along it
// (lengths 2, 4, 6, 8 of the allowed), the rest flat, two layers
Packed lane(int L, const std::vector<const Shape*>& tall, bool four, bool two, bool one) {
    // the most of the length covered, in the fewest boxes
    std::vector<int> cover(L + 1, INT_MAX), last(L + 1, -1);
    cover[0] = 0;
    for (int x = 1; x <= L; x++) {
        for (size_t i = 0; i < tall.size(); i++) {
            const int len = tall[i]->b;
            if (len <= x && cover[x - len] != INT_MAX && cover[x - len] + 1 < cover[x]) {
                cover[x] = cover[x - len] + 1;
                last[x] = (int)i;
            }
        }
    }
    Packed best;
    for (int x = L; x >= 0; x--) {
        if (cover[x] == INT_MAX) continue;
        Packed p;
        for (int at = x; at > 0; at -= tall[(size_t)last[at]]->b) p.add(tall[(size_t)last[at]]->size, 1);
        p.add(flat(2, L - x, four, two, one), 2);
        if (p.better(best)) best = p;
    }
    return best;
}

Packed packGrid(const Grid& g, const std::vector<int>& sizes) {
    const auto offered = [&](int size) {
        const Shape* s = shapeOf(size);
        return s && std::find(sizes.begin(), sizes.end(), size) != sizes.end() && takes(g, *s);
    };
    std::vector<const Shape*> tall;
    for (const Shape& s : SHAPES) {
        if (s.h == 2 && offered(s.size)) tall.push_back(&s);
    }
    const bool four = offered(4), two = offered(2), one = offered(1);
    Packed best;
    for (int turn = 0; turn < 2; turn++) {
        const int W = turn ? g.l : g.w, L = turn ? g.w : g.l;
        const int most = tall.empty() ? 0 : g.h / 2;
        for (int k = 0; k <= most; k++) {
            Packed p;
            if (k > 0) {
                p.add(lane(L, tall, four, two, one), (W / 2) * k);
                p.add(flat(1, L, false, two, one), 2 * k * (W % 2));   // the odd lane, two high
            }
            p.add(flat(W, L, four, two, one), g.h - 2 * k);
            if (p.better(best)) best = p;
        }
    }
    return best;
}

// The fewest boxes of `sizes` (each no bigger than `room`) making exactly n;
// INT_MAX where none do. `how` the box taken last for each
void change(int room, const std::vector<int>& sizes, int most, std::vector<int>& fewest, std::vector<int>& how) {
    fewest.assign((size_t)most + 1, INT_MAX);
    how.assign((size_t)most + 1, 0);
    fewest[0] = 0;
    for (int n = 1; n <= most; n++) {
        for (int s : sizes) {
            if (s > room || s > n || fewest[(size_t)(n - s)] == INT_MAX) continue;
            if (fewest[(size_t)(n - s)] + 1 < fewest[(size_t)n]) {
                fewest[(size_t)n] = fewest[(size_t)(n - s)] + 1;
                how[(size_t)n] = s;
            }
        }
    }
}

}  // namespace

Load fit(const std::vector<Grid>& grids, const std::vector<int>& sizes, int want) {
    Load out;
    std::vector<std::pair<int, size_t>> rooms;   // every box of the fullest packing, and its grid
    out.grids.resize(grids.size());
    for (size_t i = 0; i < grids.size(); i++) {
        const Packed p = packGrid(grids[i], sizes);
        out.capacity += p.scu;
        out.grids[i].capacity = p.scu;
        for (const auto& [size, n] : p.boxes) rooms.insert(rooms.end(), (size_t)n, {size, i});
    }
    const auto put = [&](int size, size_t grid) {
        out.boxes[size]++;
        out.grids[grid].boxes[size]++;
        out.grids[grid].scu += size;
    };
    if (want < 0 || want >= out.capacity) {
        for (const auto& [r, grid] : rooms) put(r, grid);
        out.scu = out.capacity;
        return out;
    }
    // Less is wanted: each box's room holds any of the sizes no bigger than
    // it - a 32's lane takes 24 + 8 or 16 + 16, a 4's room two 2s. The
    // biggest rooms first, each as full as what is still wanted lets it be
    std::vector<int> offered;
    for (int s : sizes) {
        if (shapeOf(s)) offered.push_back(s);
    }
    // (the biggest first; of one size, the first grid first)
    std::stable_sort(rooms.begin(), rooms.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::map<int, std::pair<std::vector<int>, std::vector<int>>> made;   // room -> fewest, how
    int left = want;
    for (const auto& [r, grid] : rooms) {
        if (left <= 0) break;
        if (!made.count(r)) change(r, offered, r, made[r].first, made[r].second);
        const std::vector<int>& fewest = made[r].first;
        const std::vector<int>& how = made[r].second;
        int a = (std::min)(r, left);
        while (a > 0 && fewest[(size_t)a] == INT_MAX) a--;
        for (int n = a; n > 0; n -= how[(size_t)n]) put(how[(size_t)n], grid);
        left -= a;
    }
    out.scu = want - left;
    return out;
}

std::vector<Grid> gridsOf(const std::string& ship, const std::vector<UexVehicle>* vehicles, std::string* name,
                          const std::string& module, std::vector<std::string>* modules) {
    const std::string want = TextTools::lowerAscii(ship);
    std::string uuid;
    if (vehicles) {
        for (const UexVehicle& v : *vehicles) {
            if (!v.uuid.empty() &&
                (TextTools::lowerAscii(v.fullName) == want || TextTools::lowerAscii(v.name) == want)) {
                uuid = v.uuid;
            }
        }
    }
    const ShipCargo* found = nullptr;
    size_t longest = 0;
    for (const ShipCargo& s : SHIP_CARGO) {
        if (TextTools::lowerAscii(s.ship) == want || s.uuid == uuid || s.uuid == ship ||
            TextTools::lowerAscii(s.name) == want) {
            found = &s;
            break;
        }
        // "Drake Caterpillar Best In Show Edition": the longest game name it starts with
        const std::string n = TextTools::lowerAscii(s.name);
        if (!n.empty() && want.size() > n.size() && want.compare(0, n.size(), n) == 0 && want[n.size()] == ' ' &&
            n.size() > longest) {
            longest = n.size();
            found = &s;
        }
    }
    std::vector<Grid> out;
    if (!found) return out;
    if (name) *name = found->name;
    // (its default's line comes first, the other modules' after it, the
    // same class)
    const std::string wanted = TextTools::lowerAscii(module);
    const ShipCargo* fitted = found;
    for (const ShipCargo* s = found; s != std::end(SHIP_CARGO) && std::string(s->ship) == found->ship; ++s) {
        if (modules && *found->module) modules->push_back(s->module);
        if (!wanted.empty() && TextTools::lowerAscii(s->module) == wanted) fitted = s;
    }
    for (int i = fitted->first; i < fitted->first + fitted->count; i++) {
        const CargoGridSpec& c = CARGO_GRIDS[i];
        out.push_back({c.w, c.l, c.h, c.small, c.mid, c.big, c.port});
    }
    return out;
}

}  // namespace CargoPack
}  // namespace SCMiner
