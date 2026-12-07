#include "GameHUD.h"
#include "scene/Scene.h"
#include "NPC/NPC.h"
#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>

using ui::FontId;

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
float GameHUD::KeyCap(glm::vec2 pos, const std::string& key, float alpha) {
    const auto& font = painter.GetFont(FontId::Small);
    const float h = std::round(font.lineHeight + 3 * s);
    const float w = std::max(h, std::round(painter.TextWidth(FontId::Small, key) + 12 * s));
    painter.Box(pos + glm::vec2(0, 2 * s), pos + glm::vec2(w, h + 2 * s), 5 * s, Rgb(120, 100, 76, alpha));
    painter.Box(pos, pos + glm::vec2(w, h), 5 * s, Rgb(255, 250, 238, alpha), Rgb(226, 212, 186, alpha));
    painter.Text(FontId::Small, {pos.x + (w - painter.TextWidth(FontId::Small, key)) * .5f, pos.y + (h - font.lineHeight) * .5f + .5f * s},
        key, Rgb(52, 38, 26, alpha));
    return w;
}

void GameHUD::BeginFrame(int width, int height, double time) {
    now = time;
    s = std::clamp(height / 900.0f, .75f, 2.5f);
    painter.Begin(width, height, s);
}
void GameHUD::EndFrame() { painter.End(); }

void GameHUD::Draw(Scene& scene, const glm::mat4& viewProjection, int width, int height, bool visible) {
    const ui::InputFrame input = ui::TakeInput();
    if (!visible || width <= 0 || height <= 0) { chatWasOpen = false; return; }
    BeginFrame(width, height, glfwGetTime());
    DrawBubbles(scene, viewProjection);
    Status({scene.clock.Label(), scene.purse.money, scene.purse.seeds, scene.purse.crops,
            scene.dialogue.ModelReady() ? "" : scene.dialogue.ModelStatus()});
    if (scene.tradeOpen) {
        const NPC* merchant = scene.Merchant();
        TradeView trade{(merchant ? merchant->GetTraits().name : std::string("Market")) + "'s stall", {}};
        for (const auto& d : scene.TradeDeals()) trade.deals.push_back({d.label, d.coins, d.possible});
        Trade(trade);
    }
    if (scene.dialogue.IsOpen()) DrawChat(scene, input);
    else {
        chatWasOpen = false;
        const auto p = scene.player.GetPosition();
        std::string hint = scene.interactionMessage;
        if (hint.empty()) hint = scene.TradeHint();
        if (hint.empty()) hint = scene.TalkHint();
        if (hint.empty()) hint = scene.farm.GetInteractionHint(p.x, p.z);
        if (!hint.empty()) Hint(hint);
    }
    EndFrame();
}

void GameHUD::DrawChat(Scene& scene, const ui::InputFrame& input) {
    auto& dialogue = scene.dialogue;
    const ChatView view{dialogue.PartnerName(scene), &dialogue.Lines(), dialogue.Replying(),
                        dialogue.ModelReady() ? "" : dialogue.ModelStatus(), dialogue.LastTiming()};
    switch (Chat(view, input)) {
    case ChatAction::Send: if (dialogue.Send(scene, field.text)) field.Clear(); break;
    case ChatAction::Leave: dialogue.Close(scene); break;
    default: break;
    }
}

// Top right: the time of day, and the player's coins (only money for now; seeds and crops show elsewhere).
void GameHUD::Status(const StatusView& view) {
    const std::string& label = view.clock; // "Day 3, 08:15"
    const size_t comma = label.find(", ");
    const std::string day = comma == std::string::npos ? "" : label.substr(0, comma);
    const std::string time = comma == std::string::npos ? label : label.substr(comma + 2);
    const auto& bold = painter.GetFont(FontId::Bold);
    const auto& body = painter.GetFont(FontId::Body);
    const auto& small = painter.GetFont(FontId::Small);
    const float pad = 14 * s, gap = 8 * s, icon = std::round(body.lineHeight * .72f);
    const std::string coins = std::to_string(view.money) + (view.money == 1 ? " coin" : " coins");
    const float rowW = icon + 7 * s + painter.TextWidth(FontId::Body, coins);
    const float headW = painter.TextWidth(FontId::Bold, time) + gap + painter.TextWidth(FontId::Small, day);
    const float w = std::max(rowW, headW) + pad * 2, h = pad * 1.5f + bold.lineHeight + body.lineHeight;
    const glm::vec2 max{painter.Width() - 18 * s, 18 * s + h}, min{max.x - w, 18 * s};
    painter.Shadow(min + glm::vec2(0, 4 * s), max + glm::vec2(0, 4 * s), 12 * s, 14 * s, Rgb(0, 0, 0, .35f));
    painter.Box(min, max, 12 * s, Brass);
    painter.Box(min + 1.5f * s, max - 1.5f * s, 10.5f * s, PanelTop, PanelBottom);
    float x = min.x + pad;
    const float headY = min.y + pad * .7f;
    x += painter.Text(FontId::Bold, {x, headY}, time, Cream) + gap;
    painter.Text(FontId::Small, {x, headY + bold.ascent - small.ascent}, day, Muted);
    // A gold coin: rim, face and a small shine, then the amount in words.
    x = min.x + pad;
    const float rowY = headY + bold.lineHeight;
    const glm::vec2 c{x + icon * .5f, rowY + body.lineHeight * .5f};
    painter.Box(c - icon * .5f, c + icon * .5f, icon * .5f, Rgb(150, 104, 30));
    painter.Box(c - icon * .5f + 1.5f * s, c + icon * .5f - 1.5f * s, icon * .5f, Rgb(252, 214, 104), Rgb(222, 164, 52));
    painter.Box(c - icon * .22f, c + icon * .22f, icon * .22f, Rgb(255, 236, 160, .55f));
    painter.Text(FontId::Body, {x + icon + 7 * s, rowY + s}, coins, Rgb(240, 204, 120));
    if (!view.modelStatus.empty())
        painter.Text(FontId::Small, {max.x - painter.TextWidth(FontId::Small, view.modelStatus), max.y + 8 * s}, view.modelStatus, Muted);
}

