// launcher_c674.inl - C674 + C675 (driver_personal #234, user 26.11., probe 61 feedback). Included by launcher_c653.inl
// (namespace c6) right after launcher_c661.inl. Every part is inert unless its switch is on:
//   CHI_C674=1  launcher round 3: no Fast Loading option, ONE "Smooth edges" option (Off / Smooth / Extra-smooth) instead
//               of the two edge features, "Installed packages" reworked (Driver 1 Pro + Extras shown as ONE package),
//               a greyed "Export ISO" button (coming later), no "8 cities" wording.
//   CHI_C675=1  "Controllers & memory cards" rebuilt: a controller picture with the mapped buttons (PlayStation / Xbox /
//               Nintendo names), press-to-remap, reset, rumble test, live hot-plug list; memory cards with a slot view,
//               back up and open folder. The launcher's SDL joystick hints then match the game's (same pad GUIDs, so a
//               controller's saved buttons reach the game).
// Same model / provider / binds calls as the old pages: nothing is written by just looking; a remap writes input.ini at
// once (as the old Configure page did), Mods changes apply at PLAY.

// (the switches c674_on() / c675_on() are defined near the top of launcher_c653.inl)

// =========================================================================================================================
// C674
// =========================================================================================================================
static const char* const kFastLoadingPkg = "psx.enhancement.fast-loading";
static const char* const kExtrasPkg = "driver.personal";
static const char* const kProPkg = "driver.chicago";

// C674: a package / feature the launcher no longer shows (Fast Loading)
static bool c674_hidden_pkg(const char* pkg) { return c674_on() && pkg && std::strcmp(pkg, kFastLoadingPkg) == 0; }
// 1 = Smooth edges (anti-aliasing), 2 = Extra-smooth edges (supersampling), 0 = other
static int c674_edge_kind(const RecompLauncherCModFeature& f) {
    if (!c674_on() || std::strcmp(f.package_id, kExtrasPkg) != 0) return 0;
    if (std::strcmp(f.id, "smooth-edges") == 0) return 1;
    if (std::strcmp(f.id, "supersample-edges") == 0) return 2;
    return 0;
}
static bool c674_find_feature(LauncherModel* m, const char* pkg, const char* id, RecompLauncherCModFeature* out) {
    const auto* mods = m->mods;
    if (!mods || !mods->feature_count || !mods->feature_get) return false;
    const int n = mods->feature_count(mods->ctx);
    for (int i = 0; i < n; ++i) {
        RecompLauncherCModFeature f{};
        if (mods->feature_get(mods->ctx, i, &f) && std::strcmp(f.package_id, pkg) == 0 && std::strcmp(f.id, id) == 0) {
            *out = f;
            return true;
        }
    }
    return false;
}

// the merged edge option: one card, a value button Off / Smooth / Extra-smooth over the two existing features (their ids and
// the saved state stay as they are, so every mods/state.toml keeps working; Off -> Smooth -> Extra-smooth -> Off ends where
// it started)
static bool c674_edges_card(LauncherModel* m, int idx, float w) {
    RecompLauncherCModFeature se{}, ss{};
    if (!c674_find_feature(m, kExtrasPkg, "smooth-edges", &se) || !c674_find_feature(m, kExtrasPkg, "supersample-edges", &ss))
        return false;   // only one of them installed: the normal cards
    const auto* mods = m->mods;
    const int cur = ss.enabled ? 2 : se.enabled ? 1 : 0;
    static const char* const kVal[3] = {"Off", "Smooth", "Extra-smooth"};
    static const char* const kOne[3] = {
        "Off: the sharp PlayStation look.",
        "Smooth: softens jagged edges with a quick smoothing step. Costs almost no speed.",
        "Extra-smooth: the cleanest edges, drawn at a much higher resolution. Needs a strong graphics card."};
    ImGui::PushID("c674edges");
    Card k;
    card_begin(k, w, cur ? YEL : IM_COL32(80, 80, 80, 255));
    const float iw = w - 36;
    row("mod:edges", "Smooth edges", kOne[cur], iw, 260, [&] {
        if (cycle_ctl("mod:edges", kVal[cur], 260)) {
            const int nx = (cur + 1) % 3;
            const bool want_se = nx == 1, want_ss = nx == 2;
            bool ok = true;
            if ((se.enabled != 0) != want_se) ok = mods->feature_enable(mods->ctx, se.package_id, se.id, want_se ? 1 : 0) && ok;
            if ((ss.enabled != 0) != want_ss) ok = mods->feature_enable(mods->ctx, ss.package_id, ss.id, want_ss ? 1 : 0) && ok;
            if (!ok) mod_note_error(m);
        }
    });
    bool& mo = g_more_open[idx & 63];
    toggle("more", mo ? "Less" : "More about this", &mo);
    if (mo)
        text_wrapped(f_small, IM_COL32(200, 200, 200, 255),
                     "Softens the jagged, stair-stepped look of slanted edges (roofs, lane lines, car outlines).\n"
                     "Smooth: a quick smoothing step over the finished picture; costs almost no speed.\n"
                     "Extra-smooth: the game is drawn at a much higher resolution (twice your chosen resolution, at least 8x) "
                     "and shrunk to fit your screen. Needs a strong graphics card: about 400 MB more graphics memory (at 16x "
                     "about 1.5 GB); with too little the resolution is lowered automatically.\n"
                     "Only for the Vulkan renderer (ours); choose it before you start the game.");
    card_end(k);
    ImGui::PopID();
    return true;
}

// Fast Loading is no longer offered: a copy that still had it switched on gets it switched off at PLAY (nothing else
// changes; with it off - the default - nothing is written)
static void c674_before_play(LauncherModel* m) {
    if (!c674_on()) return;
    RecompLauncherCModFeature f{};
    if (c674_find_feature(m, kFastLoadingPkg, "fast-loading", &f) && f.enabled && m->mods->feature_enable)
        m->mods->feature_enable(m->mods->ctx, f.package_id, f.id, 0);
}

