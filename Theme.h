#pragma once

namespace ui {
const Colour ground{0xff0b1018}, panel{0xff131c28}, well{0xff1c2939},
    edge{0xff2a3749}, ink{0xfff0f6ff}, muted{0xffacbdd0}, mint{0xff63e3bc},
    amber{0xffffba74}, blue{0xff95b6ff}, quiet{0xff7890aa};
inline Font font(float size, bool bold = false) {
  return Font(FontOptions(size, bold ? Font::bold : Font::plain));
}
inline void box(Graphics &g, int x, int y, int w, int h, Colour c,
                float r = 8) {
  g.setColour(c);
  g.fillRoundedRectangle(Rectangle<int>(x, y, w, h).toFloat(), r);
}
inline void text(Graphics &g, String msg, int x, int y, int w, int h, Colour c,
                 float size = 14, bool bold = false,
                 Justification align = Justification::centredLeft) {
  g.setFont(font(size, bold));
  g.setColour(c);
  g.drawText(msg, x, y, w, h, align, true);
}
struct Skin final : LookAndFeel_V4 {
  Skin() {
    setColour(Label::textColourId, ink);
    setColour(ComboBox::textColourId, ink);
    setColour(PopupMenu::backgroundColourId, panel);
    setColour(PopupMenu::textColourId, ink);
    setColour(PopupMenu::highlightedBackgroundColourId, well.brighter(.15f));
    setColour(PopupMenu::highlightedTextColourId, mint);
    setColour(TooltipWindow::backgroundColourId, well);
    setColour(TooltipWindow::textColourId, ink);
    setColour(TooltipWindow::outlineColourId, mint);
    setColour(Slider::thumbColourId, mint);
    setColour(Slider::backgroundColourId, edge);
    setColour(Slider::trackColourId, mint.darker(.4f));
    setColour(Slider::textBoxTextColourId, ink);
    setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour(Slider::textBoxBackgroundColourId, well);
    setColour(TextButton::buttonColourId, well);
    setColour(TextButton::textColourOffId, ink);
  }
  Font getTextButtonFont(TextButton &, int) override { return font(14, true); }
  Font getComboBoxFont(ComboBox &) override { return font(15, true); }
  void drawButtonBackground(Graphics &g, Button &b, const Colour &base,
                            bool over, bool down) override {
    auto bounds = b.getLocalBounds().toFloat().reduced(.5f);
    auto fill = down ? base.darker(.2f) : over ? base.brighter(.13f) : base;
    g.setColour(fill.withMultipliedAlpha(b.isEnabled() ? 1.f : .5f));
    g.fillRoundedRectangle(bounds, 7);
    g.setColour(over ? mint : ink.withAlpha(.08f));
    g.drawRoundedRectangle(bounds, 7, 1);
  }
  void drawComboBox(Graphics &g, int w, int h, bool down, int, int, int, int,
                    ComboBox &b) override {
    box(g, 0, 0, w, h, well, 7);
    g.setColour(b.isMouseOver(true) || down ? mint : edge);
    g.drawRoundedRectangle(.5f, .5f, w - 1.f, h - 1.f, 7, 1);
    g.setColour(mint);
    g.drawLine(w - 22, h / 2 - 2, w - 17, h / 2 + 3, 1.6f);
    g.drawLine(w - 17, h / 2 + 3, w - 12, h / 2 - 2, 1.6f);
  }
  void drawToggleButton(Graphics &g, ToggleButton &b, bool over,
                        bool) override {
    bool on = b.getToggleState();
    int y = b.getHeight() / 2;
    auto c = b.getName() == "live" ? amber : mint;
    box(g, 0, y - 7, 25, 14, on ? c : edge, 7);
    g.setColour(on ? ground : muted);
    g.fillEllipse(on ? 13.f : 2.f, y - 5.f, 10.f, 10.f);
    text(g, b.getButtonText(), 31, 0, b.getWidth() - 31, b.getHeight(),
         over ? ink : muted, 13, true);
  }
};
struct Help : Component, SettableTooltipClient {
  void setup(Component &parent, int x, int y, String desc) {
    setTooltip(desc);
    setTitle(desc);
    setMouseCursor(MouseCursor::PointingHandCursor);
    parent.addAndMakeVisible(*this);
    setBounds(x, y, 20, 20);
  }
  void mouseEnter(const MouseEvent &) override { repaint(); }
  void mouseExit(const MouseEvent &) override { repaint(); }
  void paint(Graphics &g) override {
    auto c = isMouseOver() ? mint : muted;
    g.setColour(c.withAlpha(.7f));
    g.drawEllipse(2.5f, 2.5f, 15, 15, 1);
    text(g, "?", 0, 0, 20, 20, c, 13, true, Justification::centred);
  }
};
} // namespace ui
