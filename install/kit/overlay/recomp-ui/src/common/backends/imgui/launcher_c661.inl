// launcher_c661.inl - C661 (driver_personal #219, user probe-60 feedback 25.11.): Settings + Mods pages in the C653 look.
// Grouped (a group rail on the left, one group at a time on the right), plain language, a one-line "what this does" under
// every option, the Driver theme. Same model / provider calls as the old pages (launcher_model_* cycles and toggles, the
// mod provider's feature_enable / feature_set_option), so values round-trip exactly as before; nothing is written until
// PLAY. Rules kept: one "Driver 1 Pro" option (C224), renderer settings only under Settings > Renderer (C225), no
// duplicates, Max Quality (PC only) one Mods option, anti-aliasing its own toggle, Rewind under Developer, Skip Intro.
// Included by launcher_c653.inl (namespace c6). Off with CHI_C661=0 (the C653 pages then show the old Settings / Mods).

static int g_set_group = 0;      // selected Settings group
static int g_mod_group = 0;      // selected Mods group
static std::string g_activate;   // test hook: "c653:activate:<row id>" presses that row once
static bool g_more_open[64] = {};
static std::string g_scroll_to;  // a feature switched on: bring its card (and its new options) into view

static bool c661_on() { return c653::cfg().c661; }

static bool activated(const char* id) {
    if (!g_activate.empty() && g_activate == id) {
        g_activate.clear();
        return true;
    }
    return false;
}

// the one-liner: the first sentence of a description (plus the next one when the first is very short, e.g. "Made a
// mistake?" or "For a PC only.")
static std::string first_sentence(const char* d) {
    const std::string s = d ? d : "";
    size_t end = 0;
    int sentences = 0;
    for (size_t i = 0; i + 1 < s.size() && sentences < 2; ++i) {
        if (s[i] == '\n') { end = i; break; }
        if ((s[i] == '.' || s[i] == '!' || s[i] == '?') && s[i + 1] == ' ') {
            end = i + 1;
            ++sentences;
            if (end >= 45) break;
        }
    }
    if (end == 0) end = s.size();
    return s.substr(0, end);
}

// C661 r2 (Strategy 25.11.): every description is ONE short line (max ~90 characters, never wrapped at 1280x720); a longer
// text is cut at a word with an ellipsis (Mods show the full text behind "More about this")
static std::string one_line(const std::string& d, float max_w) {
    std::string s = d;
    for (char& c : s) if (c == '\n') c = ' ';
    auto fits = [&](const std::string& t) { return t.size() <= 90 && text_size(f_small, 14.5f, t.c_str()).x <= max_w; };
    if (fits(s)) return s;
    const std::string ell = "…";   // U+2026
    size_t cut = std::min<size_t>(s.size(), 90);
    while (cut > 0) {
        size_t sp = s.rfind(' ', cut - 1);
        if (sp == std::string::npos || sp == 0) break;
        std::string t = s.substr(0, sp);
        while (!t.empty() && (t.back() == ',' || t.back() == ';' || t.back() == ':')) t.pop_back();
        if (fits(t + ell)) return t + ell;
        cut = sp;
    }
    return s.substr(0, 40) + ell;
}

