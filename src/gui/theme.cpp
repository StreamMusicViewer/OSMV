#include "theme.hpp"
#include "locale.hpp"
#include "common/embedded_fonts.hpp"
#include "IconsFontAwesome6.h"
#include "imgui_internal.h"
#include "imgui_stdlib.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <unordered_map>
#include <vector>

namespace osmv::gui {

namespace {
ImVec4 rgba(uint8_t r, uint8_t g, uint8_t b, float a = 1.0f) {
    return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a);
}

ImVec4 lerp_col(const ImVec4& a, const ImVec4& b, float t) {
    return ImVec4(a.x + (b.x - a.x) * t,
                  a.y + (b.y - a.y) * t,
                  a.z + (b.z - a.z) * t,
                  a.w + (b.w - a.w) * t);
}

const ImWchar* latin_ranges() {
    static const ImWchar ranges[] = {
        0x0020, 0x00FF, // Basic Latin + Latin Supplement (French accents)
        0x0100, 0x017F, // Latin Extended-A
        0x2010, 0x2027, // Dashes, quotes, bullet
        0x20AC, 0x20AC, // Euro sign
        0,
    };
    return ranges;
}

const ImWchar* fa_icon_ranges() {
    static ImVector<ImWchar> ranges;
    if (ranges.empty()) {
        ImFontGlyphRangesBuilder builder;
        const char* icons[] = {
            ICON_FA_MUSIC, ICON_FA_CLOCK, ICON_FA_CALENDAR, ICON_FA_HOURGLASS,
            ICON_FA_STOPWATCH, ICON_FA_MICROCHIP, ICON_FA_ALIGN_LEFT, ICON_FA_GLOBE,
            ICON_FA_GAMEPAD, ICON_FA_TV, ICON_FA_GEAR, ICON_FA_CIRCLE_QUESTION,
            ICON_FA_MOON, ICON_FA_SUN, ICON_FA_POWER_OFF, ICON_FA_COPY,
            ICON_FA_CHECK, ICON_FA_PLAY, ICON_FA_PAUSE, ICON_FA_ROTATE_LEFT,
            ICON_FA_TRASH, ICON_FA_FOLDER_OPEN, ICON_FA_EYE, ICON_FA_EYE_SLASH,
            ICON_FA_ARROW_UP, ICON_FA_ARROW_DOWN, ICON_FA_CIRCLE_INFO, ICON_FA_BOLT,
            ICON_FA_LINK, ICON_FA_KEY, ICON_FA_MAGNIFYING_GLASS, ICON_FA_FORWARD_STEP,
            ICON_FA_FLOPPY_DISK, ICON_FA_PALETTE, ICON_FA_LANGUAGE, ICON_FA_MEMORY,
            ICON_FA_NETWORK_WIRED, ICON_FA_COMPACT_DISC, ICON_FA_SHUFFLE, ICON_FA_SLIDERS,
            ICON_FA_DESKTOP, ICON_FA_FILE_LINES, ICON_FA_HEADPHONES, ICON_FA_WAVE_SQUARE,
            ICON_FA_ARROW_UP_RIGHT_FROM_SQUARE, ICON_FA_CODE, ICON_FA_BOOKMARK,
            ICON_FA_LAYER_GROUP, ICON_FA_WAND_MAGIC_SPARKLES,
            ICON_FA_CHEVRON_LEFT, ICON_FA_CHEVRON_RIGHT, ICON_FA_CHESS_BOARD,
            ICON_FA_ARROWS_ROTATE, ICON_FA_CLOUD_ARROW_DOWN, ICON_FA_CIRCLE_ARROW_UP,
            ICON_FA_TRIANGLE_EXCLAMATION
        };
        for (const char* ic : icons) builder.AddText(ic);
        builder.BuildRanges(&ranges);
    }
    return ranges.Data;
}
} // namespace

