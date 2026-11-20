// UEX's vehicles list read (UexVehicles.h): name, hold and box sizes, each
// vehicle as UEX has it. Fetching it is Application's (UexService.cpp).
#include "UexVehicles.h"

#include "MiniJson.h"

#include <cstdlib>

namespace SCMiner {

bool readUexVehicles(const std::string& json, std::vector<UexVehicle>& out, std::string& why) {
    out.clear();
    JsonValue answer;
    if (!parseJson(json, answer, why)) {
        why = "Vehicle list unreadable: " + why;
        return false;
    }
    if (answer.textOr("status") != "ok") {
        why = "UEX responded: " + answer.textOr("status", "nothing");
        return false;
    }
    const JsonValue* data = answer.find("data");
    if (!data || data->kind != JsonValue::Kind::Array) {
        why = "Response contained no data";
        return false;
    }
    for (const JsonValue& row : data->items) {
        UexVehicle v;
        v.name = row.textOr("name");
        v.fullName = row.textOr("name_full");
        if (v.name.empty()) continue;
        v.scu = (int)row.numberOr("scu");
        v.uuid = row.textOr("uuid");
        const std::string sizes = row.textOr("container_sizes");
        for (size_t at = 0; at < sizes.size();) {
            size_t end = sizes.find(',', at);
            if (end == std::string::npos) end = sizes.size();
            const int size = std::atoi(sizes.substr(at, end - at).c_str());
            if (size > 0) v.boxes.push_back(size);
            at = end + 1;
        }
        out.push_back(std::move(v));
    }
    return true;
}

}  // namespace SCMiner