static bool g_c674_tech = false;
static void c674_install_package(LauncherModel* m) {
    const auto* mods = m->mods;
    const char* ext = mods->archive_extension && mods->archive_extension[0] ? mods->archive_extension : ".psxmod";
    char pat[64];
    std::snprintf(pat, sizeof(pat), "*%s", ext);
    const char* patterns[] = {pat};
    char path[1024] = {0};
    if (launcher_pick_file("Add a mod package", patterns, 1, "Mod package", path, sizeof(path))) {
        if (!mods->install_archive || !mods->install_archive(mods->ctx, path)) mod_note_error(m);
        else std::snprintf(m->mod_status, sizeof(m->mod_status), "Package added. Changes apply when you press PLAY.");
    }
}
// "Installed packages": Driver 1 Pro (+ the former "Driver - Extras") as ONE package, other packages as plain cards
static void c674_packages(LauncherModel* m, float w) {
    const auto* mods = m->mods;
    text_wrapped(f_h2, YEL, "Installed packages");
    text_wrapped(f_small, MUTED, "What is installed in this copy of the game.");
    if (m->mod_status[0]) text_wrapped(f_small, WARN, m->mod_status);
    ImGui::Dummy(ImVec2(0, 6));
    if (!mods || !mods->package_count || !mods->package_get) return;
    std::vector<RecompLauncherCModPackage> pro, other;
    const int n = mods->package_count(mods->ctx);
    for (int i = 0; i < n; ++i) {
        RecompLauncherCModPackage p{};
        if (!mods->package_get(mods->ctx, i, &p) || c674_hidden_pkg(p.id)) continue;
        if (std::strcmp(p.id, kProPkg) == 0 || std::strcmp(p.id, kExtrasPkg) == 0) pro.push_back(p);
        else other.push_back(p);
    }
    std::stable_sort(pro.begin(), pro.end(), [](const RecompLauncherCModPackage& a, const RecompLauncherCModPackage& b) {
        return std::strcmp(a.id, kProPkg) == 0 && std::strcmp(b.id, kProPkg) != 0;
    });
    if (!pro.empty()) {
        int opts = 0;
        std::vector<std::string> groups;
        if (mods->feature_count && mods->feature_get) {
            const int fn = mods->feature_count(mods->ctx);
            for (int i = 0; i < fn; ++i) {
                RecompLauncherCModFeature f{};
                if (!mods->feature_get(mods->ctx, i, &f)) continue;
                if (std::strcmp(f.package_id, kProPkg) != 0 && std::strcmp(f.package_id, kExtrasPkg) != 0) continue;
                if (f.hidden) continue;
                if (c674_edge_kind(f) == 2) continue;   // shown as one option with smooth-edges
                ++opts;
                const std::string gname = f.group[0] ? f.group : "Other";
                if (std::find(groups.begin(), groups.end(), gname) == groups.end()) groups.push_back(gname);
            }
        }
        std::string err;
        for (const auto& p : pro)
            if (p.has_error) err += std::string(err.empty() ? "" : "  ") + (p.status[0] ? p.status : "a part has a problem");
        Card k;
        card_begin(k, w, YEL);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 a = ImGui::GetCursorScreenPos();
        text_at(dl, f_h2, 23.0f, a, TXT, "Driver 1 Pro");
        const ImVec2 ts = text_size(f_h2, 23.0f, "Driver 1 Pro");
        char ver[64];
        std::snprintf(ver, sizeof(ver), "version %s", pro[0].version);
        text_at(dl, f_small, 14.5f, add(a, ImVec2(ts.x + 14, 7)), MUTED, ver);
        mark(dl, add(a, ImVec2(w - 60, 12)), 11, err.empty() ? M_OK : M_BAD);
        ImGui::Dummy(ImVec2(w - 36, 34));
        text_wrapped(f_body, IM_COL32(215, 215, 215, 255),
                     "Everything Driver 1 Pro adds to the original game, in one package: the Driver 2 cities, walking on foot, "
                     "cheats, quality-of-life, picture and performance options and the developer tools. Built from your own "
                     "Driver 1 and Driver 2 discs.");
        ImGui::Dummy(ImVec2(0, 4));
        char line[160];
        std::snprintf(line, sizeof(line), "%d options in %d groups (Mods: ", opts, (int)groups.size());
        std::string gl = line;
        for (size_t i = 0; i < groups.size(); ++i) gl += (i ? ", " : "") + groups[i];
        gl += ")";
        text_wrapped(f_small, MUTED, gl.c_str());
        text_wrapped(f_small, err.empty() ? GOOD : BAD, err.empty() ? "Installed and ready" : ("Problem: " + err).c_str());
        ImGui::Dummy(ImVec2(0, 2));
        toggle("tech", g_c674_tech ? "Hide technical details" : "Technical details", &g_c674_tech);
        if (g_c674_tech) {
            for (const auto& p : pro) {
                char t[320];
                std::snprintf(t, sizeof(t), "%s %s  -  part '%s'%s%s", p.id, p.version, p.name,
                              p.license[0] ? ", licence " : "", p.license);
                text_wrapped(f_small, IM_COL32(190, 190, 190, 255), t);
            }
            text_wrapped(f_small, MUTED,
                         "Two internal parts keep every saved Mods choice working; the launcher shows them as one package.");
        }
        card_end(k);
    }
    if (!other.empty()) {
        text_wrapped(f_bold, TXT, "Other mod packages");
        ImGui::Dummy(ImVec2(0, 4));
        for (const auto& p : other) {
            ImGui::PushID(p.id);
            Card k;
            card_begin(k, w, IM_COL32(110, 110, 110, 255));
            char t[200];
            std::snprintf(t, sizeof(t), "%s  (version %s)", p.name, p.version);
            text_wrapped(f_bold, TXT, t);
            if (p.description[0]) text_wrapped(f_small, MUTED, one_line(p.description, w - 60).c_str());
            if (p.has_error) text_wrapped(f_small, BAD, p.status);
            if (p.removable && mods->remove_package) {
                if (button("rm", "Remove", ImVec2(130, 36), K_SECONDARY)) {
                    if (!mods->remove_package(mods->ctx, p.id, p.version)) mod_note_error(m);
                }
            }
            card_end(k);
            ImGui::PopID();
        }
    }
    ImGui::Dummy(ImVec2(0, 4));
    if (mods->install_archive && button("addpkg", "Add a mod package...", ImVec2(260, 44), K_SECONDARY)) c674_install_package(m);
}

// Export ISO (main screen): greyed, "coming later" (PS1 goal, Milestone 8; not built)
static bool g_c674_force_tip = false;   // test hook c653:tip:export (proof sheet: show the tooltip without a mouse)
static const char* const kExportTip =
    "Coming later: make a PlayStation disc image (ISO) of Driver 1 Pro to play on a real PlayStation or in an emulator.";
static void c674_export_iso_button(ImVec2 sz) {
    ImGui::PushID("c674iso");
    const ImVec2 a = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##iso", sz, ImGuiButtonFlags_EnableNav);   // focusable (keyboard / pad users read the tip too)
    const bool hov = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled | ImGuiHoveredFlags_DelayShort);
    const bool foc = ImGui::IsItemFocused() && GImGui->NavCursorVisible;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 b = add(a, sz);
    dl->AddRectFilled(a, b, IM_COL32(26, 26, 26, 230), 5.0f);
    dl->AddRect(a, b, (hov || foc) ? IM_COL32(150, 150, 150, 255) : IM_COL32(70, 70, 70, 255), 5.0f, 0, 1.0f);
    if (foc) dl->AddRect(add(a, ImVec2(-4, -4)), add(b, ImVec2(4, 4)), IM_COL32(255, 255, 255, 255), 7.0f, 0, 2.5f);
    disc_icon(dl, add(a, ImVec2(24, sz.y * 0.5f)), 12, IM_COL32(110, 110, 110, 255));
    text_at(dl, f_bold, 17.0f, add(a, ImVec2(46, sz.y * 0.5f - 11)), IM_COL32(125, 125, 125, 255), "Export ISO");
    const char* soon = "SOON";
    const ImVec2 st = text_size(f_small, 12.0f, soon);
    const ImVec2 sa(b.x - st.x - 22, a.y + (sz.y - st.y - 6) * 0.5f);
    dl->AddRectFilled(sa, add(sa, ImVec2(st.x + 12, st.y + 6)), IM_COL32(60, 60, 60, 255), 3.0f);
    text_at(dl, f_small, 12.0f, add(sa, ImVec2(6, 3)), IM_COL32(170, 170, 170, 255), soon);
    if (hov || foc || g_c674_force_tip) {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 10));
        if (g_c674_force_tip || foc) ImGui::SetNextWindowPos(ImVec2(a.x, b.y + 8));
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(380.0f);
        ImGui::PushFont(f_small);
        ImGui::TextUnformatted(kExportTip);
        ImGui::PopFont();
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
        ImGui::PopStyleVar();
    }
    ImGui::PopID();
}

// =========================================================================================================================
// C675: controllers + memory cards
// =========================================================================================================================
// physical controls: 0..14 = SDL gamepad buttons SOUTH..DPAD_RIGHT, then touchpad, triggers, stick axes
enum Phys {
    PH_S = 0, PH_E, PH_W, PH_N, PH_BACK, PH_GUIDE, PH_START, PH_LS, PH_RS, PH_LB, PH_RB, PH_DU, PH_DD, PH_DL, PH_DR,
    PH_TOUCH, PH_LT, PH_RT, PH_LSTICK, PH_RSTICK, PH_COUNT
};
static int phys_of_token(const std::string& tok) {
    std::string t = tok;
    while (!t.empty() && (t.back() == '+' || t.back() == '-' || t.back() == ' ')) t.pop_back();
    while (!t.empty() && t.front() == ' ') t.erase(0, 1);
    static const struct { const char* n; int p; } kT[] = {
        {"a", PH_S}, {"south", PH_S}, {"b", PH_E}, {"east", PH_E}, {"x", PH_W}, {"west", PH_W}, {"y", PH_N}, {"north", PH_N},
        {"back", PH_BACK}, {"guide", PH_GUIDE}, {"start", PH_START}, {"leftstick", PH_LS}, {"rightstick", PH_RS},
        {"leftshoulder", PH_LB}, {"rightshoulder", PH_RB}, {"dpup", PH_DU}, {"dpdown", PH_DD}, {"dpleft", PH_DL},
        {"dpright", PH_DR}, {"touchpad", PH_TOUCH}, {"lefttrigger", PH_LT}, {"lt", PH_LT}, {"righttrigger", PH_RT},
        {"rt", PH_RT}, {"leftx", PH_LSTICK}, {"lefty", PH_LSTICK}, {"rightx", PH_RSTICK}, {"righty", PH_RSTICK}};
    for (const auto& e : kT)
        if (t == e.n) return e.p;
    return -1;
}
static const char* phys_name(int fam, int ps_gen, int ph) {
    static const char* const kPS[PH_COUNT] = {"Cross", "Circle", "Square", "Triangle", "Create", "PS button", "Options",
                                              "L3", "R3", "L1", "R1", "D-pad up", "D-pad down", "D-pad left", "D-pad right",
                                              "Touchpad", "L2", "R2", "Left stick", "Right stick"};
    static const char* const kXB[PH_COUNT] = {"A", "B", "X", "Y", "View", "Xbox button", "Menu", "Left stick click",
                                              "Right stick click", "LB", "RB", "D-pad up", "D-pad down", "D-pad left",
                                              "D-pad right", "Touchpad", "LT", "RT", "Left stick", "Right stick"};
    static const char* const kNS[PH_COUNT] = {"B", "A", "Y", "X", "Minus", "Home", "Plus", "Left stick click",
                                              "Right stick click", "L", "R", "D-pad up", "D-pad down", "D-pad left",
                                              "D-pad right", "Touchpad", "ZL", "ZR", "Left stick", "Right stick"};
    if (ph < 0 || ph >= PH_COUNT) return "?";
    if (fam == LNG_PADFAM_PS) {
        if (ph == PH_BACK) return ps_gen == 4 ? "Share" : ps_gen == 3 ? "Select" : "Create";
        if (ph == PH_START && ps_gen == 3) return "Start";
        return kPS[ph];
    }
    if (fam == LNG_PADFAM_NINTENDO) return kNS[ph];
    return kXB[ph];
}
static std::string token_dir(const std::string& tok) {
    std::string t = tok;
    while (!t.empty() && t.back() == ' ') t.pop_back();
    const bool neg = !t.empty() && t.back() == '-';
    if (t.rfind("leftx", 0) == 0 || t.rfind("rightx", 0) == 0) return neg ? " left" : " right";
    if (t.rfind("lefty", 0) == 0 || t.rfind("righty", 0) == 0) return neg ? " up" : " down";
    return "";
}
// "a,dpup" -> "Cross / D-pad up" in the pad's own names
static std::string phys_label_of_binding(const char* src, int fam, int ps_gen) {
    if (!src || !src[0] || std::strcmp(src, "(unbound)") == 0) return "not set";
    std::string s = src, out;
    size_t pos = 0;
    while (pos <= s.size()) {
        size_t c = s.find(',', pos);
        if (c == std::string::npos) c = s.size();
        const std::string tok = s.substr(pos, c - pos);
        if (!tok.empty()) {
            const int ph = phys_of_token(tok);
            out += (out.empty() ? "" : " / ") + (ph >= 0 ? std::string(phys_name(fam, ps_gen, ph)) + token_dir(tok) : tok);
        }
        pos = c + 1;
    }
    return out.empty() ? "not set" : out;
}