void load_fonts(float scale, UiContext& ui) {
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();

    const float base_px = std::round(15.5f * scale);
    const float title_px = std::round(21.0f * scale);
    const float small_px = std::round(13.0f * scale);

    auto add_merged = [&](float px, float icon_px) -> ImFont* {
        ImFontConfig cfg;
        cfg.FontDataOwnedByAtlas = false;
        cfg.OversampleH = 2;
        cfg.OversampleV = 1;
        cfg.PixelSnapH = true;
        ImFont* f = io.Fonts->AddFontFromMemoryTTF(
            const_cast<unsigned char*>(assets::kInterFontTtf),
            static_cast<int>(assets::kInterFontTtfSize),
            px, &cfg, latin_ranges());

        ImFontConfig icfg;
        icfg.FontDataOwnedByAtlas = false;
        icfg.MergeMode = true;
        icfg.PixelSnapH = true;
        icfg.GlyphMinAdvanceX = icon_px;
        io.Fonts->AddFontFromMemoryTTF(
            const_cast<unsigned char*>(assets::kFaSolidTtf),
            static_cast<int>(assets::kFaSolidTtfSize),
            icon_px, &icfg, fa_icon_ranges());
        return f;
    };

    ui.font_regular = add_merged(base_px, base_px * 0.92f);
    ui.font_title = add_merged(title_px, title_px * 0.90f);
    ui.font_small = add_merged(small_px, small_px * 0.92f);

    // Load monospace code font from OS font directory with built-in ProggyClean fallback
    const float code_px = std::round(14.5f * scale);
    ui.font_code = nullptr;
    static constexpr const char* kMonoFontPaths[] = {
#ifdef _WIN32
        "C:\\Windows\\Fonts\\CascadiaMono.ttf",
        "C:\\Windows\\Fonts\\consola.ttf",
        "C:\\Windows\\Fonts\\lucon.ttf"
#elif defined(__APPLE__)
        "/System/Library/Fonts/Monaco.ttf",
        "/System/Library/Fonts/SFNSMono.ttf",
        "/Library/Fonts/Courier New.ttf"
#else
        "/usr/share/fonts/TTF/JetBrainsMono-Regular.ttf",
        "/usr/share/fonts/truetype/jetbrains-mono/JetBrainsMono-Regular.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
        "/usr/share/fonts/TTF/DejaVuSansMono.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf",
        "/usr/share/fonts/liberation-mono/LiberationMono-Regular.ttf"
#endif
    };
    std::error_code ec;
    for (const char* path : kMonoFontPaths) {
        if (std::filesystem::exists(path, ec)) {
            ImFontConfig mcfg;
            mcfg.OversampleH = 2;
            mcfg.OversampleV = 1;
            mcfg.PixelSnapH = true;
            ui.font_code = io.Fonts->AddFontFromFileTTF(path, code_px, &mcfg, latin_ranges());
            if (ui.font_code) break;
        }
    }
    if (!ui.font_code) {
        ImFontConfig dcfg;
        dcfg.SizePixels = std::round(13.0f * scale);
        ui.font_code = io.Fonts->AddFontDefault(&dcfg);
    }

    io.FontDefault = ui.font_regular;
    io.Fonts->Build();
}

ThemeColors make_theme_colors(const std::string& theme_name, const std::string& accent_name) {
    ThemeColors c;
    c.is_dark = (theme_name != "light");

    if (accent_name == "emerald") {
        c.accent = rgba(16, 185, 129);
        c.accent_hover = rgba(5, 150, 105);
    } else if (accent_name == "cyan") {
        c.accent = rgba(6, 182, 212);
        c.accent_hover = rgba(8, 145, 178);
    } else if (accent_name == "rose") {
        c.accent = rgba(244, 63, 94);
        c.accent_hover = rgba(225, 29, 72);
    } else if (accent_name == "amber") {
        c.accent = rgba(245, 158, 11);
        c.accent_hover = rgba(217, 119, 6);
    } else {
        // Default Discord Blurple / Indigo
        c.accent = rgba(88, 101, 242);
        c.accent_hover = rgba(71, 82, 196);
    }
    c.accent_soft = ImVec4(c.accent.x, c.accent.y, c.accent.z, c.is_dark ? 0.16f : 0.12f);

    c.success = rgba(34, 197, 94);
    c.warning = rgba(245, 158, 11);
    c.danger = rgba(239, 68, 68);

    if (c.is_dark) {
        c.bg_window  = rgba(14, 17, 23);
        c.bg_sidebar = rgba(18, 22, 31);
        c.bg_card    = rgba(23, 28, 39);
        c.bg_input   = rgba(13, 16, 22);
        c.bg_hover   = rgba(33, 40, 56);
        c.border     = rgba(41, 49, 68);
        c.text_main  = rgba(241, 245, 249);
        c.text_sub   = rgba(148, 163, 184);
        c.text_dim   = rgba(100, 116, 139);
    } else {
        c.bg_window  = rgba(243, 246, 251);
        c.bg_sidebar = rgba(255, 255, 255);
        c.bg_card    = rgba(255, 255, 255);
        c.bg_input   = rgba(248, 250, 252);
        c.bg_hover   = rgba(236, 241, 249);
        c.border     = rgba(218, 226, 239);
        c.text_main  = rgba(15, 23, 42);
        c.text_sub   = rgba(71, 85, 105);
        c.text_dim   = rgba(148, 163, 184);
    }
    return c;
}

