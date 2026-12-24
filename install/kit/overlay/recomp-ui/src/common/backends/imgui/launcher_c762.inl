// launcher_c762.inl - C762 (driver_personal Infrastructure #293, user 01.12. / 02.12.): an easier first setup.
// Included by launcher_c653.inl (namespace c6) after launcher_c674.inl. Two runtime switches, both default OFF:
//   CHI_C762_FIX=1  honest basics in every guide: a cut-off copy is refused (core identify), a full disk is called a full
//                   disk (backend), 'really close?' while the game is being built, the PC stays awake while it builds,
//                   'Ready' only when checked, no 'Skip' (Driver-only) in the first setup, a stale red error goes away
//                   when the disc was sorted into its own step, a plugged-in controller becomes player 1 on a fresh
//                   profile.
//   CHI_C762=1      the new setup guide of the launcher SHELL (install mode), look A 'road map' (user 02.12.): four
//                   stops Start -> Discs -> Build -> Drive, all three discs on one page, 'Look on this PC', the BIOS step
//                   gone (the free BIOS is used; an own BIOS stays in Settings), Build = tools + game + cities with
//                   pause / quieter / close-and-go-on-later, a problem page, the ready page. No playing Driver while the
//                   cities build (user decision 3). Procedural drawing in the launcher's own Driver style (no game art).

static bool c762_guide() { return c653::c762_on() && c653::install_mode() && g.view == V_WIZARD; }

enum { S7_START = 0, S7_DISCS, S7_BUILD, S7_DRIVE };
struct G7 {
    bool init = false;
    int stop = S7_START;
    bool chain = false;          // Build pressed: tools first (if missing), then Prepare
    bool built_here = false;     // #296: a build was started in this session (its failure clears the go-on marker)
    bool resume_wait = false;    // #296: an unfinished build waits for the start-up check, then goes on
    bool ask_close = false, close_ok = false;
    bool details = false;
    bool auto_stop = true;       // no stop chosen by the player yet: the guide moves to Drive once the game is ready
    int popup = 0;               // 1 = 'I only have the discs', 2 = 'Where is the number?'
    std::string copied;          // 'Copy report' feedback
    double copied_t = 0.0;
} g7;

static bool c762_all_discs() { return disc_ok(0) && disc_ok(1) && disc_ok(2); }
static bool c762_ready() {
    const c653::PrepPhase ph = c653::prep_state().phase;
    return c653::tools_state().phase == c653::TOOLS_READY && !c653::game_exe().empty() &&
           (ph == c653::PREP_CURRENT || ph == c653::PREP_DONE);
}
static bool c762_failed() {
    const c653::PrepPhase ph = c653::prep_state().phase;
    return (c653::tools_state().phase == c653::TOOLS_FAILED && !c653::tools_busy()) ||
           (!c653::prep_busy() && (ph == c653::PREP_FAILED || ph == c653::PREP_NO_TOOL));
}
// #296: where the saves are: 'Driver 1 Pro files/saves' for a fresh unzip, the folder's own 'saves' for an older folder
// that was updated in place (or a Quiver / one-folder install)
static bool c762_in_files_folder() {
    std::string r = c653::cfg().install_root;
    while (!r.empty() && (r.back() == '\\' || r.back() == '/')) r.pop_back();
    const size_t cut = r.find_last_of("\\/");
    std::string leaf = cut == std::string::npos ? r : r.substr(cut + 1);
    for (char& ch : leaf) ch = (char)std::tolower((unsigned char)ch);
    return leaf == "driver 1 pro files";
}
static bool c762_running() { return c653::tools_busy() || c653::prep_busy() || g7.chain; }
static std::string c762_fail_text() {
    const c653::ToolsState ts = c653::tools_state();
    if (ts.phase == c653::TOOLS_FAILED && !ts.fail.empty()) return ts.fail;
    const c653::PrepState ps = c653::prep_state();
    if (!ps.fail.empty()) return ps.fail;
    return ps.status.empty() ? std::string("The build stopped.") : ps.status;
}

static void c762_start_build(LauncherModel* m) {
    g7.stop = S7_BUILD;
    if (c653::prep_busy() || c653::tools_busy()) return;   // already running: just show it
    c653::resume_mark(true);
    g7.built_here = true;
    if (c653::tools_state().phase != c653::TOOLS_READY) {
        g7.chain = true;
        c653::tools_install_async();
    } else {
        g7.chain = false;
        c670_pass_bios(m);
        c653::prep_build_async();
    }
}

// ---- per frame (also with the old guide: only the CHI_C762_FIX parts) ---------------------------------------------------
static void c762_pick_pad(LauncherModel* m) {
    static bool done = false;
    if (done || !c653::c762_fix_on() || !std::getenv("D1P_C762_P1_FRESH")) return;
    if (std::getenv("D1P_C763_P1_CHOSEN")) { done = true; return; }   // C763: the player picked a device here: keep it
    if (m->s.player_src[0] != 1) { done = true; return; }   // a controller is already chosen
    if (g_pad_count <= 0) return;                           // none yet: picked as soon as one is plugged in
    launcher_model_cancel_capture(m);
    launcher_model_set_source(m, 0, 2, g_pads[0].id, g_pads[0].name, g_pads[0].guid);
    launcher_binds_apply_psx_pad_profile(m, 0);
    launcher_binds_refresh(m);
    done = true;
    std::fprintf(stderr, "driver_personal C762: player 1 = controller '%s' (player 1 was never chosen on this PC)\n",
                 g_pads[0].name);
}
static void c762_frame(LauncherModel* m) {
    c653::keep_awake_tick();
    c762_pick_pad(m);
    std::string f;
    while (c653::pop_found(&f)) accept_disc(m, f, -1);
    if (!c762_guide()) return;
    if (!g7.init) {
        g7.init = true;
        const bool any = disc_ok(0) || disc_ok(1) || disc_ok(2);
        g7.stop = any ? S7_DISCS : S7_START;
        if (c762_all_discs() && c653::resume_marked()) {   // a build was closed / the PC restarted: go on by itself
            std::fprintf(stderr, "driver_personal C762: an unfinished build was found: it goes on\n");
            // #296: the start-up check (C711 / Prepare check) may still run: c762_start_build would only show it and
            // the build never went on. Wait for it, then build unless the check found the game ready.
            if (c653::prep_busy() || c653::tools_busy()) g7.resume_wait = true;
            else c762_start_build(m);
        }
    }
    if (g7.resume_wait && !c653::prep_busy() && !c653::tools_busy()) {
        g7.resume_wait = false;
        if (!c762_ready()) {
            std::fprintf(stderr, "driver_personal C762: the start-up check is done: the unfinished build goes on\n");
            c762_start_build(m);
        }
    }
    if (g7.chain && !c653::tools_busy()) {   // tools arrived -> the game + cities
        if (c653::tools_state().phase == c653::TOOLS_READY) {
            if (!c653::prep_busy()) {
                g7.chain = false;
                c670_pass_bios(m);
                c653::prep_build_async();
            }
        } else if (c653::tools_state().phase == c653::TOOLS_FAILED) {
            g7.chain = false;
        }
    }
    // #296: go on by itself only after an interruption (closed, PC restarted), not after a failure: a failed build shows
    // its problem page and waits for 'Try again' (which sets the marker again)
    if (g7.built_here && !g7.close_ok && !g7.chain && c762_failed() && !c762_running() && c653::resume_marked()) {
        c653::resume_mark(false);
        std::fprintf(stderr, "driver_personal C762: the build failed: it does not go on by itself at the next start\n");
    }
    if (c762_ready()) {
        if (c653::resume_marked()) c653::resume_mark(false);
        if (g7.stop == S7_BUILD || (g7.auto_stop && c762_all_discs())) g7.stop = S7_DRIVE;
    }
}
static bool c762_drop(const std::string& path) {
    if (!c762_guide()) return false;
    std::error_code ec;
#if defined(__cpp_char8_t)
    const std::filesystem::path p(std::u8string(path.begin(), path.end()));
#else
    const std::filesystem::path p = std::filesystem::u8path(path);
#endif
    if (!std::filesystem::is_directory(p, ec)) return false;
    c653::scan_async(path);
    g7.stop = S7_DISCS;
    return true;
}