// PS1 buttons shown on the page (spec index into kPsxPadButtons): face + shoulders | d-pad + sticks + start / select
static const int kC675Order[16] = {6, 5, 7, 4, 8, 10, 9, 11, 0, 1, 2, 3, 12, 13, 14, 15};
// the physical control a PS1 button "naturally" sits on (same place on every modern pad)
static int natural_phys(int b) {
    static const int k[16] = {PH_DU, PH_DD, PH_DL, PH_DR, PH_N, PH_E, PH_S, PH_W, PH_LB, PH_LT, PH_RB, PH_RT, PH_LS, PH_RS,
                              PH_START, PH_BACK};
    return (b >= 0 && b < 16) ? k[b] : -1;
}

// PS1 glyph icon: face symbols in their colours, arrows for the d-pad, text pills for the rest
static void ps1_icon(ImDrawList* dl, ImVec2 c, float r, int b, bool lit = false) {
    const ImU32 bg = lit ? IM_COL32(242, 194, 0, 255) : IM_COL32(22, 22, 22, 255);
    const float t = std::max(1.6f, r * 0.17f);
    if (b >= 4 && b <= 7) {
        dl->AddCircleFilled(c, r, bg, 24);
        dl->AddCircle(c, r, IM_COL32(95, 95, 95, 255), 24, 1.0f);
        const float k = r * 0.48f;
        if (b == 4) {   // triangle (green)
            ImVec2 p[3] = {add(c, ImVec2(0, -k * 1.05f)), add(c, ImVec2(k, k * 0.75f)), add(c, ImVec2(-k, k * 0.75f))};
            dl->AddPolyline(p, 3, IM_COL32(64, 210, 160, 255), ImDrawFlags_Closed, t);
        } else if (b == 5) {   // circle (red)
            dl->AddCircle(c, k, IM_COL32(245, 90, 95, 255), 20, t);
        } else if (b == 6) {   // cross (blue)
            dl->AddLine(add(c, ImVec2(-k, -k)), add(c, ImVec2(k, k)), IM_COL32(120, 160, 255, 255), t);
            dl->AddLine(add(c, ImVec2(-k, k)), add(c, ImVec2(k, -k)), IM_COL32(120, 160, 255, 255), t);
        } else {   // square (pink)
            dl->AddRect(add(c, ImVec2(-k * 0.85f, -k * 0.85f)), add(c, ImVec2(k * 0.85f, k * 0.85f)), IM_COL32(240, 130, 200, 255),
                        1.0f, 0, t);
        }
        return;
    }
    if (b >= 0 && b <= 3) {
        dl->AddCircleFilled(c, r, bg, 24);
        dl->AddCircle(c, r, IM_COL32(95, 95, 95, 255), 24, 1.0f);
        const float k = r * 0.5f;
        ImVec2 p[3];
        if (b == 0) { p[0] = add(c, ImVec2(0, -k)); p[1] = add(c, ImVec2(k, k * 0.6f)); p[2] = add(c, ImVec2(-k, k * 0.6f)); }
        else if (b == 1) { p[0] = add(c, ImVec2(0, k)); p[1] = add(c, ImVec2(-k, -k * 0.6f)); p[2] = add(c, ImVec2(k, -k * 0.6f)); }
        else if (b == 2) { p[0] = add(c, ImVec2(-k, 0)); p[1] = add(c, ImVec2(k * 0.6f, -k)); p[2] = add(c, ImVec2(k * 0.6f, k)); }
        else { p[0] = add(c, ImVec2(k, 0)); p[1] = add(c, ImVec2(-k * 0.6f, k)); p[2] = add(c, ImVec2(-k * 0.6f, -k)); }
        dl->AddTriangleFilled(p[0], p[1], p[2], IM_COL32(220, 220, 220, 255));
        return;
    }
    static const char* const kTxt[16] = {"", "", "", "", "", "", "", "", "L1", "L2", "R1", "R2", "L3", "R3", "STA", "SEL"};
    const char* s = (b >= 0 && b < 16) ? kTxt[b] : "?";
    const float fs = r * 0.95f;
    const ImVec2 ts = text_size(f_bold, fs, s);
    const float hw = std::max(r, ts.x * 0.5f + 5);
    dl->AddRectFilled(add(c, ImVec2(-hw, -r * 0.8f)), add(c, ImVec2(hw, r * 0.8f)), bg, r * 0.5f);
    dl->AddRect(add(c, ImVec2(-hw, -r * 0.8f)), add(c, ImVec2(hw, r * 0.8f)), IM_COL32(95, 95, 95, 255), r * 0.5f);
    text_at(dl, f_bold, fs, ImVec2(c.x - ts.x * 0.5f, c.y - ts.y * 0.5f), IM_COL32(230, 230, 230, 255), s);
}
static const char* ps1_name(int b) {
    static const char* const k[16] = {"Up", "Down", "Left", "Right", "Triangle", "Circle", "Cross", "Square",
                                      "L1", "L2", "R1", "R2", "L3", "R3", "Start", "Select"};
    return (b >= 0 && b < 16) ? k[b] : "?";
}