void apply_imgui_style(const ThemeColors& c) {
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowPadding = ImVec2(0, 0);
    st.FramePadding = ImVec2(10, 7);
    st.ItemSpacing = ImVec2(10, 8);
    st.ItemInnerSpacing = ImVec2(6, 6);
    st.ScrollbarSize = 10.0f;
    st.WindowRounding = 0.0f;
    st.ChildRounding = 12.0f;
    st.FrameRounding = 8.0f;
    st.PopupRounding = 8.0f;
    st.ScrollbarRounding = 8.0f;
    st.GrabRounding = 8.0f;
    st.FrameBorderSize = 1.0f;
    st.ChildBorderSize = 1.0f;
    st.WindowBorderSize = 0.0f;

    auto* col = st.Colors;
    col[ImGuiCol_Text] = c.text_main;
    col[ImGuiCol_TextDisabled] = c.text_dim;
    col[ImGuiCol_WindowBg] = c.bg_window;
    col[ImGuiCol_ChildBg] = c.bg_card;
    col[ImGuiCol_PopupBg] = c.bg_card;
    col[ImGuiCol_Border] = c.border;
    col[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
    col[ImGuiCol_FrameBg] = c.bg_input;
    col[ImGuiCol_FrameBgHovered] = c.bg_hover;
    col[ImGuiCol_FrameBgActive] = c.bg_hover;
    col[ImGuiCol_Button] = c.bg_hover;
    col[ImGuiCol_ButtonHovered] = ImVec4(c.accent.x, c.accent.y, c.accent.z, 0.25f);
    col[ImGuiCol_ButtonActive] = c.accent;
    col[ImGuiCol_Header] = c.accent_soft;
    col[ImGuiCol_HeaderHovered] = ImVec4(c.accent.x, c.accent.y, c.accent.z, 0.22f);
    col[ImGuiCol_HeaderActive] = ImVec4(c.accent.x, c.accent.y, c.accent.z, 0.30f);
    col[ImGuiCol_CheckMark] = c.accent;
    col[ImGuiCol_SliderGrab] = c.accent;
    col[ImGuiCol_SliderGrabActive] = c.accent_hover;
    col[ImGuiCol_Separator] = c.border;
    col[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
    col[ImGuiCol_ScrollbarGrab] = c.border;
    col[ImGuiCol_ScrollbarGrabHovered] = c.text_dim;
    col[ImGuiCol_ScrollbarGrabActive] = c.accent;
}

void page_header(UiContext& ui, const char* icon, const char* title, const char* subtitle) {
    ImGui::PushFont(ui.font_title);
    ImGui::TextColored(ui.colors.accent, "%s", icon);
    ImGui::SameLine(0, 10);
    ImGui::TextUnformatted(title);
    ImGui::PopFont();

    if (subtitle && subtitle[0]) {
        ImGui::PushFont(ui.font_small);
        ImGui::PushStyleColor(ImGuiCol_Text, ui.colors.text_sub);
        ImGui::TextWrapped("%s", subtitle);
        ImGui::PopStyleColor();
        ImGui::PopFont();
    }
    ImGui::Dummy(ImVec2(0, 6));
}

bool toggle_switch(UiContext& ui, const char* id, const char* label, bool* value) {
    static std::unordered_map<ImGuiID, float> s_anim;
    ImGuiWindow* win = ImGui::GetCurrentWindow();
    if (win->SkipItems) return false;

    const float h = 22.0f;
    const float w = 40.0f;
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const ImGuiID gid = win->GetID(id);

    ImGui::InvisibleButton(id, ImVec2(w, h));
    bool clicked = ImGui::IsItemClicked();
    bool hovered = ImGui::IsItemHovered();
    if (clicked) {
        *value = !(*value);
    }

    float& t = s_anim[gid];
    float target = *value ? 1.0f : 0.0f;
    if (s_anim.find(gid) == s_anim.end()) t = target;
    float dt = std::min(ImGui::GetIO().DeltaTime, 0.05f);
    if (std::abs(t - target) > 0.005f) {
        t += (target - t) * std::min(1.0f, dt * 16.0f);
        ui.animating = true;
    } else {
        t = target;
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec4 track_off = hovered ? ui.colors.bg_hover : ui.colors.bg_input;
    ImVec4 track_col = lerp_col(track_off, ui.colors.accent, t);
    ImVec4 border_col = lerp_col(ui.colors.border, ui.colors.accent, t);

    dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), ImGui::ColorConvertFloat4ToU32(track_col), h * 0.5f);
    dl->AddRect(pos, ImVec2(pos.x + w, pos.y + h), ImGui::ColorConvertFloat4ToU32(border_col), h * 0.5f, 0, 1.0f);

    float r = (h - 6.0f) * 0.5f;
    float knob_x = pos.x + 3.0f + r + t * (w - 6.0f - 2.0f * r);
    float knob_y = pos.y + h * 0.5f;
    ImVec4 knob_col = *value ? ImVec4(1, 1, 1, 1) : lerp_col(ui.colors.text_sub, ImVec4(1, 1, 1, 1), t);
    dl->AddCircleFilled(ImVec2(knob_x, knob_y), r, ImGui::ColorConvertFloat4ToU32(knob_col));

    if (label && label[0]) {
        ImGui::SameLine(0, 10);
        ImGui::AlignTextToFramePadding();
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 3.0f);
        ImGui::PushStyleColor(ImGuiCol_Text, *value ? ui.colors.text_main : ui.colors.text_sub);
        ImGui::TextUnformatted(label);
        ImGui::PopStyleColor();
        if (ImGui::IsItemClicked()) {
            *value = !(*value);
            clicked = true;
        }
    }
    return clicked;
}

