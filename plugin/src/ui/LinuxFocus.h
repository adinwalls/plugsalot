// Plugsalot - GPL-3.0-or-later
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace plugsalot
{

// Asks the X server (XWayland on COSMIC) to send keystrokes straight to the window that holds `c`.
// Hosts keep the keyboard on their own window around the plugin's, and JUCE's own request can be
// ignored, so a text box inside the plugin would not get typing. Returns false if there is no display.
bool takeSystemKeyboardFocus(juce::Component& c);

} // namespace plugsalot