// ---- the controller picture ---------------------------------------------------------------------------------------------
struct PadLayout { ImVec2 pos[PH_COUNT]; };
static PadLayout pad_layout(int fam) {
    PadLayout L{};
    const bool ps = fam == LNG_PADFAM_PS;
    const ImVec2 dpad = ps ? ImVec2(-100, -22) : ImVec2(-48, 30), lstick = ps ? ImVec2(-52, 30) : ImVec2(-100, -22);
    const ImVec2 face(100, -22), rstick(ps ? 52 : 48, 30);
    L.pos[PH_N] = add(face, ImVec2(0, -25));
    L.pos[PH_E] = add(face, ImVec2(25, 0));
    L.pos[PH_S] = add(face, ImVec2(0, 25));
    L.pos[PH_W] = add(face, ImVec2(-25, 0));
    L.pos[PH_DU] = add(dpad, ImVec2(0, -17));
    L.pos[PH_DD] = add(dpad, ImVec2(0, 17));
    L.pos[PH_DL] = add(dpad, ImVec2(-17, 0));
    L.pos[PH_DR] = add(dpad, ImVec2(17, 0));
    L.pos[PH_LSTICK] = L.pos[PH_LS] = lstick;
    L.pos[PH_RSTICK] = L.pos[PH_RS] = rstick;
    L.pos[PH_BACK] = ps ? ImVec2(-70, -62) : ImVec2(-30, -28);
    L.pos[PH_START] = ps ? ImVec2(70, -62) : ImVec2(30, -28);
    L.pos[PH_GUIDE] = ps ? ImVec2(0, 14) : ImVec2(0, -56);
    L.pos[PH_TOUCH] = ImVec2(0, -40);
    L.pos[PH_LB] = ImVec2(-112, -86);
    L.pos[PH_RB] = ImVec2(112, -86);
    L.pos[PH_LT] = ImVec2(-112, -108);
    L.pos[PH_RT] = ImVec2(112, -108);
    return L;
}
// draws the pad; `tags[ph]` = PS1 buttons on that control (-1 none), `lit` = SDL button mask held now,
// `hi` = control to highlight (the focused / remapping row)
static void draw_pad_picture(ImDrawList* dl, ImVec2 c, int fam, int ps_gen, const std::vector<int> tags[PH_COUNT],
                             uint32_t lit, int hi, bool show_natural_tags) {
    const PadLayout L = pad_layout(fam);
    const bool ps = fam == LNG_PADFAM_PS;
    const bool white = ps && ps_gen == 5;
    const ImU32 body = white ? IM_COL32(214, 214, 218, 255) : IM_COL32(56, 56, 60, 255);
    const ImU32 body_edge = white ? IM_COL32(150, 150, 156, 255) : IM_COL32(96, 96, 102, 255);
    const ImU32 well = white ? IM_COL32(30, 30, 34, 255) : IM_COL32(28, 28, 30, 255);
    const ImU32 cap = IM_COL32(44, 44, 48, 255), cap_lit = IM_COL32(242, 194, 0, 255);
    auto P = [&](ImVec2 v) { return add(c, v); };
    auto is_lit = [&](int ph) { return ph >= 0 && ph < 15 ? (lit >> ph) & 1u : (ph == PH_TOUCH ? (lit >> 20) & 1u : 0u); };
    // shoulders + triggers (behind the body)
    for (int s = 0; s < 2; ++s) {
        const float sx = s ? 1.0f : -1.0f;
        const int tb = s ? PH_RT : PH_LT, bb = s ? PH_RB : PH_LB;
        const ImVec2 t0 = P(ImVec2(sx * 84 - 34, -118)), t1 = P(ImVec2(sx * 84 + 34, -96));
        dl->AddRectFilled(ImVec2(std::min(t0.x, t1.x), t0.y), ImVec2(std::max(t0.x, t1.x), t1.y), hi == tb ? cap_lit : cap, 8.0f);
        const ImVec2 b0 = P(ImVec2(sx * 92 - 38, -98)), b1 = P(ImVec2(sx * 92 + 38, -78));
        dl->AddRectFilled(ImVec2(std::min(b0.x, b1.x), b0.y), ImVec2(std::max(b0.x, b1.x), b1.y),
                          (hi == bb || is_lit(bb)) ? cap_lit : IM_COL32(64, 64, 68, 255), 6.0f);
        const char* tn = phys_name(fam, ps_gen, tb);
        const char* bn = phys_name(fam, ps_gen, bb);
        const ImVec2 tts = text_size(f_bold, 13.0f, tn), bts = text_size(f_bold, 13.0f, bn);
        text_at(dl, f_bold, 13.0f, P(ImVec2(sx * 84 - tts.x * 0.5f, -114)), hi == tb ? BLACK : IM_COL32(200, 200, 200, 255), tn);
        text_at(dl, f_bold, 13.0f, P(ImVec2(sx * 92 - bts.x * 0.5f, -95)), (hi == bb || is_lit(bb)) ? BLACK : IM_COL32(220, 220, 220, 255), bn);
    }
    // grips + body
    dl->AddCircleFilled(P(ImVec2(-108, 52)), 50, body, 40);
    dl->AddCircleFilled(P(ImVec2(108, 52)), 50, body, 40);
    dl->AddRectFilled(P(ImVec2(-152, -80)), P(ImVec2(152, 52)), body, 46.0f);
    dl->AddRect(P(ImVec2(-152, -80)), P(ImVec2(152, 52)), body_edge, 46.0f, 0, 1.5f);
    if (ps) {   // touchpad + light bar
        dl->AddRectFilled(P(ImVec2(-50, -74)), P(ImVec2(50, -14)), (hi == PH_TOUCH || is_lit(PH_TOUCH)) ? cap_lit : well, 8.0f);
        if (ps_gen >= 4) dl->AddRectFilled(P(ImVec2(-44, -13)), P(ImVec2(44, -10)), IM_COL32(60, 120, 255, 200), 2.0f);
    }
    // d-pad
    for (int d = PH_DU; d <= PH_DR; ++d) {
        const ImVec2 q = P(L.pos[d]);
        const bool on = hi == d || is_lit(d);
        dl->AddRectFilled(add(q, ImVec2(-9, -9)), add(q, ImVec2(9, 9)), on ? cap_lit : well, 3.0f);
        const float k = 4.5f;
        ImVec2 p0, p1, p2;
        if (d == PH_DU) { p0 = add(q, ImVec2(0, -k)); p1 = add(q, ImVec2(k, k * 0.6f)); p2 = add(q, ImVec2(-k, k * 0.6f)); }
        else if (d == PH_DD) { p0 = add(q, ImVec2(0, k)); p1 = add(q, ImVec2(-k, -k * 0.6f)); p2 = add(q, ImVec2(k, -k * 0.6f)); }
        else if (d == PH_DL) { p0 = add(q, ImVec2(-k, 0)); p1 = add(q, ImVec2(k * 0.6f, -k)); p2 = add(q, ImVec2(k * 0.6f, k)); }
        else { p0 = add(q, ImVec2(k, 0)); p1 = add(q, ImVec2(-k * 0.6f, k)); p2 = add(q, ImVec2(-k * 0.6f, -k)); }
        dl->AddTriangleFilled(p0, p1, p2, on ? BLACK : IM_COL32(170, 170, 170, 255));
    }
    // sticks
    for (int s = 0; s < 2; ++s) {
        const int ph = s ? PH_RS : PH_LS, ax = s ? PH_RSTICK : PH_LSTICK;
        const ImVec2 q = P(L.pos[ph]);
        const bool on = hi == ph || hi == ax || is_lit(ph);
        dl->AddCircleFilled(q, 25, well, 32);
        dl->AddCircleFilled(q, 18, on ? cap_lit : IM_COL32(70, 70, 74, 255), 32);
        dl->AddCircle(q, 13, on ? IM_COL32(40, 30, 0, 255) : IM_COL32(95, 95, 100, 255), 32, 1.5f);
    }
    // face buttons
    for (int f = PH_S; f <= PH_N; ++f) {
        const ImVec2 q = P(L.pos[f]);
        const bool on = hi == f || is_lit(f);
        dl->AddCircleFilled(q, 12, on ? cap_lit : IM_COL32(26, 26, 28, 255), 28);
        if (ps) {
            static const int kPsb[4] = {6, 5, 7, 4};   // S E W N -> cross circle square triangle
            ps1_icon(dl, q, 11, kPsb[f], on);
        } else {
            const char* n = phys_name(fam, ps_gen, f);
            static const ImU32 kXc[4] = {IM_COL32(90, 200, 90, 255), IM_COL32(235, 80, 70, 255), IM_COL32(80, 140, 240, 255),
                                         IM_COL32(240, 200, 50, 255)};
            const ImVec2 ts = text_size(f_bold, 15.0f, n);
            text_at(dl, f_bold, 15.0f, ImVec2(q.x - ts.x * 0.5f, q.y - ts.y * 0.5f),
                    on ? BLACK : (fam == LNG_PADFAM_XBOX ? kXc[f] : IM_COL32(220, 220, 220, 255)), n);
        }
    }
    // small middle buttons
    for (int ph : {PH_BACK, PH_START, PH_GUIDE}) {
        const ImVec2 q = P(L.pos[ph]);
        const bool on = hi == ph || is_lit(ph);
        if (ph == PH_GUIDE) dl->AddCircleFilled(q, ps ? 7.0f : 11.0f, on ? cap_lit : well, 20);
        else dl->AddRectFilled(add(q, ImVec2(-8, -5)), add(q, ImVec2(8, 5)), on ? cap_lit : well, 4.0f);
        const char* n = phys_name(fam, ps_gen, ph);
        if (ph != PH_GUIDE) {
            const ImVec2 ts = text_size(f_small, 11.5f, n);
            text_at(dl, f_small, 11.5f, ImVec2(q.x - ts.x * 0.5f, q.y - 20), white ? IM_COL32(60, 60, 64, 255)
                                                                                     : IM_COL32(160, 160, 160, 255), n);
        }
    }
    // PS1 tags: which PS1 button each control presses (yellow ring + icon next to it)
    static const ImVec2 kOff[PH_COUNT] = {
        ImVec2(0, 24), ImVec2(25, 0), ImVec2(-25, 0), ImVec2(0, -24),      // S E W N
        ImVec2(0, 17), ImVec2(0, 0), ImVec2(0, 17),                         // back guide start (under the button)
        ImVec2(-30, 22), ImVec2(30, 22),                                    // L3 R3 (sticks)
        ImVec2(-48, 0), ImVec2(48, 0),                                      // LB RB
        ImVec2(0, -20), ImVec2(0, 20), ImVec2(-20, 0), ImVec2(20, 0),      // d-pad
        ImVec2(0, 0), ImVec2(-46, 0), ImVec2(46, 0), ImVec2(0, 0), ImVec2(0, 0)};
    for (int ph = 0; ph < PH_COUNT; ++ph) {
        if (tags[ph].empty() || ph == PH_LSTICK || ph == PH_RSTICK) continue;
        float ox = 0;
        for (size_t i = 0; i < tags[ph].size(); ++i) {
            const int b = tags[ph][i];
            if ((!show_natural_tags || (ph >= PH_DU && ph <= PH_DR)) && natural_phys(b) == ph) continue;   // arrows speak for themselves
            ImVec2 q = P(add(L.pos[ph], kOff[ph]));
            if (ph == PH_LB || ph == PH_RB) q = P(ImVec2(ph == PH_LB ? -160 : 160, -88));
            if (ph == PH_LT || ph == PH_RT) q = P(ImVec2(ph == PH_LT ? -150 : 150, -110));
            if (ph == PH_LS || ph == PH_RS) q = P(add(L.pos[ph], ImVec2(ph == PH_LS ? -32 : 32, 22)));
            if (ph >= PH_S && ph <= PH_N) q = P(add(L.pos[ph], ImVec2(kOff[ph].x * 0.95f, kOff[ph].y * 0.95f)));
            q.x += ox;
            dl->AddCircleFilled(q, 10.5f, YEL, 24);
            ps1_icon(dl, q, 8.5f, b);
            ox += (ph == PH_LB || ph == PH_LT || ph == PH_DL || ph == PH_W) ? -22 : 22;
        }
    }
}