bool begin_card(UiContext& ui, const char* id, float height) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ui.colors.bg_card);
    ImGui::PushStyleColor(ImGuiCol_Border, ui.colors.border);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 14));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.0f);

    ImGuiChildFlags flags = ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding;
    if (height <= 0.0f) flags |= ImGuiChildFlags_AutoResizeY;

    return ImGui::BeginChild(id, ImVec2(-1, height), flags);
}

void end_card() {
    ImGui::EndChild();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(2);
    ImGui::Dummy(ImVec2(0, 6));
}

void section_title(UiContext& ui, const char* title, const char* hint) {
    ImGui::TextColored(ui.colors.text_main, "%s", title);
    if (hint && hint[0]) {
        ImGui::PushFont(ui.font_small);
        ImGui::PushStyleColor(ImGuiCol_Text, ui.colors.text_sub);
        ImGui::TextWrapped("%s", hint);
        ImGui::PopStyleColor();
        ImGui::PopFont();
    }
    ImGui::Dummy(ImVec2(0, 2));
}

void status_pill(const ThemeColors& c, const char* text, ImVec4 dot_color) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 pad(10, 4);
    ImVec2 txt_sz = ImGui::CalcTextSize(text);
    ImVec2 pos = ImGui::GetCursorScreenPos();
    float w = pad.x * 2.0f + 12.0f + txt_sz.x;
    float h = pad.y * 2.0f + txt_sz.y;

    ImVec4 bg(dot_color.x, dot_color.y, dot_color.z, c.is_dark ? 0.16f : 0.12f);
    ImVec4 brd(dot_color.x, dot_color.y, dot_color.z, 0.45f);
    dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), ImGui::ColorConvertFloat4ToU32(bg), h * 0.5f);
    dl->AddRect(pos, ImVec2(pos.x + w, pos.y + h), ImGui::ColorConvertFloat4ToU32(brd), h * 0.5f);
    dl->AddCircleFilled(ImVec2(pos.x + pad.x + 4.0f, pos.y + h * 0.5f), 4.0f, ImGui::ColorConvertFloat4ToU32(dot_color));
    dl->AddText(ImVec2(pos.x + pad.x + 13.0f, pos.y + pad.y), ImGui::ColorConvertFloat4ToU32(c.text_main), text);
    ImGui::Dummy(ImVec2(w, h));
}

bool token_chip(UiContext& ui, const char* token, std::string& target_str, const char* tooltip) {
    ImGui::PushFont(ui.font_small);
    ImGui::PushStyleColor(ImGuiCol_Button, ui.colors.accent_soft);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(ui.colors.accent.x, ui.colors.accent.y, ui.colors.accent.z, 0.30f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ui.colors.accent);
    ImGui::PushStyleColor(ImGuiCol_Text, ui.colors.accent);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 14.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(9, 4));
    std::string lbl = std::string("+") + token;
    bool clicked = ImGui::Button(lbl.c_str());
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(4);
    ImGui::PopFont();

    if (tooltip && tooltip[0] && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
        ImGui::SetTooltip("%s", tooltip);
    }
    if (clicked) {
        if (!target_str.empty() && target_str.back() != ' ' && target_str.back() != ':') {
            target_str.push_back(' ');
        }
        target_str += token;
    }
    return clicked;
}

void copy_path_row(UiContext& ui, const char* id, const char* label, const std::string& path_str, const std::string& lang) {
    ImGui::PushID(id);
    ImGui::PushFont(ui.font_small);
    ImGui::TextColored(ui.colors.text_sub, "%s", label);
    ImGui::PopFont();

    const float btn_w = 106.0f;
    float avail = ImGui::GetContentRegionAvail().x;
    ImGui::SetNextItemWidth(std::max(120.0f, avail - btn_w - 8.0f));
    std::string ro = path_str;
    ImGui::InputText("##path", &ro, ImGuiInputTextFlags_ReadOnly);
    ImGui::SameLine(0, 8);

    double now = ImGui::GetTime();
    bool is_copied = (ui.copied_id == id && now < ui.copied_until);
    if (is_copied) {
        ImGui::PushStyleColor(ImGuiCol_Button, ui.colors.success);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ui.colors.success);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
        std::string clbl = std::string(ICON_FA_CHECK " ") + tr(lang, "copied");
        ImGui::Button(clbl.c_str(), ImVec2(btn_w, 0));
        ImGui::PopStyleColor(3);
        ui.animating = true;
    } else {
        std::string clbl = std::string(ICON_FA_COPY " ") + tr(lang, "copy");
        if (subtle_button(ui.colors, clbl.c_str(), ImVec2(btn_w, 0))) {
            ImGui::SetClipboardText(path_str.c_str());
            ui.copied_id = id;
            ui.copied_until = now + 1.8;
        }
    }
    ImGui::PopID();
}

