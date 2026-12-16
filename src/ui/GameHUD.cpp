#include "GameHUD.h"
#include "ui/HudArt.h"
#include <cstdlib>
#include <cstdio>
#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>

using ui::FontId;
namespace art = ui::art;

namespace {
glm::vec4 Rgb(int r, int g, int b, float a = 1) { return {r / 255.0f, g / 255.0f, b / 255.0f, a}; }
glm::vec4 Fade(glm::vec4 c, float alpha) { c.a *= alpha; return c; }
float EaseOut(float t) { t = std::clamp(t, 0.0f, 1.0f); return 1 - (1 - t) * (1 - t) * (1 - t); }

// The HUD's palette: dark walnut panels with brass edges, parchment speech bubbles.
const glm::vec4 PanelTop = Rgb(48, 36, 26, .93f), PanelBottom = Rgb(30, 22, 16, .94f);
const glm::vec4 Brass = Rgb(201, 156, 92, .9f);
const glm::vec4 Cream = Rgb(246, 234, 210);
const glm::vec4 Muted = Rgb(246, 234, 210, .5f);
const glm::vec4 PlayerInk = Rgb(222, 238, 250);
const glm::vec4 Parchment = Rgb(255, 250, 238, .97f), ParchmentLow = Rgb(244, 231, 204, .97f);
const glm::vec4 Ink = Rgb(54, 38, 24), Edge = Rgb(96, 66, 40, .95f);

// Each villager's name tag gets its own colour, picked from the id.
glm::vec4 TagColor(const std::string& id) {
    static const glm::vec4 colors[] = {Rgb(170, 88, 56), Rgb(78, 122, 70), Rgb(66, 102, 142),
                                       Rgb(136, 82, 126), Rgb(176, 128, 46), Rgb(70, 124, 124)};
    unsigned h = 2166136261u;
    for (char c : id) h = (h ^ static_cast<unsigned char>(c)) * 16777619u;
    return colors[h % std::size(colors)];
}
std::string Dots(double now) { return std::string(1 + int(now * 2.5) % 3, '.'); }
} // namespace

void GameHUD::Init(GLFWwindow* w) {
    window = w;
    painter.Init();
}

const std::vector<std::string>& GameHUD::Wrapped(FontId font, const std::string& text, float width) {
    if (wrapCache.size() > 600) wrapCache.clear();
    const std::string key = std::to_string(int(font)) + "|" + std::to_string(int(width)) + "|" + text;
    auto it = wrapCache.find(key);
    if (it == wrapCache.end()) it = wrapCache.emplace(key, painter.Wrap(font, text, width)).first;
    return it->second;
}

// A key drawn as a little raised key cap; returns its width.
float GameHUD::KeyCap(glm::vec2 pos, const std::string& key, float alpha, FontId fontId, float height) {
    const auto& font = painter.GetFont(fontId);
    const float h = height > 0 ? height : std::round(font.lineHeight + 3 * s);
    const float w = std::max(h, std::round(painter.TextWidth(fontId, key) + 12 * s));
    painter.Box(pos + glm::vec2(0, 2 * s), pos + glm::vec2(w, h + 2 * s), 5 * s, Rgb(120, 100, 76, alpha));
    painter.Box(pos, pos + glm::vec2(w, h), 5 * s, Rgb(255, 250, 238, alpha), Rgb(226, 212, 186, alpha));
    painter.Text(fontId, {pos.x + (w - painter.TextWidth(fontId, key)) * .5f, pos.y + (h - font.lineHeight) * .5f + .5f * s},
        key, Rgb(52, 38, 26, alpha));
    return w;
}

void GameHUD::BeginFrame(int width, int height, double time) {
    now = time;
    s = std::clamp(height / 900.0f, .75f, 2.5f);
    painter.Begin(width, height, s);
}
void GameHUD::EndFrame() { painter.End(); }