// a setting row: label + one-line description on the left, the control on the right (drawn by `ctrl`)
template <typename F>
static void row(const char* id, const char* label, const std::string& desc, float w, float ctrl_w, F ctrl) {
    ImGui::PushID(id);
    const ImVec2 a = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float tw = w - ctrl_w - 36;
    text_at(dl, f_bold, 17.0f, add(a, ImVec2(0, 4)), TXT, label);
    const std::string line = one_line(desc, tw);
    text_at(dl, f_small, 14.5f, add(a, ImVec2(0, 27)), MUTED, line.c_str());
    const float h = 58.0f;
    ImGui::SetCursorScreenPos(ImVec2(a.x + w - ctrl_w, a.y + (h - 40.0f) * 0.5f));
    ctrl();
    ImGui::SetCursorScreenPos(ImVec2(a.x, a.y + h));
    dl->AddLine(ImVec2(a.x, a.y + h - 1), ImVec2(a.x + w, a.y + h - 1), IM_COL32(55, 55, 55, 255));
    ImGui::Dummy(ImVec2(w, 1));
    ImGui::PopID();
}
// on / off switch
static bool switch_ctl(const char* id, bool on, bool dim = false) {
    ImGui::PushID(id);
    const ImVec2 a = ImGui::GetCursorScreenPos(), sz(96, 40);
    bool pressed = ImGui::InvisibleButton("##sw", sz, ImGuiButtonFlags_EnableNav);
    pressed = (activated(id) || pressed) && !dim;
    const bool hov = ImGui::IsItemHovered(), foc = ImGui::IsItemFocused() && GImGui->NavCursorVisible;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 pa = add(a, ImVec2(0, 6)), pb = add(a, ImVec2(56, 34));
    dl->AddRectFilled(pa, pb, dim ? IM_COL32(60, 60, 60, 255) : on ? (hov || foc ? YEL_HI : YEL) : IM_COL32(70, 70, 70, 255),
                      14.0f);
    const float kx = on ? pb.x - 14 : pa.x + 14;
    dl->AddCircleFilled(ImVec2(kx, (pa.y + pb.y) * 0.5f), 11.0f, on ? BLACK : IM_COL32(200, 200, 200, 255), 24);
    text_at(dl, f_bold, 17.0f, add(a, ImVec2(64, 9)), on ? TXT : MUTED, on ? "On" : "Off");
    if (foc) dl->AddRect(add(a, ImVec2(-4, -1)), add(a, ImVec2(100, 41)), IM_COL32(255, 255, 255, 255), 8.0f, 0, 2.5f);
    ImGui::PopID();
    return pressed;
}
// C880: a switch that is always on: same shape, grey, no button behind it (mouse, keyboard and controller all pass it by)
static void switch_locked_on() {
    const ImVec2 a = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 pa = add(a, ImVec2(0, 6)), pb = add(a, ImVec2(56, 34));
    dl->AddRectFilled(pa, pb, IM_COL32(60, 60, 60, 255), 14.0f);
    dl->AddCircleFilled(ImVec2(pb.x - 14, (pa.y + pb.y) * 0.5f), 11.0f, IM_COL32(125, 125, 125, 255), 24);
    text_at(dl, f_bold, 17.0f, add(a, ImVec2(64, 9)), MUTED, "On");
    ImGui::Dummy(ImVec2(96, 40));
}
// value button that steps to the next choice (mouse, Enter, controller A)
static bool cycle_ctl(const char* id, const char* value, float w = 260.0f, bool dim = false) {
    ImGui::PushID(id);
    const ImVec2 a = ImGui::GetCursorScreenPos(), sz(w, 40);
    bool pressed = ImGui::InvisibleButton("##cy", sz, ImGuiButtonFlags_EnableNav);
    pressed = (activated(id) || pressed) && !dim;
    const bool hov = ImGui::IsItemHovered(), foc = ImGui::IsItemFocused() && GImGui->NavCursorVisible;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 b = add(a, sz);
    dl->AddRectFilled(a, b, (hov || foc) ? IM_COL32(52, 52, 52, 255) : IM_COL32(34, 34, 34, 255), 5.0f);
    dl->AddRect(a, b, (hov || foc) ? YEL : IM_COL32(90, 90, 90, 255), 5.0f, 0, (hov || foc) ? 2.0f : 1.0f);
    dl->PushClipRect(a, ImVec2(b.x - 30, b.y), true);
    text_at(dl, f_bold, 17.0f, add(a, ImVec2(14, 10)), dim ? MUTED : TXT, value);
    dl->PopClipRect();
    const ImVec2 c(b.x - 18, a.y + 20);
    dl->AddTriangleFilled(add(c, ImVec2(-4, -7)), add(c, ImVec2(5, 0)), add(c, ImVec2(-4, 7)), dim ? MUTED : YEL);
    if (foc) dl->AddRect(add(a, ImVec2(-4, -4)), add(b, ImVec2(4, 4)), IM_COL32(255, 255, 255, 255), 7.0f, 0, 2.5f);
    ImGui::PopID();
    return pressed;
}
// - value + (volume)
static int stepper_ctl(const char* id, const char* value) {
    int d = 0;
    ImGui::PushID(id);
    if (button("minus", "-", ImVec2(44, 40), K_SECONDARY, f_h2, 23.0f) || activated((std::string(id) + "-").c_str())) d = -1;
    ImGui::SameLine(0, 8);
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const ImVec2 ts = text_size(f_bold, 17.0f, value);
    text_at(ImGui::GetWindowDrawList(), f_bold, 17.0f, ImVec2(a.x + (70 - ts.x) * 0.5f, a.y + 10), TXT, value);
    ImGui::Dummy(ImVec2(70, 40));
    ImGui::SameLine(0, 8);
    if (button("plus", "+", ImVec2(44, 40), K_SECONDARY, f_h2, 23.0f) || activated((std::string(id) + "+").c_str())) d = +1;
    ImGui::PopID();
    return d;
}
// the group rail (left)
static void group_rail(const char* id, const std::vector<std::string>& names, int* sel, ImVec2 a, float h) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float rh = std::min(56.0f, h / std::max<size_t>(1, names.size()));
    for (size_t i = 0; i < names.size(); ++i) {
        const ImVec2 p = add(a, ImVec2(0, i * rh));
        ImGui::SetCursorScreenPos(p);
        ImGui::PushID(id);
        ImGui::PushID((int)i);
        const bool pressed = ImGui::InvisibleButton("##g", ImVec2(250, rh - 6), ImGuiButtonFlags_EnableNav);
        const bool hov = ImGui::IsItemHovered(), foc = ImGui::IsItemFocused() && GImGui->NavCursorVisible;
        ImGui::PopID();
        ImGui::PopID();
        if (pressed || (foc && *sel != (int)i && GImGui->NavJustMovedToId == ImGui::GetItemID())) *sel = (int)i;
        const bool cur = *sel == (int)i;
        if (cur) {
            dl->AddRectFilled(p, add(p, ImVec2(250, rh - 6)), IM_COL32(242, 194, 0, 40), 4.0f);
            dl->AddRectFilled(p, add(p, ImVec2(5, rh - 6)), YEL, 2.0f);
        }
        if (hov || foc)
            dl->AddRect(p, add(p, ImVec2(250, rh - 6)), foc ? IM_COL32(255, 255, 255, 255) : LINE, 4.0f, 0, foc ? 2.0f : 1.0f);
        text_at(dl, cur ? f_bold : f_body, 17.0f, add(p, ImVec2(18, (rh - 6) * 0.5f - 10)), cur ? YEL : TXT, names[i].c_str());
    }
}