// ---- state -------------------------------------------------------------------------------------------------------------
static int g_c675_group = 0;
static std::string g_c675_note;
static double g_c675_note_until = 0.0;
static int g_c675_focus_b = -1;          // PS1 button row hovered / focused (picture highlight)
static uint32_t g_c675_vpad[4] = {};     // test pads attached via LNG_SCRIPT
static void c675_note(const std::string& s, double secs = 4.0) {
    g_c675_note = s;
    g_c675_note_until = ImGui::GetTime() + secs;
}

struct SrcOpt { int kind; uint32_t id; std::string name, guid; bool live; };
static std::vector<SrcOpt> c675_sources(LauncherModel* m, int p) {
    std::vector<SrcOpt> v;
    if (p > 0) v.push_back({0, 0, "Nobody", "", true});
    v.push_back({1, 0, "Keyboard", "", true});
    for (int i = 0; i < g_pad_count; ++i) {
        bool dup = false;
        for (const auto& o : v) dup = dup || (!o.guid.empty() && o.guid == g_pads[i].guid);
        if (!dup) v.push_back({2, g_pads[i].id, g_pads[i].name, g_pads[i].guid, true});
    }
    if (m->s.player_src[p] == 2 && m->s.player_gamepad_guid[p][0]) {
        bool have = false;
        for (const auto& o : v) have = have || o.guid == m->s.player_gamepad_guid[p];
        if (!have) v.push_back({2, 0, m->player_pad_name[p][0] ? m->player_pad_name[p] : "Controller",
                                m->s.player_gamepad_guid[p], false});
    }
    return v;
}
static int c675_current(LauncherModel* m, int p, const std::vector<SrcOpt>& v) {
    for (size_t i = 0; i < v.size(); ++i) {
        const SrcOpt& o = v[i];
        if (o.kind != m->s.player_src[p]) continue;
        if (o.kind != 2) return (int)i;
        if (m->s.player_gamepad_guid[p][0] ? o.guid == m->s.player_gamepad_guid[p] : o.id == m->player_pad_id[p]) return (int)i;
    }
    return -1;
}
static void c675_use(LauncherModel* m, int p, const SrcOpt& o) {
    if (p == 0) c763_p1_chosen();   // C763: chosen by hand
    launcher_model_cancel_capture(m);
    launcher_model_set_source(m, p, o.kind, o.id, o.kind == 2 ? o.name.c_str() : nullptr, o.kind == 2 ? o.guid.c_str() : nullptr);
    if (o.kind == 2) launcher_binds_apply_psx_pad_profile(m, p);
    launcher_binds_refresh(m);
}
static const LauncherPad* c675_live_pad(LauncherModel* m, int p) {
    if (m->s.player_src[p] != 2) return nullptr;
    for (int i = 0; i < g_pad_count; ++i) {
        if (m->s.player_gamepad_guid[p][0] ? std::strcmp(g_pads[i].guid, m->s.player_gamepad_guid[p]) == 0
                                           : g_pads[i].id == m->player_pad_id[p])
            return &g_pads[i];
    }
    return nullptr;
}
static std::string pad_kind_text(const LauncherPadInfo& in, const char* name) {
    std::string k;
    if (in.family == LNG_PADFAM_PS) k = in.ps_gen == 5 ? "PlayStation 5 DualSense" : in.ps_gen == 4 ? "PlayStation 4 DualShock 4"
                                                                                                    : "PlayStation 3 controller";
    else if (in.family == LNG_PADFAM_XBOX) k = "Xbox controller";
    else if (in.family == LNG_PADFAM_NINTENDO) k = "Nintendo Switch controller";
    else k = name && name[0] ? name : "Controller";
    std::string s = k;
    if (in.is_virtual) s += "  -  test pad";
    else if (in.connection == 1) s += "  -  USB cable";
    else if (in.connection == 2) s += "  -  wireless (Bluetooth)";
    if (in.battery >= 0) s += "  -  battery " + std::to_string(in.battery) + "%" + (in.charging ? " (charging)" : "");
    std::string caps;
    if (in.has_rumble) caps += "rumble";
    if (in.has_touchpad) caps += std::string(caps.empty() ? "" : ", ") + "touchpad";
    if (in.has_gyro) caps += std::string(caps.empty() ? "" : ", ") + "motion";
    if (!caps.empty()) s += "  -  " + caps;
    return s;
}

