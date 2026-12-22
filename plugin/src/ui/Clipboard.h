// Plugsalot - GPL-3.0-or-later
// Copy and paste that can't lock up the host.
//
// JUCE answers clipboard requests from the plugin's own event loop, and waits there for other
// programs' answers. In MusicBrew (Qt) both sides share one thread: when text is copied in the
// plugin, Qt asks for it straight away and waits, the plugin can't answer because that same thread
// is waiting, and the whole program freezes (10 seconds, measured). This clipboard has its own X
// connection and its own thread, so it can always answer, and pasting never waits either.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace plugsalot
{

// Use through juce::SharedResourcePointer<Clipboard>. The processor holds one too, so copied text
// stays available after the plugin's window is closed.
class Clipboard final
{
public:
    Clipboard();
    ~Clipboard();

    void copy(const juce::String& text);
    // Calls back on the message thread with the clipboard's text (empty if there is none).
    void paste(std::function<void(const juce::String&)> done);

private:
    class Worker;
    std::unique_ptr<Worker> worker;   // started by the first copy or paste
};

} // namespace plugsalot