// ---- Settings ---------------------------------------------------------------------------------------------------------
struct SetGroup { const char* name; int kind; };
enum { SG_SCREEN = 0, SG_RENDER, SG_SOUND, SG_LANG, SG_BIOS, SG_KEYS, SG_PADS };

static void settings_group(LauncherModel* m, int kind, float w) {
    const float cw = 270.0f;
    switch (kind) {
    case SG_SCREEN:
        if (m->has_window_size)
            row("winsize", "Window size", "How big the game window is when it is not full screen.", w, cw,
                [&] { if (cycle_ctl("winsize", launcher_model_window_size_label(m), cw)) launcher_model_cycle_window_size(m); });
        else
            row("winscale", "Window size", "How big the game window is when it is not full screen.", w, cw,
                [&] { if (cycle_ctl("winscale", launcher_model_scale_label(m), cw)) launcher_model_cycle_scale(m); });
        row("fullscreen", "Full screen", "Fill the whole screen. Off = a normal window.", w, cw,
            [&] { if (cycle_ctl("fullscreen", launcher_model_fullscreen_label(m), cw)) launcher_model_cycle_fullscreen(m); });
        if (m->num_display_layouts > 0)
            row("layout", "Screen layout", "How the picture is placed on the screen.", w, cw,
                [&] { if (cycle_ctl("layout", launcher_model_display_layout_label(m), cw)) launcher_model_cycle_display_layout(m); });
        if (m->has_vsync)
            row("vsync", "VSync", "Waits for your screen so the picture never tears. Off = the least delay.", w, cw,
                [&] { if (cycle_ctl("vsync", launcher_model_vsync_label(m), cw)) launcher_model_cycle_vsync(m); });
        if (m->has_integer_scale)
            row("intscale", "Whole-pixel scaling", "Scales the picture by whole steps only, for perfectly even pixels.", w, cw,
                [&] { if (switch_ctl("intscale", m->s.integer_scale != 0)) launcher_model_toggle_integer_scale(m); });
        break;
    case SG_RENDER:
        if (m->has_renderer)
            row("renderer", "Renderer", "How the game is drawn. Vulkan: fastest and sharpest. OpenGL if Vulkan fails.", w, cw,
                [&] { if (cycle_ctl("renderer", launcher_model_renderer_label(m), cw)) launcher_model_toggle_renderer(m); });
        if (m->has_supersampling)
            row("res", "Sharpness (internal resolution)", "How sharp the 3D picture is. 2x for laptops, 4x+ needs a strong graphics card.", w, cw,
                [&] { if (cycle_ctl("res", launcher_model_supersampling_label(m), cw)) launcher_model_cycle_supersampling(m); });
        if (m->has_geometry_precision) {
            if (launcher_c225s_on())
                row("pgxp", "Steady 3D (PGXP)", "Stops wobbling polygons and warping road textures. The game plays the same.",
                    w, cw, [&] { if (switch_ctl("pgxp", launcher_model_pgxp(m) != 0)) launcher_model_toggle_pgxp(m); });
            else
                row("persp", "Perspective textures", "Stops large floors and walls from warping as the camera moves.", w, cw,
                    [&] { if (switch_ctl("persp", m->s.perspective_texturing != 0)) launcher_model_toggle_perspective_texturing(m); });
        }
        if (m->has_antialiasing)
            row("aa", "Smooth scaling", "Smooths the picture when stretched to the window. Edge smoothing: Mods > Visual.", w, cw,
                [&] { if (cycle_ctl("aa", launcher_model_aa_label(m), cw)) launcher_model_cycle_aa(m); });
        if (m->has_sharp_filter)
            row("sharpfilt", "Scaling filter", "How the picture is smoothed when it is scaled up.", w, cw,
                [&] { if (cycle_ctl("sharpfilt", launcher_model_scaling_filter_label(m), cw)) launcher_model_cycle_scaling_filter(m); });
        else if (m->has_texture_filter)
            row("texfilt", "Texture filtering", "Nearest keeps the crisp PlayStation look; Bilinear smooths textures.", w, cw,
                [&] { if (cycle_ctl("texfilt", launcher_model_texture_filter_label(m), cw)) launcher_model_toggle_texture_filter(m); });
        else
            row("linfilt", "Smooth picture", "Smooths the picture when it is scaled up.", w, cw,
                [&] { if (switch_ctl("linfilt", m->s.linear_filter != 0)) launcher_model_toggle_filter(m); });
        if (m->has_fmv_filter) {
            const bool aa_off = m->has_antialiasing && m->s.antialiasing == 0;
            row("fmvfilt", "Video filtering", aa_off ? "How the story videos are scaled up (needs Smooth scaling on)."
                                                      : "How the story videos are scaled up.", w, cw,
                [&] { if (cycle_ctl("fmvfilt", aa_off ? "Nearest" : launcher_model_fmv_filter_label(m), cw, aa_off))
                          launcher_model_cycle_fmv_filter(m); });
        }
        if (m->has_affine_filter)
            row("affine", "Background smoothing", "Smooths scaled backgrounds.", w, cw,
                [&] { if (switch_ctl("affine", m->s.affine_filter != 0)) launcher_model_toggle_affine_filter(m); });
        if (m->has_screen_kind)
            row("screen", "Screen look", "An optional old-TV look. Raw = the clean picture.", w, cw,
                [&] { if (cycle_ctl("screen", launcher_model_screen_kind_label(m), cw)) launcher_model_cycle_screen_kind(m); });
        if (m->has_frame_interp && m->s.renderer) {
            row("interp", "Frame interpolation", "Adds in-between frames for smoother motion.", w, cw,
                [&] { if (switch_ctl("interp", m->s.frame_interp != 0)) launcher_model_toggle_frame_interp(m); });
            if (m->s.frame_interp)
                row("interpfps", "Target frame rate", "The frame rate the in-between frames aim for.", w, cw,
                    [&] { if (cycle_ctl("interpfps", launcher_model_interp_fps_label(m), cw)) launcher_model_cycle_interp_fps(m); });
        }
        if (m->has_shader) {   // the framework's shader picker (file list) as it is
            ImGui::Spacing();
            draw_shader_row(m, g_dt);
        }
        if (m->has_skip_fmv)
            row("skipfmv", "Skip videos", "Skips the story videos.", w, cw,
                [&] { if (switch_ctl("skipfmv", m->s.auto_skip_fmv != 0)) launcher_model_toggle_skip_fmv(m); });
        break;
    case SG_SOUND: {
        const SystemProfile* ap = (const SystemProfile*)m->profile;
        char vol[16];
        std::snprintf(vol, sizeof(vol), "%d%%", m->s.volume);
        row("volume", "Volume", "The game's overall volume.", w, cw, [&] {
            const int d = stepper_ctl("volume", vol);
            if (d) launcher_model_volume_delta(m, d);
        });
        if (!ap || !ap->hide_audio_freq)
            row("freq", "Sample rate", "Leave at 44100 Hz unless your sound has problems.", w, cw,
                [&] { if (cycle_ctl("freq", launcher_model_freq_label(m), cw)) launcher_model_cycle_freq(m); });
        if (m->has_spu_hq)
            row("spuhq", "High-quality sound", "The most accurate PlayStation sound. Turn off only on a very slow PC.", w, cw,
                [&] { if (switch_ctl("spuhq", m->s.spu_hq != 0)) launcher_model_toggle_spu_hq(m); });
        if (m->num_audio_devices > 0 && m->audio_device_labels) {
            ImGui::Spacing();
            text_wrapped(f_bold, TXT, "Sound output");
            ImGui::SetNextItemWidth(w);
            if (ImGui::BeginCombo("##audiodev", launcher_model_audio_device_label(m))) {
                if (ImGui::Selectable("(system default)", m->s.audio_device[0] == '\0')) launcher_model_set_audio_device(m, NULL);
                for (int i = 0; i < m->num_audio_devices; ++i) {
                    const char* name = m->audio_device_labels[i];
                    if (name && name[0] && ImGui::Selectable(name, std::strcmp(m->s.audio_device, name) == 0))
                        launcher_model_set_audio_device(m, name);
                }
                ImGui::EndCombo();
            }
        }
        break;
    }
    case SG_LANG:
        row("lang", "Language", "The language of the game's texts.", w, cw,
            [&] { if (cycle_ctl("lang", launcher_model_language_label(m), cw)) launcher_model_cycle_language(m); });
        break;
    case SG_BIOS: {
        const bool free_bios = !m->s.bios_path[0];
        row("biosfree", "Free BIOS (OpenBIOS)", "Included with the game. Works for everybody.", w, cw, [&] {
            if (cycle_ctl("biosfree", free_bios ? "In use" : "Use the free BIOS", cw, free_bios)) use_bios(m, "");
        });
        row("biosown", "Your own BIOS", free_bios ? std::string("From your own PlayStation (SCPH-1001). Optional.")
                                                  : "In use: " + bios_value(m), w, cw, [&] {
            if (cycle_ctl("biosown", "Choose BIOS file...", cw)) pick_bios(m);
        });
        if (g.bios_bad) text_wrapped(f_small, IM_COL32(255, 120, 110, 255), g.bios_note.c_str());
        break;
    }
    case SG_KEYS:
        text_wrapped(f_small, MUTED, "Keys for things like full screen, fast-forward and rewind. Click a key to change it.");
        ImGui::Spacing();
        draw_hotkeys_controls(m, g_dt);
        break;
    case SG_PADS:
        if (launcher_model_multitap_available(m))
            row("multitap", "Multitap", "Lets more than two controllers connect.", w, cw, [&] {
                const bool on = launcher_model_multitap_enabled(m) != 0;
                if (switch_ctl("multitap", on)) launcher_model_toggle_multitap(m);
            });
        if (launcher_model_multitap_analog_available(m))
            row("mtanalog", "Multitap analog sticks", "Analog sticks on multitap controllers (experimental).", w, cw, [&] {
                const bool on = launcher_model_multitap_analog_enabled(m) != 0;
                if (switch_ctl("mtanalog", on)) launcher_model_toggle_multitap_analog(m);
            });
        break;
    }
}