// Top right: a sun or moon with the time and day, a gold rule, then the player's coins, the seed
// in hand and the harvest carried. A laurel sprig hangs off its left edge.
void GameHUD::Status(const StatusView& view) {
    const std::string& label = view.clock; // "Day 3, 08:15"
    const size_t comma = label.find(", ");
    const std::string day = comma == std::string::npos ? "" : label.substr(0, comma);
    const std::string time = comma == std::string::npos ? label : label.substr(comma + 2);
    const int hour = std::atoi(time.c_str());
    const auto& bold = painter.GetFont(FontId::Bold);
    const auto& body = painter.GetFont(FontId::Body);
    const float pad = 18 * s, gap = 10 * s, icon = std::round(bold.lineHeight * 1.05f);
    const std::string coins = std::to_string(view.money) + (view.money == 1 ? " coin" : " coins");
    const float coinIcon = std::round(body.lineHeight * .85f);
    float rowW = coinIcon + 8 * s + painter.TextWidth(FontId::Body, coins);
    const auto& small = painter.GetFont(FontId::Small);
    const float keyW = std::round(small.lineHeight + 3 * s) + 8 * s;
    if (!view.seedLine.empty()) rowW = std::max(rowW, coinIcon + 8 * s + painter.TextWidth(FontId::Body, view.seedLine) + 10 * s + keyW);
    if (!view.cropLine.empty()) rowW = std::max(rowW, coinIcon + 8 * s + painter.TextWidth(FontId::Body, view.cropLine));
    const int extraRows = int(!view.seedLine.empty()) + int(!view.cropLine.empty());
    const float headW = icon + gap + painter.TextWidth(FontId::Bold, time) + gap * 1.4f + painter.TextWidth(FontId::Body, day);
    const float w = std::round(std::max(rowW, headW) + pad * 2);
    const float h = std::round(pad * 1.2f + bold.lineHeight + 14 * s + body.lineHeight * (1 + extraRows) + 6 * s * extraRows + pad * .9f);
    const glm::vec2 max{painter.Width() - 20 * s, 18 * s + h}, min{max.x - w, 18 * s};
    art::Sprig(painter, {min.x + 6 * s, min.y + h * .62f}, 3.14159f * .95f, 34 * s, .9f, s, art::Rgb(150, 178, 82), art::Rgb(78, 110, 44));
    art::Sprig(painter, {min.x + 6 * s, min.y + h * .62f}, 3.14159f * 1.15f, 26 * s, -.6f, s, art::Rgb(150, 178, 82), art::Rgb(78, 110, 44));
    art::Frame(painter, min, max, 14 * s, s);
    float x = min.x + pad;
    const float headY = min.y + pad * .75f;
    const glm::vec2 iconCentre{x + icon * .5f, headY + bold.lineHeight * .5f};
    if (hour >= 6 && hour < 19) art::Sun(painter, iconCentre, icon);
    else art::Moon(painter, iconCentre, icon, art::Rgb(80, 52, 33));
    x += icon + gap;
    x += painter.Text(FontId::Bold, {x, headY + s}, time, Cream) + gap * 1.4f;
    painter.Text(FontId::Body, {x, headY + s + bold.ascent - body.ascent}, day, Rgb(246, 234, 210, .8f));
    const float ruleY = std::round(headY + bold.lineHeight + 7 * s);
    art::Divider(painter, min.x + pad * .8f, max.x - pad * .8f, ruleY, s);
    const float rowY = ruleY + 7 * s;
    x = std::round((min.x + max.x - rowW) * .5f);
    art::Coin(painter, {x + coinIcon * .5f, rowY + body.lineHeight * .5f}, coinIcon);
    painter.Text(FontId::Body, {x + coinIcon + 8 * s, rowY + s}, coins, Rgb(244, 208, 126));
    // The seed in hand (Q picks another) and the harvest carried.
    float lineY = rowY + body.lineHeight + 6 * s;
    if (!view.seedLine.empty()) {
        art::SeedBag(painter, {x + coinIcon * .5f, lineY + body.lineHeight * .5f}, coinIcon * 1.1f);
        const float tx = x + coinIcon + 8 * s;
        const float tw = painter.Text(FontId::Body, {tx, lineY + s}, view.seedLine, Cream);
        KeyCap({tx + tw + 10 * s, lineY + (body.lineHeight - small.lineHeight - 3 * s) * .5f}, "Q", .85f);
        lineY += body.lineHeight + 6 * s;
    }
    if (!view.cropLine.empty()) {
        art::Wheat(painter, {x + coinIcon * .5f, lineY + body.lineHeight * .5f}, coinIcon * 1.1f);
        painter.Text(FontId::Body, {x + coinIcon + 8 * s, lineY + s}, view.cropLine, Rgb(246, 234, 210, .85f));
    }
    if (!view.modelStatus.empty())
        painter.Text(FontId::Small, {max.x - painter.TextWidth(FontId::Small, view.modelStatus), max.y + 12 * s}, view.modelStatus, Muted);
}

// Bottom centre: "[E] Plant Seeds" becomes a key cap and its action on a brass-edged plate
// between two laurel sprigs.
void GameHUD::Hint(const std::string& hint) {
    std::string key, text = hint;
    if (hint.size() > 3 && hint[0] == '[') {
        const size_t close = hint.find(']');
        if (close != std::string::npos && close < 8) {
            key = hint.substr(1, close - 1);
            text = hint.substr(close + 1);
            text.erase(0, text.find_first_not_of(' '));
        }
    }
    const auto& body = painter.GetFont(FontId::Body);
    const float capH = std::round(body.lineHeight + 4 * s);
    const float capW = key.empty() ? 0 : std::max(capH, painter.TextWidth(FontId::Bold, key) + 16 * s) + 14 * s;
    const float h = std::round(body.lineHeight + 26 * s);
    const float w = std::round(capW + painter.TextWidth(FontId::Body, text) + 52 * s);
    const glm::vec2 min{std::round((painter.Width() - w) * .5f), painter.Height() - 40 * s - h};
    const glm::vec2 max = min + glm::vec2(w, h);
    const glm::vec4 light = art::Rgb(150, 178, 82), dark = art::Rgb(78, 110, 44);
    const float midY = min.y + h * .5f;
    for (int side : {-1, 1}) {
        const float x = side < 0 ? min.x + 8 * s : max.x - 8 * s;
        const float out = side < 0 ? 3.14159f : 0.0f;
        art::Sprig(painter, {x, midY + 3 * s}, out - side * .35f, 36 * s, side * -.5f, s, light, dark);
        art::Sprig(painter, {x, midY + 3 * s}, out + side * .35f, 28 * s, side * .4f, s, light, dark);
    }
    art::Plate(painter, min, max, s, art::Rgb(78, 48, 28, .97f), art::Rgb(50, 30, 18, .97f));
    float x = min.x + 26 * s;
    if (!key.empty()) x += KeyCap({x, midY - capH * .5f - s}, key, 1, FontId::Bold, capH) + 14 * s;
    painter.Text(FontId::Body, {x, midY - body.lineHeight * .5f + s}, text, Cream);
}

