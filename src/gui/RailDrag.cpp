// Dragging the rail's items into the player's own order (RailOrder.h): the
// tools among themselves, the plugins among themselves. A press is a click
// when let go where it was; moved a few pixels, the item follows the pointer
// and the others make room (drawRail), and where it is let go it stays.
#include "GuiInternal.h"
#include "RailOrder.h"

#include <cmath>

namespace SCMiner {

std::string MinerGUI::railKey(RailItem item, const std::string& id) {
    using R = RailItem;
    switch (item) {
        case R::Scan: return "scan";
        case R::Refinery: return "refinery";
        case R::Finder: return "finder";
        case R::Gear: return "gear";
        case R::Shops: return "shops";
        case R::Blueprints: return "blueprints";
        case R::Missions: return "missions";
        case R::Wallet: return "wallet";
        case R::Notes: return "notes";
        case R::Plugin: return "plugin:" + id;
        default: return "";   // the foot's: they stay
    }
}

void MinerGUI::setRailOrder(std::vector<std::string> order) {
    railOrder_ = std::move(order);
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

bool MinerGUI::railPress(int cx, int cy) {
    for (const RailHit& hit : railHits_) {
        if (!hit.rect.Contains((float)cx, (float)cy)) continue;
        const std::string key = railKey(hit.item, hit.id);
        if (key.empty()) return false;   // (a click, at once)
        railDrag_ = {};
        railDropGroup_.clear();
        railDrag_.down = true;
        railDrag_.item = hit.item;
        railDrag_.id = hit.id;
        railDrag_.key = key;
        railDrag_.pressY = railDrag_.y = (float)cy;
        railDrag_.grab = (float)cy - hit.rect.Y;
        SetCapture(hwnd_);
        return true;
    }
    return false;
}

bool MinerGUI::railMove(int cy) {
    if (!railDrag_.down) return false;
    railDrag_.y = (float)cy;
    if (!railDrag_.moving && std::fabs(railDrag_.y - railDrag_.pressY) > scaleF(5)) railDrag_.moving = true;
    if (railDrag_.moving) InvalidateRect(hwnd_, nullptr, FALSE);
    return true;
}

bool MinerGUI::railRelease() {
    if (!railDrag_.down) return false;
    const RailDrag was = railDrag_;
    const std::vector<std::string> group = railDropGroup_;
    railDrag_ = {};   // (before the capture goes: WM_CAPTURECHANGED finds nothing held)
    if (GetCapture() == hwnd_) ReleaseCapture();
    if (!was.moving) {
        railPick(was.item, was.id);   // a click
    } else if (!group.empty()) {
        railOrder_ = RailOrder::merged(railOrder_, group);
        if (onRailOrder_) onRailOrder_(railOrder_);
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
    return true;
}

void MinerGUI::railCancel() {
    if (!railDrag_.down) return;
    railDrag_ = {};
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MinerGUI::railDragForShot(const std::string& key, const std::string& onto, bool drop) {
    // laid out as on screen, then taken by its middle
    float y = -1.0f;
    for (const RailHit& hit : railHits_) {
        if (railKey(hit.item, hit.id) == onto) y = hit.rect.Y + hit.rect.Height / 2;
    }
    if (y < 0.0f) return;
    for (const RailHit& hit : railHits_) {
        if (railKey(hit.item, hit.id) != key) continue;
        railDrag_ = {};
        railDropGroup_.clear();
        railDrag_.down = railDrag_.moving = true;
        railDrag_.item = hit.item;
        railDrag_.id = hit.id;
        railDrag_.key = key;
        railDrag_.grab = hit.rect.Height / 2;
        railDrag_.pressY = hit.rect.Y + railDrag_.grab;
        railDrag_.y = y;
        break;
    }
    if (!railDrag_.down) return;
    if (hwnd_) {
        // the drop's place, as drawn there
        InvalidateRect(hwnd_, nullptr, FALSE);
        UpdateWindow(hwnd_);
    }
    if (drop) railRelease();
}

}  // namespace SCMiner