void live_preview_box(UiContext& ui, const char* label, const std::string& text) {
    ImGui::PushFont(ui.font_small);
    ImGui::TextColored(ui.colors.text_sub, "%s", label);
    ImGui::PopFont();

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ui.colors.bg_input);
    ImGui::PushStyleColor(ImGuiCol_Border, ui.colors.accent_soft);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 8));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 8.0f);
    std::string cid = std::string("##prev_") + label;
    if (ImGui::BeginChild(cid.c_str(), ImVec2(-1, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding)) {
        if (text.empty()) {
            ImGui::TextColored(ui.colors.text_dim, "(empty)");
        } else {
            ImGui::TextWrapped("%s", text.c_str());
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
}

bool accent_button(const ThemeColors& c, const char* label, const ImVec2& size) {
    ImGui::PushStyleColor(ImGuiCol_Button, c.accent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, c.accent_hover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, c.accent_hover);
    ImGui::PushStyleColor(ImGuiCol_Border, c.accent);
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
    bool res = ImGui::Button(label, size);
    ImGui::PopStyleColor(5);
    return res;
}

bool subtle_button(const ThemeColors& c, const char* label, const ImVec2& size) {
    ImGui::PushStyleColor(ImGuiCol_Button, c.bg_input);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, c.bg_hover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, c.accent_soft);
    ImGui::PushStyleColor(ImGuiCol_Border, c.border);
    ImGui::PushStyleColor(ImGuiCol_Text, c.text_main);
    bool res = ImGui::Button(label, size);
    ImGui::PopStyleColor(5);
    return res;
}

bool danger_button(const ThemeColors& c, const char* label, const ImVec2& size) {
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(c.danger.x, c.danger.y, c.danger.z, 0.14f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(c.danger.x, c.danger.y, c.danger.z, 0.28f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, c.danger);
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(c.danger.x, c.danger.y, c.danger.z, 0.45f));
    ImGui::PushStyleColor(ImGuiCol_Text, c.danger);
    bool res = ImGui::Button(label, size);
    ImGui::PopStyleColor(5);
    return res;
}

bool begin_folder_tabs(UiContext& ui, const char* id, const FolderTabItem* tabs, int count, int& active_index, FolderTabState& out_state) {
    out_state = {};
    if (!tabs || count <= 0) return false;
    active_index = std::clamp(active_index, 0, count - 1);

    struct FolderTabScrollState {
        float scroll_x = 0.0f;
        float target_scroll_x = 0.0f;
        int last_active = -1;
    };
    static std::unordered_map<ImGuiID, FolderTabScrollState> s_tab_scroll;

    const auto& c = ui.colors;
    const float icon_gap = 6.0f;
    const float base_pad_x = 12.0f;
    const float tab_h = std::round(ImGui::GetTextLineHeight() + 18.0f);
    const float tab_r = 9.0f;
    const float inactive_drop = 2.0f;
    const float tab_gap = 3.0f;

    std::vector<ImVec2> icon_sz(static_cast<size_t>(count));
    std::vector<ImVec2> label_sz(static_cast<size_t>(count));
    std::vector<float> content_w(static_cast<size_t>(count));
    std::vector<float> tab_w(static_cast<size_t>(count));
    std::vector<float> local_x0(static_cast<size_t>(count));
    std::vector<float> local_x1(static_cast<size_t>(count));

    float cur_local_x = 0.0f;
    for (int i = 0; i < count; ++i) {
        const char* ic = tabs[i].icon ? tabs[i].icon : "";
        const char* lbl = tabs[i].label ? tabs[i].label : "";
        icon_sz[i] = ic[0] ? ImGui::CalcTextSize(ic) : ImVec2(0.0f, 0.0f);
        label_sz[i] = lbl[0] ? ImGui::CalcTextSize(lbl) : ImVec2(0.0f, 0.0f);
        float cw = label_sz[i].x;
        if (ic[0] && lbl[0]) cw += icon_sz[i].x + icon_gap;
        else if (ic[0]) cw += icon_sz[i].x;
        content_w[i] = cw;
        tab_w[i] = std::round(cw + base_pad_x * 2.0f);
        local_x0[i] = cur_local_x;
        local_x1[i] = cur_local_x + tab_w[i];
        cur_local_x = local_x1[i] + tab_gap;
    }
    const float total_tabs_w = local_x1[count - 1];

    const ImVec2 bar_pos = ImGui::GetCursorScreenPos();
    const float avail_w = std::max(120.0f, ImGui::GetContentRegionAvail().x);
    const bool overflowing = (total_tabs_w > avail_w + 0.5f);

    const float arrow_w = 28.0f;
    const float arrow_gap = 4.0f;
    const float vp_x0 = overflowing ? (bar_pos.x + arrow_w + arrow_gap) : bar_pos.x;
    const float vp_x1 = overflowing ? (bar_pos.x + avail_w - arrow_w - arrow_gap) : (bar_pos.x + avail_w);
    const float vp_w = std::max(40.0f, vp_x1 - vp_x0);
    const float max_scroll = overflowing ? std::max(0.0f, total_tabs_w - vp_w) : 0.0f;

    const ImGuiID gid = ImGui::GetCurrentWindow()->GetID(id);
    FolderTabScrollState& st_scroll = s_tab_scroll[gid];
    if (!overflowing) {
        st_scroll.scroll_x = 0.0f;
        st_scroll.target_scroll_x = 0.0f;
    } else {
        st_scroll.target_scroll_x = std::clamp(st_scroll.target_scroll_x, 0.0f, max_scroll);
        st_scroll.scroll_x = std::clamp(st_scroll.scroll_x, 0.0f, max_scroll);
    }

    // Pass 1: Hit-testing (arrows, horizontal wheel, and visible tabs)
    bool left_hovered = false;
    bool right_hovered = false;
    bool can_left = false;
    bool can_right = false;
    std::vector<bool> hovered(static_cast<size_t>(count), false);

    ImGui::PushID(id);
    if (overflowing) {
        can_left = (st_scroll.target_scroll_x > 0.5f);
        can_right = (st_scroll.target_scroll_x < max_scroll - 0.5f);

        const float arrow_y0 = bar_pos.y + inactive_drop;
        const float arrow_h = tab_h - inactive_drop;

        ImGui::SetCursorScreenPos(ImVec2(bar_pos.x, arrow_y0));
        if (ImGui::InvisibleButton("##ftab_left", ImVec2(arrow_w, arrow_h)) && can_left) {
            float new_target = -1.0f;
            for (int i = count - 1; i >= 0; --i) {
                if (local_x0[i] < st_scroll.target_scroll_x - 1.0f) {
                    new_target = local_x0[i];
                    break;
                }
            }
            if (new_target < 0.0f) {
                new_target = st_scroll.target_scroll_x - std::max(120.0f, vp_w * 0.6f);
            }
            st_scroll.target_scroll_x = std::clamp(new_target, 0.0f, max_scroll);
        }
        left_hovered = ImGui::IsItemHovered();
        if (left_hovered && can_left) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        }

        ImGui::SetCursorScreenPos(ImVec2(bar_pos.x + avail_w - arrow_w, arrow_y0));
        if (ImGui::InvisibleButton("##ftab_right", ImVec2(arrow_w, arrow_h)) && can_right) {
            float new_target = -1.0f;
            for (int i = 0; i < count; ++i) {
                if (local_x1[i] > st_scroll.target_scroll_x + vp_w + 1.0f) {
                    new_target = local_x1[i] - vp_w;
                    break;
                }
            }
            if (new_target < 0.0f) {
                new_target = st_scroll.target_scroll_x + std::max(120.0f, vp_w * 0.6f);
            }
            st_scroll.target_scroll_x = std::clamp(new_target, 0.0f, max_scroll);
        }
        right_hovered = ImGui::IsItemHovered();
        if (right_hovered && can_right) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        }

        ImGuiIO& io = ImGui::GetIO();
        if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
            ImGui::IsMouseHoveringRect(ImVec2(vp_x0, bar_pos.y), ImVec2(vp_x1, bar_pos.y + tab_h))) {
            if (io.MouseWheelH != 0.0f) {
                st_scroll.target_scroll_x = std::clamp(st_scroll.target_scroll_x - io.MouseWheelH * 60.0f, 0.0f, max_scroll);
            } else if (io.KeyShift && io.MouseWheel != 0.0f) {
                st_scroll.target_scroll_x = std::clamp(st_scroll.target_scroll_x - io.MouseWheel * 60.0f, 0.0f, max_scroll);
            }
        }
    }

    for (int i = 0; i < count; ++i) {
        const float x0 = vp_x0 + local_x0[i] - st_scroll.scroll_x;
        const float x1 = vp_x0 + local_x1[i] - st_scroll.scroll_x;
        const float vis_x0 = overflowing ? std::max(x0, vp_x0) : x0;
        const float vis_x1 = overflowing ? std::min(x1, vp_x1) : x1;
        if (vis_x1 <= vis_x0 + 1.0f) continue;

        ImGui::PushID(i);
        const float y0 = bar_pos.y + ((i == active_index) ? 0.0f : inactive_drop);
        const float h = tab_h - ((i == active_index) ? 0.0f : inactive_drop);
        ImGui::SetCursorScreenPos(ImVec2(vis_x0, y0));
        if (ImGui::InvisibleButton("##ftab", ImVec2(vis_x1 - vis_x0, h))) {
            active_index = i;
        }
        hovered[i] = ImGui::IsItemHovered();
        if (hovered[i]) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        }
        ImGui::PopID();
    }
    ImGui::PopID();

    if (overflowing && st_scroll.last_active != active_index) {
        if (local_x0[active_index] < st_scroll.target_scroll_x) {
            st_scroll.target_scroll_x = local_x0[active_index];
        } else if (local_x1[active_index] > st_scroll.target_scroll_x + vp_w) {
            st_scroll.target_scroll_x = local_x1[active_index] - vp_w;
        }
        st_scroll.target_scroll_x = std::clamp(st_scroll.target_scroll_x, 0.0f, max_scroll);
    }
    st_scroll.last_active = active_index;

    if (overflowing) {
        const float diff = st_scroll.target_scroll_x - st_scroll.scroll_x;
        if (std::abs(diff) > 0.5f) {
            const float dt = std::min(ImGui::GetIO().DeltaTime, 0.05f);
            st_scroll.scroll_x += diff * std::min(1.0f, dt * 18.0f);
            ui.animating = true;
        } else {
            st_scroll.scroll_x = st_scroll.target_scroll_x;
        }
        st_scroll.scroll_x = std::clamp(st_scroll.scroll_x, 0.0f, max_scroll);
    }

    // Pass 2: Drawing
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec4 idle_fill = c.is_dark ? rgba(18, 22, 31) : rgba(231, 237, 246);
    const ImVec4 hover_fill = c.is_dark ? rgba(29, 35, 49) : rgba(221, 230, 243);
    const ImVec4 idle_border(c.border.x, c.border.y, c.border.z, c.is_dark ? 0.65f : 0.85f);

    if (overflowing) {
        dl->PushClipRect(ImVec2(vp_x0, bar_pos.y), ImVec2(vp_x1, bar_pos.y + tab_h + 1.0f), true);
    }

    for (int i = 0; i < count; ++i) {
        const bool is_active = (i == active_index);
        const bool is_hovered = hovered[i];
        const float x0 = vp_x0 + local_x0[i] - st_scroll.scroll_x;
        const float x1 = vp_x0 + local_x1[i] - st_scroll.scroll_x;
        const float y0 = bar_pos.y + (is_active ? 0.0f : inactive_drop);
        const float y1 = bar_pos.y + tab_h;

        if (is_active) {
            float seam_l = x0 + 1.0f;
            float seam_r = x1 - 1.0f;
            if (overflowing) {
                seam_l = std::max(seam_l, vp_x0);
                seam_r = std::min(seam_r, vp_x1);
            }
            if (seam_r > seam_l) {
                out_state.active_tab_left = seam_l;
                out_state.active_tab_right = seam_r;
            }

            dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1 + 1.0f),
                              ImGui::ColorConvertFloat4ToU32(c.bg_card), tab_r, ImDrawFlags_RoundCornersTop);
            dl->AddRect(ImVec2(x0, y0), ImVec2(x1, y1 + 1.0f),
                        ImGui::ColorConvertFloat4ToU32(c.border), tab_r, ImDrawFlags_RoundCornersTop, 1.0f);

            dl->PushClipRect(ImVec2(x0, y0), ImVec2(x1, y0 + 3.0f), true);
            dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y0 + tab_r * 2.0f),
                              ImGui::ColorConvertFloat4ToU32(c.accent), tab_r, ImDrawFlags_RoundCornersTop);
            dl->PopClipRect();
        } else {
            const ImVec4& fill = is_hovered ? hover_fill : idle_fill;
            const ImVec4& brd = is_hovered ? c.border : idle_border;
            dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1),
                              ImGui::ColorConvertFloat4ToU32(fill), tab_r, ImDrawFlags_RoundCornersTop);
            dl->AddRect(ImVec2(x0, y0), ImVec2(x1, y1 + 1.0f),
                        ImGui::ColorConvertFloat4ToU32(brd), tab_r, ImDrawFlags_RoundCornersTop, 1.0f);
        }

        const ImVec4 icon_col = is_active ? c.accent : (is_hovered ? c.text_main : c.text_dim);
        const ImVec4 text_col = (is_active || is_hovered) ? c.text_main : c.text_sub;

        const char* ic = tabs[i].icon ? tabs[i].icon : "";
        const char* lbl = tabs[i].label ? tabs[i].label : "";
        const float text_top = y0 + (is_active ? 2.0f : 0.0f);
        const float inner_h = y1 - text_top;
        float tx = std::round(x0 + (tab_w[i] - content_w[i]) * 0.5f);

        if (ic[0]) {
            const float iy = std::round(text_top + (inner_h - icon_sz[i].y) * 0.5f);
            dl->AddText(ImVec2(tx, iy), ImGui::ColorConvertFloat4ToU32(icon_col), ic);
            tx += icon_sz[i].x + (lbl[0] ? icon_gap : 0.0f);
        }
        if (lbl[0]) {
            const float ly = std::round(text_top + (inner_h - label_sz[i].y) * 0.5f);
            dl->AddText(ImVec2(tx, ly), ImGui::ColorConvertFloat4ToU32(text_col), lbl);
        }
    }

    if (overflowing) {
        const float fade_w = 14.0f;
        const ImU32 fade_opaque = ImGui::ColorConvertFloat4ToU32(
            ImVec4(c.bg_window.x, c.bg_window.y, c.bg_window.z, 0.85f));
        const ImU32 fade_clear = ImGui::ColorConvertFloat4ToU32(
            ImVec4(c.bg_window.x, c.bg_window.y, c.bg_window.z, 0.0f));
        if (st_scroll.scroll_x > 1.0f) {
            dl->AddRectFilledMultiColor(ImVec2(vp_x0, bar_pos.y), ImVec2(vp_x0 + fade_w, bar_pos.y + tab_h),
                                        fade_opaque, fade_clear, fade_clear, fade_opaque);
        }
        if (st_scroll.scroll_x < max_scroll - 1.0f) {
            dl->AddRectFilledMultiColor(ImVec2(vp_x1 - fade_w, bar_pos.y), ImVec2(vp_x1, bar_pos.y + tab_h),
                                        fade_clear, fade_opaque, fade_opaque, fade_clear);
        }
        dl->PopClipRect();

        auto draw_arrow_btn = [&](float bx0, float bx1, bool enabled, bool is_hovered, const char* icon) {
            const float by0 = bar_pos.y + inactive_drop;
            const float by1 = bar_pos.y + tab_h;
            const float btn_r = 8.0f;
            ImVec4 fill;
            ImVec4 brd;
            ImVec4 icol;
            if (!enabled) {
                fill = ImVec4(idle_fill.x, idle_fill.y, idle_fill.z, 0.45f);
                brd = ImVec4(c.border.x, c.border.y, c.border.z, 0.35f);
                icol = ImVec4(c.text_dim.x, c.text_dim.y, c.text_dim.z, 0.35f);
            } else if (is_hovered) {
                fill = hover_fill;
                brd = c.border;
                icol = c.accent;
            } else {
                fill = idle_fill;
                brd = idle_border;
                icol = c.text_main;
            }
            dl->AddRectFilled(ImVec2(bx0, by0), ImVec2(bx1, by1),
                              ImGui::ColorConvertFloat4ToU32(fill), btn_r, ImDrawFlags_RoundCornersTop);
            dl->AddRect(ImVec2(bx0, by0), ImVec2(bx1, by1 + 1.0f),
                        ImGui::ColorConvertFloat4ToU32(brd), btn_r, ImDrawFlags_RoundCornersTop, 1.0f);

            ImGui::PushFont(ui.font_small);
            const ImVec2 isz = ImGui::CalcTextSize(icon);
            const float ix = std::round(bx0 + (bx1 - bx0 - isz.x) * 0.5f);
            const float iy = std::round(by0 + (by1 - by0 - isz.y) * 0.5f);
            dl->AddText(ImVec2(ix, iy), ImGui::ColorConvertFloat4ToU32(icol), icon);
            ImGui::PopFont();
        };

        draw_arrow_btn(bar_pos.x, bar_pos.x + arrow_w, can_left, left_hovered, ICON_FA_CHEVRON_LEFT);
        draw_arrow_btn(bar_pos.x + avail_w - arrow_w, bar_pos.x + avail_w, can_right, right_hovered, ICON_FA_CHEVRON_RIGHT);
        out_state.tabs_right = bar_pos.x + avail_w;
    } else {
        out_state.tabs_right = bar_pos.x + total_tabs_w;
    }

    ImGui::SetCursorScreenPos(ImVec2(bar_pos.x, bar_pos.y + tab_h));

    std::string body_id = std::string(id) + "_body";
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 0.0f);

    out_state.open = ImGui::BeginChild(body_id.c_str(), ImVec2(-1.0f, 0.0f),
                                       ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PopStyleColor();
    return out_state.open;
}

