// A gamepad in the UI documents: one chosen button that the stick or the d-pad moves, a ring round it (`.pad-ring`), a main button
// and a way back. What can be chosen is what a finger could press right now: a visible <button> (or an element with the attribute
// pad-item) whose middle is not covered, so a window over a page takes the choice by itself. See docs/gamepad.md.
#include "UiPad.h"

#include <algorithm>
#include <cmath>

namespace aiverse::ui {
namespace {

struct Box {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    float midX() const { return (x0 + x1) * 0.5f; }
    float midY() const { return (y0 + y1) * 0.5f; }
};

Box boxOf(Rml::Element* e) {
    const Rml::Vector2f at = e->GetAbsoluteOffset(Rml::BoxArea::Border), size = e->GetBox().GetSize(Rml::BoxArea::Border);
    return {at.x, at.y, at.x + size.x, at.y + size.y};
}

bool inside(Rml::Element* e, const Rml::Element* ancestor) {
    for (; e; e = e->GetParentNode()) if (e == ancestor) return true;
    return false;
}

bool scrolls(Rml::Element* e, bool vertical) {
    const auto& cv = e->GetComputedValues();
    const Rml::Style::Overflow o = vertical ? cv.overflow_y() : cv.overflow_x();
    if (o != Rml::Style::Overflow::Auto && o != Rml::Style::Overflow::Scroll) return false;
    return vertical ? e->GetScrollHeight() > e->GetClientHeight() + 0.5f : e->GetScrollWidth() > e->GetClientWidth() + 0.5f;
}

Rml::Element* scrollBox(Rml::Element* e) {
    for (e = e ? e->GetParentNode() : nullptr; e; e = e->GetParentNode()) if (scrolls(e, true) || scrolls(e, false)) return e;
    return nullptr;
}

// Would a tap reach it? An entry a list has scrolled away counts by the edge of the list next to it.
bool reachable(Rml::Context& c, Rml::Element* e) {
    if (!e || !e->GetOwnerDocument() || !e->IsVisible(true)) return false;
    if (e->GetComputedValues().pointer_events() == Rml::Style::PointerEvents::None) return false;
    const Box b = boxOf(e);
    if (b.x1 - b.x0 < 1 || b.y1 - b.y0 < 1) return false;
    float x = b.midX(), y = b.midY();
    if (Rml::Element* list = scrollBox(e)) {
        const Box l = boxOf(list);
        const float cx = std::clamp(x, l.x0 + 1, std::max(l.x0 + 1, l.x1 - 1)), cy = std::clamp(y, l.y0 + 1, std::max(l.y0 + 1, l.y1 - 1));
        if (cx != x || cy != y) return inside(c.GetElementAtPoint({cx, cy}), list);
    }
    return inside(c.GetElementAtPoint({x, y}), e);
}

void collect(Rml::Context& c, const char* selector, Rml::ElementList& out) {
    for (int i = c.GetNumDocuments() - 1; i >= 0; --i) {
        Rml::ElementDocument* d = c.GetDocument(i);
        if (!d->IsVisible()) continue;
        Rml::ElementList found;
        d->QuerySelectorAll(found, selector);
        for (Rml::Element* e : found) if (reachable(c, e)) out.push_back(e);
    }
}

Rml::Element* first(Rml::Context& c, const char* selector) {
    Rml::ElementList all;
    collect(c, selector, all);
    return all.empty() ? nullptr : all.front();
}

constexpr const char* kItems = "button, [pad-item]";

// From one box to the next in a direction: straight ahead before aside, near before far.
Rml::Element* nextItem(const Rml::ElementList& all, Rml::Element* from, int dx, int dy) {
    const Box a = boxOf(from);
    Rml::Element* best = nullptr;
    float score = 1e30f;
    for (Rml::Element* e : all) {
        if (e == from) continue;
        const Box b = boxOf(e);
        const float mx = b.midX() - a.midX(), my = b.midY() - a.midY();
        const float ahead = mx * float(dx) + my * float(dy);
        if (ahead < 2) continue;
        // the way between the two edges; middles alone would pass over a wide button below a narrow one
        const float gap = std::max(0.f, dx ? (dx > 0 ? b.x0 - a.x1 : a.x0 - b.x1) : (dy > 0 ? b.y0 - a.y1 : a.y0 - b.y1));
        const float aside = dx ? std::max({0.f, b.y0 - a.y1, a.y0 - b.y1}) : std::max({0.f, b.x0 - a.x1, a.x0 - b.x1});
        const float off = std::abs(dx ? my : mx);
        if (aside > 0 && aside > ahead * 2) continue;   // rather beside than ahead
        const float s = gap + ahead * 0.2f + aside * 3 + off * 0.3f;
        if (s < score) { score = s; best = e; }
    }
    return best;
}

} // namespace

bool UiPad::pressDefault(Rml::Context& c) {
    Rml::Element* e = first(c, "[pad-default]");
    if (e) e->Click();
    return e != nullptr;
}

bool UiPad::back(Rml::Context& c) {
    Rml::Element* e = first(c, "[pad-back]");
    if (e) e->Click();
    return e != nullptr;
}

bool UiPad::press(Rml::Context& c) {
    Rml::Element* e = shown_ ? focus_.get() : nullptr;
    if (!e || !reachable(c, e)) return pressDefault(c);
    e->Click();
    return true;
}

void UiPad::move(Rml::Context& c, int dx, int dy) {
    if (!dx && !dy) return;
    Rml::Element* from = focus_.get();
    if (!from || !reachable(c, from)) { show(c, true); return; }   // the first push only shows where one is
    Rml::ElementList all;
    collect(c, kItems, all);
    if (Rml::Element* to = nextItem(all, from, dx, dy)) {
        focus_ = to->GetObserverPtr();
        if (scrollBox(to)) to->ScrollIntoView(Rml::ScrollIntoViewOptions(Rml::ScrollAlignment::Nearest, Rml::ScrollAlignment::Nearest));
    } else {   // nothing to choose that way: a list of plain text scrolls
        Rml::ElementList boxes;
        from->GetOwnerDocument()->QuerySelectorAll(boxes, "*");
        for (Rml::Element* e : boxes) {
            if (!scrolls(e, dy != 0) || !reachable(c, e)) continue;
            if (dy) e->SetScrollTop(e->GetScrollTop() + float(dy) * e->GetClientHeight() * 0.3f);
            else e->SetScrollLeft(e->GetScrollLeft() + float(dx) * e->GetClientWidth() * 0.3f);
            break;
        }
    }
}

void UiPad::show(Rml::Context& c, bool on) {
    shown_ = on;
    Rml::Element* e = on ? focus_.get() : nullptr;
    if (on && !(e && reachable(c, e))) {
        const bool rebuilt = !e;   // the page was built anew (a list, another language): the button in the same place
        e = nullptr;
        if (rebuilt && x_ >= 0) {
            Rml::ElementList all;
            collect(c, kItems, all);
            for (Rml::Element* i : all)
                if (const Box b = boxOf(i); x_ > b.x0 && x_ < b.x1 && y_ > b.y0 && y_ < b.y1 &&
                    i->GetOwnerDocument()->GetSourceURL() == page_) { e = i; break; }
        }
        if (!e) e = first(c, "[pad-default]");
        if (!e) e = first(c, kItems);
        focus_ = e ? e->GetObserverPtr() : Rml::ObserverPtr<Rml::Element>();
    }
    Rml::Element* ring = ring_.get();
    Rml::ElementDocument* page = e ? e->GetOwnerDocument() : nullptr;
    if (ring && ring->GetOwnerDocument() != page) {
        if (Rml::Element* parent = ring->GetParentNode()) parent->RemoveChild(ring);
        ring = nullptr;
    }
    if (!page) { x_ = y_ = -1; return; }
    const Box b = boxOf(e);
    x_ = b.midX(); y_ = b.midY(); page_ = page->GetSourceURL();
    if (!ring) {
        Rml::ElementPtr made = page->CreateElement("div");
        made->SetClass("pad-ring", true);
        made->SetProperty("position", "absolute");
        made->SetProperty("box-sizing", "border-box");
        made->SetProperty("pointer-events", "none");
        ring = page->AppendChild(std::move(made));
        ring_ = ring->GetObserverPtr();
    }
    const Rml::Vector2f origin = page->GetAbsoluteOffset(Rml::BoxArea::Padding);
    const float edge = 4 * c.GetDensityIndependentPixelRatio();
    const auto px = [](float v) { return Rml::Property(std::round(v), Rml::Unit::PX); };
    ring->SetProperty(Rml::PropertyId::Left, px(b.x0 - origin.x - edge));
    ring->SetProperty(Rml::PropertyId::Top, px(b.y0 - origin.y - edge));
    ring->SetProperty(Rml::PropertyId::Width, px(b.x1 - b.x0 + 2 * edge));
    ring->SetProperty(Rml::PropertyId::Height, px(b.y1 - b.y0 + 2 * edge));
}

} // namespace aiverse::ui