// Bottom centre: "[E] Plant Seeds" becomes a key cap and its action.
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
    const auto& small = painter.GetFont(FontId::Small);
    const float capW = key.empty() ? 0 : std::max(small.lineHeight + 3 * s, painter.TextWidth(FontId::Small, key) + 12 * s) + 10 * s;
    const float w = capW + painter.TextWidth(FontId::Body, text) + 36 * s, h = body.lineHeight + 16 * s;
    const glm::vec2 min{std::round((painter.Width() - w) * .5f), painter.Height() - 44 * s - h};
    const glm::vec2 max = min + glm::vec2(w, h);
    painter.Shadow(min + glm::vec2(0, 3 * s), max + glm::vec2(0, 3 * s), h * .5f, 12 * s, Rgb(0, 0, 0, .3f));
    painter.Box(min, max, h * .5f, Rgb(36, 27, 19, .82f), Rgb(24, 18, 13, .86f));
    float x = min.x + 18 * s;
    if (!key.empty()) x += KeyCap({x, min.y + (h - small.lineHeight - 3 * s) * .5f - s}, key, 1) + 10 * s;
    painter.Text(FontId::Body, {x, min.y + (h - body.lineHeight) * .5f + s}, text, Cream);
}

// The merchant's stall: one row per deal, 1-4 to pick, E to close.
void GameHUD::Trade(const TradeView& view) {
    const std::string& title = view.title;
    const auto& deals = view.deals;
    const auto& body = painter.GetFont(FontId::Body);
    const auto& bold = painter.GetFont(FontId::Bold);
    const float pad = 18 * s, rowH = body.lineHeight + 10 * s;
    float labelW = painter.TextWidth(FontId::Bold, title);
    for (const auto& d : deals) labelW = std::max(labelW, painter.TextWidth(FontId::Body, d.label) + 140 * s);
    const float w = labelW + pad * 2;
    const float h = pad + bold.lineHeight + 10 * s + rowH * deals.size() + 12 * s + body.lineHeight + pad * .6f;
    // Above the hint line, which still shows what a deal did ("Sold 3 crops for 36 coins").
    const glm::vec2 min{std::round((painter.Width() - w) * .5f), painter.Height() - 110 * s - h};
    const glm::vec2 max = min + glm::vec2(w, h);
    painter.Shadow(min + glm::vec2(0, 6 * s), max + glm::vec2(0, 6 * s), 16 * s, 20 * s, Rgb(0, 0, 0, .45f));
    painter.Box(min, max, 16 * s, Brass);
    painter.Box(min + 1.5f * s, max - 1.5f * s, 14.5f * s, PanelTop, PanelBottom);
    float y = min.y + pad;
    painter.Text(FontId::Bold, {min.x + pad, y}, title, Rgb(240, 200, 130));
    y += bold.lineHeight + 10 * s;
    for (size_t i = 0; i < deals.size(); ++i) {
        const auto& d = deals[i];
        const float alpha = d.possible ? 1 : .38f;
        if (i % 2 == 0) painter.Box({min.x + pad * .5f, y}, {max.x - pad * .5f, y + rowH}, 8 * s, Rgb(255, 236, 200, .05f));
        const float textY = y + (rowH - body.lineHeight) * .5f + s;
        const float cap = KeyCap({min.x + pad, y + (rowH - painter.GetFont(FontId::Small).lineHeight - 3 * s) * .5f - s}, std::to_string(i + 1), alpha);
        painter.Text(FontId::Body, {min.x + pad + cap + 12 * s, textY}, d.label, Fade(Cream, alpha));
        const std::string coins = (d.coins >= 0 ? "+" : "") + std::to_string(d.coins) + " coins";
        painter.Text(FontId::Body, {max.x - pad - painter.TextWidth(FontId::Body, coins), textY}, coins,
            Fade(d.coins >= 0 ? Rgb(160, 214, 120) : Rgb(236, 150, 120), alpha));
        y += rowH;
    }
    y += 12 * s;
    const float cap = KeyCap({min.x + pad, y}, "E", .9f);
    painter.Text(FontId::Small, {min.x + pad + cap + 8 * s, y + 2 * s}, "Close", Muted);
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
    const float panelH = plateH * .55f + 8 * s + logH + 12 * s + inputH + 10 * s + small.lineHeight + 3 * s + pad * .8f;
    const float appear = EaseOut(float(now - chatOpenedAt) / .22f);
    const float bottom = std::round(H - 22 * s + (1 - appear) * 36 * s);
    const glm::vec2 min{std::round((W - width) * .5f), bottom - panelH}, max{min.x + width, bottom};

    // Panel, brass edged, with the villager's name plate over its top edge.
    painter.Shadow(min + glm::vec2(0, 8 * s), max + glm::vec2(0, 8 * s), 18 * s, 26 * s, Rgb(0, 0, 0, .5f * appear));
    painter.Box(min, max, 18 * s, Fade(Brass, appear));
    painter.Box(min + 1.5f * s, max - 1.5f * s, 16.5f * s, Fade(PanelTop, appear), Fade(PanelBottom, appear));
    painter.Box({min.x + 20 * s, min.y + 2.5f * s}, {max.x - 20 * s, min.y + 3.5f * s}, .5f * s, Rgb(255, 225, 170, .10f * appear));
    const float nameW = painter.TextWidth(FontId::Bold, name);
    const glm::vec2 plateMin{min.x + 26 * s, min.y - plateH * .45f}, plateMax{plateMin.x + nameW + 34 * s, plateMin.y + plateH};
    painter.Shadow(plateMin + glm::vec2(0, 3 * s), plateMax + glm::vec2(0, 3 * s), plateH * .5f, 8 * s, Rgb(0, 0, 0, .4f * appear));
    painter.Box(plateMin, plateMax, plateH * .5f, Rgb(92, 62, 36, appear));
    painter.Box(plateMin + 1.5f * s, plateMax - 1.5f * s, plateH * .5f - 1.5f * s, Rgb(236, 190, 112, appear), Rgb(196, 138, 70, appear));
    painter.Text(FontId::Bold, {plateMin.x + 17 * s, plateMin.y + (plateH - bold.lineHeight) * .5f + s}, name, Rgb(46, 30, 16, appear));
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
    const float padX = 12 * s, padY = 8 * s, tail = 15 * s, radius = 12 * s, half = 11 * s;
    float textW = thinking ? 40 * s : 0;
    for (const auto& l : lines) textW = std::max(textW, painter.TextWidth(FontId::BubbleText, l));
    const float tagH = std::round(tagFont.lineHeight + 4 * s);
    const float tagW = name.empty() ? 0 : painter.TextWidth(FontId::BubbleName, name) + 16 * s;
    const float top = name.empty() ? padY : tagH * .5f + 4 * s;
    const float w = std::round(std::max(textW + padX * 2, tagW + 20 * s));
    const float h = std::round(top + (thinking ? font.lineHeight : lines.size() * font.lineHeight) + padY);
    anchor = glm::round(anchor - glm::vec2(0, rise));
    const float bottom = anchor.y - tail;
    float left = std::clamp(anchor.x - w * .5f, 8 * s, painter.Width() - 8 * s - w);
    const glm::vec2 min{left, bottom - h}, max{left + w, bottom};
    const float tx = std::clamp(anchor.x, min.x + radius + half, max.x - radius - half);
    const glm::vec2 tip{std::clamp(anchor.x, min.x + 6 * s, max.x - 6 * s), anchor.y};
    const float b = 1.6f * s;

    painter.Shadow(min + glm::vec2(0, 5 * s), max + glm::vec2(0, 5 * s), radius, 12 * s, Rgb(0, 0, 0, .28f * alpha));
    painter.Box(min - b, max + b, radius + b, Fade(Edge, alpha));
    painter.Triangle({tx - half - b * 1.6f, bottom - 2 * s}, {tx + half + b * 1.6f, bottom - 2 * s}, tip + glm::vec2(0, b * 1.8f), Fade(Edge, alpha), false);
    painter.Box(min, max, radius, Fade(Parchment, alpha), Fade(ParchmentLow, alpha));
    painter.Triangle({tx - half, bottom - 2 * s}, {tx + half, bottom - 2 * s}, tip, Fade(ParchmentLow, alpha), false);

    if (!name.empty()) {
        const glm::vec2 tagMin{min.x + 10 * s, min.y - tagH * .5f}, tagMax{tagMin.x + tagW, tagMin.y + tagH};
        const glm::vec4 color = TagColor(name);
        painter.Box(tagMin - b * .8f, tagMax + b * .8f, tagH * .5f + b, Fade(Edge, alpha));
        painter.Box(tagMin, tagMax, tagH * .5f, Fade(color * glm::vec4(1.12f, 1.12f, 1.12f, 1), alpha), Fade(color, alpha));
        painter.Text(FontId::BubbleName, {tagMin.x + 8 * s, tagMin.y + (tagH - tagFont.lineHeight) * .5f + .5f * s}, name, Rgb(255, 250, 240, alpha));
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

// What villagers say to each other, over their heads (nearby and on screen only), and a thinking
// bubble over the villager the player is talking to until their reply starts.
void GameHUD::DrawBubbles(Scene& scene, const glm::mat4& viewProjection) {
    const glm::vec3 eye = scene.player.GetPosition();
    const double dialogueNow = ai::Dialogue::Now();
    auto project = [&](const NPC& npc, glm::vec2& out, float& distance) {
        const glm::vec3 head = npc.GetPosition() + glm::vec3(0, 2.2f, 0);
        distance = glm::length(head - eye);
        if (distance > 22) return false;
        const glm::vec4 clip = viewProjection * glm::vec4(head, 1);
        if (clip.w <= .1f) return false; // behind the camera
        const glm::vec2 ndc{clip.x / clip.w, clip.y / clip.w};
        if (std::abs(ndc.x) > 1.2f || std::abs(ndc.y) > 1.2f) return false;
        out = {(ndc.x * .5f + .5f) * painter.Width(), (.5f - ndc.y * .5f) * painter.Height()};
        return true;
    };
    struct Pending { float distance; glm::vec2 anchor; std::string name; const std::vector<std::string>* lines;
                     size_t reveal; float alpha, rise; bool thinking; };
    std::vector<Pending> pending;
    static const std::vector<std::string> none;
    for (auto it = seenBubbles.begin(); it != seenBubbles.end();)
        it = scene.dialogue.Bubbles().count(it->first) ? std::next(it) : seenBubbles.erase(it);
    for (const auto& [id, bubble] : scene.dialogue.Bubbles()) {
        const NPC* npc = scene.FindNPC(id);
        if (!npc || npc->IsHidden() || bubble.text.empty()) continue;
        auto& seen = seenBubbles[id];
        if (seen.text != bubble.text) seen = {bubble.text, now};
        glm::vec2 anchor; float distance;
        if (!project(*npc, anchor, distance)) continue;
        const float age = float(now - seen.since);
        const float fadeOut = std::clamp(float(bubble.until - dialogueNow) / .5f, 0.0f, 1.0f);
        const float alpha = std::clamp(1.3f - distance / 22, .35f, 1.0f) * EaseOut(age / .2f) * fadeOut;
        pending.push_back({distance, anchor, npc->GetTraits().name, &Wrapped(FontId::BubbleText, bubble.text, 250 * s),
                           size_t(age * 55), alpha, (1 - EaseOut(age / .25f)) * 10 * s, false});
    }
    const auto& dialogue = scene.dialogue;
    if (dialogue.IsOpen() && dialogue.Replying() && (dialogue.Lines().empty() || dialogue.Lines().back().fromPlayer ||
                                                     dialogue.Lines().back().text.empty())) {
        if (const NPC* npc = scene.FindNPC(dialogue.TalkingTo()); npc && !npc->IsHidden()) {
            glm::vec2 anchor; float distance;
            if (project(*npc, anchor, distance)) pending.push_back({distance, anchor, "", &none, 0, 1, 0, true});
        }
    }
    std::sort(pending.begin(), pending.end(), [](const Pending& a, const Pending& b) { return a.distance > b.distance; });
    for (const auto& p : pending) DrawBubble(p.anchor, p.name, *p.lines, p.reveal, p.alpha, p.rise, p.thinking);
}

void GameHUD::SpeechBubble(glm::vec2 anchor, const std::string& name, const std::string& text, float age, float fade) {
    DrawBubble(anchor, name, Wrapped(FontId::BubbleText, text, 250 * s), size_t(age * 55), EaseOut(age / .2f) * fade,
               (1 - EaseOut(age / .25f)) * 10 * s, false);
}
void GameHUD::ThinkingBubble(glm::vec2 anchor) {
    static const std::vector<std::string> none;
    DrawBubble(anchor, "", none, 0, 1, 0, true);
}