static void c675_player(LauncherModel* m, int p, float w) {
    const float cw = 360.0f;
    const std::vector<SrcOpt> src = c675_sources(m, p);
    const int cur = c675_current(m, p, src);
    const LauncherPad* pad = c675_live_pad(m, p);
    LauncherPadInfo info{};
    info.battery = -1;
    const bool have_info = pad && launcher_input_pad_info(pad->id, &info);
    const bool is_pad = m->s.player_src[p] == 2, is_kb = m->s.player_src[p] == 1;
    std::string desc;
    if (is_pad && have_info) desc = pad_kind_text(info, pad->name);
    else if (is_pad) desc = "Not connected right now. Switch it on or plug it in: it is picked up at once.";
    else if (is_kb) desc = g_pad_count ? "A controller is connected: choose it here." : "Plug in or switch on a controller: it appears here at once.";
    else desc = "This player is not used.";
    char lbl[96];
    std::snprintf(lbl, sizeof(lbl), "%s%s", cur >= 0 ? src[cur].name.c_str() : "Choose...",
                  (cur >= 0 && !src[cur].live) ? " (not connected)" : "");
    char rid[32];
    std::snprintf(rid, sizeof(rid), "pad:src%d", p);
    row(rid, "Controller", desc, w, cw, [&] {
        if (cycle_ctl(rid, lbl, cw) && !src.empty()) c675_use(m, p, src[(cur + 1) % (int)src.size()]);
    });
    ImGui::Dummy(ImVec2(0, 4));

    // picture (left) + PS1 button list (right)
    const int fam = have_info ? info.family : LNG_PADFAM_PS;
    const int ps_gen = have_info ? info.ps_gen : 5;
    std::vector<int> tags[PH_COUNT];
    for (int b = 0; b < 16; ++b) {
        const char* s = m->pad_binds[p][b];
        size_t pos = 0;
        const std::string str = s;
        while (pos <= str.size() && !str.empty()) {
            size_t c = str.find(',', pos);
            if (c == std::string::npos) c = str.size();
            const int ph = phys_of_token(str.substr(pos, c - pos));
            if (ph >= 0) tags[ph].push_back(b);
            pos = c + 1;
        }
    }
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const float pic_w = 400.0f, pic_h = 286.0f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, add(a, ImVec2(pic_w, pic_h)), IM_COL32(18, 18, 18, 235), 6.0f);
    dl->AddRect(a, add(a, ImVec2(pic_w, pic_h)), IM_COL32(58, 58, 58, 255), 6.0f);
    const int hi_ph = (g_c675_focus_b >= 0 && is_pad) ? [&] {
        const char* s = m->pad_binds[p][g_c675_focus_b];
        const std::string str = s;
        return phys_of_token(str.substr(0, str.find(',')));
    }() : -1;
    if (is_kb) {
        const char* t1 = "Keyboard";
        const ImVec2 t1s = text_size(f_h2, 23.0f, t1);
        text_at(dl, f_h2, 23.0f, add(a, ImVec2((pic_w - t1s.x) * 0.5f, 100)), TXT, t1);
        text_at(dl, f_small, 14.5f, add(a, ImVec2(30, 140)), MUTED,
                "Choose a PlayStation button on the right, then press the key you want for it.", pic_w - 60);
    } else if (!is_pad) {
        text_at(dl, f_small, 14.5f, add(a, ImVec2(30, 130)), MUTED, "Nobody plays on this port.", pic_w - 60);
    } else {
        const uint32_t lit = pad ? launcher_input_gamepad_button_mask(pad->id) : 0;
        draw_pad_picture(dl, add(a, ImVec2(pic_w * 0.5f, 156)), fam, ps_gen, tags, lit, hi_ph, fam != LNG_PADFAM_PS);
        const char* cap = !pad ? "Showing a PlayStation 5 DualSense until your controller is connected."
                          : fam == LNG_PADFAM_PS ? "Every button does what its symbol says. Buttons you hold light up."
                                                 : "Yellow tags: the PlayStation button each one presses.";
        text_at(dl, f_small, 13.0f, add(a, ImVec2(14, pic_h - 24)), MUTED, cap, pic_w - 28);
    }
    ImGui::Dummy(ImVec2(pic_w, pic_h));
    const ImVec2 la = add(a, ImVec2(pic_w + 22, 0));
    const float colw = (w - pic_w - 22 - 12) * 0.5f;
    const float rh = 35.0f;
    int focus_b = -1;
    for (int i = 0; i < 16; ++i) {
        const int b = kC675Order[i];
        const ImVec2 q = add(la, ImVec2((i / 8) * (colw + 12), (i % 8) * rh));
        ImGui::SetCursorScreenPos(q);
        ImGui::PushID(b);
        ps1_icon(dl, add(q, ImVec2(13, 15)), 12, b);
        text_at(dl, f_body, 16.0f, add(q, ImVec2(32, 5)), TXT, ps1_name(b));
        const bool cap = m->capturing && m->capture_btn == b && (is_pad ? m->capture_pad : !m->capture_pad);
        std::string chip = cap ? (is_pad ? "press a button..." : "press a key...")
                               : is_pad ? phys_label_of_binding(m->pad_binds[p][b], fam, ps_gen)
                                        : (is_kb ? std::string(m->binds[p][b]) : std::string("-"));
        const float chip_w = colw - 104;
        ImGui::SetCursorScreenPos(add(q, ImVec2(100, 0)));
        char cid[32];
        std::snprintf(cid, sizeof(cid), "map:%d", b);
        const ImVec2 ca = ImGui::GetCursorScreenPos();
        bool pressed = ImGui::InvisibleButton("##chip", ImVec2(chip_w, 30), ImGuiButtonFlags_EnableNav);
        pressed = pressed || activated(cid);
        const bool hov = ImGui::IsItemHovered(), foc = ImGui::IsItemFocused() && GImGui->NavCursorVisible;
        if (hov || foc) focus_b = b;
        const ImVec2 cb = add(ca, ImVec2(chip_w, 30));
        dl->AddRectFilled(ca, cb, cap ? YEL : (hov || foc) ? IM_COL32(52, 52, 52, 255) : IM_COL32(32, 32, 32, 255), 5.0f);
        dl->AddRect(ca, cb, cap ? YEL_HI : (hov || foc) ? YEL : IM_COL32(80, 80, 80, 255), 5.0f);
        if (foc) dl->AddRect(add(ca, ImVec2(-3, -3)), add(cb, ImVec2(3, 3)), IM_COL32(255, 255, 255, 255), 6.0f, 0, 2.0f);
        dl->PushClipRect(ca, ImVec2(cb.x - 4, cb.y), true);
        text_at(dl, f_bold, 15.0f, add(ca, ImVec2(10, 6)), cap ? BLACK : TXT, chip.c_str());
        dl->PopClipRect();
        if (pressed && (is_pad || is_kb)) {
            m->cfg_player = p;
            m->map_all_active = false;
            m->map_all_wait_release = false;
            if (is_pad) {
                launcher_model_begin_pad_capture(m, b);
                if (m->capturing && m->player_pad_id[p] && !launcher_input_gamepad_at_rest(m->player_pad_id[p]))
                    m->map_all_wait_release = true;
            } else {
                launcher_model_begin_capture(m, b);
            }
        }
        ImGui::PopID();
    }
    g_c675_focus_b = m->capturing ? m->capture_btn : focus_b;
    ImGui::SetCursorScreenPos(add(a, ImVec2(0, pic_h + 12)));

    // bottom row: mode, deadzone, rumble test, reset
    ImGui::PushID("padrow");
    if (m->pad_mode_supported && m->pad_mode_selectable) {
        const bool analog = m->s.pad_mode[p] == 1;
        const bool kb_digital = is_kb;
        if (cycle_ctl("pad:mode", kb_digital ? "Mode: D-Pad" : analog ? "Mode: Analog" : "Mode: D-Pad", 190, kb_digital))
            launcher_model_set_pad_mode(m, p, analog ? 2 : 1);
        ImGui::SameLine(0, 14);
    }
    if (is_pad) {
        char dz[24];
        std::snprintf(dz, sizeof(dz), "%d%%", m->s.deadzone[p]);
        const ImVec2 ta = ImGui::GetCursorScreenPos();
        text_at(dl, f_small, 14.5f, add(ta, ImVec2(0, 11)), MUTED, "Stick dead zone");
        ImGui::SetCursorScreenPos(add(ta, ImVec2(112, 0)));
        const int d = stepper_ctl("pad:dz", dz);
        if (d) {
            launcher_model_deadzone_delta(m, p, d);
            if (m->s.player_gamepad_guid[p][0]) launcher_binds_save_psx_gamepad(m, p + 1);
        }
        ImGui::SameLine(0, 14);
        if (button("rumble", "Test rumble", ImVec2(150, 40), K_SECONDARY, nullptr, 0.0f, nullptr, !pad) || activated("pad:rumble")) {
            if (!pad) c675_note("Connect the controller first.");
            else if (have_info && !info.has_rumble) c675_note("This controller has no rumble motors (or the connection does not allow it).");
            else {
                const int ok = launcher_input_rumble(pad->id, 0xC000, 0xC000, 450);
                if (info.has_trigger_rumble) launcher_input_rumble_triggers(pad->id, 0x8000, 0x8000, 450);
                c675_note(ok ? "Rumbling: you should feel it now." : "The controller refused rumble.");
            }
        }
        ImGui::SameLine(0, 14);
    }
    if ((is_pad || is_kb) && (button("reset", "Reset to defaults", ImVec2(190, 40), K_SECONDARY) || activated("pad:reset"))) {
        launcher_model_cancel_capture(m);
        launcher_binds_reset_player(m, p + 1);
        launcher_binds_refresh(m);
        c675_note(is_pad ? "Buttons reset to the standard layout for this controller." : "Keys reset to the standard layout.");
    }
    ImGui::PopID();
    ImGui::Dummy(ImVec2(0, 4));
    const ImVec2 sl = ImGui::GetCursorScreenPos();
    if (m->capturing)
        text_at(dl, f_small, 14.5f, sl, WARN,
                is_pad ? "Press the controller button you want (Esc cancels)." : "Press the key you want (Esc cancels).");
    else if (ImGui::GetTime() < g_c675_note_until)
        text_at(dl, f_small, 14.5f, sl, YEL, g_c675_note.c_str());
    else
        text_at(dl, f_small, 14.5f, sl, IM_COL32(130, 130, 130, 255),
                is_pad ? "Click a button on the right, then press the one you want. Saved for this controller automatically."
                       : "Click a button on the right, then press the key you want.");
    ImGui::Dummy(ImVec2(w, 20));
}

