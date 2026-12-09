#include "views.hpp"
#include "locale.hpp"
#include "common/os_utils.hpp"
#include "common/settings.hpp"
#include "common/updater.hpp"
#include "common/version.hpp"
#include "IconsFontAwesome6.h"
#include "imgui_stdlib.h"

#include <algorithm>
#include <cstdio>
#include <ctime>

namespace osmv::gui {

void render_view_settings(GuiAppState& st) {
    const auto& lang = st.settings.general.language;
    auto& ui = st.ui;
    const auto& c = ui.colors;
    auto& g = st.settings.general;

    page_header(ui, ICON_FA_GEAR, tr(lang, "set_title"), tr(lang, "set_sub"));

    // ── Appearance & Language Card ───────────────────────────────────────────
    if (begin_card(ui, "##set_appearance")) {
        section_title(ui, tr(lang, "set_lang"));
        auto lang_btn = [&](const char* code, const char* label) {
            bool active = (g.language == code);
            if (active ? accent_button(c, label, ImVec2(120, 32)) : subtle_button(c, label, ImVec2(120, 32))) {
                g.language = code;
                st.mark_changed_immediate();
            }
        };
        lang_btn("fr", "Fran\xC3\xA7""ais");
        ImGui::SameLine();
        lang_btn("en", "English");

        ImGui::Dummy(ImVec2(0, 10));
        section_title(ui, tr(lang, "set_theme"));
        std::string dark_lbl = std::string(ICON_FA_MOON " ") + tr(lang, "set_dark");
        std::string light_lbl = std::string(ICON_FA_SUN " ") + tr(lang, "set_light");
        if (g.theme != "light" ? accent_button(c, dark_lbl.c_str(), ImVec2(120, 32)) : subtle_button(c, dark_lbl.c_str(), ImVec2(120, 32))) {
            g.theme = "dark";
            st.theme_changed = true;
            st.mark_changed_immediate();
        }
        ImGui::SameLine();
        if (g.theme == "light" ? accent_button(c, light_lbl.c_str(), ImVec2(120, 32)) : subtle_button(c, light_lbl.c_str(), ImVec2(120, 32))) {
            g.theme = "light";
            st.theme_changed = true;
            st.mark_changed_immediate();
        }

        ImGui::Dummy(ImVec2(0, 10));
        section_title(ui, tr(lang, "set_accent"));
        struct Swatch { const char* id; const char* name; ImVec4 col; };
        const Swatch swatches[] = {
            {"blurple", "Blurple", ImVec4(88 / 255.f, 101 / 255.f, 242 / 255.f, 1.f)},
            {"emerald", "Emerald", ImVec4(16 / 255.f, 185 / 255.f, 129 / 255.f, 1.f)},
            {"cyan",    "Cyan",    ImVec4(6 / 255.f, 182 / 255.f, 212 / 255.f, 1.f)},
            {"rose",    "Rose",    ImVec4(244 / 255.f, 63 / 255.f, 94 / 255.f, 1.f)},
            {"amber",   "Amber",   ImVec4(245 / 255.f, 158 / 255.f, 11 / 255.f, 1.f)}
        };
        for (int i = 0; i < 5; ++i) {
            if (i > 0) ImGui::SameLine(0, 10);
            ImGui::PushID(swatches[i].id);
            bool active = (g.accent == swatches[i].id);
            ImGui::PushStyleColor(ImGuiCol_Button, swatches[i].col);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, swatches[i].col);
            ImGui::PushStyleColor(ImGuiCol_Border, active ? c.text_main : swatches[i].col);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, active ? 2.5f : 0.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 16.0f);
            if (ImGui::Button(active ? ICON_FA_CHECK : "", ImVec2(32, 32))) {
                g.accent = swatches[i].id;
                st.theme_changed = true;
                st.mark_changed_immediate();
            }
            ImGui::PopStyleVar(2);
            ImGui::PopStyleColor(3);
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", swatches[i].name);
            ImGui::PopID();
        }
    }
    end_card();

    // ── Output Directory & Startup Card ──────────────────────────────────────
    if (begin_card(ui, "##set_paths")) {
        section_title(ui, tr(lang, "set_outdir"), tr(lang, "set_outdir_hint"));
        float avail = ImGui::GetContentRegionAvail().x;
        ImGui::SetNextItemWidth(std::max(140.0f, avail - 135.0f));
        if (ImGui::InputTextWithHint("##out_dir", os::path_to_utf8(cfg::shared_dir() / "dynamic_text").c_str(), &g.output_dir)) {
            st.mark_changed_debounced();
        }
        ImGui::SameLine(0, 8);
        if (subtle_button(c, tr(lang, "set_reset_dir"), ImVec2(125, 0))) {
            g.output_dir.clear();
            st.mark_changed_immediate();
        }

        ImGui::Dummy(ImVec2(0, 8));
        if (toggle_switch(ui, "##set_opengui", tr(lang, "set_open_gui"), &g.open_gui_on_startup)) {
            st.mark_changed_immediate();
        }
        if (toggle_switch(ui, "##set_autostart", tr(lang, "set_autostart"), &g.autostart)) {
            os::set_autostart(g.autostart);
            st.mark_changed_immediate();
        }
    }
    end_card();

    // ── Automatic Updates Card ───────────────────────────────────────────────
    if (begin_card(ui, "##set_updates")) {
        section_title(ui, tr(lang, "upd_card"), tr(lang, "upd_sub"));

        const auto& up = st.update_snap;
        const auto phase = up.phase;

        ImGui::PushFont(ui.font_small);
        ImGui::TextColored(c.text_sub, "%s: v" OSMV_VERSION_STR, tr(lang, "upd_current_ver"));
        ImGui::PopFont();
        ImGui::SameLine(0, 12);

        switch (phase) {
            case updater::UpdatePhase::Checking:
                status_pill(c, tr(lang, "upd_checking"), c.accent);
                ui.animating = true;
                break;
            case updater::UpdatePhase::UpToDate:
                status_pill(c, tr(lang, "upd_up_to_date"), c.success);
                break;
            case updater::UpdatePhase::UpdateAvailable: {
                std::string lbl = std::string(tr(lang, "upd_available")) + ": " + up.release.tag_name;
                status_pill(c, lbl.c_str(), c.accent);
                break;
            }
            case updater::UpdatePhase::Downloading:
                status_pill(c, tr(lang, "upd_downloading"), c.accent);
                ui.animating = true;
                break;
            case updater::UpdatePhase::Verifying:
                status_pill(c, tr(lang, "upd_verifying"), c.accent);
                ui.animating = true;
                break;
            case updater::UpdatePhase::Extracting:
                status_pill(c, tr(lang, "upd_extracting"), c.accent);
                ui.animating = true;
                break;
            case updater::UpdatePhase::ReadyToApply:
                status_pill(c, tr(lang, "upd_restarting"), c.success);
                ui.animating = true;
                break;
            case updater::UpdatePhase::Error:
                status_pill(c, tr(lang, "upd_err_prefix"), c.danger);
                break;
            case updater::UpdatePhase::Idle:
            default:
                break;
        }

        ImGui::Dummy(ImVec2(0, 6));
        if (toggle_switch(ui, "##set_autoupdate", tr(lang, "upd_auto_check"), &g.auto_check_updates)) {
            st.mark_changed_immediate();
        }

        const bool busy = (phase == updater::UpdatePhase::Checking ||
                           phase == updater::UpdatePhase::Downloading ||
                           phase == updater::UpdatePhase::Verifying ||
                           phase == updater::UpdatePhase::Extracting ||
                           phase == updater::UpdatePhase::ReadyToApply);

        if (!busy) {
            ImGui::Dummy(ImVec2(0, 6));
            std::string chk_lbl = std::string(ICON_FA_ARROWS_ROTATE "  ") + tr(lang, "upd_check_now");
            if (subtle_button(c, chk_lbl.c_str())) {
                g.last_update_check_epoch = static_cast<int64_t>(std::time(nullptr));
                st.mark_changed_debounced();
                st.updater.check_async(true);
            }
        }

        if (phase == updater::UpdatePhase::UpdateAvailable) {
            ImGui::Dummy(ImVec2(0, 8));
            if (!up.release.release_notes.empty()) {
                ImGui::PushFont(ui.font_small);
                ImGui::TextColored(c.text_sub, "%s", tr(lang, "upd_changelog"));
                ImGui::PopFont();
                ImGui::PushStyleColor(ImGuiCol_ChildBg, c.bg_input);
                ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10, 8));
                if (ImGui::BeginChild("##upd_notes", ImVec2(-1, 110),
                                      ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding)) {
                    ImGui::PushFont(ui.font_small);
                    ImGui::PushStyleColor(ImGuiCol_Text, c.text_sub);
                    ImGui::TextWrapped("%s", up.release.release_notes.c_str());
                    ImGui::PopStyleColor();
                    ImGui::PopFont();
                }
                ImGui::EndChild();
                ImGui::PopStyleVar();
                ImGui::PopStyleColor();
                ImGui::Dummy(ImVec2(0, 6));
            }

            if (up.install_writable) {
                std::string inst_lbl = std::string(ICON_FA_CLOUD_ARROW_DOWN "  ") +
                                       tr(lang, "upd_install_btn") + " (" + up.release.tag_name + ")";
                if (accent_button(c, inst_lbl.c_str())) {
                    st.updater.start_install_async();
                }
                ImGui::SameLine(0, 8);
                std::string gh_lbl = std::string(ICON_FA_ARROW_UP_RIGHT_FROM_SQUARE "  ") + tr(lang, "upd_open_github");
                if (subtle_button(c, gh_lbl.c_str())) {
                    os::open_url_in_browser(up.release.html_url);
                }
            } else {
                ImGui::TextColored(c.warning, ICON_FA_TRIANGLE_EXCLAMATION "  %s", tr(lang, "upd_readonly_hint"));
                ImGui::Dummy(ImVec2(0, 4));
                std::string gh_lbl = std::string(ICON_FA_ARROW_UP_RIGHT_FROM_SQUARE "  ") + tr(lang, "upd_open_github");
                if (accent_button(c, gh_lbl.c_str())) {
                    os::open_url_in_browser(up.release.html_url);
                }
            }
        } else if (phase == updater::UpdatePhase::Downloading ||
                   phase == updater::UpdatePhase::Verifying ||
                   phase == updater::UpdatePhase::Extracting ||
                   phase == updater::UpdatePhase::ReadyToApply) {
            ImGui::Dummy(ImVec2(0, 8));
            float frac = 0.0f;
            char prog_buf[96] = "";
            if (phase == updater::UpdatePhase::Downloading) {
                double dl_mb = static_cast<double>(up.downloaded_bytes) / (1024.0 * 1024.0);
                if (up.total_bytes > 0) {
                    frac = std::clamp(static_cast<float>(up.downloaded_bytes) / static_cast<float>(up.total_bytes), 0.0f, 1.0f);
                    double tot_mb = static_cast<double>(up.total_bytes) / (1024.0 * 1024.0);
                    std::snprintf(prog_buf, sizeof(prog_buf), "%.1f / %.1f MB (%.0f%%)", dl_mb, tot_mb, frac * 100.0f);
                } else {
                    std::snprintf(prog_buf, sizeof(prog_buf), "%.1f MB", dl_mb);
                }
            } else if (phase == updater::UpdatePhase::Verifying) {
                frac = 0.92f;
                std::snprintf(prog_buf, sizeof(prog_buf), "%s", tr(lang, "upd_verifying"));
            } else if (phase == updater::UpdatePhase::Extracting) {
                frac = 0.97f;
                std::snprintf(prog_buf, sizeof(prog_buf), "%s", tr(lang, "upd_extracting"));
            } else {
                frac = 1.0f;
                std::snprintf(prog_buf, sizeof(prog_buf), "%s", tr(lang, "upd_restarting"));
            }

            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, c.accent);
            ImGui::ProgressBar(frac, ImVec2(-1, 22), prog_buf);
            ImGui::PopStyleColor();

            if (phase == updater::UpdatePhase::Downloading) {
                ImGui::Dummy(ImVec2(0, 4));
                if (danger_button(c, tr(lang, "upd_cancel"))) {
                    st.updater.cancel();
                }
            }
        } else if (phase == updater::UpdatePhase::Error) {
            ImGui::Dummy(ImVec2(0, 6));
            ImGui::TextColored(c.danger, "%s", up.error.c_str());
            ImGui::Dummy(ImVec2(0, 6));
            if (!up.release.asset_url.empty() && up.install_writable) {
                if (accent_button(c, tr(lang, "upd_retry"))) {
                    st.updater.start_install_async();
                }
                ImGui::SameLine(0, 8);
            } else {
                if (accent_button(c, tr(lang, "upd_retry"))) {
                    st.updater.check_async(true);
                }
                ImGui::SameLine(0, 8);
            }
            const std::string& gh_url = up.release.html_url.empty()
                                            ? std::string(updater::kGithubReleasesPage)
                                            : up.release.html_url;
            std::string gh_lbl = std::string(ICON_FA_ARROW_UP_RIGHT_FROM_SQUARE "  ") + tr(lang, "upd_open_github");
            if (subtle_button(c, gh_lbl.c_str())) {
                os::open_url_in_browser(gh_url);
            }
        }
    }
    end_card();
}

