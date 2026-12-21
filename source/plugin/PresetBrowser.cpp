// outSIDer – SID synthesizer
// Copyright (C) 2026  Frank "Xenox" Neumann / Particular Sound
// SPDX-License-Identifier: GPL-3.0-or-later

#include "PresetBrowser.h"
#include "Presets.h"

using namespace juce;

// ===========================================================================
// The scrollable two column list
// ===========================================================================

class PresetBrowser::List final : public Component
{
public:
    explicit List (PresetBrowser& o) : owner (o) {}

    static constexpr int rowH = 40, gap = 10;

    void update()
    {
        const int rows = ((int) owner.visible.size() + 1) / 2;
        setSize (getWidth(), jmax (1, rows * (rowH + 6)));
        confirm = -1;
        repaint();
    }

    Rectangle<int> cell (int n) const
    {
        const int w = (getWidth() - gap) / 2;
        return { (n % 2) * (w + gap), (n / 2) * (rowH + 6), w, rowH };
    }

    int cellAt (Point<int> p) const
    {
        for (int n = 0; n < (int) owner.visible.size(); ++n)
            if (cell (n).contains (p)) return n;
        return -1;
    }

    Rectangle<int> trashArea (int n) const   { return cell (n).removeFromRight (40); }
    Rectangle<int> deleteArea (int n) const  { auto c = cell (n); c.removeFromRight (8); return c.removeFromRight (150).removeFromLeft (70).reduced (0, 7); }
    Rectangle<int> cancelArea (int n) const  { auto c = cell (n); c.removeFromRight (8); return c.removeFromRight (75).reduced (0, 7); }

    void paint (Graphics& g) override
    {
        using namespace colours;
        if (owner.visible.empty())
        {
            g.setFont (fonts::caption());
            g.setColour (dim);
            g.drawText ("NO PRESETS FOUND", getLocalBounds().withHeight (80), Justification::centred, false);
            return;
        }

        for (int n = 0; n < (int) owner.visible.size(); ++n)
        {
            const auto& e = owner.entries[(size_t) owner.visible[(size_t) n]];
            auto r = cell (n).toFloat();
            const bool cur = e.id == owner.currentId;

            g.setColour (cur ? pillOn : (n == hover ? pill.brighter (0.05f) : pill));
            g.fillRoundedRectangle (r, 10.0f);
            g.setColour (cur ? accent.withAlpha (0.7f) : pillBorder);
            g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.0f);

            auto inner = cell (n).reduced (16, 0);

            if (n == confirm)
            {
                g.setFont (fonts::get (12.5f, fonts::Weight::SemiBold, 0.03f));
                g.setColour (text);
                g.drawText ("Delete \"" + e.name + "\"?", inner.withTrimmedRight (160), Justification::centredLeft, true);
                auto d = deleteArea (n).toFloat(), c = cancelArea (n).toFloat();
                g.setColour (accent);
                g.fillRoundedRectangle (d, d.getHeight() / 2);
                g.setColour (pillOn);
                g.fillRoundedRectangle (c, c.getHeight() / 2);
                g.setFont (fonts::get (11.0f, fonts::Weight::Bold, 0.08f));
                g.setColour (Colours::black);
                g.drawText ("DELETE", d, Justification::centred, false);
                g.setColour (text);
                g.drawText ("CANCEL", c, Justification::centred, false);
                continue;
            }

            // tags on the right
            auto tags = inner.removeFromRight (130);
            if (e.user && n == hover)
            {
                // trash icon
                auto t = trashArea (n).toFloat().withSizeKeepingCentre (14.0f, 16.0f);
                g.setColour (n == hoverTrash ? accent : dim);
                g.drawRoundedRectangle (t.withTrimmedTop (4.0f), 2.0f, 1.3f);
                g.drawLine (t.getX() - 2.0f, t.getY() + 3.0f, t.getRight() + 2.0f, t.getY() + 3.0f, 1.3f);
                g.drawLine (t.getCentreX() - 3.0f, t.getY(), t.getCentreX() + 3.0f, t.getY(), 1.3f);
                tags.removeFromRight (30);
            }
            g.setFont (fonts::get (9.5f, fonts::Weight::SemiBold, 0.14f));
            g.setColour (dim);
            g.drawText (e.category.toUpperCase(), tags, Justification::centredRight, false);
            if (e.user)
            {
                const int tw = (int) GlyphArrangement::getStringWidth (g.getCurrentFont(), e.category.toUpperCase());
                auto ut = tags.withTrimmedRight (tw + 10).removeFromRight (40).withSizeKeepingCentre (40, 18).toFloat();
                g.setColour (accent.withAlpha (0.18f));
                g.fillRoundedRectangle (ut, 9.0f);
                g.setColour (accent);
                g.drawText ("USER", ut, Justification::centred, false);
            }

            // long names get a smaller font first, so that e.g. "… Snare1" and "… Snare2" stay apart
            const auto weight = cur ? fonts::Weight::Bold : fonts::Weight::SemiBold;
            float size = 13.5f;
            auto font = fonts::get (size, weight, 0.02f);
            const float room = (float) inner.getWidth() - 4.0f;
            const float w = GlyphArrangement::getStringWidth (font, e.name);
            if (w > room)
            {
                size = jmax (10.0f, size * room / w);
                font = fonts::get (size, weight, 0.0f);
            }
            g.setFont (font);
            g.setColour (cur ? accent : text);
            g.drawText (e.name, inner, Justification::centredLeft, true);
        }
    }

    void mouseMove (const MouseEvent& e) override
    {
        const int h = cellAt (e.getPosition());
        int ht = -1;
        if (h >= 0 && owner.entries[(size_t) owner.visible[(size_t) h]].user && trashArea (h).contains (e.getPosition())) ht = h;
        if (h != hover || ht != hoverTrash) { hover = h; hoverTrash = ht; repaint(); }
    }

    void mouseExit (const MouseEvent&) override { hover = hoverTrash = -1; repaint(); }

    void mouseUp (const MouseEvent& e) override
    {
        const int n = cellAt (e.getPosition());
        if (n < 0) { confirm = -1; repaint(); return; }
        const auto& entry = owner.entries[(size_t) owner.visible[(size_t) n]];

        if (n == confirm)
        {
            if (deleteArea (n).contains (e.getPosition()) && owner.onDelete) { confirm = -1; owner.onDelete (entry); return; }
            if (cancelArea (n).contains (e.getPosition())) { confirm = -1; repaint(); }
            return;
        }
        confirm = -1;

        if (entry.user && trashArea (n).contains (e.getPosition()))
        {
            confirm = n;
            repaint();
            return;
        }

        if (owner.onSelect) owner.onSelect (entry.id);
        if (e.getNumberOfClicks() >= 2) owner.close();
    }