// The merchant's stall under a striped awning: a title between gold sprigs, then one row per deal
// with its icon and key (1-4 picks it), and E to close.
void GameHUD::Trade(const TradeView& view) {
    const std::string& title = view.title;
    const auto& deals = view.deals;
    const auto& body = painter.GetFont(FontId::Body);
    const auto& titleFont = painter.GetFont(FontId::Title);
    const auto& small = painter.GetFont(FontId::Small);
    const float pad = 28 * s, rowH = std::round(body.lineHeight + 18 * s), icon = std::round(rowH * .72f);
    const float titleW = painter.TextWidth(FontId::Title, title);
    float rowsW = titleW + 90 * s;
    for (const auto& d : deals) rowsW = std::max(rowsW, icon + painter.TextWidth(FontId::Body, d.label) + 170 * s);
    const float w = std::round(rowsW + pad * 2);
    const float awningH = 50 * s;
    const float h = std::round(awningH * .5f + titleFont.lineHeight + 16 * s + rowH * deals.size() + 14 * s + small.lineHeight + pad * .8f);
    // Above the hint line, which still shows what a deal did ("Sold 3 crops for 36 coins").
    const glm::vec2 min{std::round((painter.Width() - w) * .5f), painter.Height() - 124 * s - h};
    const glm::vec2 max = min + glm::vec2(w, h);
    const glm::vec4 leafLight = art::Rgb(150, 178, 82), leafDark = art::Rgb(78, 110, 44);
    art::Sprig(painter, {min.x + 10 * s, max.y - 10 * s}, 3.14159f * .8f, 34 * s, .7f, s, leafLight, leafDark);
    art::Sprig(painter, {max.x - 10 * s, max.y - 10 * s}, 3.14159f * .2f, 34 * s, -.7f, s, leafLight, leafDark);
    art::Frame(painter, min, max, 20 * s, s);
    const float awningW = std::round(std::min(w * .46f, 230 * s));
    art::Awning(painter, {(min.x + max.x - awningW) * .5f, min.y - awningH * .5f}, {(min.x + max.x + awningW) * .5f, min.y + awningH * .5f}, s);

    float y = min.y + awningH * .5f + 6 * s;
    const float cx = (min.x + max.x) * .5f;
    const glm::vec4 gold = Rgb(244, 204, 132), goldDark = Rgb(190, 136, 56);
    painter.Text(FontId::Title, {cx - titleW * .5f, y}, title, gold);
    const float sprigY = y + titleFont.lineHeight * .72f;
    art::Sprig(painter, {cx - titleW * .5f - 14 * s, sprigY}, -3.14159f * .62f, 26 * s, .8f, s, gold, goldDark);
    art::Sprig(painter, {cx + titleW * .5f + 14 * s, sprigY}, -3.14159f * .38f, 26 * s, -.8f, s, gold, goldDark);
    y += titleFont.lineHeight + 2 * s;
    art::Divider(painter, cx - titleW * .5f, cx + titleW * .5f, y, s);
    y += 12 * s;

    const glm::vec2 listMin{min.x + pad * .6f, y}, listMax{max.x - pad * .6f, y + rowH * deals.size()};
    painter.Box(listMin - 1.0f * s, listMax + 1.0f * s, 9 * s, Rgb(214, 162, 88, .35f));
    painter.Box(listMin, listMax, 8 * s, Rgb(40, 24, 14, .6f), Rgb(32, 19, 11, .6f));
    for (size_t i = 0; i < deals.size(); ++i) {
        const auto& d = deals[i];
        const float alpha = d.possible ? 1 : .4f;
        if (i > 0) painter.Box({listMin.x + 8 * s, y - .5f * s}, {listMax.x - 8 * s, y + .5f * s}, .5f * s, Rgb(214, 162, 88, .22f));
        if (int(i) == view.selected) painter.Box({listMin.x + 3 * s, y + 3 * s}, {listMax.x - 3 * s, y + rowH - 3 * s}, 6 * s, Rgb(214, 162, 88, .32f), Rgb(170, 120, 60, .32f));
        const float midY = y + rowH * .5f;
        const glm::vec2 iconCentre{listMin.x + 14 * s + icon * .5f, midY};
        if (d.label.rfind("Sell", 0) == 0) art::Wheat(painter, iconCentre, icon, alpha);
        else art::SeedBag(painter, iconCentre, icon, alpha);
        // The deal's key on a small badge at the icon's corner.
        const std::string digit = std::to_string(i + 1);
        const float badge = std::round(small.lineHeight * .95f);
        const glm::vec2 bc = iconCentre + glm::vec2(icon * .42f, icon * .34f);
        painter.Circle(bc, badge * .5f + 1.2f * s, Rgb(60, 36, 20, alpha));
        painter.Circle(bc, badge * .5f, Rgb(255, 248, 232, alpha), Rgb(222, 204, 172, alpha));
        painter.Text(FontId::Small, {bc.x - painter.TextWidth(FontId::Small, digit) * .5f, bc.y - small.lineHeight * .5f + .5f * s}, digit,
            Rgb(60, 40, 24, alpha));
        const float textY = midY - body.lineHeight * .5f + s;
        painter.Text(FontId::Body, {listMin.x + 30 * s + icon, textY}, d.label, Fade(Cream, alpha));
        const std::string coins = (d.coins >= 0 ? "+" : "") + std::to_string(d.coins) + " coins";
        painter.Text(FontId::Body, {listMax.x - 14 * s - painter.TextWidth(FontId::Body, coins), textY}, coins,
            Fade(d.coins >= 0 ? Rgb(168, 220, 110) : Rgb(240, 132, 104), alpha));
        y += rowH;
    }
    y += 12 * s;
    const float capH = std::round(small.lineHeight + 3 * s);
    const std::string pickText = "Pick   ", takeText = "Take   ", closeText = "Close";
    const float keyW = capH + 8 * s;
    const float closeW = keyW * 3 + painter.TextWidth(FontId::Small, pickText + takeText + closeText);
    float kx = cx - closeW * .5f;
    kx += KeyCap({kx, y}, "W/S", .9f) + 8 * s;
    painter.Text(FontId::Small, {kx, y + 2 * s}, pickText, Muted); kx += painter.TextWidth(FontId::Small, pickText);
    kx += KeyCap({kx, y}, "Enter", .9f) + 8 * s;
    painter.Text(FontId::Small, {kx, y + 2 * s}, takeText, Muted); kx += painter.TextWidth(FontId::Small, takeText);
    kx += KeyCap({kx, y}, "E", .9f) + 8 * s;
    painter.Text(FontId::Small, {kx, y + 2 * s}, closeText, Muted);
}