void render_view_help(GuiAppState& st) {
    const auto& lang = st.settings.general.language;
    auto& ui = st.ui;
    const auto& c = ui.colors;
    const auto dyn = cfg::dynamic_text_dir(st.settings);

    page_header(ui, ICON_FA_CIRCLE_QUESTION, tr(lang, "help_title"), tr(lang, "help_sub"));

    // ── About + Live RAM Card ────────────────────────────────────────────────
    if (begin_card(ui, "##help_about")) {
        if (st.logo_tex) {
            ImGui::Image(st.logo_tex, ImVec2(72, 72));
            ImGui::SameLine(0, 18);
        }
        ImGui::BeginGroup();
        {
            ImGui::PushFont(ui.font_title);
            ImGui::TextUnformatted("OBS Stream Music Viewer (OSMV)");
            ImGui::PopFont();
            ImGui::TextColored(c.accent, "Version " OSMV_VERSION_STR " — C++20 Native");
            ImGui::Dummy(ImVec2(0, 2));
            ImGui::PushStyleColor(ImGuiCol_Text, c.text_sub);
            ImGui::TextWrapped("%s", tr(lang, "help_desc"));
            ImGui::PopStyleColor();
        }
        ImGui::EndGroup();

        ImGui::Dummy(ImVec2(0, 8));
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0, 6));

        section_title(ui, tr(lang, "help_mem_title"));
        uint64_t gui_kb = os::get_process_memory_kb();
        char mem_buf[160];
        std::snprintf(mem_buf, sizeof(mem_buf), "%s: %.1f MB   |   %s: %.1f MB",
                      tr(lang, "daemon_ram"), st.snap.daemon_ram_kb / 1024.0,
                      tr(lang, "gui_ram"), gui_kb / 1024.0);
        status_pill(c, mem_buf, c.success);
    }
    end_card();

    // ── OBS Quick Setup Card ─────────────────────────────────────────────────
    if (begin_card(ui, "##help_obs")) {
        section_title(ui, tr(lang, "help_obs_title"));
        ImGui::PushStyleColor(ImGuiCol_Text, c.text_sub);
        ImGui::TextWrapped("%s", tr(lang, "help_obs_1"));
        ImGui::Dummy(ImVec2(0, 2));
        ImGui::TextWrapped("%s", tr(lang, "help_obs_2"));
        ImGui::Dummy(ImVec2(0, 2));
        ImGui::TextWrapped("%s", tr(lang, "help_obs_3"));
        ImGui::PopStyleColor();

        ImGui::Dummy(ImVec2(0, 8));
        std::string open_lbl = std::string(ICON_FA_FOLDER_OPEN " ") + tr(lang, "open_folder");
        if (accent_button(c, open_lbl.c_str())) {
            os::open_folder(dyn);
        }
        ImGui::SameLine(0, 10);
        if (subtle_button(c, "shared/index.html")) {
            os::open_folder(cfg::shared_dir());
        }
    }
    end_card();
}

} // namespace osmv::gui

