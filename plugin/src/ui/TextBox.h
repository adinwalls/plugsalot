// Plugsalot - GPL-3.0-or-later
// A text box whose copy, cut and paste go through Clipboard instead of JUCE's own (see Clipboard.h).
// Use it for every text box in the plugin.
#pragma once

#include "Clipboard.h"

namespace plugsalot
{

class TextBox : public juce::TextEditor
{
public:
    using juce::TextEditor::TextEditor;

    void copyText()
    {
        if (getPasswordCharacter() == 0 && getHighlightedText().isNotEmpty())
            clipboard->copy(getHighlightedText());
    }

    void cutText()
    {
        if (isReadOnly() || getPasswordCharacter() != 0 || getHighlightedText().isEmpty())
            return;
        copyText();
        insertTextAtCaret({});
    }

    void pasteText()
    {
        if (isReadOnly())
            return;
        clipboard->paste([safe = juce::Component::SafePointer<TextBox>(this)](const juce::String& text)
        {
            if (safe == nullptr || safe->isReadOnly())
                return;
            const auto t = safe->isMultiLine() ? text : text.removeCharacters("\r\n");
            if (t.isNotEmpty())
                safe->insertTextAtCaret(t);
        });
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        switch (clipboardAction(key))
        {
            case Clip::copy:  copyText();  return true;
            case Clip::cut:   cutText();   return true;
            case Clip::paste: pasteText(); return true;
            case Clip::none:  break;
        }
        return juce::TextEditor::keyPressed(key);
    }

    void performPopupMenuAction(int item) override
    {
        switch (item)
        {
            case juce::StandardApplicationCommandIDs::copy:  copyText();  break;
            case juce::StandardApplicationCommandIDs::cut:   cutText();   break;
            case juce::StandardApplicationCommandIDs::paste: pasteText(); break;
            default: juce::TextEditor::performPopupMenuAction(item); break;
        }
    }

private:
    enum class Clip { none, copy, cut, paste };

    // Ctrl+C, X, V (plus Ctrl+Insert, Shift+Delete, Shift+Insert). Some hosts (and some keyboard
    // layouts) deliver the key as the raw control character (0x03, 0x18, 0x16) or with odd
    // modifier flags, so those count too.
    static Clip clipboardAction(const juce::KeyPress& key)
    {
        const auto mods = key.getModifiers();
        const int code = key.getKeyCode();
        const auto ch = key.getTextCharacter();
        if (mods.isAltDown())
            return Clip::none;
        if (mods.isShiftDown() && ! mods.isCtrlDown())
        {
            if (code == juce::KeyPress::insertKey) return Clip::paste;
            if (code == juce::KeyPress::deleteKey) return Clip::cut;
        }
        if (mods.isCtrlDown())
        {
            if (! mods.isShiftDown() && code == juce::KeyPress::insertKey) return Clip::copy;
            if (code == 'V' || code == 'v') return Clip::paste;
            if (code == 'C' || code == 'c') return Clip::copy;
            if (code == 'X' || code == 'x') return Clip::cut;
        }
        if (ch == (juce::juce_wchar) 0x16) return Clip::paste;
        if (ch == (juce::juce_wchar) 0x03) return Clip::copy;
        if (ch == (juce::juce_wchar) 0x18) return Clip::cut;
        return Clip::none;
    }

    juce::SharedResourcePointer<Clipboard> clipboard;
};

} // namespace plugsalot