static void c661_settings(LauncherModel* m, ImVec2 o, float W, float H) {
    std::vector<SetGroup> gs = {{"Screen", SG_SCREEN}, {"Renderer", SG_RENDER}, {"Sound", SG_SOUND}};
    if (m->num_languages > 0) gs.push_back({"Language", SG_LANG});
    if (m->has_bios) gs.push_back({"BIOS", SG_BIOS});
    gs.push_back({"Keyboard shortcuts", SG_KEYS});
    if (avail_input(m)) gs.push_back({"Controllers", SG_PADS});
    std::vector<std::string> names;
    for (auto& s : gs) names.push_back(s.name);
    g_set_group = std::max(0, std::min((int)gs.size() - 1, g_set_group));
    const float top = 176, h = H - top - 48;
    group_rail("setrail", names, &g_set_group, add(o, ImVec2(46, top)), h);
    const float x0 = 46 + 250 + 30, w = W - x0 - 46;
    ImGui::SetCursorScreenPos(add(o, ImVec2(x0, top)));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(14, 14, 14, 225));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22, 16));
    ImGui::BeginChild("##c661set", ImVec2(w, h), ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened);
    text_wrapped(f_h2, YEL, names[g_set_group].c_str());
    static const char* const kIntro[] = {
        "The game window.", "How the game is drawn. Changes take effect when you press PLAY.", "Volume and sound quality.",
        "", "The PlayStation's start-up program.", "", ""};
    const char* intro = kIntro[gs[g_set_group].kind];
    if (intro[0]) text_wrapped(f_small, MUTED, intro);
    ImGui::Dummy(ImVec2(0, 6));
    settings_group(m, gs[g_set_group].kind, w - 44);
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

