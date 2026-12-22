// Plugsalot - GPL-3.0-or-later
// Makes text boxes typeable inside hosts that keep the system keyboard focus.
//
// JUCE only gives a text box the keyboard if the plugin's own window holds the
// system's input focus, but hosts keep that focus on the window around it. So a click in
// any text box asks the system for the keyboard. If the host still keeps it and forwards
// keystrokes instead (Ardour), they reach JUCE with no focused component and would be
// dropped; they are handed to the text box that was last clicked.
#pragma once

#include "LinuxFocus.h"
#include "TextBox.h"

namespace plugsalot
{

class KeyboardFallback final : private juce::MouseListener, private juce::KeyListener
{
public:
    // `insideHost`: false in the standalone app, which has a window of its own and needs no help.
    KeyboardFallback(juce::Component& editorRoot, bool insideHost) : root(editorRoot), takeFocus(insideHost)
    {
        root.addMouseListener(this, true);
        root.addKeyListener(this);
    }

    ~KeyboardFallback() override
    {
        detachFromTopLevel();
        root.removeKeyListener(this);
        root.removeMouseListener(this);
    }

    // Call when the editor is attached to (or moved within) the host window: keys
    // with no focused component are delivered to the window's top-level component.
    void attachToTopLevel()
    {
        auto* top = root.getTopLevelComponent();
        if (top == topLevel.getComponent())
            return;
        detachFromTopLevel();
        topLevel = top;
        if (top != nullptr && top != &root)
            top->addKeyListener(this);
    }

private:
    void detachFromTopLevel()
    {
        if (auto* t = topLevel.getComponent())
            if (t != &root)
                t->removeKeyListener(this);
        topLevel = nullptr;
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        attachToTopLevel();
        // A click in a text box (or on its scroll area) makes it the target; a click anywhere
        // else clears it so keys go back to the host. Read-only text counts, so it can be copied.
        TextBox* box = nullptr;
        for (auto* c = e.eventComponent; c != nullptr && c != &root && box == nullptr; c = c->getParentComponent())
            box = dynamic_cast<TextBox*>(c);
        target = box;
        if (box == nullptr || ! takeFocus || e.mods.isPopupMenu() || ! takeSystemKeyboardFocus(*box))
            return;
        // Focus the box once the system has answered.
        for (int ms : { 30, 120, 300 })
            juce::Timer::callAfterDelay(ms, [this, safeRoot = juce::Component::SafePointer<juce::Component>(&root), box = target]
            {
                if (safeRoot != nullptr && box != nullptr && box == target && ! box->hasKeyboardFocus(false))
                    box->grabKeyboardFocus();
            });
    }

    bool keyPressed(const juce::KeyPress& key, juce::Component*) override
    {
        auto* t = target.getComponent();
        if (t == nullptr || ! t->isShowing() || ! t->isEnabled())
            return false;
        // Only step in when JUCE found no focused component of ours for the key.
        auto* focused = juce::Component::getCurrentlyFocusedComponent();
        if (focused != nullptr && root.isParentOf(focused))
            return false;
        return t->keyPressed(key);
    }

    juce::Component& root;
    const bool takeFocus;
    juce::Component::SafePointer<juce::Component> topLevel;
    juce::Component::SafePointer<TextBox> target;
};

} // namespace plugsalot
