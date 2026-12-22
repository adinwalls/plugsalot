// Plugsalot - GPL-3.0-or-later
#include "LinuxFocus.h"

#include <X11/Xlib.h>

namespace plugsalot
{

// Xlib's default error handler calls exit(), which takes the whole host down. A focus
// request can legitimately fail (BadMatch when the window isn't viewable, BadWindow
// when the host just destroyed it), so errors from it are swallowed.
static int ignoreXError(Display*, XErrorEvent*) { return 0; }

bool takeSystemKeyboardFocus(juce::Component& c)
{
    static Display* const display = XOpenDisplay(nullptr);
    auto* peer = c.getPeer();
    if (display == nullptr || peer == nullptr)
        return false;
    const auto window = (Window) (juce::pointer_sized_uint) peer->getNativeHandle();
    if (window == 0)
        return false;
    // CurrentTime: JUCE passes the window's last user-activity time, which an
    // embedded window often doesn't have, and the server then ignores the request.
    // Errors arrive asynchronously, so sync inside the guard. The handler is process-wide,
    // so the host's own handler is put back straight afterwards.
    auto previous = XSetErrorHandler(ignoreXError);
    XSetInputFocus(display, window, RevertToParent, CurrentTime);
    XSync(display, False);
    XSetErrorHandler(previous);
    return true;
}

} // namespace plugsalot