// Bottom right: the tile the player looks at. A walnut card with the crop's name, whose field it is,
// then bars for growth and water and a warning when it is drying out.
void GameHUD::TilePanel(const TileView& view) {
    const auto& bold = painter.GetFont(FontId::Bold);
    const auto& body = painter.GetFont(FontId::Body);
    const auto& small = painter.GetFont(FontId::Small);
    const float pad = 16 * s, barH = std::round(7 * s), w = std::round(290 * s);
    float h = pad + bold.lineHeight + 2 * s + small.lineHeight + 12 * s;
    const bool growth = view.growth >= 0, water = view.water >= 0;
    if (!view.state.empty()) h += body.lineHeight + 6 * s;
    if (growth) h += small.lineHeight + barH + 12 * s;
    if (water) h += small.lineHeight + barH + 12 * s;
    if (!view.warning.empty()) h += small.lineHeight + 6 * s;
    h = std::round(h + pad * .6f);
    const glm::vec2 max{painter.Width() - 20 * s, painter.Height() - 40 * s}, min = max - glm::vec2(w, h);
    art::Frame(painter, min, max, 12 * s, s);
    float y = min.y + pad * .8f;
    const float x = min.x + pad;
    painter.Text(FontId::Bold, {x, y}, view.title, Rgb(244, 204, 132));
    y += bold.lineHeight + 2 * s;
    painter.Text(FontId::Small, {x, y}, view.owner, Muted);
    y += small.lineHeight + 4 * s;
    art::Divider(painter, min.x + pad * .7f, max.x - pad * .7f, y, s);
    y += 8 * s;
    if (!view.state.empty()) {
        painter.Text(FontId::Body, {x, y}, view.state, Cream);
        y += body.lineHeight + 6 * s;
    }
    const auto bar = [&](const std::string& label, float value, glm::vec4 fill, glm::vec4 fillLow) {
        painter.Text(FontId::Small, {x, y}, label, Rgb(246, 234, 210, .8f));
        y += small.lineHeight + 3 * s;
        const glm::vec2 b0{x, y}, b1{max.x - pad, y + barH};
        painter.Box(b0, b1, barH * .5f, Rgb(20, 12, 6, .75f));
        const float v = std::clamp(value, 0.0f, 1.0f);
        if (v > 0) painter.Box(b0, {b0.x + std::max(barH, (b1.x - b0.x) * v), b1.y}, barH * .5f, fill, fillLow);
        y += barH + 9 * s;
    };
    if (growth) bar(view.growthText, view.growth, Rgb(168, 214, 98), Rgb(110, 160, 60));
    if (water) bar(view.waterText, view.water, Rgb(120, 180, 240), Rgb(70, 120, 200));
    if (!view.warning.empty()) painter.Text(FontId::Small, {x, y}, view.warning, Rgb(240, 150, 104));
}

// A thin brass outline round the targeted tile.
void GameHUD::TileOutline(const glm::vec2 corners[4], float alpha) {
    for (int i = 0; i < 4; ++i) {
        const glm::vec2 a = corners[i], b = corners[(i + 1) % 4];
        const glm::vec2 d = b - a;
        const float length = glm::length(d);
        if (length < 1) continue;
        painter.RotatedBox((a + b) * .5f, {length * .5f, 1.2f * s}, 1.2f * s, std::atan2(d.y, d.x), Rgb(255, 226, 150, .85f * alpha));
    }
}

// Asleep: the world dims to night blue, a card in the middle shows the racing clock and Space to wake.
void GameHUD::SleepOverlay(const std::string& clock, float slept) {
    painter.Box({0, 0}, {painter.Width(), painter.Height()}, 0, Rgb(8, 10, 24, .62f), Rgb(4, 5, 14, .78f));
    const auto& title = painter.GetFont(FontId::Title);
    const auto& body = painter.GetFont(FontId::Body);
    const std::string heading = "Sleeping" + Dots(now);
    char sleptText[64];
    std::snprintf(sleptText, sizeof sleptText, "%.1f hours asleep", slept);
    const float w = std::round(std::max(320 * s, painter.TextWidth(FontId::Body, clock) + 120 * s));
    const float h = std::round(title.lineHeight + body.lineHeight * 2 + 90 * s);
    const glm::vec2 min{std::round((painter.Width() - w) * .5f), std::round((painter.Height() - h) * .5f)}, max = min + glm::vec2(w, h);
    art::Frame(painter, min, max, 18 * s, s);
    const float cx = (min.x + max.x) * .5f;
    float y = min.y + 20 * s;
    const glm::vec2 moon{cx - painter.TextWidth(FontId::Title, "Sleeping...") * .5f - 24 * s, y + title.lineHeight * .5f};
    art::Moon(painter, moon, title.lineHeight * .9f, art::Rgb(80, 52, 33));
    painter.Text(FontId::Title, {cx - painter.TextWidth(FontId::Title, "Sleeping...") * .5f, y}, heading, Rgb(244, 204, 132));
    y += title.lineHeight + 6 * s;
    painter.Text(FontId::Body, {cx - painter.TextWidth(FontId::Body, clock) * .5f, y}, clock, Cream);
    y += body.lineHeight + 2 * s;
    painter.Text(FontId::Small, {cx - painter.TextWidth(FontId::Small, sleptText) * .5f, y}, sleptText, Muted);
    y += body.lineHeight + 8 * s;
    const std::string wake = "Wake up";
    const auto& small = painter.GetFont(FontId::Small);
    const float capW = std::round(small.lineHeight + 3 * s) * 2.6f;
    const float rowW = capW + 8 * s + painter.TextWidth(FontId::Small, wake);
    float kx = cx - rowW * .5f;
    kx += KeyCap({kx, y}, "Space", .95f) + 8 * s;
    painter.Text(FontId::Small, {kx, y + 2 * s}, wake, Rgb(246, 234, 210, .85f));
}

