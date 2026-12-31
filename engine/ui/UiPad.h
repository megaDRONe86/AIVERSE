// The choice of a gamepad in the UI documents (UiPad.cpp, docs/gamepad.md). One per UiLayer.
#pragma once
#include <string>

#include <RmlUi/Core.h>

namespace aiverse::ui {

class UiPad {
public:
    static bool pressDefault(Rml::Context& c);   // clicks the first reachable element with the attribute pad-default
    static bool back(Rml::Context& c);           // the same for pad-back
    bool press(Rml::Context& c);                 // clicks the chosen button; without one, the main button
    void move(Rml::Context& c, int dx, int dy);  // to the next button that way; a list without buttons scrolls
    void show(Rml::Context& c, bool on);         // every frame: keeps the choice on something that can be pressed, and the ring on it

private:
    Rml::ObserverPtr<Rml::Element> focus_, ring_;
    float x_ = -1, y_ = -1;   // where the chosen button was drawn last
    Rml::String page_;        // and on which document
    bool shown_ = false;
};

} // namespace aiverse::ui
