// UEX's vehicles list read (UexVehicles.h): name, hold and box sizes, each
// vehicle as UEX has it. Fetching it is Application's (UexService.cpp).
#include "UexVehicles.h"

#include "MiniJson.h"
#include "UexPrices.h"

#include <cstdlib>

namespace SCMiner {

bool readUexVehicles(const std::string& json, std::vector<UexVehicle>& out, std::string& why) {
    out.clear();
    JsonValue answer;
    if (!parseJson(json, answer, why)) {
        why = "Vehicle list unreadable: " + why;
        return false;
    }
    const JsonValue* data = uexRows(answer, why);
    if (!data) return false;
    for (const JsonValue& row : data->items) {
        UexVehicle v;
        v.name = row.textOr("name");
        v.fullName = row.textOr("name_full");
        if (v.name.empty()) continue;
        v.scu = (int)row.numberOr("scu");
        v.uuid = row.textOr("uuid");
        v.id = (int)row.numberOr("id");
        v.boxes = uexBoxSizes(row.textOr("container_sizes"));
        out.push_back(std::move(v));
    }
    return true;
}

}  // namespace SCMiner