private:
    PresetBrowser& owner;
    int hover = -1, hoverTrash = -1, confirm = -1;
};

// ===========================================================================

void PresetNameButton::paintButton (Graphics& g, bool over, bool down)
{
    using namespace colours;
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (down ? pillOn : (over ? pill.brighter (0.06f) : pill));
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    g.setColour (over ? faint : pillBorder);
    g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.0f);

    auto inner = getLocalBounds().reduced (18, 0);
    // chevron
    const float ax = (float) inner.getRight() - 4.0f, ay = r.getCentreY();
    Path arrow;
    arrow.startNewSubPath (ax - 4.0f, ay - 2.0f);
    arrow.lineTo (ax, ay + 2.0f);
    arrow.lineTo (ax + 4.0f, ay - 2.0f);
    g.setColour (over ? colours::text : dim);
    g.strokePath (arrow, PathStrokeType (1.5f, PathStrokeType::curved, PathStrokeType::rounded));
    inner.removeFromRight (18);

    g.setFont (fonts::get (9.5f, fonts::Weight::SemiBold, 0.14f));
    g.setColour (dim);
    const String cat = category.toUpperCase();
    const int cw = (int) GlyphArrangement::getStringWidth (g.getCurrentFont(), cat) + 4;
    g.drawText (cat, inner.removeFromLeft (cw), Justification::centredLeft, false);

    g.setFont (fonts::get (13.0f, fonts::Weight::SemiBold, 0.04f));
    g.setColour (colours::text);
    g.drawText (name, inner.withTrimmedRight (cw), Justification::centred, true);
}

// ===========================================================================