void end_folder_tabs(UiContext& ui, const FolderTabState& state) {
    ImGui::EndChild();
    ImGui::PopStyleVar(3);

    const ImVec2 panel_min = ImGui::GetItemRectMin();
    const ImVec2 panel_max = ImGui::GetItemRectMax();
    if (panel_max.x > panel_min.x && panel_max.y > panel_min.y) {
        const auto& c = ui.colors;
        const float panel_r = 12.0f;
        ImDrawFlags corner_flags = ImDrawFlags_RoundCornersBottom;
        if (state.tabs_right < panel_max.x - panel_r) {
            corner_flags |= ImDrawFlags_RoundCornersTopRight;
        }

        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(panel_min, panel_max, ImGui::ColorConvertFloat4ToU32(c.bg_card), panel_r, corner_flags);
        dl->AddRect(panel_min, panel_max, ImGui::ColorConvertFloat4ToU32(c.border), panel_r, corner_flags, 1.0f);

        if (state.active_tab_right > state.active_tab_left) {
            const float seam_x0 = std::max(panel_min.x + 1.0f, state.active_tab_left);
            const float seam_x1 = std::min(panel_max.x - 1.0f, state.active_tab_right);
            if (seam_x1 > seam_x0) {
                dl->AddRectFilled(ImVec2(seam_x0, panel_min.y - 1.0f), ImVec2(seam_x1, panel_min.y + 2.0f),
                                  ImGui::ColorConvertFloat4ToU32(c.bg_card));
            }
        }
    }

    ImGui::Dummy(ImVec2(0, 6));
}

void folder_section_divider(UiContext& ui) {
    (void)ui;
    ImGui::Dummy(ImVec2(0, 8));
    ImGui::Separator();
    ImGui::Dummy(ImVec2(0, 8));
}

} // namespace osmv::gui