// The conversation: the exchange so far as speech pills (theirs left, yours right), the reply as it
// streams in, and the text box. Enter says it, Esc leaves, the wheel or Page Up/Down scroll back.
GameHUD::ChatAction GameHUD::Chat(const ChatView& view, const ui::InputFrame& input) {
    const std::string& name = view.name;
    ChatAction action = ChatAction::None;
    if (!chatWasOpen) { // the key that opened the chat must not be typed into it
        chatWasOpen = true; field.Clear(); chatScroll = 0; chatOpenedAt = now;
    } else {
        if (input.Pressed(GLFW_KEY_ESCAPE)) { field.Clear(); chatWasOpen = false; return ChatAction::Leave; }
        if (field.Apply(input, window, now)) { action = ChatAction::Send; chatScroll = 0; }
    }
    const auto& body = painter.GetFont(FontId::Body);
    const auto& bold = painter.GetFont(FontId::Bold);
    const auto& small = painter.GetFont(FontId::Small);
    const auto& italic = painter.GetFont(FontId::Italic);
    const float W = float(painter.Width()), H = float(painter.Height());
    const float width = std::round(std::min(780 * s, W - 40 * s)), pad = 18 * s;
    const float logH = std::round(std::min(260 * s, H * .36f));
    const float inputH = std::round(body.lineHeight + 18 * s);
    const float plateH = std::round(bold.lineHeight + 10 * s);
    const float panelH = plateH * .55f + 8 * s + logH + 12 * s + inputH + 10 * s + small.lineHeight + 3 * s + pad * 1.25f;
    const float appear = EaseOut(float(now - chatOpenedAt) / .22f);
    const float bottom = std::round(H - 22 * s + (1 - appear) * 36 * s);
    const glm::vec2 min{std::round((W - width) * .5f), bottom - panelH}, max{min.x + width, bottom};

    // The framed panel, with the villager's name plate (and a wheat sprig) over its top edge.
    art::Frame(painter, min, max, 20 * s, s, appear);
    const float nameW = painter.TextWidth(FontId::Bold, name), wheat = plateH * .62f;
    const glm::vec2 plateMin{min.x + 28 * s, min.y - plateH * .45f}, plateMax{plateMin.x + nameW + wheat + 44 * s, plateMin.y + plateH};
    art::Plate(painter, plateMin, plateMax, s, art::Rgb(120, 70, 38, appear), art::Rgb(84, 48, 26, appear), appear);
    art::Wheat(painter, {plateMin.x + 16 * s + wheat * .5f, plateMin.y + plateH * .5f}, wheat, appear);
    painter.Text(FontId::Bold, {plateMin.x + 24 * s + wheat, plateMin.y + (plateH - bold.lineHeight) * .5f + s}, name, Rgb(250, 236, 206, appear));
    if (!view.modelStatus.empty())
        painter.Text(FontId::Small, {max.x - pad - painter.TextWidth(FontId::Small, view.modelStatus), min.y + 10 * s}, view.modelStatus,
            Rgb(240, 160, 110, .9f * appear));

    // The exchange, newest at the bottom.
    const glm::vec2 logMin{min.x + pad, plateMax.y + 8 * s}, logMax{max.x - pad, plateMax.y + 8 * s + logH};
    const float pillPadX = 13 * s, pillPadY = 7 * s, gap = 8 * s;
    const float textW = std::round((logMax.x - logMin.x) * .8f - pillPadX * 2);
    struct Item { int kind; const std::vector<std::string>* lines; float h; }; // kind 0 villager, 1 player, 2 narration, 3 thinking
    std::vector<Item> items;
    std::vector<std::string> streaming; // the reply still coming in, with its dots (not cached)
    static const std::vector<ai::ChatLine> noLines;
    const auto& lines = view.lines ? *view.lines : noLines;
    float total = 0;
    for (size_t i = 0; i < lines.size(); ++i) {
        const auto& line = lines[i];
        const bool live = view.replying && i + 1 == lines.size() && !line.fromPlayer;
        Item item{};
        if (live && line.text.empty()) { item = {3, nullptr, body.lineHeight + pillPadY * 2}; }
        else if (!line.fromPlayer && !line.text.empty() && line.text[0] == '(') {
            item = {2, &Wrapped(FontId::Italic, line.text, logMax.x - logMin.x - 40 * s), 0};
            item.h = item.lines->size() * italic.lineHeight + 2 * s;
        } else {
            if (live) { streaming = painter.Wrap(FontId::Body, line.text + " " + Dots(now), textW); item.lines = &streaming; }
            else item.lines = &Wrapped(FontId::Body, line.text, textW);
            item.kind = line.fromPlayer ? 1 : 0;
            item.h = item.lines->size() * body.lineHeight + pillPadY * 2;
        }
        total += item.h + (items.empty() ? 0 : gap);
        items.push_back(item);
    }
    if (view.replying && (lines.empty() || lines.back().fromPlayer)) { // waiting for the first word
        total += body.lineHeight + pillPadY * 2 + (items.empty() ? 0 : gap);
        items.push_back({3, nullptr, body.lineHeight + pillPadY * 2});
    }
    const float maxScroll = std::max(0.0f, total - logH);
    chatScroll += input.scroll * body.lineHeight * 2;
    if (input.Pressed(GLFW_KEY_PAGE_UP)) chatScroll += logH * .8f;
    if (input.Pressed(GLFW_KEY_PAGE_DOWN)) chatScroll -= logH * .8f;
    chatScroll = std::clamp(chatScroll, 0.0f, maxScroll);
    float y = total <= logH ? logMin.y : logMax.y - total + chatScroll;
    if (items.empty()) {
        const std::string invite = "Say hello to " + name + ".";
        painter.Text(FontId::Italic, {logMin.x + (logMax.x - logMin.x - painter.TextWidth(FontId::Italic, invite)) * .5f,
            logMin.y + (logH - italic.lineHeight) * .5f}, invite, Fade(Muted, appear));
    }
    painter.PushClip({logMin.x - pad * .5f, logMin.y}, {logMax.x + pad * .5f, logMax.y});
    for (const auto& item : items) {
        if (y + item.h >= logMin.y && y <= logMax.y) {
            if (item.kind == 2) {
                for (size_t k = 0; k < item.lines->size(); ++k) {
                    const auto& l = (*item.lines)[k];
                    painter.Text(FontId::Italic, {logMin.x + (logMax.x - logMin.x - painter.TextWidth(FontId::Italic, l)) * .5f,
                        y + k * italic.lineHeight}, l, Fade(Muted, appear));
                }
            } else if (item.kind == 3) {
                const glm::vec2 a{logMin.x, y}, b{logMin.x + 62 * s, y + item.h};
                painter.Box(a, b, 12 * s, Rgb(255, 236, 200, .09f * appear));
                for (int k = 0; k < 3; ++k) {
                    const float bounce = std::max(0.0f, float(std::sin(now * 7 - k * .8))) * 3 * s;
                    const glm::vec2 c{a.x + 18 * s + k * 13 * s, (a.y + b.y) * .5f - bounce};
                    painter.Box(c - 3.5f * s, c + 3.5f * s, 3.5f * s, Fade(Cream, (.45f + .5f * bounce / (3 * s)) * appear));
                }
            } else {
                float widest = 0;
                for (const auto& l : *item.lines) widest = std::max(widest, painter.TextWidth(FontId::Body, l));
                const float pillW = widest + pillPadX * 2;
                const bool mine = item.kind == 1;
                const float x = mine ? logMax.x - pillW : logMin.x;
                const glm::vec4 fill = mine ? Rgb(120, 168, 204, .22f * appear) : Rgb(255, 236, 200, .09f * appear);
                painter.Box({x, y}, {x + pillW, y + item.h}, 12 * s, fill);
                for (size_t k = 0; k < item.lines->size(); ++k)
                    painter.Text(FontId::Body, {x + pillPadX, y + pillPadY + k * body.lineHeight + s}, (*item.lines)[k],
                        Fade(mine ? PlayerInk : Cream, appear));
            }
        }
        y += item.h + gap;
    }
    painter.PopClip();
    // Soft edges where the log scrolls out of view.
    const float fadeH = 16 * s;
    if (total > logH && chatScroll < maxScroll)
        painter.Box({logMin.x - pad * .5f, logMin.y}, {logMax.x + pad * .5f, logMin.y + fadeH}, 0, Fade(PanelTop, appear), Fade(PanelTop, 0));
    if (chatScroll > 0) {
        painter.Box({logMin.x - pad * .5f, logMax.y - fadeH}, {logMax.x + pad * .5f, logMax.y}, 0, Fade(PanelBottom, 0), Fade(PanelBottom, appear));
        const std::string more = "Newer below  (Page Down)";
        painter.Text(FontId::Small, {logMax.x - painter.TextWidth(FontId::Small, more), logMax.y - small.lineHeight}, more, Fade(Muted, appear));
    }

    // The text box.
    const bool replying = view.replying;
    const glm::vec2 inMin{min.x + pad, logMax.y + 12 * s}, inMax{max.x - pad, logMax.y + 12 * s + inputH};
    painter.Box(inMin, inMax, 11 * s, Fade(replying ? Rgb(201, 156, 92, .3f) : Rgb(201, 156, 92, .75f), appear));
    painter.Box(inMin + 1.5f * s, inMax - 1.5f * s, 9.5f * s, Rgb(12, 9, 6, .7f * appear), Rgb(22, 16, 11, .7f * appear));
    const float textX = inMin.x + 14 * s, textY = inMin.y + (inputH - body.lineHeight) * .5f + s;
    const float boxRight = inMax.x - 14 * s;
    if (field.text.empty()) {
        const std::string hint = replying ? name + " is speaking" + Dots(now) : "Say something to " + name + "...";
        painter.Text(FontId::Italic, {textX, inMin.y + (inputH - italic.lineHeight) * .5f + s}, hint, Fade(Muted, appear));
    }
    const float caretX = painter.TextWidth(FontId::Body, field.text, 0, field.caret);
    const float room = boxRight - textX;
    const float shift = std::max(0.0f, caretX - room + 4 * s);
    painter.PushClip({textX - 2 * s, inMin.y}, {boxRight + 2 * s, inMax.y});
    if (!field.text.empty()) painter.Text(FontId::Body, {textX - shift, textY}, field.text, Fade(replying ? Muted : Cream, appear));
    if (!replying && std::fmod(now - field.lastEdit, 1.0) < .55) {
        const float cx = std::round(textX - shift + caretX);
        painter.Box({cx, textY + 1 * s}, {cx + 2 * s, textY + body.lineHeight - 3 * s}, 1 * s, Fade(Rgb(240, 196, 120), appear));
    }
    painter.PopClip();

    // Key hints, and how fast the last reply came.
    float x = min.x + pad;
    const float footY = inMax.y + 9 * s;
    const glm::vec4 hintInk = Fade(Muted, appear);
    x += KeyCap({x, footY}, "Enter", .85f * appear) + 7 * s;
    x += painter.Text(FontId::Small, {x, footY + 2 * s}, "Say", hintInk) + 18 * s;
    x += KeyCap({x, footY}, "Esc", .85f * appear) + 7 * s;
    painter.Text(FontId::Small, {x, footY + 2 * s}, "Leave", hintInk);
    if (!view.timing.empty())
        painter.Text(FontId::Small, {max.x - pad - painter.TextWidth(FontId::Small, view.timing), footY + 2 * s},
            view.timing, Rgb(246, 234, 210, .3f * appear));
    return action;
}