// ---- memory cards -------------------------------------------------------------------------------------------------------
struct CardSlot { int state; std::string title; };   // state: 0 free, 1 first block, 2 more blocks of a save
struct CardView { std::string path; double t = -100.0; bool ok = false; bool exists = false; CardSlot s[15]; int used = 0; };
static CardView g_cardv[2];
static std::string sjis_to_ascii(const unsigned char* p, int n) {
    std::string o;
    for (int i = 0; i < n && p[i]; ++i) {
        const unsigned c = p[i];
        if (c < 0x80) { o += (char)c; continue; }
        if (i + 1 >= n) break;
        const unsigned d = p[i + 1];
        ++i;
        if (c == 0x82 && d >= 0x60 && d <= 0x79) o += (char)('A' + d - 0x60);
        else if (c == 0x82 && d >= 0x81 && d <= 0x9A) o += (char)('a' + d - 0x81);
        else if (c == 0x82 && d >= 0x4F && d <= 0x58) o += (char)('0' + d - 0x4F);
        else if (c == 0x81 && d == 0x40) o += ' ';
        else if (c == 0x81) {
            static const struct { unsigned char k; char v; } kP[] = {{0x43, ','}, {0x44, '.'}, {0x46, ':'}, {0x47, ';'},
                {0x48, '?'}, {0x49, '!'}, {0x5E, '/'}, {0x7C, '-'}, {0x5B, '-'}, {0x69, '('}, {0x6A, ')'}, {0x6D, '['},
                {0x6E, ']'}, {0x7B, '+'}, {0x81, '='}, {0x96, '*'}, {0x94, '#'}, {0x95, '&'}, {0x66, '\''}, {0x68, '"'}};
            for (const auto& e : kP) if (e.k == d) { o += e.v; break; }
        }
    }
    while (!o.empty() && o.back() == ' ') o.pop_back();
    return o;
}
static void card_refresh(int slot, const char* path) {
    CardView& v = g_cardv[slot];
    if (v.path == (path ? path : "") && ImGui::GetTime() - v.t < 2.0) return;
    v = CardView();
    v.path = path ? path : "";
    v.t = ImGui::GetTime();
    if (v.path.empty()) return;
    FILE* f = std::fopen(v.path.c_str(), "rb");
    if (!f) return;
    v.exists = true;
    std::vector<unsigned char> d(131072);
    const size_t n = std::fread(d.data(), 1, d.size(), f);
    std::fclose(f);
    if (n < 0x2000 * 16 || d[0] != 'M' || d[1] != 'C') return;
    v.ok = true;
    for (int i = 0; i < 15; ++i) {
        const unsigned char* fr = &d[0x80 * (i + 1)];
        const unsigned st = fr[0];
        if (st == 0x51) {
            v.s[i].state = 1;
            v.s[i].title = sjis_to_ascii(&d[0x2000 * (i + 1) + 4], 64);
            const size_t dbl = v.s[i].title.find("  ");   // the readable name ends at the first wide gap
            if (dbl != std::string::npos) v.s[i].title.resize(dbl);
            if (v.s[i].title.empty()) v.s[i].title = std::string((const char*)fr + 0x0A, strnlen((const char*)fr + 0x0A, 20));
            ++v.used;
        } else if (st == 0x52 || st == 0x53) {
            v.s[i].state = 2;
            ++v.used;
        }
    }
}
static std::string dir_of(const std::string& p) {
    const size_t k = p.find_last_of("/\\");
    return k == std::string::npos ? std::string(".") : p.substr(0, k);
}
static std::string base_of(const std::string& p) {
    const size_t k = p.find_last_of("/\\");
    return k == std::string::npos ? p : p.substr(k + 1);
}
static bool card_backup(const std::string& path, std::string* out) {
    const std::string dir = dir_of(path) + "/backups";
    std::string stem = base_of(path);
    const size_t dot = stem.find_last_of('.');
    const std::string ext = dot == std::string::npos ? ".mcd" : stem.substr(dot);
    if (dot != std::string::npos) stem = stem.substr(0, dot);
    char ts[64] = "backup";
#if defined(LNG_SDL3)
    SDL_Time now = 0;
    SDL_DateTime dt{};
    if (SDL_GetCurrentTime(&now) && SDL_TimeToDateTime(now, &dt, true))
        std::snprintf(ts, sizeof(ts), "%04d-%02d-%02d_%02d%02d%02d", dt.year, dt.month, dt.day, dt.hour, dt.minute, dt.second);
    SDL_CreateDirectory(dir.c_str());
    const std::string dst = dir + "/" + stem + "_" + ts + ext;
    if (!SDL_CopyFile(path.c_str(), dst.c_str())) return false;
    *out = "backups/" + base_of(dst);
    return true;
#else
    const std::string dst = dir_of(path) + "/" + stem + "_backup" + ext;
    FILE* a = std::fopen(path.c_str(), "rb");
    if (!a) return false;
    FILE* b = std::fopen(dst.c_str(), "wb");
    if (!b) { std::fclose(a); return false; }
    char buf[8192];
    size_t k;
    while ((k = std::fread(buf, 1, sizeof(buf), a)) > 0) std::fwrite(buf, 1, k, b);
    std::fclose(a);
    std::fclose(b);
    *out = base_of(dst);
    (void)ts;
    return true;
#endif
}
static std::string g_card_note[2];
static void c675_card(LauncherModel* m, int slot, float w) {
    ImGui::PushID(slot);
    const char* path = m->s.memcard_path[slot];
    card_refresh(slot, path);
    const CardView& v = g_cardv[slot];
    const bool on = m->s.memcard_enabled[slot] != 0;
    Card k;
    card_begin(k, w, on ? YEL : IM_COL32(80, 80, 80, 255));
    const float iw = w - 36;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 a = ImGui::GetCursorScreenPos();
    float x0 = 0;
    if (g_memcard.w > 0 && g_memcard.h > 0) {
        const float ih = 70.0f, iwid = g_memcard.w * ih / (float)g_memcard.h;
        dl->AddImage(tid(g_memcard), a, add(a, ImVec2(iwid, ih)));
        x0 = iwid + 14;
    }
    char title[48];
    std::snprintf(title, sizeof(title), "Memory card %d", slot + 1);
    text_at(dl, f_h2, 23.0f, add(a, ImVec2(x0, 0)), on ? TXT : MUTED, title);
    const std::string fname = path[0] ? base_of(path) : std::string("no card file chosen");
    text_at(dl, f_small, 14.5f, add(a, ImVec2(x0, 30)), MUTED, fname.c_str());
    char used[64];
    if (!path[0]) std::snprintf(used, sizeof(used), "-");
    else if (!v.exists) std::snprintf(used, sizeof(used), "new card (created when the game saves)");
    else if (!v.ok) std::snprintf(used, sizeof(used), "not a PlayStation memory card file");
    else std::snprintf(used, sizeof(used), "%d of 15 blocks used", v.used);
    text_at(dl, f_small, 14.5f, add(a, ImVec2(x0, 50)), v.exists && !v.ok ? BAD : IM_COL32(200, 200, 200, 255), used);
    ImGui::SetCursorScreenPos(add(a, ImVec2(iw - 100, 14)));
    char sid[24];
    std::snprintf(sid, sizeof(sid), "card:on%d", slot);
    if (switch_ctl(sid, on)) launcher_model_toggle_memcard(m, slot);
    ImGui::SetCursorScreenPos(add(a, ImVec2(0, 82)));
    // slot view: 15 blocks, 5 x 3
    const float gap = 6, cwid = (iw - gap * 4) / 5.0f, ch = 42;
    const ImVec2 g0 = ImGui::GetCursorScreenPos();
    for (int i = 0; i < 15; ++i) {
        const ImVec2 q = add(g0, ImVec2((i % 5) * (cwid + gap), (i / 5) * (ch + gap)));
        const CardSlot& s = v.s[i];
        const ImU32 fill = s.state == 1 ? IM_COL32(64, 54, 10, 255) : s.state == 2 ? IM_COL32(44, 38, 12, 255) : IM_COL32(26, 26, 26, 255);
        dl->AddRectFilled(q, add(q, ImVec2(cwid, ch)), fill, 4.0f);
        dl->AddRect(q, add(q, ImVec2(cwid, ch)), s.state ? YEL_DIM : IM_COL32(60, 60, 60, 255), 4.0f);
        char num[8];
        std::snprintf(num, sizeof(num), "%d", i + 1);
        text_at(dl, f_small, 11.5f, add(q, ImVec2(5, 3)), IM_COL32(120, 120, 120, 255), num);
        const char* t = s.state == 1 ? s.title.c_str() : s.state == 2 ? "(continued)" : "free";
        dl->PushClipRect(q, add(q, ImVec2(cwid - 3, ch)), true);
        text_at(dl, f_small, 12.0f, add(q, ImVec2(5, s.state == 1 ? 15 : 20)), s.state == 1 ? TXT : IM_COL32(110, 110, 110, 255), t,
                cwid - 8);   // a save name wraps to 2 lines
        dl->PopClipRect();
    }
    ImGui::Dummy(ImVec2(iw, 3 * ch + 2 * gap + 8));
    // actions
    const float bw = (iw - 10) * 0.5f;
    char bid[24];
    std::snprintf(bid, sizeof(bid), "card:backup%d", slot);
    if (button("backup", "Back up", ImVec2(bw, 38), K_SECONDARY, nullptr, 0.0f, nullptr, !v.exists) || activated(bid)) {
        std::string where;
        if (!v.exists) g_card_note[slot] = "Nothing to back up yet.";
        else if (card_backup(path, &where)) g_card_note[slot] = "Saved a copy: " + where;
        else g_card_note[slot] = "The backup could not be written.";
    }
    ImGui::SameLine(0, 10);
    if (button("folder", "Open folder", ImVec2(bw, 38), K_SECONDARY, nullptr, 0.0f, nullptr, !path[0]) && path[0]) {
        std::string url = "file:///" + dir_of(path);
        for (char& c : url) if (c == '\\') c = '/';
#if defined(LNG_SDL3)
        if (!SDL_OpenURL(url.c_str())) g_card_note[slot] = "Could not open the folder.";
#else
        if (SDL_OpenURL(url.c_str()) != 0) g_card_note[slot] = "Could not open the folder.";
#endif
    }
    static const char* kPats[] = {"*.mcd", "*.mcr", "*.mc"};
    if (button("choose", "Use another card...", ImVec2(bw, 38), K_SECONDARY)) {
        char buf[512] = {0};
        if (launcher_pick_file("Choose a memory card file", kPats, 3, "PS1 memory card (.mcd .mcr .mc)", buf, sizeof(buf))) {
            launcher_model_set_memcard_path(m, slot, buf);
            g_cardv[slot].t = -100.0;
        }
    }
    ImGui::SameLine(0, 10);
    if (button("new", "New empty card...", ImVec2(bw, 38), K_SECONDARY)) {
        char buf[512] = {0};
        if (launcher_pick_save_file("Create a new memory card", kPats, 3, "PS1 memory card (.mcd)", buf, sizeof(buf))) {
            launcher_model_new_memcard(m, slot, buf);
            g_cardv[slot].t = -100.0;
        }
    }
    if (!g_card_note[slot].empty()) text_wrapped(f_small, YEL, g_card_note[slot].c_str());
    card_end(k);
    ImGui::PopID();
}
static void c675_cards(LauncherModel* m, float w) {
    text_wrapped(f_small, MUTED, "Driver saves your progress on memory card 1. Card 2 is optional.");
    ImGui::Dummy(ImVec2(0, 4));
    const float cw = (w - 16) * 0.5f;
    const ImVec2 a = ImGui::GetCursorScreenPos();
    float hmax = 0;
    for (int s = 0; s < 2; ++s) {
        ImGui::SetCursorScreenPos(add(a, ImVec2(s * (cw + 16), 0)));
        ImGui::BeginGroup();
        c675_card(m, s, cw);
        ImGui::EndGroup();
        hmax = std::max(hmax, ImGui::GetItemRectSize().y);
    }
    ImGui::SetCursorScreenPos(add(a, ImVec2(0, hmax)));
    ImGui::Dummy(ImVec2(w, 1));
}