// ---- Mods -------------------------------------------------------------------------------------------------------------
static int group_rank(const std::string& g) {
    if (g == "Driver 1 Pro") return 0;
    if (g == "Quality of Life") return 1;
    if (g == "Performance") return 2;
    if (g == "Developer") return 9;
    return 5;
}
static void c661_option(LauncherModel* m, const RecompLauncherCModFeature& f, const RecompLauncherCModOption& op, float w) {
    const auto* mods = m->mods;
    const float cw = 260.0f;
    char rid[160];
    std::snprintf(rid, sizeof(rid), "opt:%s:%s", f.id, op.id);
    const bool inert = op.disabled != 0;
    std::string desc = first_sentence(op.description);
    if (desc.empty()) desc = " ";
    auto set = [&](const char* v) {
        if (!inert && !mods->feature_set_option(mods->ctx, f.package_id, f.id, op.id, v)) mod_note_error(m);
    };
    if (op.type == RECOMP_MOD_OPTION_BOOLEAN) {
        row(rid, op.label, desc, w, cw, [&] {
            const bool on = std::strcmp(op.value, "true") == 0;
            if (switch_ctl(rid, on, inert)) set(on ? "false" : "true");
        });
    } else if (op.type == RECOMP_MOD_OPTION_CHOICE) {
        std::vector<RecompLauncherCModChoice> cs;
        int cur = 0;
        for (int i = 0; i < op.choice_count; ++i) {
            RecompLauncherCModChoice c{};
            if (mods->feature_choice_get && mods->feature_choice_get(mods->ctx, f.package_id, f.id, op.id, i, &c)) {
                if (std::strcmp(c.value, op.value) == 0) cur = (int)cs.size();
                cs.push_back(c);
            }
        }
        const char* shown = cs.empty() ? op.value : (cs[cur].label[0] ? cs[cur].label : cs[cur].value);
        row(rid, op.label, desc, w, cw, [&] {
            if (cycle_ctl(rid, shown, cw, inert) && !cs.empty()) set(cs[(cur + 1) % cs.size()].value);
        });
    } else {   // integer / text: the framework's own input field
        row(rid, op.label, desc, w, cw, [&] {
            char next[RECOMP_LAUNCHER_MOD_VALUE_MAX];
            std::snprintf(next, sizeof(next), "%s", op.value);
            ImGui::SetNextItemWidth(cw);
            if (inert) ImGui::BeginDisabled();
            const bool ch = op.type == RECOMP_MOD_OPTION_TEXT ? draw_mod_text_option(op, next, sizeof(next))
                                                              : draw_mod_integer_option(op, next, sizeof(next));
            if (inert) ImGui::EndDisabled();
            if (ch) set(next);
        });
    }
}
static void c661_feature(LauncherModel* m, const RecompLauncherCModFeature& f, int idx, float w) {
    const auto* mods = m->mods;
    ImGui::PushID(f.package_id);
    ImGui::PushID(f.id);
    char rid[160];
    std::snprintf(rid, sizeof(rid), "mod:%s", f.id);
    std::string one = first_sentence(f.description);
    if (f.has_error && f.status[0]) one = std::string("Problem: ") + f.status;
    if (f.locked_on && !f.has_error) one = "Always on. This is Driver 1 Pro itself, so it cannot be switched off.";   // C880
    const bool on = f.enabled != 0;
    if (g_scroll_to == rid) {
        ImGui::SetScrollHereY(0.15f);
        g_scroll_to.clear();
    }
    Card k;
    card_begin(k, w, on ? YEL : IM_COL32(80, 80, 80, 255));
    const float iw = w - 36;
    row(rid, f.name, one, iw, 110, [&] {
        if (f.locked_on) { switch_locked_on(); return; }   // C880
        if (switch_ctl(rid, on)) {
            if (!mods->feature_enable(mods->ctx, f.package_id, f.id, on ? 0 : 1)) mod_note_error(m);
            else if (!on && f.option_count > 0) g_scroll_to = rid;
        }
    });
    const std::string full = f.description;
    if (full.size() > one.size() + 2) {
        bool& mo = g_more_open[idx & 63];
        toggle("more", mo ? "Less" : "More about this", &mo);
        if (mo) text_wrapped(f_small, IM_COL32(200, 200, 200, 255), full.c_str());
    }
    if (on && f.option_count > 0 && mods->feature_option_get) {
        for (int i = 0; i < f.option_count; ++i) {
            RecompLauncherCModOption op{};
            if (!mods->feature_option_get(mods->ctx, f.package_id, f.id, i, &op)) continue;
            c661_option(m, f, op, iw);
        }
    }
    card_end(k);
    ImGui::PopID();
    ImGui::PopID();
}
static void c661_mods(LauncherModel* m, ImVec2 o, float W, float H) {
    const auto* mods = m->mods;
    const float top = 176, h = H - top - 48;
    std::vector<std::pair<std::string, std::vector<std::pair<int, RecompLauncherCModFeature>>>> groups;
    if (mods && mods->feature_count && mods->feature_get) {
        std::vector<ModFeatureListItem> items;
        const int n = mods->feature_count(mods->ctx);
        for (int i = 0; i < n; ++i) {
            ModFeatureListItem it{};
            it.index = i;
            if (!mods->feature_get(mods->ctx, i, &it.feature)) continue;
            // C224 rule: a hidden feature (a required background part) is hidden while ON, shown when off
            if (it.feature.hidden && (driver_c224_on() ? it.feature.enabled != 0 : !it.feature.enabled)) continue;
            if (c674_hidden_pkg(it.feature.package_id)) continue;   // C674: Fast Loading is no longer offered
            items.push_back(it);
        }
        std::stable_sort(items.begin(), items.end(), mod_feature_less);
        for (const auto& it : items) {
            const std::string gname = it.feature.group[0] ? it.feature.group : "Other";
            auto g = std::find_if(groups.begin(), groups.end(), [&](const auto& x) { return x.first == gname; });
            if (g == groups.end()) {
                groups.push_back({gname, {}});
                g = groups.end() - 1;
            }
            g->second.push_back({it.index, it.feature});
        }
        std::stable_sort(groups.begin(), groups.end(),
                         [](const auto& a, const auto& b) { return group_rank(a.first) < group_rank(b.first); });
    }
    std::vector<std::string> names;
    for (auto& g : groups) names.push_back(g.first);
    names.push_back("Installed packages");
    g_mod_group = std::max(0, std::min((int)names.size() - 1, g_mod_group));
    group_rail("modrail", names, &g_mod_group, add(o, ImVec2(46, top)), h);
    const float x0 = 46 + 250 + 30, w = W - x0 - 46;
    ImGui::SetCursorScreenPos(add(o, ImVec2(x0, top)));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(14, 14, 14, 225));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22, 16));
    ImGui::BeginChild("##c661mods", ImVec2(w, h), ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened);
    const float cw = w - 44;
    if (g_mod_group < (int)groups.size()) {
        text_wrapped(f_h2, YEL, names[g_mod_group].c_str());
        text_wrapped(f_small, MUTED, "Switch extras on or off. Changes take effect when you press PLAY.");
        if (m->mod_status[0]) text_wrapped(f_small, WARN, m->mod_status);
        ImGui::Dummy(ImVec2(0, 6));
        int k = 0;
        for (const auto& it : groups[g_mod_group].second) {
            const int ek = c674_edge_kind(it.second);   // C674: the two edge features = ONE option
            if (ek == 2) {
                bool merged = false;
                for (const auto& o2 : groups[g_mod_group].second) merged = merged || c674_edge_kind(o2.second) == 1;
                if (merged) continue;
            }
            if (ek == 1 && c674_edges_card(m, k, cw)) { ++k; continue; }
            c661_feature(m, it.second, k++, cw);
        }
    } else if (c674_on()) {   // C674: reworked package page (Driver 1 Pro + Extras as one)
        c674_packages(m, cw);
    } else {
        text_wrapped(f_h2, YEL, "Installed packages");
        text_wrapped(f_small, MUTED, "Technical list of the installed mod packages (for advanced users).");
        ImGui::Dummy(ImVec2(0, 6));
        draw_mod_packages(m, g_dt);
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}