// One speech bubble: parchment with an ink outline, a coloured name tag on its top edge, and a tail
// down to the speaker's head. reveal: characters shown so far (typewriter); thinking: bouncing dots.
void GameHUD::DrawBubble(glm::vec2 anchor, const std::string& name, const std::vector<std::string>& lines,
                         size_t reveal, float alpha, float rise, bool thinking) {
    const auto& font = painter.GetFont(FontId::BubbleText);
    const auto& tagFont = painter.GetFont(FontId::BubbleName);
    const float padX = 16 * s, padY = 10 * s, tail = 15 * s, radius = 14 * s, half = 11 * s;
    float textW = thinking ? 40 * s : 0;
    for (const auto& l : lines) textW = std::max(textW, painter.TextWidth(FontId::BubbleText, l));
    const float tagH = std::round(tagFont.lineHeight + 9 * s), wheat = std::round(tagH * .55f);
    const float tagW = name.empty() ? 0 : painter.TextWidth(FontId::BubbleName, name) + wheat + 30 * s;
    const float top = name.empty() ? padY : tagH * .5f + 5 * s;
    const float w = std::round(std::max(textW + padX * 2, tagW + 20 * s));
    const float h = std::round(top + (thinking ? font.lineHeight : lines.size() * font.lineHeight) + padY);
    anchor = glm::round(anchor - glm::vec2(0, rise));
    const float bottom = anchor.y - tail;
    float left = std::clamp(anchor.x - w * .5f, 8 * s, painter.Width() - 8 * s - w);
    const glm::vec2 min{left, bottom - h}, max{left + w, bottom};
    const float tx = std::clamp(anchor.x, min.x + radius + half, max.x - radius - half);
    const glm::vec2 tip{std::clamp(anchor.x, min.x + 6 * s, max.x - 6 * s), anchor.y};
    const float b = 2.6f * s, g = 1.3f * s;
    const glm::vec4 gold = Rgb(206, 154, 82);

    // Dark ink rim, a gold edge, then the parchment, for both the body and the tail.
    painter.Shadow(min + glm::vec2(0, 5 * s), max + glm::vec2(0, 5 * s), radius, 12 * s, Rgb(0, 0, 0, .3f * alpha));
    painter.Box(min - b, max + b, radius + b, Fade(Edge, alpha));
    painter.Triangle({tx - half - b * 1.6f, bottom - 2 * s}, {tx + half + b * 1.6f, bottom - 2 * s}, tip + glm::vec2(0, b * 1.9f), Fade(Edge, alpha), false);
    painter.Box(min - g, max + g, radius + g, Fade(gold, alpha));
    painter.Triangle({tx - half - g * 1.6f, bottom - 2 * s}, {tx + half + g * 1.6f, bottom - 2 * s}, tip + glm::vec2(0, g * 1.9f), Fade(gold, alpha), false);
    painter.Box(min, max, radius, Fade(Parchment, alpha), Fade(ParchmentLow, alpha));
    painter.Triangle({tx - half, bottom - 2 * s}, {tx + half, bottom - 2 * s}, tip, Fade(ParchmentLow, alpha), false);
    // A faint inked line just inside the edge.
    painter.Box(min + 4 * s, max - 4 * s, radius - 4 * s, Rgb(150, 104, 56, .28f * alpha));
    painter.Box(min + 5 * s, max - 5 * s, radius - 5 * s, Fade(glm::mix(Parchment, ParchmentLow, .06f), alpha),
                Fade(glm::mix(Parchment, ParchmentLow, .94f), alpha));

    if (!name.empty()) {
        const glm::vec2 tagMin{min.x + 14 * s, min.y - tagH * .55f}, tagMax{tagMin.x + tagW, tagMin.y + tagH};
        const glm::vec4 color = TagColor(name);
        art::Plate(painter, tagMin, tagMax, s, color * glm::vec4(.82f, .82f, .82f, 1), color * glm::vec4(.55f, .55f, .55f, 1), alpha);
        art::Wheat(painter, {tagMin.x + 12 * s + wheat * .5f, tagMin.y + tagH * .5f}, wheat, alpha);
        painter.Text(FontId::BubbleName, {tagMin.x + 17 * s + wheat, tagMin.y + (tagH - tagFont.lineHeight) * .5f + s}, name, Rgb(255, 244, 222, alpha));
    }
    const float textX = min.x + padX, textY = min.y + top;
    if (thinking) {
        for (int k = 0; k < 3; ++k) {
            const float bounce = std::max(0.0f, float(std::sin(now * 7 - k * .8))) * 3 * s;
            const glm::vec2 c{min.x + w * .5f + (k - 1) * 12 * s, textY + font.lineHeight * .5f - bounce};
            painter.Box(c - 3.5f * s, c + 3.5f * s, 3.5f * s, Fade(Ink, (.45f + .45f * bounce / (3 * s)) * alpha));
        }
        return;
    }
    size_t left_ = reveal;
    for (size_t k = 0; k < lines.size() && left_ > 0; ++k) {
        const std::string& l = lines[k];
        size_t cut = 0, count = 0;
        while (cut < l.size() && count < left_) { unsigned c; cut = ui::NextCodepoint(l, cut, c); ++count; }
        painter.Text(FontId::BubbleText, {textX, textY + k * font.lineHeight}, l.substr(0, cut), Fade(Ink, alpha));
        left_ -= std::min(left_, count + 1);
    }
}