// every frame (C675 on): a connected controller without its own saved buttons takes them from the same controller seen
// over another connection (DualSense USB <-> Bluetooth have different SDL GUIDs); writes input.ini once, only then
static void c675_frame(LauncherModel* m) {
    for (int i = 0; i < g_pad_count; ++i)
        if (g_pads[i].guid[0] && launcher_binds_psx_adopt_sibling(m, g_pads[i].guid))
            std::fprintf(stderr, "[c675] %s: buttons taken over from the same controller's other connection\n", g_pads[i].guid);
}

// the page (rail: one group per player + Memory cards)
static void c675_page(LauncherModel* m, ImVec2 o, float W, float H) {
    int np = launcher_model_visible_player_count(m);
    np = std::max(1, std::min(LNG_MAX_PLAYERS, np));
    std::vector<std::string> names;
    for (int p = 0; p < np; ++p) names.push_back(np == 1 ? std::string("Controller") : "Player " + std::to_string(p + 1));
    names.push_back("Memory cards");
    const float top = 176, h = H - top - 48;
    g_c675_group = std::max(0, std::min((int)names.size() - 1, g_c675_group));
    group_rail("padrail", names, &g_c675_group, add(o, ImVec2(46, top)), h);
    const float x0 = 46 + 250 + 30, w = W - x0 - 46;
    ImGui::SetCursorScreenPos(add(o, ImVec2(x0, top)));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(14, 14, 14, 225));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22, 14));
    ImGui::BeginChild("##c675", ImVec2(w, h), ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened);
    if (g_c675_group < np) c675_player(m, g_c675_group, w - 44);
    else c675_cards(m, w - 44);
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

// ---- LNG_SCRIPT test hooks (c653:...): tip:export, mouse:X,Y, padgroup:N, vpad:ps5|xbox|ps4|switch, vunplug:N,
//      vpress:N:BUTTON, vrelease:N:BUTTON, vrumble:N, usepad:N, usekb
static int c674_script(LauncherModel* m, const std::string& s) {
    auto arg = [&](const char* k) { return s.substr(std::strlen(k)); };
    if (s == "tip:export") { g_c674_force_tip = true; return 1; }
    if (s == "tip:off") { g_c674_force_tip = false; return 1; }
    if (s.rfind("mouse:", 0) == 0) {
        float x = 0, y = 0;
        if (std::sscanf(arg("mouse:").c_str(), "%f,%f", &x, &y) == 2) ImGui::GetIO().AddMousePosEvent(x * g.u, y * g.u);
        return 1;
    }
    if (s.rfind("mbtn:", 0) == 0) {   // C880: left button down (1) / up (0) at the mouse: position
        ImGui::GetIO().AddMouseButtonEvent(0, arg("mbtn:") == "1");
        return 1;
    }
    if (s.rfind("padgroup:", 0) == 0) { g_c675_group = std::atoi(arg("padgroup:").c_str()); return 1; }
    if (s.rfind("vpad:", 0) == 0) {
        const std::string k = arg("vpad:");
        const int kind = k == "ps5" ? 1 : k == "xbox" ? 2 : k == "ps4" ? 3 : k == "switch" ? 4 : 2;
        for (auto& id : g_c675_vpad)
            if (!id) { id = launcher_input_test_attach(kind); break; }
        return 1;
    }
    auto vid = [&](const std::string& t) -> uint32_t {
        const int i = std::atoi(t.c_str());
        return (i >= 0 && i < 4) ? g_c675_vpad[i] : 0;
    };
    if (s.rfind("vunplug:", 0) == 0) {
        const int i = std::atoi(arg("vunplug:").c_str());
        if (i >= 0 && i < 4 && g_c675_vpad[i]) { launcher_input_test_detach(g_c675_vpad[i]); g_c675_vpad[i] = 0; }
        return 1;
    }
    if (s.rfind("vpress:", 0) == 0 || s.rfind("vrelease:", 0) == 0) {
        const bool down = s.rfind("vpress:", 0) == 0;
        const std::string r = arg(down ? "vpress:" : "vrelease:");
        const size_t c = r.find(':');
        if (c != std::string::npos) launcher_input_test_button(vid(r.substr(0, c)), std::atoi(r.substr(c + 1).c_str()), down);
        return 1;
    }
    if (s.rfind("vrumble:", 0) == 0) {   // log what the virtual pad's rumble callback received
        uint16_t lo = 0, hi = 0;
        int calls = 0;
        const uint32_t id = vid(arg("vrumble:"));
        if (launcher_input_test_rumble(id, &lo, &hi, &calls))
            std::fprintf(stderr, "[c675] vrumble pad=%u calls=%d last low=%u high=%u\n", (unsigned)id, calls, lo, hi);
        return 1;
    }
    if (s.rfind("usepad:", 0) == 0) {   // select test pad N for player 1 (as the chooser would)
        const uint32_t id = vid(arg("usepad:"));
        for (int i = 0; i < g_pad_count; ++i)
            if (g_pads[i].id == id) c675_use(m, 0, {2, id, g_pads[i].name, g_pads[i].guid, true});
        return 1;
    }
    if (s == "usekb") { c675_use(m, 0, {1, 0, "Keyboard", "", true}); return 1; }
    if (s == "padinfo") {   // log the facts of every connected pad
        for (int i = 0; i < g_pad_count; ++i) {
            LauncherPadInfo in{};
            launcher_input_pad_info(g_pads[i].id, &in);
            std::fprintf(stderr, "[c675] pad id=%u name='%s' guid=%s family=%d type=%d ps_gen=%d conn=%d battery=%d rumble=%d "
                                 "trig=%d touch=%d gyro=%d virtual=%d vid=%04x pid=%04x\n",
                         (unsigned)g_pads[i].id, g_pads[i].name, g_pads[i].guid, in.family, in.type, in.ps_gen, in.connection,
                         in.battery, in.has_rumble, in.has_trigger_rumble, in.has_touchpad, in.has_gyro, in.is_virtual,
                         in.vendor, in.product);
        }
        std::fprintf(stderr, "[c675] player1 src=%d guid=%s binds:", m->s.player_src[0], m->s.player_gamepad_guid[0]);
        for (int b = 0; b < 16; ++b) std::fprintf(stderr, " %s=%s", ps1_name(b), m->pad_binds[0][b]);
        std::fprintf(stderr, "\n");
        return 1;
    }
    return 0;
}