PresetBrowser::PresetBrowser()
{
    setWantsKeyboardFocus (true);

    sourceSel = std::make_unique<Segmented> (StringArray { "All", "Factory", "User" });
    sourceSel->setSelected (0);
    sourceSel->onClick = [this] (int i) { source = i; sourceSel->setSelected (i); refilter(); };
    addAndMakeVisible (*sourceSel);

    search.setFont (fonts::get (13.5f, fonts::Weight::Medium, 0.02f));
    search.setIndents (16, 0);
    search.setJustification (Justification::centredLeft);
    search.setColour (TextEditor::backgroundColourId, colours::pill);
    search.setColour (TextEditor::outlineColourId, colours::pillBorder);
    search.setColour (TextEditor::focusedOutlineColourId, colours::accent);
    search.setTextToShowWhenEmpty ("Search", colours::faint);
    search.onTextChange = [this] { refilter(); };
    search.onEscapeKey = [this] { if (search.isEmpty()) close(); else { search.clear(); refilter(); } };
    addAndMakeVisible (search);

    folderButton.onClick = [this] { if (showFolder) showFolder(); };
    closeButton.onClick  = [this] { close(); };
    closeButton.setToggleState (true, dontSendNotification);
    addAndMakeVisible (folderButton);
    importButton.setButtonText (String::fromUTF8 ("Import instrument\xe2\x80\xa6"));
    importButton.setTooltip ("Load a GoatTracker (.ins) or SID-Wizard (.swi) instrument, or pick a sound from a .sid song, for the selected voice");
    importButton.onClick = [this] { if (onImport) onImport(); };
    addAndMakeVisible (importButton);
    addAndMakeVisible (closeButton);

    list = std::make_unique<List> (*this);
    viewport.setViewedComponent (list.get(), false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (6);
    viewport.getVerticalScrollBar().setColour (ScrollBar::thumbColourId, Colours::white.withAlpha (0.18f));
    addAndMakeVisible (viewport);
}

PresetBrowser::~PresetBrowser() = default;

StringArray PresetBrowser::categoryNames() const
{
    StringArray c { "All" };
    for (const auto& s : bk::presetCategories()) c.add (s);
    return c;
}

void PresetBrowser::setEntries (std::vector<PresetEntry> e, int cur)
{
    entries = std::move (e);
    currentId = cur;
    refilter();
}

void PresetBrowser::setCurrent (int cur)
{
    if (cur != currentId) { currentId = cur; list->repaint(); }
}

void PresetBrowser::open()
{
    setVisible (true);
    toFront (true);
    refilter();

    // scroll the current preset into view
    for (int n = 0; n < (int) visible.size(); ++n)
        if (entries[(size_t) visible[(size_t) n]].id == currentId)
            viewport.setViewPosition (0, jmax (0, list->cell (n).getY() - viewport.getHeight() / 2 + 20));
}

void PresetBrowser::close()
{
    setVisible (false);
}

int PresetBrowser::countFor (int ci) const
{
    const auto names = categoryNames();
    int n = 0;
    for (const auto& e : entries)
    {
        if (source == 1 && e.user) continue;
        if (source == 2 && ! e.user) continue;
        if (ci == 0 || e.category == names[ci]) ++n;
    }
    return n;
}

void PresetBrowser::refilter()
{
    const auto names = categoryNames();
    const auto q = search.getText().trim();
    visible.clear();
    for (int i = 0; i < (int) entries.size(); ++i)
    {
        const auto& e = entries[(size_t) i];
        if (source == 1 && e.user) continue;
        if (source == 2 && ! e.user) continue;
        if (category > 0 && e.category != names[category]) continue;
        if (q.isNotEmpty() && ! e.name.containsIgnoreCase (q) && ! e.category.containsIgnoreCase (q)) continue;
        visible.push_back (i);
    }
    list->update();
    repaint();
}

// ---------------------------------------------------------------------------

Rectangle<int> PresetBrowser::card() const
{
    return getLocalBounds().withSizeKeepingCentre (920, 680);
}

Rectangle<int> PresetBrowser::categoryArea() const
{
    auto c = card();
    return { c.getX() + 24, c.getY() + 84, 180, c.getHeight() - 84 - 80 };
}

Rectangle<int> PresetBrowser::categoryRow (int i) const
{
    auto a = categoryArea();
    return { a.getX(), a.getY() + i * 40, a.getWidth(), 34 };
}

void PresetBrowser::resized()
{
    auto c = card();
    search.setBounds (c.getRight() - 30 - 280, c.getY() + 24, 280, 36);
    const int lx = categoryArea().getRight() + 24;
    sourceSel->setBounds (lx, c.getY() + 84, 300, 34);
    viewport.setBounds (lx, c.getY() + 134, c.getRight() - 30 - lx, c.getHeight() - 134 - 80);
    list->setSize (viewport.getWidth() - 12, list->getHeight());
    list->update();
    const int by = c.getBottom() - 58;
    folderButton.setBounds (c.getX() + 30, by, 140, 34);
    importButton.setBounds (folderButton.getRight() + 12, by, 190, 34);
    closeButton.setBounds (c.getRight() - 30 - 120, by, 120, 34);
}

void PresetBrowser::paint (Graphics& g)
{
    using namespace colours;
    g.fillAll (Colours::black.withAlpha (0.72f));

    auto c = card().toFloat();
    g.setColour (Colour (0xff0d0d0d));
    g.fillRoundedRectangle (c, 16.0f);
    g.setColour (panelBorder);
    g.drawRoundedRectangle (c.reduced (0.5f), 16.0f, 1.0f);

    g.setFont (fonts::get (15.0f, fonts::Weight::Bold, 0.18f));
    g.setColour (text);
    g.drawText ("PRESETS", (int) c.getX() + 30, (int) c.getY() + 26, 300, 32, Justification::centredLeft, false);

    // separator between categories and list
    const int sx = categoryArea().getRight() + 12;
    g.setColour (panelBorder);
    g.drawVerticalLine (sx, (float) categoryArea().getY(), (float) categoryArea().getBottom());

    // categories
    const auto names = categoryNames();
    for (int i = 0; i < names.size(); ++i)
    {
        auto r = categoryRow (i);
        const bool sel = i == category;
        if (sel || i == hoverCategory)
        {
            g.setColour (sel ? pillOn : pill);
            g.fillRoundedRectangle (r.toFloat(), r.getHeight() * 0.5f);
        }
        auto t = r.reduced (16, 0);
        g.setFont (fonts::get (12.0f, sel ? fonts::Weight::Bold : fonts::Weight::SemiBold, 0.12f));
        g.setColour (sel ? accent : (i == hoverCategory ? text : dim));
        g.drawText (names[i].toUpperCase(), t, Justification::centredLeft, false);
        g.setFont (fonts::get (11.0f, fonts::Weight::Medium, 0.02f));
        g.setColour (faint.brighter (0.3f));
        g.drawText (String (countFor (i)), t, Justification::centredRight, false);
    }

    // count next to the source filter
    g.setFont (fonts::get (11.0f, fonts::Weight::Medium, 0.04f));
    g.setColour (dim);
    g.drawText (String ((int) visible.size()) + (visible.size() == 1 ? " preset" : " presets"),
                sourceSel->getBounds().withX (sourceSel->getRight() + 16).withWidth (200), Justification::centredLeft, false);

    g.setFont (fonts::get (11.0f, fonts::Weight::Medium, 0.03f));
    g.setColour (faint.brighter (0.3f));
    g.drawText (String (CharPointer_UTF8 ("Click to load  \xc2\xb7  double-click to load and close")),
                Rectangle<int> (importButton.getRight() + 16, (int) c.getBottom() - 58,
                                closeButton.getX() - 16 - importButton.getRight() - 16, 34), Justification::centred, true);
}

void PresetBrowser::mouseDown (const MouseEvent& e)
{
    const auto names = categoryNames();
    for (int i = 0; i < names.size(); ++i)
        if (categoryRow (i).contains (e.getPosition()))
        {
            category = i;
            refilter();
            return;
        }
}

void PresetBrowser::mouseUp (const MouseEvent& e)
{
    if (! card().contains (e.getPosition()) && e.mouseWasClicked()) close();
}

void PresetBrowser::mouseMove (const MouseEvent& e)
{
    int h = -1;
    const auto names = categoryNames();
    for (int i = 0; i < names.size(); ++i)
        if (categoryRow (i).contains (e.getPosition())) h = i;
    if (h != hoverCategory) { hoverCategory = h; repaint(); }
}

void PresetBrowser::mouseExit (const MouseEvent&)
{
    if (hoverCategory != -1) { hoverCategory = -1; repaint(); }
}

bool PresetBrowser::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::escapeKey) { close(); return true; }
    return false;
}