void GameHUD::SpeechBubble(glm::vec2 anchor, const std::string& name, const std::string& text, float age, float fade) {
    DrawBubble(anchor, name, Wrapped(FontId::BubbleText, text, 250 * s), size_t(age * 55), EaseOut(age / .2f) * fade,
               (1 - EaseOut(age / .25f)) * 10 * s, false);
}
void GameHUD::ThinkingBubble(glm::vec2 anchor) {
    static const std::vector<std::string> none;
    DrawBubble(anchor, "", none, 0, 1, 0, true);
}

// Esc: the game stops under a small walnut panel. Up/Down (or W/S) and Enter, 1-4, or the mouse
// pick a row; Esc again resumes. A note under the rows says what Save or Load did.
GameHUD::MenuAction GameHUD::PauseMenu(const MenuView& view, const ui::InputFrame& input) {
    struct Row { const char* label; MenuAction action; bool enabled; };
    const Row rows[] = {{"Resume", MenuAction::Resume, true}, {"Save game", MenuAction::Save, true},
                        {"Load last save", MenuAction::Load, view.hasSave}, {"Quit", MenuAction::Quit, true}};
    const int count = int(std::size(rows));
    const auto& body = painter.GetFont(FontId::Body);
    const auto& titleFont = painter.GetFont(FontId::Title);
    const auto& small = painter.GetFont(FontId::Small);
    painter.Box({-4, -4}, {painter.Width() + 4.0f, painter.Height() + 4.0f}, 2, Rgb(10, 8, 6, .5f)); // dim the world
    const float rowH = std::round(body.lineHeight + 20 * s), pad = 30 * s;
    const float w = std::round(340 * s);
    const float h = std::round(pad + titleFont.lineHeight + 20 * s + rowH * count + 16 * s + small.lineHeight * 2 + pad * .6f);
    const glm::vec2 min{std::round((painter.Width() - w) * .5f), std::round((painter.Height() - h) * .45f)};
    const glm::vec2 max = min + glm::vec2(w, h);
    art::Frame(painter, min, max, 20 * s, s);
    const float cx = (min.x + max.x) * .5f;
    float y = min.y + pad;
    const std::string title = "Paused";
    const float titleW = painter.TextWidth(FontId::Title, title);
    painter.Text(FontId::Title, {cx - titleW * .5f, y}, title, Rgb(244, 204, 132));
    y += titleFont.lineHeight + 4 * s;
    art::Divider(painter, cx - titleW, cx + titleW, y, s);
    y += 16 * s;

    // The mouse, in the painter's pixels (the framebuffer can be larger than the window).
    int ww = 1, wh = 1;
    glfwGetWindowSize(window, &ww, &wh);
    double mx = -1, my = -1;
    glfwGetCursorPos(window, &mx, &my);
    const glm::vec2 mouse{float(mx) * painter.Width() / std::max(1, ww), float(my) * painter.Height() / std::max(1, wh)};
    const bool mouseDown = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
    const bool clicked = mouseDown && !mouseWasDown;
    mouseWasDown = mouseDown;
    const bool moved = glm::length(mouse - lastMouse) > .5f;
    lastMouse = mouse;

    MenuAction picked = MenuAction::None;
    auto step = [&](int dir) { do menuChoice = (menuChoice + dir + count) % count; while (!rows[menuChoice].enabled); };
    if (!rows[menuChoice].enabled) step(1);
    if (input.Pressed(GLFW_KEY_ESCAPE)) picked = MenuAction::Resume;
    if (input.Pressed(GLFW_KEY_DOWN) || input.Pressed(GLFW_KEY_S)) step(1);
    if (input.Pressed(GLFW_KEY_UP) || input.Pressed(GLFW_KEY_W)) step(-1);
    if (input.Pressed(GLFW_KEY_ENTER) || input.Pressed(GLFW_KEY_KP_ENTER) || input.Pressed(GLFW_KEY_SPACE)) picked = rows[menuChoice].action;
    for (int i = 0; i < count; ++i) if (input.Pressed(GLFW_KEY_1 + i) && rows[i].enabled) picked = rows[i].action;

    const glm::vec2 listMin{min.x + pad * .7f, y}, listMax{max.x - pad * .7f, y + rowH * count};
    for (int i = 0; i < count; ++i) {
        const glm::vec2 a{listMin.x, y}, b{listMax.x, y + rowH - 4 * s};
        const bool hover = mouse.x >= a.x && mouse.x <= b.x && mouse.y >= a.y && mouse.y <= b.y;
        if (hover && rows[i].enabled && (moved || clicked)) menuChoice = i; // the mouse picks only when it moves
        if (hover && clicked && rows[i].enabled) picked = rows[i].action;
        const bool selected = i == menuChoice;
        const float alpha = rows[i].enabled ? 1 : .35f;
        if (selected) painter.Box(a, b, 8 * s, Rgb(214, 162, 88, .32f), Rgb(170, 120, 60, .32f));
        else painter.Box(a, b, 8 * s, Rgb(40, 24, 14, .55f));
        const std::string digit = std::to_string(i + 1);
        const float capW = KeyCap({a.x + 12 * s, (a.y + b.y) * .5f - (small.lineHeight + 3 * s) * .5f - s}, digit, .85f * alpha);
        painter.Text(FontId::Body, {a.x + 26 * s + capW, (a.y + b.y) * .5f - body.lineHeight * .5f + s}, rows[i].label,
            Fade(selected ? Rgb(255, 236, 196) : Cream, alpha));
        y += rowH;
    }
    y += 10 * s;
    if (!view.note.empty()) {
        const auto& lines = Wrapped(FontId::Small, view.note, w - pad * 1.4f);
        for (const auto& line : lines) {
            painter.Text(FontId::Small, {cx - painter.TextWidth(FontId::Small, line) * .5f, y}, line, Muted);
            y += small.lineHeight;
        }
    }
    return picked;
}