// ---- close while building -------------------------------------------------------------------------------------------
static bool c762_hold_close() {
    if (!c653::active() || !c653::c762_fix_on() || g7.close_ok) return false;
    if (!(c653::prep_busy() || c653::tools_busy())) return false;
    g7.ask_close = true;
    return true;
}
static void c762_close_modal(LauncherModel* m) {
    if (g7.ask_close && !(c653::prep_busy() || c653::tools_busy())) g7.ask_close = false;   // the build ended meanwhile
    if (!g7.ask_close) {
        if (ImGui::IsPopupOpen("##c762close")) {   // close a still-open dialog
            if (ImGui::BeginPopupModal("##c762close")) { ImGui::CloseCurrentPopup(); ImGui::EndPopup(); }
        }
        return;
    }
    ImGui::OpenPopup("##c762close");
    ImGui::SetNextWindowPos(ImVec2(ImGui::GetMainViewport()->Pos.x + ImGui::GetMainViewport()->Size.x * 0.5f,
                                   ImGui::GetMainViewport()->Pos.y + ImGui::GetMainViewport()->Size.y * 0.5f),
                            ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(620, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(28, 24));
    if (ImGui::BeginPopupModal("##c762close", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                                           ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize)) {
        text_wrapped(f_h1, TXT, "Your game is still being built");
        ImGui::Dummy(ImVec2(0, 6));
        text_wrapped(f_body, IM_COL32(215, 215, 215, 255),
                     "If you close now, the part that is being built stops. Everything already finished is kept, and "
                     "the build goes on from there the next time you start Driver 1 Pro.");
        ImGui::Dummy(ImVec2(0, 14));
        if (g.focus_req || ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        if (button("c7keep", "Keep building", ImVec2(260, 56), K_PRIMARY, f_h2, 23.0f)) {
            g7.ask_close = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine(0, 16);
        if (button("c7close", "Close anyway", ImVec2(260, 56), K_SECONDARY)) {
            g7.ask_close = false;
            g7.close_ok = true;
            ImGui::CloseCurrentPopup();
            m->action = LNG_ACTION_QUIT;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) {
            g7.ask_close = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

// ---- drawing pieces ----------------------------------------------------------------------------------------------------
static const char* const kStopNames[4] = {"Start", "Discs", "Build", "Drive"};
static int c762_reachable() {
    if (c762_ready()) return S7_DRIVE;
    if (c762_all_discs() || c762_running()) return S7_BUILD;
    return S7_DISCS;
}
static void c762_route(ImDrawList* dl, ImVec2 o, float W) {
    const float x0 = o.x + 640, x1 = o.x + W - 70, y = o.y + 40;
    const float step = (x1 - x0) / 3.0f;
    for (int i = 0; i < 3; ++i) {   // road segments (dashed yellow = travelled)
        const float a = x0 + i * step + 16, b = x0 + (i + 1) * step - 16;
        const bool done = i < g7.stop;
        dl->AddRectFilled(ImVec2(a, y - 4), ImVec2(b, y + 4), IM_COL32(40, 40, 40, 255), 2.0f);
        for (float x = a + 4; x < b - 8; x += 18)
            dl->AddRectFilled(ImVec2(x, y - 1.5f), ImVec2(std::min(x + 10, b - 4), y + 1.5f),
                              done ? YEL : IM_COL32(90, 90, 90, 255));
    }
    const int reach = c762_reachable();
    for (int i = 0; i < 4; ++i) {
        const ImVec2 c(x0 + i * step, y);
        const bool cur = i == g7.stop, done = i < g7.stop;
        ImGui::SetCursorScreenPos(ImVec2(c.x - 34, c.y - 18));
        ImGui::PushID(700 + i);
        const bool can = i <= reach && !(i < S7_BUILD && c762_running() && false);
        if (ImGui::InvisibleButton("##stop", ImVec2(68, 60), can ? ImGuiButtonFlags_EnableNav : 0) && can && i != g7.stop) {
            g7.stop = i;
            g7.auto_stop = false;
        }
        const bool hov = ImGui::IsItemHovered() && can;
        ImGui::PopID();
        if (done) mark(dl, c, 13, M_OK);
        else {
            dl->AddCircleFilled(c, 13, cur ? YEL : IM_COL32(52, 52, 52, 255), 28);
            if (hov) dl->AddCircle(c, 15, YEL_HI, 28, 2.0f);
            char n[4];
            std::snprintf(n, sizeof(n), "%d", i + 1);
            const ImVec2 ns = text_size(f_bold, 17.0f, n);
            text_at(dl, f_bold, 17.0f, ImVec2(c.x - ns.x * 0.5f, c.y - ns.y * 0.5f), cur ? BLACK : TXT, n);
        }
        const ImVec2 ls = text_size(cur ? f_bold : f_body, 15.5f, kStopNames[i]);
        text_at(dl, cur ? f_bold : f_body, 15.5f, ImVec2(c.x - ls.x * 0.5f, c.y + 18), cur ? YEL : (done ? TXT : MUTED),
                kStopNames[i]);
    }
}
static void c762_header(ImVec2 o, float W) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    title_lockup(dl, add(o, ImVec2(46, 10)), 70.0f);
    const ImVec2 ts = text_size(f_title, 70.0f, "DRIVER");
    const ImVec2 tag = add(o, ImVec2(46 + ts.x + 34, 30));
    const ImVec2 tg = text_size(f_h2, 23.0f, "1 PRO");
    dl->AddRectFilled(tag, add(tag, ImVec2(tg.x + 20, tg.y + 10)), YEL, 3.0f);
    text_at(dl, f_h2, 23.0f, add(tag, ImVec2(10, 5)), BLACK, "1 PRO");
    c762_route(dl, o, W);
    stripes(dl, add(o, ImVec2(0, 96)), add(o, ImVec2(W, 104)), 12.0f);
}
static void c762_title(ImVec2 o, const char* h, const char* sub, ImU32 sub_col = IM_COL32(205, 205, 205, 255)) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    text_at(dl, f_h1, 34.0f, add(o, ImVec2(46, 118)), TXT, h);
    if (sub && sub[0]) text_at(dl, f_body, 17.0f, add(o, ImVec2(46, 160)), sub_col, sub, 1180);
}
// a drawn disc with its label (own drawing: no game art)
static void c762_disc(ImDrawList* dl, ImVec2 c, float r, int slot, bool lit) {
    const ImU32 face = slot == 0 ? IM_COL32(214, 172, 40, 255) : IM_COL32(150, 162, 178, 255);
    const int a = lit ? 255 : 90;
    dl->AddCircleFilled(c, r, IM_COL32(210, 210, 210, a), 48);
    dl->AddCircleFilled(c, r * 0.94f, (face & 0x00FFFFFF) | ((ImU32)a << 24), 48);
    dl->AddCircle(c, r * 0.7f, IM_COL32(0, 0, 0, a / 5), 48, 2.0f);
    dl->AddCircleFilled(c, r * 0.28f, IM_COL32(185, 185, 185, a), 32);
    dl->AddCircleFilled(c, r * 0.11f, IM_COL32(12, 12, 12, 255), 20);
    const char* lab = slot == 0 ? "DRIVER" : "DRIVER 2";
    const ImVec2 ls = text_size(f_bold, 12.5f, lab);
    text_at(dl, f_bold, 12.5f, ImVec2(c.x - ls.x * 0.5f, c.y - r * 0.62f), IM_COL32(30, 22, 0, a), lab);
    const C653DiscProfile* p = prof_of_slot(slot);
    if (p) {
        std::string s = p->serial;
        const ImVec2 ss = text_size(f_small, 11.0f, s.c_str());
        text_at(dl, f_small, 11.0f, ImVec2(c.x - ss.x * 0.5f, c.y + r * 0.42f), IM_COL32(30, 22, 0, a), s.c_str());
    }
}
static std::string c762_where(const std::string& path) {   // "Driver.cue, in Downloads"
    if (path.empty()) return std::string();
    const size_t k = path.find_last_of("/\\");
    const std::string file = k == std::string::npos ? path : path.substr(k + 1);
    std::string dir = k == std::string::npos ? std::string() : path.substr(0, k);
    const size_t j = dir.find_last_of("/\\");
    if (j != std::string::npos) dir = dir.substr(j + 1);
    return dir.empty() ? file : file + ", in " + dir;
}
static const char* c762_disc_name(int s) {
    return s == 0 ? "Driver" : s == 1 ? "Driver 2, disc 1" : "Driver 2, disc 2";
}
static void c762_row_mark(ImDrawList* dl, ImVec2 c, float r, int st) {   // st: 0 empty, 1 ok, 2 working, 3 warn
    if (st == 1) mark(dl, c, r, M_OK);
    else if (st == 3) mark(dl, c, r, M_WARN);
    else if (st == 2) {
        dl->AddCircle(c, r, IM_COL32(70, 70, 70, 255), 24, 2.0f);
        const float a0 = (float)ImGui::GetTime() * 5.0f;
        dl->PathArcTo(c, r, a0, a0 + 4.0f, 20);
        dl->PathStroke(YEL, 0, 3.0f);
    } else dl->AddCircle(c, r, IM_COL32(100, 100, 100, 255), 24, 2.0f);
}
static void c762_footer_nav(ImVec2 o, float W, float H) {
    (void)W;
    ImGui::SetCursorScreenPos(add(o, ImVec2(40, H - 96)));
    if (g7.stop > S7_START && !(g7.stop == S7_BUILD && c762_running()) && g7.stop != S7_DRIVE)
        if (button("c7back", "< Back", ImVec2(140, 50), K_GHOST)) { g7.stop -= 1; g7.auto_stop = false; }
}

// ---- 1 Start -----------------------------------------------------------------------------------------------------------
static void c762_page_start(LauncherModel* m, ImVec2 o, float W) {
    (void)m;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    c762_title(o, "Let's get you on the road", "Three things to do, and only once.");
    struct Row { const char* h; const char* d; };
    static const Row rows[3] = {
        {"Add your discs", "Copies (disc images) of your own Driver disc and both Driver 2 discs. Each one is checked."},
        {"Wait while it builds", "Your PC builds the game from your discs on its own, once (about an hour). You can pause "
                                 "it, or close it and go on later."},
        {"Press PLAY", "From then on the game starts straight away."}};
    const float lw = 560;
    for (int i = 0; i < 3; ++i) {
        const ImVec2 a = add(o, ImVec2(46, 200 + i * 86.0f));
        panel_box(dl, a, add(a, ImVec2(lw, 74)));
        dl->AddRectFilled(add(a, ImVec2(12, 12)), add(a, ImVec2(62, 62)), YEL, 4.0f);
        char n[4];
        std::snprintf(n, sizeof(n), "%d", i + 1);
        const ImVec2 ns = text_size(f_h1, 34.0f, n);
        text_at(dl, f_h1, 34.0f, add(a, ImVec2(37 - ns.x * 0.5f, 37 - ns.y * 0.5f)), BLACK, n);
        text_at(dl, f_h2, 23.0f, add(a, ImVec2(80, 10)), YEL, rows[i].h);
        text_at(dl, f_small, 14.5f, add(a, ImVec2(80, 40)), IM_COL32(205, 205, 205, 255), rows[i].d, lw - 96);
    }
    // your PC
    const c653::PcFacts pc = c653::pc_facts();
    const ImVec2 a = add(o, ImVec2(640, 200)), b = add(o, ImVec2(W - 46, 446));
    panel_box(dl, a, b);
    text_at(dl, f_h2, 23.0f, add(a, ImVec2(22, 16)), YEL, "Your PC");
    text_at(dl, f_small, 14.5f, add(a, ImVec2(22 + text_size(f_h2, 23.0f, "Your PC").x + 12, 22)), MUTED, "checked just now");
    const bool tools = c653::tools_state().phase == c653::TOOLS_READY;
    char free_t[96];
    const bool room = pc.free_gb < 0 || pc.free_gb >= 5.0;
    if (pc.free_gb < 0) std::snprintf(free_t, sizeof(free_t), "could not be checked");
    else std::snprintf(free_t, sizeof(free_t), room ? "%.0f GB free on %s, about 5 GB needed"
                                                    : "only %.1f GB free on %s, about 5 GB needed", pc.free_gb, pc.drive.c_str());
    struct Fact { const char* k; std::string v; int st; };
    const Fact facts[4] = {
        {"Windows", pc.windows, 1},
        {"Free space", free_t, room ? 1 : 3},
        {"Internet", tools ? "not needed any more (the tools are here)" : "needed once, for about 290 MB of free tools", 1},
        {"Graphics", pc.vulkan ? "Vulkan works on this PC" : "OpenGL will be used (no Vulkan found)", 1}};
    for (int i = 0; i < 4; ++i) {
        const ImVec2 p = add(a, ImVec2(22, 62 + i * 38.0f));
        c762_row_mark(dl, add(p, ImVec2(10, 11)), 10, facts[i].st);
        text_at(dl, f_bold, 16.0f, add(p, ImVec2(32, 1)), TXT, facts[i].k);
        text_at(dl, f_small, 14.5f, add(p, ImVec2(150, 3)), IM_COL32(205, 205, 205, 255), facts[i].v.c_str(),
                (b.x - a.x) - 190);
    }
    text_at(dl, f_small, 14.5f, add(a, ImVec2(22, 222)), room ? GOOD : WARN,
            room ? "All good. You don't have to install anything else." : "Free up some space before the build.");
    ImGui::SetCursorScreenPos(add(o, ImVec2(46, 490)));
    focus_here();
    if (button("c7start", "Start", ImVec2(300, 66), K_PRIMARY, f_h2, 26.0f)) { g7.stop = S7_DISCS; g7.auto_stop = false; }
    text_at(dl, f_small, 14.5f, add(o, ImVec2(370, 500)), MUTED,
            "Only your own discs are used.\nNo game files are included or downloaded.");
}

// ---- 2 Discs -----------------------------------------------------------------------------------------------------------
static int c762_bad_slot() {
    for (int s = 0; s < 3; ++s)
        if (g.tried[s].state == c653::DISC_BAD || g.tried[s].state == c653::DISC_MISSING || g.chk[s].state == c653::DISC_BAD ||
            g.chk[s].state == c653::DISC_MISSING)
            return s;
    return -1;
}
static const c653::DiscCheck& c762_shown(int s) {
    return g.tried[s].state != c653::DISC_EMPTY ? g.tried[s] : g.chk[s];
}
static void c762_page_discs(LauncherModel* m, ImVec2 o, float W, float H) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    int ok = 0;
    for (int s = 0; s < 3; ++s) ok += disc_ok(s) ? 1 : 0;
    const int bad = c762_bad_slot();
    std::string head, sub;
    if (ok == 3) {
        head = "All three discs are right";
        sub = "Each one was checked: right game, right version, complete copy.";
    } else if (bad >= 0) {
        head = ok == 2 ? "Two are right, one is not" : ok == 1 ? "One is right, one is not" : "That disc does not work here";
        sub = std::string(c762_disc_name(bad)) + ": " + c762_shown(bad).headline + ". Nothing was changed on your PC.";
    } else if (ok == 0) {
        head = "Add your discs";
        sub = "Drop your disc copies anywhere on this window: files or a whole folder, in any order. We sort out which is which.";
    } else {
        head = ok == 2 ? "One more disc to go" : "Two more discs to go";
        sub.clear();
        for (int s = 0; s < 3; ++s)
            if (!disc_ok(s)) sub += std::string(sub.empty() ? "" : " and ") + c762_disc_name(s);
        sub += ok == 2 ? " is still missing. The other two are right." : " are still missing.";
    }
    c762_title(o, head.c_str(), sub.c_str(), bad >= 0 && ok < 3 ? IM_COL32(255, 120, 110, 255) : IM_COL32(205, 205, 205, 255));
    // three disc cards
    const float cw = (W - 92 - 32) / 3.0f, ch = 150, y0 = 196;
    for (int s = 0; s < 3; ++s) {
        const ImVec2 a = add(o, ImVec2(46 + s * (cw + 16), y0)), b = add(a, ImVec2(cw, ch));
        const c653::DiscCheck& c = c762_shown(s);
        const bool okd = disc_ok(s) && g.tried[s].state == c653::DISC_EMPTY;
        const bool badd = c.state == c653::DISC_BAD || c.state == c653::DISC_MISSING;
        dl->AddRectFilled(a, b, PANEL, 6.0f);
        dl->AddRect(a, b, IM_COL32(60, 60, 60, 255), 6.0f);
        if (okd || badd) dl->AddRectFilled(a, ImVec2(b.x, a.y + 4), okd ? GOOD : BAD, 6.0f, ImDrawFlags_RoundCornersTop);
        c762_disc(dl, add(a, ImVec2(62, 66)), 46, s, okd || badd);
        const float tx = a.x + 124;
        text_at(dl, f_h2, 21.0f, ImVec2(tx, a.y + 16), TXT, c762_disc_name(s));
        const C653DiscProfile* p = prof_of_slot(s);
        std::string ser = std::string("USA, ") + (p ? p->serial : "");
        text_at(dl, f_small, 14.0f, ImVec2(tx, a.y + 44), MUTED, ser.c_str());
        const float vw = b.x - tx - 14;
        if (okd) {
            mark(dl, ImVec2(tx + 9, a.y + 82), 9, M_OK);
            text_at(dl, f_small, 14.5f, ImVec2(tx + 24, a.y + 73), GOOD, "Right disc,\ncomplete copy", vw - 24);
        } else if (badd) {
            mark(dl, ImVec2(tx + 9, a.y + 82), 9, M_BAD);
            text_at(dl, f_small, 14.5f, ImVec2(tx + 24, a.y + 73), IM_COL32(255, 120, 110, 255), c.headline.c_str(), vw - 24);
        } else {
            dl->AddCircle(ImVec2(tx + 9, a.y + 82), 8, IM_COL32(110, 110, 110, 255), 20, 2.0f);
            text_at(dl, f_small, 14.5f, ImVec2(tx + 24, a.y + 73), MUTED, "not added yet");
        }
        const std::string wh = c762_where(c.path.empty() ? g.slot[s] : c.path);
        if (!wh.empty()) {
            dl->PushClipRect(ImVec2(a.x + 10, b.y - 26), ImVec2(b.x - 10, b.y), true);
            text_at(dl, f_small, 13.0f, ImVec2(a.x + 14, b.y - 24), MUTED, (wh + (badd ? ", not used" : "")).c_str());
            dl->PopClipRect();
        }
    }
    float y = y0 + ch + 16;
    if (bad >= 0 && ok < 3) {   // what you need instead
        const c653::DiscCheck& c = c762_shown(bad);
        const ImVec2 a = add(o, ImVec2(46, y)), b = add(o, ImVec2(W - 46, y + 112));
        panel_box(dl, a, b, BAD);
        text_at(dl, f_bold, 17.0f, add(a, ImVec2(22, 12)), IM_COL32(255, 140, 120, 255), "What you need instead");
        text_at(dl, f_small, 14.5f, add(a, ImVec2(22, 38)), IM_COL32(215, 215, 215, 255), c.detail.c_str(), (b.x - a.x) - 360);
        ImGui::SetCursorScreenPos(ImVec2(b.x - 316, a.y + 14));
        if (button("c7another", "Add another copy...", ImVec2(296, 40), K_SECONDARY)) pick_disc(m, bad);
        ImGui::SetCursorScreenPos(ImVec2(b.x - 316, a.y + 62));
        if (button("c7where2", "Where is the number on my disc?", ImVec2(296, 36), K_GHOST)) g7.popup = 2;
        y += 112 + 14;
    }
    if (ok < 3) {   // the drop zone with its two buttons
        const ImVec2 a = add(o, ImVec2(46, y)), b = add(o, ImVec2(W - 46, y + 126));
        dl->AddRectFilled(a, b, IM_COL32(242, 194, 0, 14), 6.0f);
        const ImU32 dc = IM_COL32(170, 140, 30, 255);
        for (float x = a.x; x < b.x; x += 16) {
            dl->AddLine(ImVec2(x, a.y), ImVec2(std::min(x + 8, b.x), a.y), dc, 2.0f);
            dl->AddLine(ImVec2(x, b.y), ImVec2(std::min(x + 8, b.x), b.y), dc, 2.0f);
        }
        for (float yy = a.y; yy < b.y; yy += 16) {
            dl->AddLine(ImVec2(a.x, yy), ImVec2(a.x, std::min(yy + 8, b.y)), dc, 2.0f);
            dl->AddLine(ImVec2(b.x, yy), ImVec2(b.x, std::min(yy + 8, b.y)), dc, 2.0f);
        }
        const char* t = "Drop your disc files or a whole folder here";
        const ImVec2 ts = text_size(f_bold, 17.0f, t);
        text_at(dl, f_bold, 17.0f, ImVec2(a.x + (b.x - a.x - ts.x) * 0.5f, a.y + 12), TXT, t);
        const float bw = 330, gap = 24, bx = a.x + (b.x - a.x - 2 * bw - gap) * 0.5f;
        ImGui::SetCursorScreenPos(ImVec2(bx, a.y + 44));
        focus_here();
        if (button("c7choose", "Choose files...", ImVec2(bw, 44), K_SECONDARY)) pick_disc(m, -1);
        ImGui::SameLine(0, gap);
        const c653::ScanState sc = c653::scan_state();
        if (button("c7look", sc.running ? "Looking..." : "Look on this PC", ImVec2(bw, 44), K_SECONDARY) && !sc.running)
            c653::scan_async();
        text_at(dl, f_small, 13.5f, ImVec2(bx + (bw - text_size(f_small, 13.5f, ".cue + .bin copies (BIN/CUE)").x) * 0.5f, a.y + 96),
                MUTED, ".cue + .bin copies (BIN/CUE)");
        char st[160];
        if (sc.running) std::snprintf(st, sizeof(st), "looking ... %d files so far", sc.files);
        else if (sc.done) std::snprintf(st, sizeof(st), sc.found ? "found %d disc%s on this PC" : "no copies found there (%d files looked at)",
                                        sc.found ? sc.found : sc.files, sc.found == 1 ? "" : "s");
        else std::snprintf(st, sizeof(st), "Downloads, Desktop, Documents, USB drives");
        const ImVec2 ss = text_size(f_small, 13.5f, st);
        text_at(dl, f_small, 13.5f, ImVec2(bx + bw + gap + (bw - ss.x) * 0.5f, a.y + 96), sc.done && !sc.found ? WARN : MUTED, st);
        y += 126 + 12;
    } else {   // all right: build
        ImGui::SetCursorScreenPos(add(o, ImVec2(46, y + 10)));
        focus_here();
        if (button("c7build", "Build my game", ImVec2(330, 76), K_PRIMARY, f_h1, 30.0f)) c762_start_build(m);
        text_at(dl, f_body, 16.0f, add(o, ImVec2(400, y + 20)), IM_COL32(215, 215, 215, 255),
                "No more clicks needed. You can keep using your PC.\nIt can be paused, and it goes on where it stopped, "
                "even after a restart.");
        y += 100;
    }
    if (!g.note.empty() && ok < 3 && bad < 0) text_at(dl, f_small, 14.5f, add(o, ImVec2(46, y)), MUTED, g.note.c_str(), W - 92);
    // help links (bottom)
    ImGui::SetCursorScreenPos(add(o, ImVec2(220, H - 92)));
    if (button("c7rip", "I only have the discs, not copies", ImVec2(330, 44), K_GHOST)) g7.popup = 1;
    ImGui::SameLine(0, 12);
    if (button("c7where", "Where is the number on my disc?", ImVec2(330, 44), K_GHOST)) g7.popup = 2;
    if (ok < 3) {
        ImGui::SameLine(0, 12);
        button("c7next", "Next", ImVec2(150, 50), K_PRIMARY, f_h2, 23.0f, nullptr, true);   // greyed until all three are right
    }
}
static void c762_popups() {
    if (!g7.popup) return;
    ImGui::OpenPopup("##c762help");
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.5f, vp->Pos.y + vp->Size.y * 0.5f), ImGuiCond_Always,
                            ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(760, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(28, 22));
    if (ImGui::BeginPopupModal("##c762help", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                                          ImGuiWindowFlags_NoMove | ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 700);
        if (g7.popup == 1) {
            text_wrapped(f_h2, YEL, "Making copies of your own discs");
            ImGui::Spacing();
            rip_hint(1);
        } else {
            text_wrapped(f_h2, YEL, "Where is the number on my disc?");
            ImGui::Spacing();
            text_wrapped(f_body, TXT, "It is printed on the disc itself, near the centre ring, and on the spine of the case.");
            ImGui::Spacing();
            kv("Driver", "SLUS-00842", 220);
            kv("Driver 2, disc 1", "SLUS-01161", 220);
            kv("Driver 2, disc 2", "SLUS-01318", 220);
            ImGui::Spacing();
            text_wrapped(f_small, MUTED, "These are the American (USA) discs. European discs (SLES-...) and Japanese discs "
                                         "(SLPS-...) hold different files and do not work here.");
        }
        ImGui::PopTextWrapPos();
        ImGui::Dummy(ImVec2(0, 10));
        if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
        if (button("c7pclose", "Close", ImVec2(180, 48), K_PRIMARY, f_h2, 23.0f) ||
            ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) {
            g7.popup = 0;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

// ---- 3 Build -----------------------------------------------------------------------------------------------------------
struct CityRow { const char* name; const char* prefix; };
static const CityRow kCities[4] = {{"Chicago", "Chicago"}, {"Havana", "Havana"}, {"Las Vegas", "Las Vegas"},
                                   {"Rio de Janeiro", "Rio"}};
static std::string c762_now(const c653::PrepState& ps) {
    const c653::ToolsState ts = c653::tools_state();
    if (c653::tools_busy() || g7.chain) return "getting the free tools";
    if (!c653::prep_busy()) return std::string();
    if (ps.step_i > 0 && ps.step_i < ps.step_n) {   // the game build: 'Compiling the game (about ...)' -> its first words
        std::string s = ps.status;
        const size_t k = s.find(" (");
        if (k != std::string::npos) s = s.substr(0, k);
        if (!s.empty()) s[0] = (char)std::tolower((unsigned char)s[0]);
        return s;
    }
    const size_t k = ps.status.find(": ", ps.status.find("part "));
    if (ps.status.find("part ") != std::string::npos && k != std::string::npos) {
        std::string s = ps.status.substr(k + 2);
        const size_t c = s.find(", ");
        return c == std::string::npos ? s : s.substr(0, c);
    }
    if (ps.status.find("cars") != std::string::npos) return "the Driver 2 cars";
    if (ps.status.find("Los Angeles") != std::string::npos) return "Los Angeles by day";
    if (ps.status.find("Installing") != std::string::npos) return "putting it all in place";
    (void)ts;
    return "the Driver 2 cities";
}
static void c762_segments(ImDrawList* dl, ImVec2 a, float w, const c653::PrepState& ps, int cur) {
    const int n = ps.parts.empty() ? 16 : (int)ps.parts.size();
    const float gap = 4, sw = (w - gap * (n - 1)) / n;
    for (int i = 0; i < n; ++i) {
        const bool done = i < (int)ps.part_done.size() && ps.part_done[i];
        const ImU32 c = done ? GOOD : i == cur ? YEL : IM_COL32(52, 52, 52, 255);
        dl->AddRectFilled(ImVec2(a.x + i * (sw + gap), a.y), ImVec2(a.x + i * (sw + gap) + sw, a.y + 10), c, 2.0f);
    }
}
static int c762_parts_done(const c653::PrepState& ps) {
    int k = 0;
    for (char d : ps.part_done) k += d ? 1 : 0;
    return k;
}
static void c762_copy_report() {
    const c653::PcFacts pc = c653::pc_facts();
    const c653::PrepState ps = c653::prep_state();
    std::string r = "Driver 1 Pro setup report\n";
    r += "Windows: " + pc.windows + "\n";
    r += "Step: " + (ps.status.empty() ? std::string("-") : ps.status) + "\n";
    r += "Problem: " + c762_fail_text() + "\n";
    r += "Last line: " + (ps.last_line.empty() ? c653::tools_state().last_line : ps.last_line) + "\n";
    // no names / paths: the install folder and the user folder are replaced
    auto scrub = [&](std::string s, const std::string& what, const char* by) {
        if (what.size() < 3) return s;
        for (size_t k; (k = s.find(what)) != std::string::npos;) s.replace(k, what.size(), by);
        return s;
    };
    r = scrub(r, c653::cfg().install_root, "ROOT");
    if (const char* up = std::getenv("USERPROFILE")) r = scrub(r, up, "USER");
    if (const char* un = std::getenv("USERNAME")) r = scrub(r, un, "USER");
    ImGui::SetClipboardText(r.c_str());
    g7.copied = "Copied. Paste it into your message on the Driver 1 Pro page.";
    g7.copied_t = ImGui::GetTime();
}
static void c762_page_problem(LauncherModel* m, ImVec2 o, float W) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const std::string fail = c762_fail_text();
    const bool disk = fail.rfind("The disk is full", 0) == 0;
    const bool net = !disk && fail.find("internet") != std::string::npos;
    c762_title(o, disk ? "The disk is full" : net ? "No internet connection" : "The build stopped", fail.c_str(),
               IM_COL32(215, 215, 215, 255));
    const ImVec2 a = add(o, ImVec2(46, 236)), b = add(o, ImVec2(760, 440));
    panel_box(dl, a, b, YEL);
    text_at(dl, f_bold, 18.0f, add(a, ImVec2(24, 14)), YEL, "What to do");
    const char* s1 = disk ? "1.  Free up some space on that drive (empty the Recycle Bin, for example)."
                   : net ? "1.  Check that this PC is online (the free tools come from python.org and GitHub)."
                         : "1.  Press 'Try again'. Most stops go away on the second try.";
    const char* s2 = disk || net ? "2.  Press 'Try again'. It goes on where it stopped."
                                 : "2.  If it stops again: press 'Copy report' and ask on the Driver 1 Pro page.";
    text_at(dl, f_body, 16.5f, add(a, ImVec2(24, 48)), TXT, s1, b.x - a.x - 48);
    text_at(dl, f_body, 16.5f, add(a, ImVec2(24, 100)), TXT, s2, b.x - a.x - 48);
    ImGui::SetCursorScreenPos(add(a, ImVec2(24, 146)));
    focus_here();
    if (button("c7retry", "Try again", ImVec2(250, 50), K_PRIMARY, f_h2, 23.0f)) c762_start_build(m);
    const ImVec2 ha = add(o, ImVec2(790, 236)), hb = add(o, ImVec2(W - 46, 440));
    panel_box(dl, ha, hb);
    text_at(dl, f_bold, 18.0f, add(ha, ImVec2(22, 14)), YEL, "Need help?");
    text_at(dl, f_small, 14.5f, add(ha, ImVec2(22, 44)), IM_COL32(205, 205, 205, 255),
            "The report says what happened. It holds no names, no folder paths and no game data.", hb.x - ha.x - 44);
    ImGui::SetCursorScreenPos(add(ha, ImVec2(22, 100)));
    if (button("c7report", "Copy report", ImVec2(hb.x - ha.x - 44, 44), K_SECONDARY)) c762_copy_report();
    if (!g7.copied.empty() && ImGui::GetTime() - g7.copied_t < 6.0)
        text_at(dl, f_small, 13.5f, add(ha, ImVec2(22, 154)), GOOD, g7.copied.c_str(), hb.x - ha.x - 44);
    const c653::PrepState ps = c653::prep_state();
    if (!ps.parts.empty()) {
        char t[64];
        std::snprintf(t, sizeof(t), "Already done: %d of %d", c762_parts_done(ps), (int)ps.parts.size());
        text_at(dl, f_bold, 16.0f, add(o, ImVec2(46, 470)), GOOD, t);
        c762_segments(dl, add(o, ImVec2(46, 500)), W - 92, ps, -1);
    }
}
static void c762_page_build(LauncherModel* m, ImVec2 o, float W) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (c762_failed() && !c762_running()) { c762_page_problem(m, o, W); return; }
    const c653::PrepState ps = c653::prep_state();
    const c653::ToolsState ts = c653::tools_state();
    const bool running = c762_running();
    const std::string now = c762_now(ps);
    const std::string sub = running ? (ps.paused ? "Paused. Press 'Go on' when you like." : "Now: " + now + ". You don't have to do anything.")
                                    : "Not running right now. It goes on where it stopped.";
    c762_title(o, "Building your game", sub.c_str());
    // left card: progress
    const ImVec2 a = add(o, ImVec2(46, 196)), b = add(o, ImVec2(800, 470));
    panel_box(dl, a, b);
    const float frac = c653::tools_busy() || g7.chain ? ts.frac * 0.05f : ps.frac;
    char pct[16];
    std::snprintf(pct, sizeof(pct), "%d%%", (int)(frac * 100.0f));
    text_sheared(dl, f_title, 64.0f, add(a, ImVec2(26, 10)), YEL, pct, 0.12f);
    const float px = a.x + 46 + text_size(f_title, 64.0f, pct).x;
    const int n = (int)ps.parts.size(), done = c762_parts_done(ps);
    char l1[96], l2[160];
    if (n > 0) std::snprintf(l1, sizeof(l1), "part %d of %d", std::min(n, done + 1), n);
    else std::snprintf(l1, sizeof(l1), "%s", c653::tools_busy() || g7.chain ? "the free tools" : "your game");
    const double el = ps.started > 0 && c653::prep_busy() ? c653::now_s() - ps.started - ps.paused_total -
                                                                (ps.paused ? c653::now_s() - ps.paused_at : 0.0)
                                                          : 0.0;
    const int mins = (int)(el / 60.0);
    std::string left;
    if (ps.cities_t0 > 0 && ps.frac > ps.cities_f0 + 0.02f && !ps.paused) {
        const double t = c653::now_s() - ps.cities_t0;
        const double rate = (ps.frac - ps.cities_f0) / std::max(1.0, t);
        const int rest = (int)((1.0 - ps.frac) / std::max(1e-6, rate) / 60.0 + 0.5);
        left = rest <= 1 ? ", almost done" : ", about " + std::to_string(rest) + " minutes left on this PC";
    } else if (running && !ps.paused) {
        left = ", working out the time left";
    }
    if (c653::prep_busy()) std::snprintf(l2, sizeof(l2), "running for %d minute%s%s", mins, mins == 1 ? "" : "s", left.c_str());
    else std::snprintf(l2, sizeof(l2), "%s", running ? "getting ready" : "");
    text_at(dl, f_bold, 18.0f, ImVec2(px, a.y + 22), TXT, l1);
    text_at(dl, f_small, 14.5f, ImVec2(px, a.y + 48), MUTED, l2, b.x - px - 20);
    progress(dl, add(a, ImVec2(26, 100)), ImVec2(b.x - a.x - 52, 16), frac, running && !ps.paused);
    c762_segments(dl, add(a, ImVec2(26, 126)), b.x - a.x - 52, ps, running ? done : -1);
    text_at(dl, f_small, 14.5f, add(a, ImVec2(26, 148)), IM_COL32(200, 200, 200, 255),
            "Finished parts are kept. If the PC sleeps or restarts, or you close this window, it goes on from here.",
            b.x - a.x - 52);
    ImGui::SetCursorScreenPos(add(a, ImVec2(26, 196)));
    focus_here();
    if (running) {
        const float bw = (b.x - a.x - 52 - 2 * 14) / 3.0f;
        if (button("c7pause", ps.paused ? "Go on" : "Pause", ImVec2(bw, 48), ps.paused ? K_PRIMARY : K_SECONDARY))
            c653::prep_pause(!ps.paused);
        ImGui::SameLine(0, 14);
        if (button("c7slow", ps.slow ? "Normal speed" : "Slower, quieter PC", ImVec2(bw, 48), K_SECONDARY))
            c653::prep_slow(!ps.slow);
        ImGui::SameLine(0, 14);
        if (button("c7later", "Close, go on later", ImVec2(bw, 48), K_SECONDARY)) {
            g7.close_ok = true;   // explicit: no question
            m->action = LNG_ACTION_QUIT;
        }
    } else if (!c762_ready()) {
        if (button("c7goon", "Build my game", ImVec2(300, 52), K_PRIMARY, f_h2, 23.0f)) c762_start_build(m);
    }
    ImGui::SetCursorScreenPos(add(o, ImVec2(46, 482)));
    toggle("c7det", "Show details", &g7.details);
    if (g7.details) {
        const std::string ln = c653::tools_busy() || g7.chain ? ts.status + "  |  " + ts.last_line : ps.status + "  |  " + ps.last_line;
        text_at(dl, f_small, 13.5f, add(o, ImVec2(46, 520)), MUTED, ln.c_str(), 740);
    } else {
        text_at(dl, f_bold, 17.0f, add(o, ImVec2(46, 524)), YEL, "While you wait");
        const char* tips[] = {
            "Driver 1 Pro plays the original Driver from your own disc: Miami, San Francisco, Los Angeles and New York.",
            "Chicago, Havana, Las Vegas and Rio are being built right now from your two Driver 2 discs.",
            "After the build, the main screen has Mods (cheats and extras), Settings (picture, sound, controls) and PLAY.",
            c762_in_files_folder()
                ? "Your saves and settings stay inside the 'Driver 1 Pro files' folder: keep it when you update."
                : "Your saves and settings stay in this Driver 1 Pro folder: keep it when you update."};
        const int k = (int)(ImGui::GetTime() / 9.0) % 4;
        text_at(dl, f_small, 14.5f, add(o, ImVec2(46, 552)), IM_COL32(205, 205, 205, 255), tips[k], 740);
    }
    // right: checklist
    const ImVec2 ra = add(o, ImVec2(826, 196)), rb = add(o, ImVec2(W - 46, 560));
    panel_box(dl, ra, rb);
    const bool tools_ok = ts.phase == c653::TOOLS_READY, tools_now = c653::tools_busy() || g7.chain;
    const bool cities_phase = ps.step_n > 0 && ps.step_i == ps.step_n;
    const bool game_ok = c762_ready() || cities_phase || (!c653::game_exe().empty() && !c653::prep_busy() && tools_ok);
    const bool game_now = c653::prep_busy() && !cities_phase;
    const std::string cur_part = n > 0 && done < n ? ps.parts[done] : std::string();
    struct Item { std::string name, note; int st; };
    std::vector<Item> items;
    items.push_back({"Tools", tools_ok ? "ready" : tools_now ? "getting them" : "free, 290 MB", tools_ok ? 1 : tools_now ? 2 : 0});
    items.push_back({"Game", game_ok ? "from your Driver disc" : game_now ? "building" : "from your Driver disc",
                     game_ok ? 1 : game_now ? 2 : 0});
    for (const CityRow& c : kCities) {
        int tot = 0, dn = 0;
        for (size_t i = 0; i < ps.parts.size(); ++i)
            if (ps.parts[i].rfind(c.prefix, 0) == 0) { ++tot; dn += ps.part_done[i] ? 1 : 0; }
        const bool here = !cur_part.empty() && cur_part.rfind(c.prefix, 0) == 0 && c653::prep_busy();
        int st = (c762_ready() || (tot > 0 && dn == tot)) ? 1 : here ? 2 : 0;
        std::string note = st == 1 ? "ready" : tot ? std::to_string(dn) + " of " + std::to_string(tot) + " parts" : "";
        if (here) {
            const size_t by = cur_part.find(" by ");
            note = by != std::string::npos ? cur_part.substr(by + 1) : "building";
        }
        items.push_back({c.name, note, st});
    }
    const bool rest_now = c653::prep_busy() && cities_phase && n > 0 && done >= n;
    items.push_back({"Cars, music, skies", c762_ready() ? "ready" : rest_now ? "building" : "", c762_ready() ? 1 : rest_now ? 2 : 0});
    for (size_t i = 0; i < items.size(); ++i) {
        const ImVec2 p = add(ra, ImVec2(22, 22 + i * 40.0f));
        c762_row_mark(dl, add(p, ImVec2(10, 11)), 10, items[i].st);
        text_at(dl, items[i].st == 2 ? f_bold : f_body, 16.5f, add(p, ImVec2(32, 1)), items[i].st == 2 ? YEL : TXT,
                items[i].name.c_str());
        const ImVec2 ns = text_size(f_small, 13.5f, items[i].note.c_str());
        text_at(dl, f_small, 13.5f, ImVec2(rb.x - 20 - ns.x, p.y + 3), MUTED, items[i].note.c_str());
    }
}

// ---- 4 Drive -----------------------------------------------------------------------------------------------------------
static void c762_page_drive(LauncherModel* m, ImVec2 o, float W) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (!c762_ready()) {   // reached by the route bar only when ready; a recheck may still run
        c762_title(o, "Almost there", "Your game is being checked...");
        return;
    }
    c762_title(o, "Ready. Have fun!", "");
    ImGui::SetCursorScreenPos(add(o, ImVec2(46, 196)));
    focus_here();
    if (button("c7play", "PLAY", ImVec2(680, 170), K_PRIMARY, f_title, 84.0f)) try_play(m);
    ImGui::SetItemDefaultFocus();
    text_at(dl, f_body, 16.5f, add(o, ImVec2(46, 388)), IM_COL32(215, 215, 215, 255),
            "Driver with its four cities, plus Chicago, Havana, Las Vegas and Rio from Driver 2.", 680);
    // controller line
    const bool pad = g_pad_count > 0;
    mark(dl, add(o, ImVec2(60, 440)), 11, pad ? M_OK : M_EMPTY);
    std::string pl = pad ? std::string("Controller found (") + g_pads[0].name + "): press A / Cross to play"
                         : "No controller plugged in: you can play with the keyboard, or plug one in now.";
    text_at(dl, f_body, 16.5f, add(o, ImVec2(82, 430)), pad ? TXT : MUTED, pl.c_str(), 640);
    // good to know
    const ImVec2 a = add(o, ImVec2(760, 196)), b = add(o, ImVec2(W - 46, 470));
    panel_box(dl, a, b);
    text_at(dl, f_h2, 21.0f, add(a, ImVec2(22, 16)), YEL, "Good to know");
    struct KV { const char* k; const char* v; };
    const KV kv7[4] = {
        {"Next time", "Driver 1 Pro opens its main screen: PLAY, Mods and Settings."},
        {"Saves", c762_in_files_folder() ? "kept in the 'saves' folder inside 'Driver 1 Pro files'."
                                         : "kept in the 'saves' folder next to Driver 1 Pro.exe."},
        {"Updates", "keep your saves, settings and the built cities."},
        {"Help", "github.com/Metalproz/Driver-1-pro"}};
    for (int i = 0; i < 4; ++i) {
        const ImVec2 p = add(a, ImVec2(22, 60 + i * 50.0f));
        text_at(dl, f_bold, 15.5f, p, TXT, kv7[i].k);
        text_at(dl, f_small, 14.0f, add(p, ImVec2(118, 1)), IM_COL32(205, 205, 205, 255), kv7[i].v, b.x - a.x - 160);
    }
}

// ---- entry -------------------------------------------------------------------------------------------------------------
static void c762_draw(LauncherModel* m, ImVec2 o, float W, float H) {
    c762_header(o, W);
    if (g7.stop == S7_BUILD && !c762_running() && !c762_failed() && c762_ready()) g7.stop = S7_DRIVE;
    switch (g7.stop) {
        case S7_START: c762_page_start(m, o, W); break;
        case S7_DISCS: c762_page_discs(m, o, W, H); break;
        case S7_BUILD: c762_page_build(m, o, W); break;
        default: c762_page_drive(m, o, W); break;
    }
    c762_footer_nav(o, W, H);
    c762_popups();
    if (back_pressed() && !g7.popup && !g7.ask_close && g7.stop > S7_START && g7.stop != S7_DRIVE &&
        !(g7.stop == S7_BUILD && c762_running())) {
        g7.stop -= 1;
        g7.auto_stop = false;
    }
}

// LNG_SCRIPT: c653:c762:stop:N, c653:c762:close, c653:c762:pause:0|1, c653:c762:slow:0|1, c653:c762:scan[:DIR],
// c653:c762:build, c653:c762:popup:0|1|2, c653:c762:awake (logs the keep-awake state)
static bool c762_script(LauncherModel* m, const std::string& s) {
    if (s.rfind("c762:", 0) != 0) return false;
    const std::string c = s.substr(5);
    if (c.rfind("stop:", 0) == 0) g7.stop = std::max(0, std::min(3, std::atoi(c.c_str() + 5)));
    else if (c == "close") { if (!c762_hold_close()) m->action = LNG_ACTION_QUIT; }
    else if (c.rfind("pause:", 0) == 0) c653::prep_pause(c[6] == '1');
    else if (c.rfind("slow:", 0) == 0) c653::prep_slow(c[5] == '1');
    else if (c == "scan") c653::scan_async();
    else if (c.rfind("scan:", 0) == 0) c653::scan_async(c.substr(5));
    else if (c == "build") c762_start_build(m);
    else if (c.rfind("popup:", 0) == 0) g7.popup = std::atoi(c.c_str() + 6);
    else if (c.rfind("until:", 0) == 0) {   // wait (re-run next frame) until: ready | fail | tools | game | cities | parts:K | scan
        const std::string u = c.substr(6);
        const c653::PrepState ps = c653::prep_state();
        bool ok = false;
        if (u == "ready") ok = c762_ready() || c762_failed();
        else if (u == "fail") ok = c762_failed() || c762_ready();
        else if (u == "tools") ok = c653::tools_busy() || c653::tools_state().phase == c653::TOOLS_READY || c762_failed();
        else if (u == "game") ok = (c653::prep_busy() && ps.step_i >= 4) || c762_failed() || c762_ready();
        else if (u == "cities") ok = ps.cities_t0 > 0.0 || c762_failed() || c762_ready();
        else if (u.rfind("parts:", 0) == 0) ok = c762_parts_done(ps) >= std::atoi(u.c_str() + 6) || c762_failed() || c762_ready();
        else if (u == "scan") ok = c653::scan_state().done;
        else if (u == "checked") ok = !c653::prep_busy() && ps.phase != c653::PREP_IDLE;
        if (!ok) launcher_debug_repeat();
    }
    else if (c == "awake")
        std::fprintf(stderr, "driver_personal C762: keep-awake %s, build %s, tools %s\n", c653::keep_awake_active() ? "ON" : "off",
                     c653::prep_busy() ? "running" : "idle", c653::tools_busy() ? "running" : "idle");
    else return false;
    return true;
}
