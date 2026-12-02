// launcher_c653.inl - C653 (driver_personal #219, user 24.11.): Driver-themed launcher: first-run wizard (welcome,
// Driver disc, Driver 2 disc 1, disc 2, BIOS, prepare, play) + main screen (PLAY, Mods, Settings, Disc setup).
//
// Included by launcher_imgui.cpp right before draw_ui(); active only when the host called
// recomp_launcher_c653_configure(enabled = 1) (Driver Recompiled: runtime switch CHI_C653=1; unset / 0 = the old UI).
// The theme is drawn procedurally (no game art): black / yellow / grey, a street-map backdrop, chunky slanted title
// lettering. Disc facts come from launcher_c653_discs.h (generated from driver_personal/chicago/inputs.py).
// Layout is designed on a 1280x720 canvas and scaled as a whole (fonts re-rasterized) up to 4K.

// (its headers are included at the top of launcher_imgui.cpp: this file sits inside its anonymous namespace)

namespace c6 {

// ---- palette ------------------------------------------------------------------------------------------------------------
static const ImU32 YEL      = IM_COL32(242, 194, 0, 255);
static const ImU32 YEL_HI   = IM_COL32(255, 216, 48, 255);
static const ImU32 YEL_DIM  = IM_COL32(150, 120, 0, 255);
static const ImU32 BLACK    = IM_COL32(8, 8, 8, 255);
static const ImU32 PANEL    = IM_COL32(22, 22, 22, 236);
static const ImU32 PANEL2   = IM_COL32(34, 34, 34, 245);
static const ImU32 LINE     = IM_COL32(70, 70, 70, 255);
static const ImU32 TXT      = IM_COL32(236, 236, 236, 255);
static const ImU32 MUTED    = IM_COL32(158, 158, 158, 255);
static const ImU32 GOOD     = IM_COL32(70, 205, 95, 255);
static const ImU32 BAD      = IM_COL32(236, 72, 64, 255);
static const ImU32 WARN     = IM_COL32(255, 170, 30, 255);

enum View { V_MAIN = 0, V_WIZARD, V_PAGE };
enum Mark { M_EMPTY = 0, M_OK, M_BAD, M_WARN };
enum Kind { K_PRIMARY = 0, K_SECONDARY, K_GHOST };
static const int kSteps = 8;   // C670: step id 7 = Tools (install mode only, shown right after Welcome)
static const char* const kStepNames[kSteps] = {"Welcome", "Driver disc", "Driver 2 - disc 1", "Driver 2 - disc 2",
                                               "BIOS (optional)", "Prepare", "Play", "Tools"};
static const int ST_TOOLS = 7;
// C670: the order the rail shows / Next and Back follow (ids above); without install mode = the 7 C653 steps
static int order_n() { return c653::install_mode() ? 8 : 7; }
static int order_at(int pos) {
    static const int inst[8] = {0, ST_TOOLS, 1, 2, 3, 4, 5, 6};
    pos = std::max(0, std::min(order_n() - 1, pos));
    return c653::install_mode() ? inst[pos] : pos;
}
static int pos_of(int id) {
    for (int q = 0; q < order_n(); ++q)
        if (order_at(q) == id) return q;
    return 0;
}
static int next_step(int id) { return order_at(pos_of(id) + 1); }
static int prev_step(int id) { return order_at(pos_of(id) - 1); }

struct State {
    bool init = false;
    View view = V_MAIN;
    int step = 0;
    bool focus_req = true;
    std::string slot[c653::kSlots];
    c653::DiscCheck chk[c653::kSlots];
    c653::DiscCheck tried[c653::kSlots];   // last rejected attempt per slot (shown until a good one arrives)
    bool hint_open[kSteps] = {};
    bool adv_open[kSteps] = {};
    std::string note;                     // short info line (e.g. "that disc belongs to step 3: saved there")
    std::string bios_note;
    bool bios_bad = false;
    float u = 1.0f;
    bool play_after_prep = false;
    bool autoplay = false;                // C670: the shell's hand-over: press PLAY once the checks are done
    int tools_seen = -1;                  // C670: last tools phase (re-check the game build when the tools arrive)
} g;

// C674 / C675 (driver_personal #234): launcher round 3 + controllers / memory cards rework; default OFF, read once
// (CHI_C674=1 / CHI_C675=1); the parts live in launcher_c674.inl
static bool c674_env_on(const char* k) {
    const char* e = std::getenv(k);
    return e && e[0] && e[0] != '0';
}
static bool c674_on() { static const bool v = c674_env_on("CHI_C674"); return v; }
static bool c675_on() { static const bool v = c674_env_on("CHI_C675"); return v; }
static void c674_export_iso_button(ImVec2 sz);
static void c674_before_play(LauncherModel* m);
static bool c674_hidden_pkg(const char* pkg);
static int c674_edge_kind(const RecompLauncherCModFeature& f);
static bool c674_edges_card(LauncherModel* m, int idx, float w);
static void c674_packages(LauncherModel* m, float w);

static ImFont *f_body = nullptr, *f_small = nullptr, *f_bold = nullptr, *f_h2 = nullptr, *f_h1 = nullptr,
              *f_title = nullptr;
static float g_built_u = 0.0f;
static LauncherTheme g_dt;   // Driver theme for the reused Mods / Settings / Controllers pages

static ImVec2 add(ImVec2 a, ImVec2 b) { return ImVec2(a.x + b.x, a.y + b.y); }

static LauncherTheme driver_theme(const LauncherTheme& base) {
    LauncherTheme t = base;
    t.background      = lng_rgba(0.05f, 0.05f, 0.05f, 1.0f);
    t.background2     = lng_rgba(0.08f, 0.08f, 0.08f, 1.0f);
    t.panel           = lng_rgba(0.086f, 0.086f, 0.086f, 0.93f);
    t.panel_hovered   = lng_rgba(0.13f, 0.13f, 0.13f, 1.0f);
    t.control         = lng_rgba(0.16f, 0.16f, 0.16f, 1.0f);
    t.control_hovered = lng_rgba(0.24f, 0.24f, 0.24f, 1.0f);
    t.border          = lng_rgba(0.30f, 0.30f, 0.30f, 1.0f);
    t.accent          = lng_rgba(0.949f, 0.761f, 0.0f, 1.0f);
    t.accent_dim      = lng_rgba(0.60f, 0.47f, 0.0f, 1.0f);
    t.accent_text     = lng_rgba(0.03f, 0.03f, 0.03f, 1.0f);
    t.accent2         = t.accent;
    t.text            = lng_rgba(0.925f, 0.925f, 0.925f, 1.0f);
    t.text_muted      = lng_rgba(0.62f, 0.62f, 0.62f, 1.0f);
    t.good            = lng_rgba(0.275f, 0.80f, 0.37f, 1.0f);
    t.warn            = lng_rgba(1.0f, 0.667f, 0.118f, 1.0f);
    t.focus_ring      = lng_rgba(1.0f, 1.0f, 1.0f, 1.0f);
    t.scanline        = lng_rgba(0, 0, 0, 0);
    t.scanlines       = 0;
    return t;
}

// ---- fonts + style (re-rasterized at the canvas scale; the canvas is always ~1280x720 logical) -------------------------
static void style_apply() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.Colors[ImGuiCol_WindowBg]       = ImVec4(0, 0, 0, 0);
    s.Colors[ImGuiCol_ChildBg]        = col(g_dt.panel);
    s.Colors[ImGuiCol_PopupBg]        = ImVec4(0.09f, 0.09f, 0.09f, 0.98f);
    s.Colors[ImGuiCol_Border]         = col(g_dt.border);
    s.Colors[ImGuiCol_FrameBg]        = col(g_dt.control);
    s.Colors[ImGuiCol_FrameBgHovered] = col(g_dt.control_hovered);
    s.Colors[ImGuiCol_FrameBgActive]  = col(g_dt.control_hovered);
    s.Colors[ImGuiCol_Button]         = col(g_dt.control);
    s.Colors[ImGuiCol_ButtonHovered]  = col(g_dt.control_hovered);
    s.Colors[ImGuiCol_ButtonActive]   = col(g_dt.accent_dim);
    s.Colors[ImGuiCol_Header]         = col(g_dt.control_hovered);
    s.Colors[ImGuiCol_HeaderHovered]  = col(g_dt.control_hovered);
    s.Colors[ImGuiCol_HeaderActive]   = col(g_dt.accent_dim);
    s.Colors[ImGuiCol_CheckMark]      = col(g_dt.accent);
    s.Colors[ImGuiCol_SliderGrab]     = col(g_dt.accent);
    s.Colors[ImGuiCol_SliderGrabActive] = col(g_dt.accent);
    s.Colors[ImGuiCol_Text]           = col(g_dt.text);
    s.Colors[ImGuiCol_TextDisabled]   = col(g_dt.text_muted);
    s.Colors[ImGuiCol_TextLink]       = col(g_dt.accent);
    s.Colors[ImGuiCol_Separator]      = col(g_dt.border);
    s.Colors[ImGuiCol_ScrollbarBg]    = ImVec4(0, 0, 0, 0.25f);
    s.Colors[ImGuiCol_ScrollbarGrab]  = ImVec4(0.35f, 0.35f, 0.35f, 1.0f);
    s.Colors[ImGuiCol_ScrollbarGrabHovered] = col(g_dt.accent_dim);
    s.Colors[ImGuiCol_NavCursor]      = ImVec4(1, 1, 1, 1);
    s.Colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0, 0, 0, 0.65f);
    s.Colors[ImGuiCol_TitleBgActive]  = col(g_dt.accent_dim);
    s.WindowRounding = 6.0f;
    s.ChildRounding = 6.0f;
    s.FrameRounding = 4.0f;
}

static bool file_ok(const char* p) {
    if (!p || !p[0]) return false;
    FILE* f = fopen(p, "rb");
    if (!f) return false;
    fclose(f);
    return true;
}

static float canvas_scale(const LauncherPlatform* p) {
    if (!p || p->logical_w <= 0 || p->logical_h <= 0) return 1.0f;
    float u = std::min((float)p->logical_w / 1280.0f, (float)p->logical_h / 720.0f);
    return std::max(0.6f, std::min(4.0f, u));
}

static void fonts_ensure(const LauncherTheme& th, const LauncherPlatform* p, const char* reg, const char* bold,
                         const char* sym) {
    const float fbs = (p && p->logical_w > 0) ? (float)p->pixel_w / (float)p->logical_w : 1.0f;
    float b = c653::cfg().safe ? 1.0f : std::round(canvas_scale(p) * fbs * 4.0f) / 4.0f;   // SAFE: fonts at 1x
    if (b < 0.5f) b = 0.5f;
    if (std::fabs(b - g_built_u) < 0.01f) return;
    g_built_u = b;
    g_dt = driver_theme(th);
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();
    static const ImWchar kLatin[] = {0x0020, 0x00FF, 0x2010, 0x2027, 0};
    static const ImWchar kTitle[] = {0x0020, 0x007E, 0};
    static const ImWchar kSym[] = {0x2190, 0x21FF, 0x2300, 0x23FF, 0x25A0, 0x25FF, 0x2600, 0x27BF, 0};
    auto addf = [&](const char* path, float sz, const ImWchar* rg, bool merge_sym) -> ImFont* {
        ImFontConfig c;
        c.OversampleH = sz * b > 40.0f ? 1 : 2;
        c.OversampleV = 1;
        ImFont* f = file_ok(path) ? io.Fonts->AddFontFromFileTTF(path, sz * b, &c, rg) : nullptr;
        if (!f) { c.SizePixels = sz * b; f = io.Fonts->AddFontDefault(&c); }
        if (merge_sym && file_ok(sym)) {
            ImFontConfig m;
            m.MergeMode = true;
            m.OversampleH = 2;
            io.Fonts->AddFontFromFileTTF(sym, sz * b, &m, kSym);
        }
        return f;
    };
    const char* bf = file_ok(bold) ? bold : reg;
    f_body = addf(reg, th.font_body > 0 ? th.font_body : 17.0f, kLatin, true);   // first = ImGui default font
    f_small = addf(reg, 14.5f, kLatin, false);
    f_bold = addf(bf, 17.0f, kLatin, false);
    f_h2 = addf(bf, 23.0f, kLatin, false);
    f_h1 = addf(bf, 34.0f, kLatin, false);
    f_title = addf(bf, 84.0f, kTitle, false);
    io.Fonts->Build();
    io.FontGlobalScale = 1.0f / b;
    ImGui_ImplOpenGL3_DestroyFontsTexture();
    ImGui_ImplOpenGL3_CreateFontsTexture();
    style_apply();
}

// Canvas: ImGui lays out on (window / u); the framebuffer scale renders it at full resolution. New mouse events are
// mapped into canvas units once (by event id, so a trickled event is never scaled twice).
static int g_fake_pad = 0;   // test hook (c653:pad:...): frames to keep the gamepad backend flag asserted
// C675: while a controller button is being remapped, and for 0.6 s after, the pad does not drive the menu (the press that
// was just bound - e.g. Circle - must not also mean "back", Cross must not also press a button); set by draw()
static double g_c675_nav_hold_until = -1.0;
static void frame_scale(const LauncherPlatform* p) {
    if (ImGui::GetTime() < g_c675_nav_hold_until) ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
    if (g_fake_pad > 0) {
        --g_fake_pad;
        ImGui::GetIO().BackendFlags |= ImGuiBackendFlags_HasGamepad;
    }
    if (!p || p->logical_w <= 0 || p->logical_h <= 0) return;
    if (c653::cfg().safe) {   // CHI_C653_SAFE=1: no canvas scaling (window size, SDL's own scale)
        g.u = 1.0f;
        if (launcher_platform_offscreen()) {   // test hook only: lay out on the offscreen size
            ImGui::GetIO().DisplaySize = ImVec2((float)p->logical_w, (float)p->logical_h);
            ImGui::GetIO().DisplayFramebufferScale = ImVec2(1.0f, 1.0f);
        }
        return;
    }
    ImGuiIO& io = ImGui::GetIO();
    const float u = canvas_scale(p);
    g.u = u;
    io.DisplaySize = ImVec2((float)p->logical_w / u, (float)p->logical_h / u);
    const float fb = ((float)p->pixel_w / (float)p->logical_w) * u;
    io.DisplayFramebufferScale = ImVec2(fb, fb);
    static ImU32 last_id = 0;
    ImU32 top = last_id;
    for (ImGuiInputEvent& e : GImGui->InputEventsQueue) {
        if (e.EventId <= last_id) continue;
        if (e.Type == ImGuiInputEventType_MousePos && e.MousePos.PosX != -FLT_MAX) {
            e.MousePos.PosX /= u;
            e.MousePos.PosY /= u;
        }
        top = std::max(top, e.EventId);
    }
    last_id = top;
}

// ---- drawing helpers ------------------------------------------------------------------------------------------------------
static void text_at(ImDrawList* dl, ImFont* f, float size, ImVec2 pos, ImU32 c, const char* t, float wrap = 0.0f) {
    dl->AddText(f, size, pos, c, t, nullptr, wrap);
}
static ImVec2 text_size(ImFont* f, float size, const char* t, float wrap = 0.0f) {
    return f->CalcTextSizeA(size, FLT_MAX, wrap, t);
}
static void text_sheared(ImDrawList* dl, ImFont* f, float size, ImVec2 pos, ImU32 c, const char* t, float shear) {
    const int v0 = dl->VtxBuffer.Size;
    dl->AddText(f, size, pos, c, t);
    const float base = pos.y + size * 0.8f;
    for (int i = v0; i < dl->VtxBuffer.Size; ++i) dl->VtxBuffer[i].pos.x += (base - dl->VtxBuffer[i].pos.y) * shear;
}
// chunky slanted "DRIVER" lettering: dark extrusion + yellow face + a thin light rim (procedural, no game art)
static void title_lockup(ImDrawList* dl, ImVec2 pos, float size) {
    const char* t = "DRIVER";
    for (int i = 7; i >= 1; --i) {
        const int v = 20 + i * 6;
        text_sheared(dl, f_title, size, add(pos, ImVec2(i * size * 0.012f, i * size * 0.012f)), IM_COL32(v, v, v, 255),
                     t, 0.2f);
    }
    text_sheared(dl, f_title, size, add(pos, ImVec2(-1.5f, -1.5f)), YEL_HI, t, 0.2f);
    text_sheared(dl, f_title, size, pos, YEL, t, 0.2f);
}
static void stripes(ImDrawList* dl, ImVec2 a, ImVec2 b, float w, float phase = 0.0f) {
    dl->AddRectFilled(a, b, YEL);
    dl->PushClipRect(a, b, true);
    const float h = b.y - a.y;
    for (float x = a.x - h - w * 2 + std::fmod(phase, w * 2); x < b.x + h; x += w * 2)
        dl->AddQuadFilled(ImVec2(x, b.y), ImVec2(x + w, b.y), ImVec2(x + w + h, a.y), ImVec2(x + h, a.y), BLACK);
    dl->PopClipRect();
}
static void mark(ImDrawList* dl, ImVec2 c, float r, int m) {
    if (m == M_EMPTY) { dl->AddCircle(c, r, IM_COL32(110, 110, 110, 255), 32, 2.0f); return; }
    const ImU32 fill = m == M_OK ? GOOD : m == M_BAD ? BAD : WARN;
    dl->AddCircleFilled(c, r, fill, 32);
    const float t = std::max(2.0f, r * 0.2f);
    if (m == M_OK) {
        ImVec2 pts[3] = {add(c, ImVec2(-r * 0.45f, 0.0f)), add(c, ImVec2(-r * 0.12f, r * 0.34f)),
                         add(c, ImVec2(r * 0.48f, -r * 0.36f))};
        dl->AddPolyline(pts, 3, IM_COL32(255, 255, 255, 255), 0, t);
    } else if (m == M_BAD) {
        const float k = r * 0.38f;
        dl->AddLine(add(c, ImVec2(-k, -k)), add(c, ImVec2(k, k)), IM_COL32(255, 255, 255, 255), t);
        dl->AddLine(add(c, ImVec2(-k, k)), add(c, ImVec2(k, -k)), IM_COL32(255, 255, 255, 255), t);
    } else {
        dl->AddLine(add(c, ImVec2(0, -r * 0.5f)), add(c, ImVec2(0, r * 0.15f)), BLACK, t);
        dl->AddCircleFilled(add(c, ImVec2(0, r * 0.45f)), t * 0.7f, BLACK);
    }
}
static void disc_icon(ImDrawList* dl, ImVec2 c, float r, ImU32 col_) {
    dl->AddCircleFilled(c, r, IM_COL32(200, 200, 200, 255), 40);
    dl->AddCircleFilled(c, r * 0.92f, IM_COL32(60, 60, 60, 255), 40);
    dl->AddCircleFilled(c, r * 0.86f, col_, 40);
    dl->AddCircle(c, r * 0.6f, IM_COL32(0, 0, 0, 60), 40, 2.0f);
    dl->AddCircleFilled(c, r * 0.3f, IM_COL32(170, 170, 170, 255), 24);
    dl->AddCircleFilled(c, r * 0.12f, BLACK, 16);
}
static void gear_icon(ImDrawList* dl, ImVec2 c, float r, ImU32 col_) {
    for (int i = 0; i < 8; ++i) {
        const float a = i * 3.14159265f / 4.0f;
        const ImVec2 d(std::cos(a), std::sin(a)), n(-d.y, d.x);
        const float w = r * 0.2f;
        dl->AddQuadFilled(add(c, ImVec2(d.x * r * 0.7f - n.x * w, d.y * r * 0.7f - n.y * w)),
                          add(c, ImVec2(d.x * r * 1.05f - n.x * w * 0.8f, d.y * r * 1.05f - n.y * w * 0.8f)),
                          add(c, ImVec2(d.x * r * 1.05f + n.x * w * 0.8f, d.y * r * 1.05f + n.y * w * 0.8f)),
                          add(c, ImVec2(d.x * r * 0.7f + n.x * w, d.y * r * 0.7f + n.y * w)), col_);
    }
    dl->AddCircleFilled(c, r * 0.78f, col_, 32);
    dl->AddCircleFilled(c, r * 0.32f, PANEL2, 24);
}
static void wrench_icon(ImDrawList* dl, ImVec2 c, float r, ImU32 col_) {
    const ImVec2 a = add(c, ImVec2(-r * 0.6f, r * 0.6f)), b = add(c, ImVec2(r * 0.35f, -r * 0.35f));
    dl->AddLine(a, b, col_, r * 0.32f);
    dl->AddCircleFilled(a, r * 0.2f, col_);
    dl->AddCircleFilled(b, r * 0.42f, col_, 24);
    dl->AddQuadFilled(add(b, ImVec2(0, -r * 0.05f)), add(b, ImVec2(r * 0.3f, -r * 0.48f)),
                      add(b, ImVec2(r * 0.5f, -r * 0.25f)), add(b, ImVec2(r * 0.05f, 0)), PANEL2);
}
static void pad_icon(ImDrawList* dl, ImVec2 c, float r, ImU32 col_) {
    dl->AddRectFilled(add(c, ImVec2(-r, -r * 0.45f)), add(c, ImVec2(r, r * 0.45f)), col_, r * 0.45f);
    dl->AddCircleFilled(add(c, ImVec2(-r * 0.65f, r * 0.45f)), r * 0.35f, col_);
    dl->AddCircleFilled(add(c, ImVec2(r * 0.65f, r * 0.45f)), r * 0.35f, col_);
    dl->AddRectFilled(add(c, ImVec2(-r * 0.62f, -r * 0.08f)), add(c, ImVec2(-r * 0.22f, r * 0.08f)), PANEL2);
    dl->AddRectFilled(add(c, ImVec2(-r * 0.5f, -r * 0.2f)), add(c, ImVec2(-r * 0.34f, r * 0.2f)), PANEL2);
    for (int i = 0; i < 4; ++i)
        dl->AddCircleFilled(add(c, ImVec2(r * (0.42f + (i % 2) * 0.22f), r * (-0.1f + (i / 2) * 0.2f) - (i == 1 ? 0 : 0))),
                            r * 0.08f, PANEL2);
}
// street-map backdrop: a fictional grid city with a river, a diagonal avenue and parks, drawn faintly; calmer behind
// the content (left), stronger toward the right edge
static void map_backdrop(ImDrawList* dl, ImVec2 o, ImVec2 s) {
    dl->AddRectFilledMultiColor(o, add(o, s), IM_COL32(18, 18, 18, 255), IM_COL32(24, 24, 22, 255),
                                IM_COL32(10, 10, 10, 255), IM_COL32(6, 6, 6, 255));
    uint32_t seed = 0xD71E5u;
    auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return (float)(seed >> 8) / 16777216.0f; };
    const float ang = -0.14f, ca = std::cos(ang), sa = std::sin(ang);
    const ImVec2 cen = add(o, ImVec2(s.x * 0.7f, s.y * 0.5f));
    auto P = [&](float x, float y) { return ImVec2(cen.x + x * ca - y * sa, cen.y + x * sa + y * ca); };
    const float ext = std::max(s.x, s.y) * 1.1f;
    // parks (blocks)
    for (int i = 0; i < 7; ++i) {
        const float x = (rnd() - 0.5f) * ext * 1.4f, y = (rnd() - 0.5f) * ext, w = 60 + rnd() * 120, h = 50 + rnd() * 90;
        dl->AddQuadFilled(P(x, y), P(x + w, y), P(x + w, y + h), P(x, y + h), IM_COL32(40, 52, 38, 70));
    }
    // streets
    int k = 0;
    for (float x = -ext; x < ext; x += 38 + rnd() * 34, ++k) {
        const bool major = (k % 4) == 0;
        dl->AddLine(P(x, -ext), P(x, ext), major ? IM_COL32(150, 150, 140, 46) : IM_COL32(130, 130, 120, 24),
                    major ? 3.2f : 1.4f);
    }
    k = 0;
    for (float y = -ext; y < ext; y += 34 + rnd() * 30, ++k) {
        const bool major = (k % 5) == 0;
        dl->AddLine(P(-ext, y), P(ext, y), major ? IM_COL32(150, 150, 140, 46) : IM_COL32(130, 130, 120, 24),
                    major ? 3.2f : 1.4f);
    }
    dl->AddLine(P(-ext, ext * 0.6f), P(ext, -ext * 0.3f), IM_COL32(170, 160, 120, 50), 5.0f);   // diagonal avenue
    // river
    ImVec2 riv[48];
    for (int i = 0; i < 48; ++i) {
        const float t = (float)i / 47.0f;
        riv[i] = P(-ext + t * ext * 2.0f, ext * 0.18f + std::sin(t * 6.0f) * 70.0f + t * 60.0f);
    }
    dl->AddPolyline(riv, 48, IM_COL32(48, 62, 76, 150), 0, 26.0f);
    dl->AddPolyline(riv, 48, IM_COL32(70, 88, 104, 90), 0, 3.0f);
    // paper grain
    for (int i = 0; i < 260; ++i) {
        const ImVec2 q = add(o, ImVec2(rnd() * s.x, rnd() * s.y));
        dl->AddRectFilled(q, add(q, ImVec2(1.2f, 1.2f)), IM_COL32(220, 210, 180, (int)(6 + rnd() * 10)));
    }
    // calm the content side + vignette
    dl->AddRectFilledMultiColor(o, add(o, ImVec2(s.x * 0.62f, s.y)), IM_COL32(8, 8, 8, 225), IM_COL32(8, 8, 8, 0),
                                IM_COL32(8, 8, 8, 0), IM_COL32(8, 8, 8, 225));
    dl->AddRectFilledMultiColor(add(o, ImVec2(0, s.y - 120)), add(o, s), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0),
                                IM_COL32(0, 0, 0, 200), IM_COL32(0, 0, 0, 200));
}

// one big themed button; returns true when activated (mouse, Enter, controller A)
static bool button(const char* id, const char* label, ImVec2 sz, int kind, ImFont* font = nullptr, float fsize = 0.0f,
                   const char* sub = nullptr, bool dim = false) {
    ImGui::PushID(id);
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const bool pressed = ImGui::InvisibleButton("##b", sz, ImGuiButtonFlags_EnableNav);
    const bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
    const bool foc = ImGui::IsItemFocused() && GImGui->NavCursorVisible;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 b = add(a, sz);
    ImU32 fill, txt, border = 0;
    if (kind == K_PRIMARY) {
        fill = dim ? IM_COL32(70, 70, 70, 255) : act ? YEL_DIM : (hov || foc) ? YEL_HI : YEL;
        txt = dim ? IM_COL32(170, 170, 170, 255) : BLACK;
    } else if (kind == K_SECONDARY) {
        fill = act ? IM_COL32(60, 60, 60, 250) : (hov || foc) ? IM_COL32(48, 48, 48, 250) : IM_COL32(30, 30, 30, 240);
        txt = dim ? MUTED : TXT;
        border = (hov || foc) ? YEL : IM_COL32(90, 90, 90, 255);
    } else {
        fill = (hov || foc) ? IM_COL32(255, 255, 255, 22) : IM_COL32(0, 0, 0, 0);
        txt = (hov || foc) ? YEL_HI : (dim ? MUTED : TXT);
    }
    if (kind == K_PRIMARY) {
        const float sk = std::min(sz.y * 0.2f, 22.0f);
        dl->AddQuadFilled(ImVec2(a.x + sk, a.y), ImVec2(b.x, a.y), ImVec2(b.x - sk, b.y), ImVec2(a.x, b.y), fill);
        if (!dim)
            for (int i = 0; i < 3; ++i) {   // speed bars at the right end
                const float x = b.x - sk - 16 - i * 11;
                dl->AddQuadFilled(ImVec2(x + sk * 0.6f, a.y + sz.y * 0.22f), ImVec2(x + sk * 0.6f + 5, a.y + sz.y * 0.22f),
                                  ImVec2(x + 5, b.y - sz.y * 0.22f), ImVec2(x, b.y - sz.y * 0.22f), IM_COL32(0, 0, 0, 70));
            }
        if (foc) {
            const float e = 5.0f;
            ImVec2 q[4] = {ImVec2(a.x + sk - e, a.y - e), ImVec2(b.x + e, a.y - e), ImVec2(b.x - sk + e, b.y + e),
                           ImVec2(a.x - e, b.y + e)};
            dl->AddPolyline(q, 4, IM_COL32(255, 255, 255, 255), ImDrawFlags_Closed, 3.0f);
        }
    } else {
        dl->AddRectFilled(a, b, fill, 5.0f);
        if (border) dl->AddRect(a, b, border, 5.0f, 0, (hov || foc) ? 2.0f : 1.0f);
        if (foc) dl->AddRect(add(a, ImVec2(-4, -4)), add(b, ImVec2(4, 4)), IM_COL32(255, 255, 255, 255), 7.0f, 0, 2.5f);
    }
    ImFont* f = font ? font : f_bold;
    const float fs = fsize > 0 ? fsize : f->FontSize * ImGui::GetIO().FontGlobalScale;
    const ImVec2 ts = text_size(f, fs, label);
    float ty = a.y + (sz.y - ts.y) * 0.5f;
    if (sub) {
        const ImVec2 ss = text_size(f_small, 14.5f, sub, sz.x - 24);
        ty = a.y + (sz.y - ts.y - ss.y - 2) * 0.5f;
        text_at(dl, f_small, 14.5f, ImVec2(a.x + (sz.x - std::min(ss.x, sz.x - 24)) * 0.5f, ty + ts.y + 2),
                kind == K_PRIMARY && !dim ? IM_COL32(40, 30, 0, 255) : MUTED, sub, sz.x - 24);
    }
    text_at(dl, f, fs, ImVec2(a.x + (sz.x - ts.x) * 0.5f, ty), txt, label);
    ImGui::PopID();
    return pressed;
}
static bool tile(const char* id, const char* label, const char* sub, ImVec2 sz, int icon) {
    ImGui::PushID(id);
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const bool pressed = ImGui::InvisibleButton("##t", sz, ImGuiButtonFlags_EnableNav);
    const bool hov = ImGui::IsItemHovered(), foc = ImGui::IsItemFocused() && GImGui->NavCursorVisible;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 b = add(a, sz);
    dl->AddRectFilled(a, b, (hov || foc) ? IM_COL32(44, 44, 44, 245) : PANEL2, 6.0f);
    dl->AddRectFilled(a, ImVec2(b.x, a.y + 5), (hov || foc) ? YEL_HI : YEL, 6.0f, ImDrawFlags_RoundCornersTop);
    if (foc) dl->AddRect(add(a, ImVec2(-4, -4)), add(b, ImVec2(4, 4)), IM_COL32(255, 255, 255, 255), 8.0f, 0, 2.5f);
    const ImVec2 ic = add(a, ImVec2(sz.x * 0.5f, 26 + sz.y * 0.2f));
    const ImU32 icol = (hov || foc) ? YEL_HI : YEL;
    if (icon == 0) wrench_icon(dl, ic, 22, icol);
    else if (icon == 1) gear_icon(dl, ic, 20, icol);
    else if (icon == 2) disc_icon(dl, ic, 23, IM_COL32(205, 205, 205, 255));
    else pad_icon(dl, ic, 22, icol);
    const ImVec2 ls = text_size(f_h2, 23.0f, label);
    text_at(dl, f_h2, 23.0f, ImVec2(a.x + (sz.x - ls.x) * 0.5f, ic.y + 32), TXT, label);
    const ImVec2 ss = text_size(f_small, 14.5f, sub, sz.x - 20);
    text_at(dl, f_small, 14.5f, ImVec2(a.x + (sz.x - ss.x) * 0.5f, ic.y + 62), MUTED, sub, sz.x - 20);
    ImGui::PopID();
    return pressed;
}
static void progress(ImDrawList* dl, ImVec2 a, ImVec2 sz, float frac, bool animate) {
    dl->AddRectFilled(a, add(a, sz), IM_COL32(40, 40, 40, 255), 4.0f);
    frac = std::max(0.0f, std::min(1.0f, frac));
    if (frac > 0.0f) {
        const ImVec2 b(a.x + sz.x * frac, a.y + sz.y);
        stripes(dl, a, b, 10.0f, animate ? (float)ImGui::GetTime() * 30.0f : 0.0f);
    }
    dl->AddRect(a, add(a, sz), IM_COL32(90, 90, 90, 255), 4.0f);
}
static void text_wrapped(ImFont* f, ImU32 c, const char* t) {
    ImGui::PushFont(f);
    ImGui::PushStyleColor(ImGuiCol_Text, c);
    ImGui::TextWrapped("%s", t);
    ImGui::PopStyleColor();
    ImGui::PopFont();
}
// a plain-language toggle line ("> Where do I get this?")
static bool toggle(const char* id, const char* label, bool* open) {
    ImGui::PushID(id);
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const ImVec2 ts = text_size(f_bold, 17.0f, label);
    const ImVec2 sz(ts.x + 40, ts.y + 14);
    const bool pressed = ImGui::InvisibleButton("##tg", sz, ImGuiButtonFlags_EnableNav);
    if (pressed) *open = !*open;
    const bool hov = ImGui::IsItemHovered(), foc = ImGui::IsItemFocused() && GImGui->NavCursorVisible;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 c = add(a, ImVec2(12, sz.y * 0.5f));
    if (*open)
        dl->AddTriangleFilled(add(c, ImVec2(-6, -3)), add(c, ImVec2(6, -3)), add(c, ImVec2(0, 5)), YEL);
    else
        dl->AddTriangleFilled(add(c, ImVec2(-3, -6)), add(c, ImVec2(5, 0)), add(c, ImVec2(-3, 6)), YEL);
    text_at(dl, f_bold, 17.0f, add(a, ImVec2(28, 7)), (hov || foc) ? YEL_HI : YEL, label);
    if (foc) dl->AddRect(a, add(a, sz), IM_COL32(255, 255, 255, 255), 4.0f, 0, 2.0f);
    ImGui::PopID();
    return pressed;
}
static void panel_box(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 accent = 0) {
    dl->AddRectFilled(a, b, PANEL, 6.0f);
    dl->AddRect(a, b, IM_COL32(60, 60, 60, 255), 6.0f);
    if (accent) dl->AddRectFilled(a, ImVec2(a.x + 5, b.y), accent, 6.0f, ImDrawFlags_RoundCornersLeft);
}
// begin a group drawn later on a panel background (measured with BeginGroup/EndGroup)
struct Card {
    ImDrawListSplitter sp;
    ImVec2 a;
    ImU32 accent;
    float w;
};
static void card_begin(Card& c, float w, ImU32 accent = 0) {
    c.a = ImGui::GetCursorScreenPos();
    c.accent = accent;
    c.w = w;
    c.sp.Split(ImGui::GetWindowDrawList(), 2);
    c.sp.SetCurrentChannel(ImGui::GetWindowDrawList(), 1);
    ImGui::SetCursorScreenPos(add(c.a, ImVec2(18, 14)));
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w - 36);
}
static void card_end(Card& c) {
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    const float h = ImGui::GetItemRectMax().y - c.a.y + 14;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    c.sp.SetCurrentChannel(dl, 0);
    panel_box(dl, c.a, add(c.a, ImVec2(c.w, h)), c.accent);
    c.sp.Merge(dl);
    ImGui::SetCursorScreenPos(ImVec2(c.a.x, c.a.y + h));
    ImGui::Dummy(ImVec2(c.w, 10));
}

// ---- disc facts ---------------------------------------------------------------------------------------------------------
static const C653DiscProfile* prof_of_slot(int slot) {
    const int i = c653::profile_of_slot(slot);
    return i >= 0 ? &kC653Discs[i] : nullptr;
}
static const char* slot_name(int slot) {
    static const char* n[c653::kSlots] = {"Driver disc", "Driver 2 - disc 1", "Driver 2 - disc 2", "Bonus disc",
                                         "Bonus disc (beta V4.11)", "Bonus disc (Euro Demo 44)"};   // C702 (#252)
    return (slot >= 0 && slot < c653::kSlots) ? n[slot] : "disc";
}
// C762 (#293, user 02.12.: no Driver-only first setup): CHI_C762_FIX=1 + the shell before its first game build = all
// three discs are needed (no 'Skip'); an install that already has a game keeps its old rule
static bool c762_first_setup() { return c653::c762_fix_on() && c653::install_mode() && c653::game_exe().empty(); }
static int needed_discs() { return c762_first_setup() ? 3 : std::max(1, std::min(3, c653::cfg().require_discs)); }
static bool slot_required(int slot) { return slot == 0 || slot < needed_discs(); }
static bool disc_ok(int slot) { return g.chk[slot].state == c653::DISC_OK; }
static bool bios_ok(LauncherModel* m) { return !m->has_bios || m->setup_bios_ok; }

static bool prep_relevant() { return disc_ok(1) || disc_ok(2) || !c653::cfg().prelaunch.empty(); }

struct Status { int mark; std::string text; int step; };
static Status status_of(LauncherModel* m) {
    if (c653::install_mode()) {
        const c653::ToolsState ts = c653::tools_state();
        if (ts.phase == c653::TOOLS_INSTALLING) return {M_WARN, "Installing the tools...", ST_TOOLS};
        if (ts.phase != c653::TOOLS_READY) return {M_BAD, "Some tools still need to be installed", ST_TOOLS};
    }
    for (int s = 0; s < 3; ++s) {
        if (!slot_required(s) || disc_ok(s)) continue;
        const bool wrong = g.chk[s].state == c653::DISC_BAD;
        return {M_BAD, std::string(slot_name(s)) + (wrong ? ": wrong disc" : " missing"), 1 + s};
    }
    if (!bios_ok(m)) return {M_BAD, "BIOS problem: choose the free BIOS in Disc setup", 4};
    const c653::PrepState ps = c653::prep_state();
    if (ps.phase == c653::PREP_BUILDING) {
        char b[96];
        std::snprintf(b, sizeof(b), c653::install_mode() ? "Building your game... %d%%" : "Preparing the Driver 2 cities... %d%%",
                      (int)(ps.frac * 100.0f));
        return {M_WARN, b, 5};
    }
    if (ps.phase == c653::PREP_DUE)
        return {M_WARN, c653::install_mode() ? "Your game needs to be built once (Prepare)"
                                             : "The Driver 2 cities need a one-time preparation", 5};
    if (ps.phase == c653::PREP_NO_TOOL || ps.phase == c653::PREP_FAILED) return {M_WARN, ps.status, 5};
    if (c653::c762_fix_on() && (ps.phase == c653::PREP_CHECKING || ps.phase == c653::PREP_IDLE))   // C762: not 'Ready' yet
        return {M_WARN, ps.phase == c653::PREP_CHECKING ? "Checking your game..." : "Not checked yet", 5};
    if (!disc_ok(1) || !disc_ok(2))
        return {M_WARN, c674_on() ? "Ready to play (add both Driver 2 discs for the Driver 2 cities)"
                                  : "Ready to play Driver's cities (add the Driver 2 discs for 4 more)", 2};
    return {M_OK, "Ready to play", 6};
}

// ---- actions --------------------------------------------------------------------------------------------------------------
static void set_model_disc(LauncherModel* m, const std::string& path) {
    if (m->num_discs > 1 && m->disc_selected == 0) launcher_model_set_disc_path(m, 0, path.c_str());
    else launcher_model_set_rom(m, path.c_str());
}
static void persist(LauncherModel* m, bool d1_changed) {
    if (d1_changed && !g.slot[0].empty()) set_model_disc(m, g.slot[0]);
    std::string err;
    if (!g.slot[0].empty() && !c653::write_roster(g.slot, &err))
        g.note = "Could not save the disc list (" + err + ").";
}
// a disc image was chosen (button / drop) while `want` was the step's slot (-1 = wherever it belongs)
static void accept_disc(LauncherModel* m, const std::string& path, int want) {
    c653::DiscCheck c = c653::identify(path);
    const int real = c653::slot_of_profile(c.profile);
    g.note.clear();
    if (c.state != c653::DISC_OK) {
        const int s = want >= 0 ? want : (real >= 0 ? real : 0);
        g.tried[s] = c;
        if (want < 0) g.note = std::string(slot_name(s)) + ": " + c.headline;
        return;
    }
    const int s = real >= 0 ? real : (want >= 0 ? want : 0);
    if (want >= 0 && s != want)
        g.note = std::string("That was ") + kC653Discs[c.profile].title + ": it belongs to the step '" + slot_name(s) +
                 "', so it was saved there.";
    else if (want < 0)
        g.note = std::string(kC653Discs[c.profile].title) + " added.";
    g.slot[s] = c.path;
    g.chk[s] = c;
    g.tried[s] = c653::DiscCheck();
    if (c653::c762_fix_on() && want >= 0 && want != s) g.tried[want] = c653::DiscCheck();   // C762: no stale red error
    persist(m, s == 0);
    if (s == 1 || s == 2) c653::prep_check_async();
}
static void pick_disc(LauncherModel* m, int slot) {
    static const char* pats[] = {"*.cue", "*.bin", "*.img", "*.iso"};
    char title[96];
    std::snprintf(title, sizeof(title), "Choose your %s image (.cue)", slot_name(slot));
    char buf[1024] = {0};
    const int r = launcher_try_pick_file(title, pats, 4, "Disc image (.cue .bin)", buf, sizeof(buf));
    if (r == 1 && buf[0]) accept_disc(m, buf, slot);
    else if (r < 0) g.note = "No file dialog available: drag the .cue file onto this window instead.";
}
static void use_bios(LauncherModel* m, const char* path) {
    launcher_model_request_bios_path(m, path ? path : "");
    g.bios_bad = false;
    g.bios_note.clear();
    if (path && path[0]) {   // the model keeps the previous choice when it refuses a file
        const char* a = path;
        const char* b = m->s.bios_path;
        for (const char* q = a; *q; ++q) if (*q == '/' || *q == '\\') a = q + 1;
        for (const char* q = b; *q; ++q) if (*q == '/' || *q == '\\') b = q + 1;
        if (!m->s.bios_path[0] || std::strcmp(a, b) != 0) {
            if (m->bios_confirm_open) launcher_model_bios_confirm_cancel(m);
            g.bios_bad = true;
            g.bios_note = std::string("That file is not a PlayStation BIOS this game can use") +
                          (m->setup_bios_detail[0] ? std::string(" (") + m->setup_bios_detail + ")" : std::string()) +
                          ". Your previous choice is still used.";
            return;
        }
    }
    if (m->bios_confirm_open) {   // valid dump, but not a BIOS this build supports
        launcher_model_bios_confirm_cancel(m);
        g.bios_bad = true;
        g.bios_note = "This BIOS is a different PlayStation model. This game supports SCPH-1001 (USA) or the "
                      "included free BIOS.";
    } else if (path && path[0] && !m->setup_bios_ok) {
        g.bios_bad = true;
        g.bios_note = m->setup_bios_detail[0] ? m->setup_bios_detail : "This file is not a usable BIOS.";
    }
}
static void pick_bios(LauncherModel* m) {
    static const char* pats[] = {"*.bin", "*.rom", "*.BIN"};
    char buf[1024] = {0};
    const int r = launcher_try_pick_file("Choose your PlayStation BIOS file", pats, 3, "BIOS file (.bin)", buf,
                                         sizeof(buf));
    if (r == 1 && buf[0]) use_bios(m, buf);
}
static void go(View v, int step = -1) {
    g.view = v;
    if (step >= 0) g.step = step;
    g.focus_req = true;
    g.note.clear();
}
// C670: the BIOS the player picked in this launcher -> Prepare (generate --bios; '' = the free OpenBIOS)
static void c670_pass_bios(LauncherModel* m) {
    if (!c653::install_mode()) return;
    c653::set_tool_env("C670_BIOS", (m->has_bios && m->setup_bios_ok) ? m->s.bios_path : "");
}
static void try_play(LauncherModel* m) {
    const Status st = status_of(m);
    if (st.mark == M_BAD) { go(V_WIZARD, st.step); return; }
    const c653::PrepState ps = c653::prep_state();
    if (ps.phase == c653::PREP_BUILDING || ps.phase == c653::PREP_CHECKING) { go(V_WIZARD, 5); return; }
    if (ps.phase == c653::PREP_DUE) {
        g.play_after_prep = true;
        c670_pass_bios(m);
        c653::prep_build_async();
        go(V_WIZARD, 5);
        return;
    }
    if (c653::install_mode()) {   // C670: the shell has no game code: start the built game (its own launcher plays)
        if (c653::game_exe().empty()) { go(V_WIZARD, 5); return; }
        if (c653::start_game(true)) m->action = LNG_ACTION_QUIT;
        else g.note = "The game could not be started. Run Prepare again.";
        return;
    }
    if (launcher_model_bios_blocks_play(m)) { launcher_model_bios_play_prompt(m); return; }
    if (!launcher_model_can_launch(m)) {
        g.note = "The Driver disc could not be checked yet: open Disc setup.";
        go(V_WIZARD, 1);
        return;
    }
    if (!launcher_model_prepare_rom_patch(m)) return;
    c674_before_play(m);   // C674: the hidden Fast Loading option is switched off (no-op when off / switch off)
    if (mod_commit_launch(m)) m->action = LNG_ACTION_LAUNCH;
    else g.note = m->mod_status[0] ? m->mod_status : "The selected Mods could not be applied.";
}

static void init_state(LauncherModel* m) {
    g.init = true;
    m->setup_wizard_open = false;   // the old setup wizard never opens under C653
    if (!c653::cfg().fresh) {
        c653::read_roster(g.slot);
        if (g.slot[0].empty() && m->rom_full[0]) g.slot[0] = m->rom_full;
    } else {
        launcher_model_set_rom(m, "");
        launcher_model_request_bios_path(m, "");
    }
    for (int s = 0; s < c653::kSlots; ++s) g.chk[s] = c653::identify(g.slot[s]);
    if (c653::install_mode()) {   // C670: the shell always shows the guide (its Mods / Settings would not reach the game)
        c653::tools_check();
        g.tools_seen = (int)c653::tools_state().phase;
        if (c653::tools_state().phase == c653::TOOLS_READY) c653::prep_check_async();
        const Status st = status_of(m);
        go(V_WIZARD, st.mark == M_BAD && st.step != ST_TOOLS ? 0 : st.mark == M_OK ? 6 : 0);
        return;
    }
    c653::prep_check_async();
    g.autoplay = c653::cfg().autoplay;   // C670: started by the shell's PLAY
    const Status st = status_of(m);
    if (st.mark == M_BAD || c653::cfg().fresh) go(V_WIZARD, 0);
    else go(V_MAIN);
}

// ---- shell ------------------------------------------------------------------------------------------------------------------
static void header(LauncherModel* m, ImVec2 o, float W) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    title_lockup(dl, add(o, ImVec2(46, 10)), 70.0f);
    const ImVec2 ts = text_size(f_title, 70.0f, "DRIVER");
    const ImVec2 tag = add(o, ImVec2(46 + ts.x + 34, 30));
    const ImVec2 tg = text_size(f_h2, 23.0f, "1 PRO");
    dl->AddRectFilled(tag, add(tag, ImVec2(tg.x + 20, tg.y + 10)), YEL, 3.0f);
    text_at(dl, f_h2, 23.0f, add(tag, ImVec2(10, 5)), BLACK, "1 PRO");
    if (!c674_on()) text_at(dl, f_small, 14.5f, add(tag, ImVec2(0, tg.y + 16)), MUTED, "your own discs");   // user 27.11.: no "8 cities" in the launcher
    // status pill (right)
    const Status st = status_of(m);
    const ImVec2 ss = text_size(f_bold, 17.0f, st.text.c_str());
    const float pw = ss.x + 56;
    const ImVec2 pa = add(o, ImVec2(W - 46 - pw, 34)), pb = add(pa, ImVec2(pw, 40));
    dl->AddRectFilled(pa, pb, IM_COL32(16, 16, 16, 230), 20.0f);
    dl->AddRect(pa, pb, st.mark == M_OK ? GOOD : st.mark == M_BAD ? BAD : WARN, 20.0f, 0, 1.5f);
    mark(dl, add(pa, ImVec2(22, 20)), 11, st.mark);
    text_at(dl, f_bold, 17.0f, add(pa, ImVec2(42, 20 - ss.y * 0.5f)), TXT, st.text.c_str());
    stripes(dl, add(o, ImVec2(0, 96)), add(o, ImVec2(W, 104)), 12.0f);
}
static void footer(ImVec2 o, float W, float H, const char* extra) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const char* t = "Mouse, keyboard (arrows, Enter, Esc = back) or controller (A = select, B = back)";
    text_at(dl, f_small, 14.5f, add(o, ImVec2(46, H - 30)), IM_COL32(120, 120, 120, 255), t);
    if (extra && extra[0]) {
        const ImVec2 es = text_size(f_small, 14.5f, extra);
        text_at(dl, f_small, 14.5f, add(o, ImVec2(W - 46 - es.x, H - 30)), IM_COL32(120, 120, 120, 255), extra);
    }
}
static bool back_pressed() {
    const ImGuiIO& io = ImGui::GetIO();
    if (io.WantTextInput) return false;
    return ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) ||
           ImGui::IsKeyPressed(ImGuiKey_Backspace, false);
}
static void focus_here() {
    if (g.focus_req) {
        ImGui::SetKeyboardFocusHere();
        g.focus_req = false;
    }
}

// ---- main screen ----------------------------------------------------------------------------------------------------------
static void disc_row(ImDrawList* dl, ImVec2 a, float w, int mk, const char* name, const char* value) {
    mark(dl, add(a, ImVec2(14, 16)), 12, mk);
    text_at(dl, f_bold, 17.0f, add(a, ImVec2(38, 2)), TXT, name);
    text_at(dl, f_small, 14.5f, add(a, ImVec2(38, 23)), mk == M_OK ? MUTED : mk == M_BAD ? BAD : WARN, value);
    (void)w;
}
static std::string slot_value(int s) {
    if (disc_ok(s)) return kC653Discs[g.chk[s].profile].title;
    if (g.chk[s].state == c653::DISC_BAD) return "wrong disc: " + g.chk[s].headline;
    if (g.chk[s].state == c653::DISC_MISSING) return "the image was moved or deleted";
    return slot_required(s) ? "missing (needed)" : "missing (needed for the Driver 2 cities)";
}
static std::string bios_value(LauncherModel* m) {
    if (!m->has_bios) return "built in";
    if (!m->s.bios_path[0]) return m->setup_bios_ok ? "the included free BIOS (OpenBIOS)" : "not available";
    const char* b = m->s.bios_path;
    for (const char* q = b; *q; ++q) if (*q == '/' || *q == '\\') b = q + 1;
    return std::string("your BIOS file ") + b + (m->setup_bios_ok ? "" : " - not usable");
}
// C702 (Infrastructure #256, user 27.11.): the main screen's disc card also lists the optional bonus discs (Driver beta
// V4.11, Euro Demo 43, Euro Demo 44): each marked optional; a missing one is drawn greyed with a short note of what it
// adds; never part of status_of() (a missing or wrong bonus disc never blocks 'Ready to play'). CHI_C702=1 (run_env);
// default OFF = the card as before.
static bool c702_on() { static const bool v = c674_env_on("CHI_C702"); return v; }
static float c702_bonus_rows(ImDrawList* dl, ImVec2 a, float rw, float y) {
    struct Row { int slot; const char* name; const char* adds; };
    static const Row rows[3] = {
        {4, "Driver beta V4.11", "the cut cutscene, beta music, skies and cars"},
        {3, "Euro Demo 43", "the beta Buick and the night-rain sky"},
        {5, "Euro Demo 44", "three beta cars and the rain sky"},
    };
    const ImU32 grey_name = IM_COL32(125, 125, 125, 255), grey_note = IM_COL32(105, 105, 105, 255);
    dl->AddLine(add(a, ImVec2(20, y - 6)), add(a, ImVec2(rw - 20, y - 6)), LINE);
    text_at(dl, f_bold, 17.0f, add(a, ImVec2(24, y + 4)), TXT, "Bonus discs");
    const ImVec2 hs = text_size(f_bold, 17.0f, "Bonus discs");
    text_at(dl, f_small, 14.5f, add(a, ImVec2(24 + hs.x + 8, y + 6)), MUTED, "optional");
    y += 34;
    for (const Row& r : rows) {
        const ImVec2 p = add(a, ImVec2(20, y));
        const bool ok = disc_ok(r.slot), bad = g.chk[r.slot].state == c653::DISC_BAD;
        mark(dl, add(p, ImVec2(14, 13)), 10, ok ? M_OK : bad ? M_WARN : M_EMPTY);
        text_at(dl, f_bold, 15.5f, add(p, ImVec2(38, 1)), ok || bad ? TXT : grey_name, r.name);
        const std::string note = ok ? std::string("Unlocks ") + r.adds
                                    : bad ? "wrong disc: " + g.chk[r.slot].headline
                                          : std::string("Add it for ") + r.adds;
        text_at(dl, f_small, 13.5f, add(p, ImVec2(38, 21)), ok ? MUTED : bad ? WARN : grey_note, note.c_str(), rw - 78);
        y += 40;
    }
    return y + 6;
}
static void draw_main(LauncherModel* m, ImVec2 o, float W, float H) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float left = 46, top = 130;
    const float colw = std::min(660.0f, (W - 46 * 2 - 40) * 0.58f);
    // PLAY
    const Status st = status_of(m);
    ImGui::SetCursorScreenPos(add(o, ImVec2(left, top)));
    focus_here();
    if (button("play", "PLAY", ImVec2(colw, 150), K_PRIMARY, f_title, 76.0f,
               st.mark == M_BAD ? "Something is missing - press to fix it" : nullptr,   // user 27.11.: no "8 cities"
               st.mark == M_BAD))
        try_play(m);
    ImGui::SetItemDefaultFocus();
    // status line
    mark(dl, add(o, ImVec2(left + 14, top + 178)), 13, st.mark);
    text_at(dl, f_h2, 23.0f, add(o, ImVec2(left + 38, top + 164)), st.mark == M_BAD ? BAD : TXT, st.text.c_str());
    if (!g.note.empty()) text_at(dl, f_small, 14.5f, add(o, ImVec2(left + 38, top + 194)), WARN, g.note.c_str(), colw);
    // tiles
    const float tw = (colw - 2 * 16) / 3.0f;
    ImGui::SetCursorScreenPos(add(o, ImVec2(left, top + 222)));
    if (tile("mods", "Mods", c674_on() ? "Cheats and extras" : "Cities, cheats and extras", ImVec2(tw, 150), 0)) {
        launcher_model_set_view(m, LNG_VIEW_MODS);
        go(V_PAGE);
    }
    ImGui::SameLine(0, 16);
    if (tile("settings", "Settings", "Picture, sound, controls", ImVec2(tw, 150), 1)) {
        launcher_model_set_view(m, LNG_VIEW_SETTINGS);
        go(V_PAGE);
    }
    ImGui::SameLine(0, 16);
    if (tile("discs", "Disc setup", "Your discs and BIOS", ImVec2(tw, 150), 2)) go(V_WIZARD, 0);
    ImGui::SetCursorScreenPos(add(o, ImVec2(left, top + 392)));
    if (button("ctrl", "Controllers & memory cards", ImVec2(colw * 0.55f, 46), K_SECONDARY)) {
        launcher_model_set_view(m, LNG_VIEW_DASHBOARD);
        go(V_PAGE);
    }
    if (c674_on()) {   // C674: Export ISO (greyed, coming later) next to it, the skip toggle on its own line below
        ImGui::SameLine(0, 16);
        c674_export_iso_button(ImVec2(colw - colw * 0.55f - 16, 46));
        ImGui::SetCursorScreenPos(add(o, ImVec2(left + 2, top + 454)));
    } else {
        ImGui::SameLine(0, 18);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 10);
    }
    bool skip = m->s.skip_launcher != 0;
    ImGui::PushFont(f_small);
    if (ImGui::Checkbox("Start the game directly next time", &skip)) launcher_model_request_skip_toggle(m);
    ImGui::PopFont();
    // right: your discs card
    const float rx = left + colw + 40, rw = W - rx - 46;
    if (rw > 260) {
        // C702: the optional bonus disc rows (c702_bonus_rows: line + heading 34 + 3 rows x 40 + 6 = 160). C727 (#270, user
        // probe 65): the C674 card (no city list) had only 120 of them -> Euro Demo 44's row sat below the panel's border;
        // the city-list card keeps 120 (its city block's spare room takes the rest).
        const float bonus_h = c702_on() ? (c674_on() ? 166.0f : 120.0f) : 0.0f;
        const ImVec2 a = add(o, ImVec2(rx, top)),
                     b = add(a, ImVec2(rw, (c674_on() ? 300.0f : 392.0f + 46.0f) + bonus_h));   // C674: no city list
        panel_box(dl, a, b, YEL);
        text_at(dl, f_h2, 23.0f, add(a, ImVec2(24, 16)), YEL, "YOUR DISCS");
        float y = 60;
        for (int s = 0; s < 3; ++s, y += 56) {
            const int mk = disc_ok(s) ? M_OK : (slot_required(s) || g.chk[s].state == c653::DISC_BAD) ? M_BAD : M_WARN;
            disc_row(dl, add(a, ImVec2(20, y)), rw - 40, mk, slot_name(s), slot_value(s).c_str());
        }
        disc_row(dl, add(a, ImVec2(20, y)), rw - 40, bios_ok(m) ? M_OK : M_BAD, "BIOS", bios_value(m).c_str());
        y += 66;
        if (c702_on()) y = c702_bonus_rows(dl, a, rw, y);
        if (c674_on()) return;   // C674: no city list (no "8 cities" idea)
        dl->AddLine(add(a, ImVec2(20, y)), add(a, ImVec2(rw - 20, y)), LINE);
        text_at(dl, f_bold, 17.0f, add(a, ImVec2(24, y + 12)), TXT, "Cities");
        text_at(dl, f_small, 14.5f, add(a, ImVec2(24, y + 36)), MUTED,
                "Driver: Miami, San Francisco, Los Angeles, New York", rw - 48);
        const bool d2 = disc_ok(1) && disc_ok(2);
        text_at(dl, f_small, 14.5f, add(a, ImVec2(24, y + 58)), d2 ? MUTED : IM_COL32(110, 110, 110, 255),
                d2 ? "Driver 2: Chicago, Havana, Las Vegas, Rio" : "Driver 2: Chicago, Havana, Las Vegas, Rio (needs both Driver 2 discs)",
                rw - 48);
    }
    (void)H;
}

// ---- wizard ---------------------------------------------------------------------------------------------------------------
static int step_mark(LauncherModel* m, int i) {
    if (i >= 1 && i <= 3) {
        const int s = i - 1;
        if (disc_ok(s)) return M_OK;
        if (g.chk[s].state == c653::DISC_BAD || g.chk[s].state == c653::DISC_MISSING) return M_BAD;
        return M_EMPTY;
    }
    if (i == 4) return bios_ok(m) ? M_OK : M_BAD;
    if (i == ST_TOOLS) {
        const c653::ToolsState ts = c653::tools_state();
        return ts.phase == c653::TOOLS_READY ? M_OK : ts.phase == c653::TOOLS_FAILED ? M_BAD : M_EMPTY;
    }
    if (i == 5) {
        if (c653::install_mode() ? !disc_ok(0) : (!disc_ok(1) || !disc_ok(2))) return M_EMPTY;   // nothing to prepare from yet
        const c653::PrepState ps = c653::prep_state();
        if (ps.phase == c653::PREP_CURRENT || ps.phase == c653::PREP_DONE || ps.phase == c653::PREP_SHIPPED) return M_OK;
        if (ps.phase == c653::PREP_FAILED || ps.phase == c653::PREP_NO_TOOL) return M_BAD;
        if (ps.phase == c653::PREP_NOT_INSTALLED) return M_WARN;
        return M_EMPTY;
    }
    return M_EMPTY;
}
static void rail(LauncherModel* m, ImVec2 a, float h) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float step_h = std::min(64.0f, h / order_n());
    for (int q = 0; q < order_n(); ++q) {
        const int i = order_at(q);
        const ImVec2 p = add(a, ImVec2(0, q * step_h));
        ImGui::SetCursorScreenPos(p);
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##st", ImVec2(250, step_h - 8), ImGuiButtonFlags_EnableNav)) go(V_WIZARD, i);
        const bool hov = ImGui::IsItemHovered(), foc = ImGui::IsItemFocused() && GImGui->NavCursorVisible;
        ImGui::PopID();
        const bool cur = i == g.step;
        if (cur) dl->AddRectFilled(p, add(p, ImVec2(250, step_h - 8)), IM_COL32(242, 194, 0, 40), 4.0f);
        if (hov || foc) dl->AddRect(p, add(p, ImVec2(250, step_h - 8)), foc ? IM_COL32(255, 255, 255, 255) : LINE, 4.0f,
                                    0, foc ? 2.0f : 1.0f);
        const ImVec2 c = add(p, ImVec2(22, (step_h - 8) * 0.5f));
        const int mk = step_mark(m, i);
        if (mk == M_OK || mk == M_BAD || mk == M_WARN) mark(dl, c, 13, mk);
        else {
            dl->AddCircleFilled(c, 13, cur ? YEL : IM_COL32(60, 60, 60, 255), 24);
            char n[4];
            std::snprintf(n, sizeof(n), "%d", q + 1);
            const ImVec2 ns = text_size(f_bold, 17.0f, n);
            text_at(dl, f_bold, 17.0f, ImVec2(c.x - ns.x * 0.5f, c.y - ns.y * 0.5f), cur ? BLACK : TXT, n);
        }
        if (q + 1 < order_n())
            dl->AddLine(add(c, ImVec2(0, 15)), add(c, ImVec2(0, step_h - 15)), IM_COL32(70, 70, 70, 255), 2.0f);
        text_at(dl, cur ? f_bold : f_body, 17.0f, add(p, ImVec2(46, (step_h - 8) * 0.5f - 10)), cur ? YEL : TXT,
                kStepNames[i]);
    }
}
static void status_box(const c653::DiscCheck& c, float w, bool required) {
    int mk = c.state == c653::DISC_OK ? M_OK : c.state == c653::DISC_EMPTY ? (required ? M_EMPTY : M_EMPTY) : M_BAD;
    std::string head = c.headline, det = c.detail;
    if (c.state == c653::DISC_EMPTY) {
        head = "No disc image chosen yet";
        det = required ? "Press the button above, or drag the .cue file onto this window."
                       : "Optional here, but without it the Driver 2 cities are not available.";
    }
    Card k;
    card_begin(k, w, mk == M_OK ? GOOD : mk == M_BAD ? BAD : IM_COL32(90, 90, 90, 255));
    const ImVec2 a = ImGui::GetCursorScreenPos();
    mark(ImGui::GetWindowDrawList(), add(a, ImVec2(16, 16)), 15, mk);
    ImGui::SetCursorScreenPos(add(a, ImVec2(44, 0)));
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w - 90);
    text_wrapped(f_h2, mk == M_BAD ? IM_COL32(255, 120, 110, 255) : TXT, head.c_str());
    text_wrapped(f_body, TXT, det.c_str());
    if (!c.path.empty()) text_wrapped(f_small, MUTED, c.path.c_str());
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    card_end(k);
}
static void kv(const char* k, const std::string& v, float kw = 150) {
    ImGui::PushFont(f_bold);
    ImGui::TextUnformatted(k);
    ImGui::PopFont();
    ImGui::SameLine(kw);
    ImGui::PushFont(f_body);
    ImGui::TextWrapped("%s", v.c_str());
    ImGui::PopFont();
}
static const char* region_text(const char* serial) {
    const std::string r = c653::region_of_volume(serial);
    if (r == "USA") return "USA / North America (NTSC)";
    if (r == "Europe") return "Europe (PAL)";
    if (r == "Japan") return "Japan";
    return "-";
}
static void rip_hint(int slot) {
    const bool d2 = slot == 1 || slot == 2;
    text_wrapped(f_body, TXT, "How to make a disc image from your own disc:");
    ImGui::Spacing();
    static const char* steps[] = {
        "1.  You need your original disc and a PC with a CD or DVD drive (an external USB drive works too).",
        "2.  Install a free disc copying (\"ripping\") program that can save a BIN/CUE image. If it asks for a mode, "
        "choose \"raw\" or \"2352 bytes per sector\".",
        "3.  Put the disc in the drive and choose \"Create image from disc\" (the name differs between programs). "
        "Pick BIN/CUE as the format and save it, for example in Documents\\Driver discs.",
        "4.  You get two files: a small .cue file and a large .bin file (several hundred MB). Keep both in the same folder.",
        "5.  Come back here and press \"Choose disc image...\" and pick the .cue file, or drag it onto this window.",
    };
    for (const char* s : steps) text_wrapped(f_body, IM_COL32(215, 215, 215, 255), s);
    if (d2)
        text_wrapped(f_body, IM_COL32(215, 215, 215, 255),
                     "Driver 2 comes on two discs: copy each disc on its own, so you get two .cue + .bin pairs.");
    ImGui::Spacing();
    text_wrapped(f_small, MUTED, "Only use copies of discs you own. ISO, CHD and compressed files do not work here: "
                                 "make a BIN/CUE copy.");
}
static void version_box(int slot, float w) {
    const C653DiscProfile* p = prof_of_slot(slot);
    if (!p) return;
    Card k;
    card_begin(k, w);
    text_wrapped(f_h2, YEL, "Which version do I need?");
    ImGui::Spacing();
    kv("Game", p->title);
    kv("Region", region_text(p->serial));
    kv("Serial", std::string(p->serial) + "  (printed on the disc and on the spine of the case)");
    kv("Version", "The version number is not printed on the disc: the game checks it when you add the image.");
    kv("Not accepted", "The European (PAL) and Japanese versions (other serials), and any release whose game program "
                       "differs from this one. You see a red cross and the reason when a wrong disc is added.");
    card_end(k);
}
static void advanced_box(int slot, float w) {
    const C653DiscProfile* p = prof_of_slot(slot);
    if (!p) return;
    Card k;
    card_begin(k, w);
    kv("Checked file", std::string(p->exe) + " on the disc (volume " + p->volume + ")", 190);
    kv("Accepted MD5", p->exe_md5, 190);
    if (p->image_md5[0]) kv("Known good .bin MD5", std::string(p->image_md5) + "  (reference only)", 190);
    const c653::DiscCheck& c = g.tried[slot].state != c653::DISC_EMPTY ? g.tried[slot] : g.chk[slot];
    if (!c.volume.empty()) kv("Your image", "volume " + c.volume + (c.exe_md5.empty() ? "" : ", MD5 " + c.exe_md5), 190);
    if (!c.path.empty()) kv("File", c.path, 190);
    text_wrapped(f_small, MUTED, "A copy whose other bytes differ but that carries the same files is accepted (same "
                                 "rule as the city builder, driver_personal/chicago/inputs.py).");
    card_end(k);
}
static bool nav_row(const char* next_label, bool next_ok, bool show_back = true, const char* skip_label = nullptr,
                    bool* skip = nullptr) {
    bool next = false;
    if (show_back) {
        if (button("back", "< Back", ImVec2(150, 50), K_GHOST)) go(V_WIZARD, prev_step(g.step));
        ImGui::SameLine(0, 16);
    }
    if (skip_label && skip) {
        *skip = button("skip", skip_label, ImVec2(300, 50), K_SECONDARY);
        ImGui::SameLine(0, 16);
    }
    if (next_label) next = button("next", next_label, ImVec2(220, 50), K_PRIMARY, f_h2, 23.0f, nullptr, !next_ok) && next_ok;
    return next;
}
static void wizard_disc_step(LauncherModel* m, int slot, float w) {
    const bool req = slot_required(slot);
    static const char* heads[3] = {"Add your Driver disc", "Add Driver 2 - disc 1", "Add Driver 2 - disc 2"};
    static const char* intro[3] = {
        "Driver is the game you will play. Choose the disc image you made from your own Driver disc.",
        "Driver 2 brings the cities Chicago, Havana, Las Vegas and Rio. Its discs are only read to build those cities: "
        "the game itself runs from the Driver disc.",
        "The second Driver 2 disc. It is read together with disc 1 to build the Driver 2 cities."};
    text_wrapped(f_h1, TXT, heads[slot]);
    text_wrapped(f_body, IM_COL32(205, 205, 205, 255), intro[slot]);
    ImGui::Dummy(ImVec2(0, 8));
    focus_here();
    if (button("choose", "Choose disc image...", ImVec2(330, 70), K_PRIMARY, f_h2, 23.0f)) pick_disc(m, slot);
    ImGui::SameLine(0, 20);
    {   // drop zone
        const ImVec2 a = ImGui::GetCursorScreenPos(), sz(std::max(200.0f, w - 350), 70), b = add(a, sz);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImU32 dc = IM_COL32(120, 120, 120, 255);
        for (float x = a.x; x < b.x; x += 16) {
            dl->AddLine(ImVec2(x, a.y), ImVec2(std::min(x + 8, b.x), a.y), dc, 2.0f);
            dl->AddLine(ImVec2(x, b.y), ImVec2(std::min(x + 8, b.x), b.y), dc, 2.0f);
        }
        for (float y = a.y; y < b.y; y += 16) {
            dl->AddLine(ImVec2(a.x, y), ImVec2(a.x, std::min(y + 8, b.y)), dc, 2.0f);
            dl->AddLine(ImVec2(b.x, y), ImVec2(b.x, std::min(y + 8, b.y)), dc, 2.0f);
        }
        const char* t = "or drag the .cue file here";
        const ImVec2 ts = text_size(f_bold, 17.0f, t);
        text_at(dl, f_bold, 17.0f, ImVec2(a.x + (sz.x - ts.x) * 0.5f, a.y + (sz.y - ts.y) * 0.5f), MUTED, t);
        ImGui::Dummy(sz);
    }
    ImGui::Dummy(ImVec2(0, 6));
    const c653::DiscCheck& shown = g.tried[slot].state != c653::DISC_EMPTY ? g.tried[slot] : g.chk[slot];
    status_box(shown, w, req);
    if (g.tried[slot].state != c653::DISC_EMPTY && disc_ok(slot))
        text_wrapped(f_small, MUTED, (std::string("Still saved from before: ") + g.chk[slot].headline).c_str());
    if (!g.note.empty()) text_wrapped(f_bold, WARN, g.note.c_str());
    if (!disc_ok(slot) && g.slot[slot].empty() && !g.hint_open[g.step] && g.tried[slot].state == c653::DISC_EMPTY)
        g.hint_open[g.step] = true;   // first visit of an empty step: the hint is open
    toggle("hint", "Where do I get this?", &g.hint_open[g.step]);
    if (g.hint_open[g.step]) {
        Card k;
        card_begin(k, w);
        rip_hint(slot);
        card_end(k);
    }
    version_box(slot, w);
    toggle("adv", "Advanced details", &g.adv_open[g.step]);
    if (g.adv_open[g.step]) advanced_box(slot, w);
}
static void wizard_bios_step(LauncherModel* m, float w) {
    text_wrapped(f_h1, TXT, "PlayStation BIOS (optional)");
    text_wrapped(f_body, IM_COL32(205, 205, 205, 255),
                 "The BIOS is the PlayStation's start-up program. The game comes with a free replacement (OpenBIOS), "
                 "so most players can simply press Next.");
    ImGui::Dummy(ImVec2(0, 8));
    const bool free_bios = !m->s.bios_path[0];
    const float cw = (w - 20) * 0.5f;
    focus_here();
    if (button("free", free_bios ? "Free BIOS  (selected)" : "Use the free BIOS", ImVec2(cw, 70),
               free_bios ? K_PRIMARY : K_SECONDARY, f_h2, 23.0f, "Included with the game - recommended"))
        use_bios(m, "");
    ImGui::SameLine(0, 20);
    if (button("own", free_bios ? "Use my own BIOS file..." : "My own BIOS  (selected)", ImVec2(cw, 70),
               free_bios ? K_SECONDARY : K_PRIMARY, f_h2, 23.0f, "From your own PlayStation (SCPH-1001)"))
        pick_bios(m);
    ImGui::Dummy(ImVec2(0, 6));
    {
        Card k;
        const bool ok = bios_ok(m) && !g.bios_bad;
        card_begin(k, w, ok ? GOOD : BAD);
        const ImVec2 a = ImGui::GetCursorScreenPos();
        mark(ImGui::GetWindowDrawList(), add(a, ImVec2(16, 16)), 15, ok ? M_OK : M_BAD);
        ImGui::SetCursorScreenPos(add(a, ImVec2(44, 0)));
        ImGui::BeginGroup();
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w - 90);
        text_wrapped(f_h2, TXT, ("Using " + bios_value(m)).c_str());
        if (g.bios_bad) text_wrapped(f_body, IM_COL32(255, 120, 110, 255), g.bios_note.c_str());
        else if (m->setup_bios_detail[0]) text_wrapped(f_small, MUTED, m->setup_bios_detail);
        ImGui::PopTextWrapPos();
        ImGui::EndGroup();
        card_end(k);
    }
    toggle("hint", "Where do I get this?", &g.hint_open[g.step]);
    if (g.hint_open[g.step]) {
        Card k;
        card_begin(k, w);
        text_wrapped(f_body, TXT,
                     "You do not need your own BIOS: the included free BIOS works. If you want the original one, it "
                     "has to come from your own PlayStation.");
        ImGui::Spacing();
        text_wrapped(f_body, IM_COL32(215, 215, 215, 255),
                     "A BIOS file is a copy of the chip inside your console. It is made by running a small homebrew "
                     "\"BIOS dump\" program on your own PlayStation, which needs a way to start homebrew on it (for "
                     "example a modchip or a memory-card exploit). This is for experienced users: if it sounds "
                     "complicated, keep the free BIOS.");
        ImGui::Spacing();
        kv("Accepted", "SCPH-1001 (USA, BIOS v2.2), file size 512 KB, CRC32 37157331 (the game checks it).", 150);
        kv("Not accepted", "Other PlayStation models: this build only contains the SCPH-1001 BIOS and the free one.",
           150);
        card_end(k);
    }
}
static void wizard_prep_step(LauncherModel* m, float w) {
    const c653::Cfg& c = c653::cfg();
    const c653::PrepState ps = c653::prep_state();
    if (c653::install_mode()) {
        text_wrapped(f_h1, TXT, "Build your game");
        text_wrapped(f_body, IM_COL32(205, 205, 205, 255),
                     "Driver 1 Pro now builds the game from your Driver disc, then Chicago, Havana, Las Vegas and Rio "
                     "from your Driver 2 discs. This is needed once (and again after an update). The game itself takes "
                     "a few minutes, the Driver 2 cities about an hour. You can keep using your PC.");
    } else
    text_wrapped(f_h1, TXT, "Prepare the Driver 2 cities");
    if (c653::install_mode()) {
    } else if (!c.prelaunch.empty())
        text_wrapped(f_body, IM_COL32(205, 205, 205, 255),
                     "The game now builds Chicago, Havana, Las Vegas and Rio from your Driver 2 discs. This is needed "
                     "once (and again after an update) and takes about 30 minutes. You can keep using your PC.");
    else
        text_wrapped(f_body, IM_COL32(205, 205, 205, 255),
                     "This copy of the game comes with the Driver 2 cities already prepared.");
    ImGui::Dummy(ImVec2(0, 8));
    const bool busy = ps.phase == c653::PREP_BUILDING || ps.phase == c653::PREP_CHECKING;
    const int mk = (ps.phase == c653::PREP_CURRENT || ps.phase == c653::PREP_DONE || ps.phase == c653::PREP_SHIPPED) ? M_OK
                   : (ps.phase == c653::PREP_FAILED || ps.phase == c653::PREP_NO_TOOL) ? M_BAD
                   : M_WARN;
    Card k;
    card_begin(k, w, mk == M_OK ? GOOD : mk == M_BAD ? BAD : WARN);
    const ImVec2 a = ImGui::GetCursorScreenPos();
    mark(ImGui::GetWindowDrawList(), add(a, ImVec2(16, 16)), 15, mk);
    ImGui::SetCursorScreenPos(add(a, ImVec2(44, 0)));
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w - 90);
    text_wrapped(f_h2, TXT, ps.status.empty() ? "Checking..." : ps.status.c_str());
    if (ps.phase == c653::PREP_BUILDING) {
        ImGui::Dummy(ImVec2(0, 4));
        const ImVec2 pa = ImGui::GetCursorScreenPos();
        progress(ImGui::GetWindowDrawList(), pa, ImVec2(w - 100, 22), ps.frac, true);
        ImGui::Dummy(ImVec2(w - 100, 26));
        const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        char t[96];
        if (c653::install_mode())   // C670: the backend's title line carries the part's time; under the bar only the percent
            std::snprintf(t, sizeof(t), "%d%%", (int)(ps.frac * 100.0f));
        else
            std::snprintf(t, sizeof(t), "%d%%  -  running for %d min", (int)(ps.frac * 100.0f), (int)((now - ps.started) / 60.0));
        if (c653::install_mode()) {   // C670: an activity spinner next to the line (visible life between percent steps)
            ImDrawList* sdl = ImGui::GetWindowDrawList();
            const ImVec2 sp = ImGui::GetCursorScreenPos();
            const ImVec2 c(sp.x + 8.0f, sp.y + 9.0f);
            const float a0 = (float)ImGui::GetTime() * 6.0f;
            sdl->PathArcTo(c, 7.0f, a0, a0 + 4.2f, 20);
            sdl->PathStroke(YEL, 0, 2.5f);
            ImGui::SetCursorScreenPos(ImVec2(sp.x + 24.0f, sp.y));
        }
        text_wrapped(f_small, MUTED, t);
        if (c653::install_mode() && ps.frac >= 0.10f)   // C670: the long part (the Driver 2 cities)
            text_wrapped(f_small, MUTED,
                         "This part takes a while (about an hour the first time). You can keep using your PC. Finished "
                         "parts are kept: if you close the launcher, Prepare continues where it stopped.");
    }
    if (ps.phase == c653::PREP_NO_TOOL)
        text_wrapped(f_body, TXT, c653::install_mode()
                                      ? "The tools are not installed yet: go back to the Tools step."
                                      : "Install Python 3 (python.org), then start the game again. Driver's own cities "
                                        "work without it.");
    if (ps.phase == c653::PREP_FAILED)
        text_wrapped(f_body, TXT, c653::install_mode()
                                      ? "Nothing was changed on your PC. The details are in install_log.txt in the "
                                        "Driver 1 Pro folder. Press 'Prepare now' to try again."
                                      : "Driver's own cities still work. The details are in setup_cache/logs/auto.log.");
    if (ps.phase == c653::PREP_NOT_INSTALLED)
        text_wrapped(f_body, TXT, c674_on() ? "You can play Driver's own cities." : "You can play Driver's four cities.");
    if (c653::install_mode() && !disc_ok(0))
        text_wrapped(f_small, BAD, "Add your Driver disc first (step 3): the game is built from it.");
    if (!disc_ok(1) || !disc_ok(2))
        text_wrapped(f_small, WARN, c674_on() ? "Without both Driver 2 discs only Driver's own cities are available."
                                              : "Without both Driver 2 discs only Driver's four cities are available.");
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    card_end(k);
    focus_here();
    const bool can_build = !c653::install_mode() || (disc_ok(0) && c653::tools_state().phase == c653::TOOLS_READY);
    if (!c.prelaunch.empty() && !busy && can_build && (ps.phase == c653::PREP_DUE || ps.phase == c653::PREP_FAILED))
        if (button("build", "Prepare now", ImVec2(260, 56), K_PRIMARY, f_h2, 23.0f)) {
            c670_pass_bios(m);
            c653::prep_build_async();
        }
    if (!busy && ps.phase != c653::PREP_DUE) {
        if (!c.prelaunch.empty() && (ps.phase == c653::PREP_FAILED || ps.phase == c653::PREP_DUE)) ImGui::SameLine(0, 16);
        if (button("recheck", "Check again", ImVec2(200, 56), K_SECONDARY)) c653::prep_check_async();
    }
    if (g.play_after_prep && (ps.phase == c653::PREP_DONE || ps.phase == c653::PREP_CURRENT)) {
        g.play_after_prep = false;
        go(V_WIZARD, 6);
    }
    (void)m;
}
static void wizard_welcome(LauncherModel* m, float w) {
    text_wrapped(f_h1, TXT, "Welcome! Let's get your game ready.");
    text_wrapped(f_body, IM_COL32(205, 205, 205, 255),
                 c674_on() ? "Driver 1 Pro plays the original Driver from copies of your own discs, with extras: the Driver 2 "
                             "cities (from your Driver 2 discs), cheats and options for today's PCs."
                           : "Driver 1 Pro plays the original Driver - Miami, San Francisco, Los Angeles and New York - plus "
                             "Driver 2's Chicago, Havana, Las Vegas and Rio from your Driver 2 discs. It runs from copies of "
                             "your own discs.");   // user 27.11.: no city count
    ImGui::Dummy(ImVec2(0, 10));
    text_wrapped(f_h2, YEL, "What you need");
    ImGui::Dummy(ImVec2(0, 4));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float cw = (w - 3 * 14) / 4.0f;
    const ImVec2 a = ImGui::GetCursorScreenPos();
    for (int i = 0; i < 4; ++i) {
        const ImVec2 p = add(a, ImVec2(i * (cw + 14), 0)), q = add(p, ImVec2(cw, 150));
        panel_box(dl, p, q);
        if (i < 3) disc_icon(dl, add(p, ImVec2(cw * 0.5f, 42)), 28,
                             i == 0 ? IM_COL32(210, 170, 40, 255) : IM_COL32(150, 160, 175, 255));
        else gear_icon(dl, add(p, ImVec2(cw * 0.5f, 42)), 22, IM_COL32(150, 150, 150, 255));
        const C653DiscProfile* pr = i < 3 ? prof_of_slot(i) : nullptr;
        const char* name = i < 3 ? slot_name(i) : "BIOS (optional)";
        const ImVec2 ns = text_size(f_bold, 17.0f, name);
        text_at(dl, f_bold, 17.0f, ImVec2(p.x + (cw - ns.x) * 0.5f, p.y + 80), TXT, name);
        const char* sub = pr ? pr->serial : "free one included";
        const ImVec2 ss = text_size(f_small, 14.5f, sub);
        text_at(dl, f_small, 14.5f, ImVec2(p.x + (cw - ss.x) * 0.5f, p.y + 104), MUTED, sub);
        if (i < 3) {
            const int mk = disc_ok(i) ? M_OK : M_EMPTY;
            if (mk == M_OK) mark(dl, add(p, ImVec2(cw - 18, 18)), 10, M_OK);
        }
    }
    ImGui::Dummy(ImVec2(w, 160));
    text_wrapped(f_body, IM_COL32(205, 205, 205, 255),
                 c653::cfg().prelaunch.empty()
                     ? "If your disc images are ready, setup takes a few minutes. If you only have the physical "
                       "discs, each step explains how to copy them to your PC."
                     : "If your disc images are ready, setup takes a few minutes. Building the Driver 2 cities then runs "
                       "for about an hour, and you can keep using your PC. If you only have the physical discs, each "
                       "step explains how to copy them to your PC.");   // Strategy 27.11.: honest Prepare time
    ImGui::Dummy(ImVec2(0, 10));
    focus_here();
    if (button("start", "Let's start", ImVec2(260, 60), K_PRIMARY, f_h2, 23.0f)) go(V_WIZARD, next_step(0));
    (void)m;
}
static void wizard_play_step(LauncherModel* m, float w) {
    const Status st = status_of(m);
    text_wrapped(f_h1, TXT, st.mark == M_BAD ? "Almost there" : "All set!");
    ImGui::Dummy(ImVec2(0, 6));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 a = ImGui::GetCursorScreenPos();
    for (int s = 0; s < 3; ++s) {
        const int mk = disc_ok(s) ? M_OK : (slot_required(s) || g.chk[s].state == c653::DISC_BAD) ? M_BAD : M_WARN;
        disc_row(dl, add(a, ImVec2(0, s * 50.0f)), w, mk, slot_name(s), slot_value(s).c_str());
    }
    disc_row(dl, add(a, ImVec2(0, 150)), w, bios_ok(m) ? M_OK : M_BAD, "BIOS", bios_value(m).c_str());
    ImGui::Dummy(ImVec2(w, 206));
    mark(dl, add(ImGui::GetCursorScreenPos(), ImVec2(14, 14)), 13, st.mark);
    ImGui::SetCursorScreenPos(add(ImGui::GetCursorScreenPos(), ImVec2(38, 0)));
    text_wrapped(f_h2, st.mark == M_BAD ? BAD : TXT, st.text.c_str());
    ImGui::Dummy(ImVec2(0, 12));
    focus_here();
    if (button("play", "PLAY", ImVec2(std::min(w, 520.0f), 110), K_PRIMARY, f_title, 64.0f,
               st.mark == M_BAD ? "Something is missing - press to fix it" : nullptr, st.mark == M_BAD))
        try_play(m);
}
// C670: the Tools step (installed / portable shell): what Driver 1 Pro needs on this PC, installed into its own folder
static void wizard_tools_step(LauncherModel* m, float w) {
    const c653::ToolsState ts = c653::tools_state();
    text_wrapped(f_h1, TXT, "Install the tools");
    text_wrapped(f_body, IM_COL32(205, 205, 205, 255),
                 "Driver 1 Pro builds the game on your PC from your own disc. For that it needs a few free tools: "
                 "Python (python.org), Driver Recompiled 0.3.6 and its build tools (GitHub). They are downloaded from "
                 "their official sites (about 290 MB, checked with a fingerprint) and go into the Driver 1 Pro folder "
                 "only: nothing is installed on Windows itself.");
    ImGui::Dummy(ImVec2(0, 8));
    const int mk = ts.phase == c653::TOOLS_READY ? M_OK : ts.phase == c653::TOOLS_FAILED ? M_BAD : M_WARN;
    Card k;
    card_begin(k, w, mk == M_OK ? GOOD : mk == M_BAD ? BAD : WARN);
    const ImVec2 a = ImGui::GetCursorScreenPos();
    mark(ImGui::GetWindowDrawList(), add(a, ImVec2(16, 16)), 15, mk);
    ImGui::SetCursorScreenPos(add(a, ImVec2(44, 0)));
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w - 90);
    text_wrapped(f_h2, TXT, ts.status.empty() ? "Checking..." : ts.status.c_str());
    if (ts.phase == c653::TOOLS_INSTALLING) {
        ImGui::Dummy(ImVec2(0, 4));
        progress(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos(), ImVec2(w - 100, 22), ts.frac, true);
        ImGui::Dummy(ImVec2(w - 100, 26));
        char t[64];
        std::snprintf(t, sizeof(t), "%d%%", (int)(ts.frac * 100.0f));
        text_wrapped(f_small, MUTED, t);
    }
    if (ts.phase == c653::TOOLS_MISSING && !ts.missing.empty())
        text_wrapped(f_body, TXT, ("Still needed: " + ts.missing + ".").c_str());
    if (ts.phase == c653::TOOLS_FAILED) {
        text_wrapped(f_body, TXT, ts.fail.c_str());
        ImGui::Dummy(ImVec2(0, 4));
        text_wrapped(f_small, MUTED,
                     "The first setup needs an internet connection. If a download keeps failing, the official pages "
                     "are: python.org/downloads (Python 3.13), github.com/alexbeavs-ps1-ports/driver-recomp/releases "
                     "(v0.3.6) and github.com/RetroPortingToolKit/RetroPorting-Toolchains/releases (v1.0.14). Then "
                     "press 'Try again'. Details: install_log.txt in the Driver 1 Pro folder.");
    }
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    card_end(k);
    focus_here();
    if (ts.phase != c653::TOOLS_INSTALLING && ts.phase != c653::TOOLS_READY) {
        if (button("tinstall", ts.phase == c653::TOOLS_FAILED ? "Try again" : "Install required tools", ImVec2(330, 56),
                   K_PRIMARY, f_h2, 23.0f))
            c653::tools_install_async();
        ImGui::SameLine(0, 16);
        if (button("trecheck", "Check again", ImVec2(200, 56), K_SECONDARY)) c653::tools_check();
    }
    (void)m;
}
static void draw_wizard(LauncherModel* m, ImVec2 o, float W, float H) {
    if (c653::install_mode()) {   // C670: tools arrived -> check the game build once
        const int tp = (int)c653::tools_state().phase;
        if (tp != g.tools_seen) {
            g.tools_seen = tp;
            if (tp == c653::TOOLS_READY && !c653::prep_busy()) c653::prep_check_async();
        }
    }
    rail(m, add(o, ImVec2(46, 130)), H - 130 - 110);
    const float x0 = 46 + 250 + 36, w = W - x0 - 46;
    ImGui::SetCursorScreenPos(add(o, ImVec2(x0, 124)));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(0, 0, 0, 0));
    ImGui::BeginChild("##wz", ImVec2(w + 12, H - 124 - 104), ImGuiChildFlags_NavFlattened);
    const float cw = w - 20;
    ImGui::PushTextWrapPos(cw);
    switch (g.step) {
        case 0: wizard_welcome(m, cw); break;
        case 1: case 2: case 3: wizard_disc_step(m, g.step - 1, cw); break;
        case 4: wizard_bios_step(m, cw); break;
        case 5: wizard_prep_step(m, cw); break;
        case ST_TOOLS: wizard_tools_step(m, cw); break;
        default: wizard_play_step(m, cw); break;
    }
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(0, 20));
    ImGui::EndChild();
    ImGui::PopStyleColor();
    // bottom navigation
    ImGui::SetCursorScreenPos(add(o, ImVec2(x0, H - 92)));
    if (g.step == 0) {
        if (!c653::install_mode() && button("tomain", "Go to the main screen", ImVec2(300, 50), K_GHOST)) go(V_MAIN);
    } else if (g.step == ST_TOOLS) {
        if (nav_row("Next  >", c653::tools_state().phase == c653::TOOLS_READY)) go(V_WIZARD, next_step(ST_TOOLS));
    } else if (g.step >= 1 && g.step <= 3) {
        const int s = g.step - 1;
        bool skip = false;
        const bool optional = !slot_required(s) && !disc_ok(s);
        if (nav_row("Next  >", disc_ok(s), true, optional ? "Skip (Driver's cities only)" : nullptr, &skip))
            go(V_WIZARD, next_step(g.step));
        if (skip) go(V_WIZARD, next_step(g.step));
    } else if (g.step == 4) {
        if (nav_row("Next  >", bios_ok(m))) go(V_WIZARD, 5);
    } else if (g.step == 5) {
        const c653::PrepState ps = c653::prep_state();
        const bool busy = ps.phase == c653::PREP_BUILDING || ps.phase == c653::PREP_CHECKING;
        const bool due = c653::c762_fix_on() && (ps.phase == c653::PREP_DUE || ps.phase == c653::PREP_FAILED);   // C762
        if (nav_row("Next  >", !busy && !due)) go(V_WIZARD, 6);
    } else {
        nav_row(nullptr, false);
        ImGui::SameLine(0, 16);
        if (!c653::install_mode() && button("main", "Go to the main screen", ImVec2(300, 50), K_SECONDARY)) go(V_MAIN);
    }
    if (back_pressed()) {
        if (g.step > 0) go(V_WIZARD, prev_step(g.step));
        else if (!c653::install_mode()) go(V_MAIN);
    }
}

#include "launcher_c661.inl"   // C661: the reworked Settings + Mods pages
#include "launcher_c674.inl"   // C674 / C675 (#234): launcher round 3, controllers + memory cards (switches inside)
#include "launcher_c762.inl"   // C762 (#293): honest first setup (CHI_C762_FIX) + the new setup guide (CHI_C762)

// ---- reused pages (Mods / Settings / Controllers & memory cards) ---------------------------------------------------------
static void draw_page(LauncherModel* m, ImVec2 o, float W, float H) {
    const char* title = m->view == LNG_VIEW_MODS ? "MODS"
                        : m->view == LNG_VIEW_SETTINGS ? "SETTINGS"
                        : m->view == LNG_VIEW_CONTROLLER ? "CONTROLLER"
                        : m->view == LNG_VIEW_CREDITS ? "CREDITS"
                        : "CONTROLLERS & MEMORY CARDS";
    ImGui::SetCursorScreenPos(add(o, ImVec2(46, 118)));
    focus_here();
    bool back = button("pgback", "< Back", ImVec2(130, 44), K_SECONDARY);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    text_at(dl, f_h1, 34.0f, add(o, ImVec2(46 + 150, 120)), YEL, title);
    if (m->view == LNG_VIEW_SETTINGS && launcher_model_can_restore_defaults(m)) {
        ImGui::SetCursorScreenPos(add(o, ImVec2(W - 46 - 190, 118)));
        if (button("restore", "Restore defaults", ImVec2(190, 44), K_GHOST)) launcher_model_request_restore_defaults(m);
    }
    const bool c661_page = c661_on() && (m->view == LNG_VIEW_MODS || m->view == LNG_VIEW_SETTINGS);
    const bool c675_page_on = c675_on() && (m->view == LNG_VIEW_DASHBOARD || m->view == LNG_VIEW_CONTROLLER);
    if (c675_page_on) {   // C675: the rebuilt Controllers & memory cards page
        if (m->view == LNG_VIEW_CONTROLLER) launcher_model_set_view(m, LNG_VIEW_DASHBOARD);
        c675_page(m, o, W, H);
    } else if (c661_page) {   // C661: grouped plain-language pages (own rail + panel)
        if (m->view == LNG_VIEW_SETTINGS) c661_settings(m, o, W, H);
        else c661_mods(m, o, W, H);
    } else {
        ImGui::SetCursorScreenPos(add(o, ImVec2(46, 176)));
        ImGui::PushStyleColor(ImGuiCol_ChildBg, IM_COL32(10, 10, 10, 215));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 14));
        ImGui::BeginChild("##page", ImVec2(W - 92, H - 176 - 48), ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened);
        switch (m->view) {
            case LNG_VIEW_MODS: draw_mods(m, g_dt); break;
            case LNG_VIEW_SETTINGS: draw_settings(m, g_dt); break;
            case LNG_VIEW_CONTROLLER: draw_controller(m, g_dt); break;
            case LNG_VIEW_CREDITS: draw_credits(m, g_dt); break;
            default: draw_dashboard(m, g_dt, (int)(W - 92)); break;
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }
    if (back_pressed() && !m->capturing && !m->hk_capturing && !m->camera_capturing &&
        ImGui::GetTime() >= g_c675_nav_hold_until)   // C675: not the press that was just bound
        back = true;
    if (back) {
        if (m->view == LNG_VIEW_CONTROLLER) launcher_model_set_view(m, LNG_VIEW_DASHBOARD);
        else { launcher_model_set_view(m, LNG_VIEW_DASHBOARD); go(V_MAIN); }
    }
}

// ---- entry points (called from launcher_imgui.cpp) ------------------------------------------------------------------------
static void draw(LauncherModel* m, const LauncherTheme& th) {
    if (!g.init) init_state(m);
    if (c675_on()) {
        c675_frame(m);   // C675: USB <-> Bluetooth profile carry-over (writes only when it copies)
        if (m->capturing) g_c675_nav_hold_until = ImGui::GetTime() + 0.6;
    }
    if (g.autoplay && !c653::prep_busy()) {   // C670: hand-over from the shell
        const c653::PrepPhase ph = c653::prep_state().phase;
        if (ph != c653::PREP_IDLE && ph != c653::PREP_CHECKING) {
            g.autoplay = false;
            if (status_of(m).mark != M_BAD) try_play(m);
        }
    }
    const LauncherTheme* prev_th = g_th;   // reused pages read the global theme (section headings): Driver colours
    g_th = &g_dt;
    c762_frame(m);   // C762: keep awake, controller pick, discs found on this PC (inert with the switches off)
    std::string drop;
    while (c653::pop_drop(&drop))
        if (!c762_drop(drop))   // C762 guide: a dropped folder is searched for the discs
            accept_disc(m, drop, (g.view == V_WIZARD && g.step >= 1 && g.step <= 3 && !c762_guide()) ? g.step - 1 : -1);
    ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 o = vp->Pos, S = vp->Size;
    map_backdrop(ImGui::GetBackgroundDrawList(), o, S);
    ImGui::SetNextWindowPos(o);
    ImGui::SetNextWindowSize(S);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("##c653", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoBringToFrontOnFocus |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleVar();
    ImGui::PushFont(f_body);
    if (c762_guide()) {   // C762: the new setup guide (look A) replaces the shell's wizard
        c762_draw(m, o, S.x, S.y);
    } else {
        header(m, o, S.x);
    }
    if (c762_guide()) {
    } else if (g.view == V_MAIN) {
        draw_main(m, o, S.x, S.y);
    } else if (g.view == V_WIZARD) {
        draw_wizard(m, o, S.x, S.y);
    } else {
        draw_page(m, o, S.x, S.y);
    }
    {   // driver_personal C711: the launcher's one plain line when this PC has no usable Vulkan (main.cpp D1P_C711_NOTE)
        const char* c711_note = std::getenv("D1P_C711_NOTE");
        footer(o, S.x, S.y, g.view == V_WIZARD && !c653::install_mode() ? "Disc setup can be opened again from the main screen"
                                                                          : (c711_note ? c711_note : ""));
    }
    // the framework's own dialogs (BIOS mismatch, skip-launcher confirm, restore defaults, file browser fallback)
    draw_bios_confirm_modal(m, g_dt);
    draw_bios_play_modal(m, g_dt);
    draw_standalone_builtin_rom_picker(m, g_dt);
    draw_skip_modal(m);
    draw_restore_defaults_modal(m);
    if (m->tpak_slots > 0) draw_tpak_modal(m, g_dt);
    c762_close_modal(m);   // C762: ask before closing while the game is being built
    ImGui::PopFont();
    ImGui::End();
    g_th = prev_th;
    (void)th;
}

// LNG_SCRIPT extension commands (tests / proof sheets): c653:view:main|wizard|mods|settings|controllers,
// c653:step:N, c653:drop:PATH, c653:pick:SLOT:PATH, c653:bios:free|PATH, c653:hint:0|1, c653:adv:0|1, c653:play,
// c653:prep:check|build, C670: c653:tools:install|check
static int script_cmd(LauncherPlatform* p, LauncherModel* m, const char* c) {
    (void)p;
    if (std::strncmp(c, "c653:", 5) != 0 || !c653::active()) return 0;
    if (!g.init) init_state(m);
    const std::string s = c + 5;
    auto arg = [&](const char* k) { return s.substr(std::strlen(k)); };
    if (s.rfind("view:", 0) == 0) {
        const std::string v = arg("view:");
        if (v == "main") go(V_MAIN);
        else if (v == "wizard") go(V_WIZARD);
        else if (v == "mods") { launcher_model_set_view(m, LNG_VIEW_MODS); go(V_PAGE); }
        else if (v == "settings") { launcher_model_set_view(m, LNG_VIEW_SETTINGS); go(V_PAGE); }
        else if (v == "controllers") { launcher_model_set_view(m, LNG_VIEW_DASHBOARD); go(V_PAGE); }
    } else if (s.rfind("step:", 0) == 0) {
        go(V_WIZARD, std::max(0, std::min(kSteps - 1, std::atoi(arg("step:").c_str()))));
    } else if (s.rfind("drop:", 0) == 0) {
        c653::push_drop(arg("drop:").c_str());
    } else if (s.rfind("pick:", 0) == 0) {
        const std::string r = arg("pick:");
        const size_t k = r.find(':');
        if (k != std::string::npos) accept_disc(m, r.substr(k + 1), std::atoi(r.substr(0, k).c_str()));
    } else if (s.rfind("bios:", 0) == 0) {
        const std::string b = arg("bios:");
        use_bios(m, b == "free" ? "" : b.c_str());
    } else if (s.rfind("hint:", 0) == 0) {
        g.hint_open[g.step] = arg("hint:") == "1";
    } else if (s.rfind("adv:", 0) == 0) {
        g.adv_open[g.step] = arg("adv:") == "1";
    } else if (s == "play") {
        try_play(m);
    } else if (s.rfind("activate:", 0) == 0) {   // C661: press a Settings / Mods row once
        g_activate = arg("activate:");
    } else if (s.rfind("setgroup:", 0) == 0) {
        g_set_group = std::atoi(arg("setgroup:").c_str());
    } else if (s.rfind("modgroup:", 0) == 0) {
        g_mod_group = std::atoi(arg("modgroup:").c_str());
    } else if (s.rfind("pad:", 0) == 0) {   // controller navigation test: one d-pad / face-button press
        static const struct { const char* n; ImGuiKey k; } kPad[] = {
            {"up", ImGuiKey_GamepadDpadUp}, {"down", ImGuiKey_GamepadDpadDown}, {"left", ImGuiKey_GamepadDpadLeft},
            {"right", ImGuiKey_GamepadDpadRight}, {"a", ImGuiKey_GamepadFaceDown}, {"b", ImGuiKey_GamepadFaceRight}};
        for (const auto& e : kPad)
            if (arg("pad:") == e.n) {
                s_pad_nav_armed = true;
                g_fake_pad = 600;   // keep ImGuiBackendFlags_HasGamepad asserted (the SDL backend clears it without a pad)
                ImGui::GetIO().AddKeyEvent(e.k, true);
                ImGui::GetIO().AddKeyEvent(e.k, false);
            }
    } else if (s.rfind("key:", 0) == 0) {   // keyboard navigation test (straight into ImGui; SDL needs a focused window)
        static const struct { const char* n; ImGuiKey k; } kKey[] = {
            {"up", ImGuiKey_UpArrow}, {"down", ImGuiKey_DownArrow}, {"left", ImGuiKey_LeftArrow},
            {"right", ImGuiKey_RightArrow}, {"enter", ImGuiKey_Enter}, {"esc", ImGuiKey_Escape}, {"tab", ImGuiKey_Tab}};
        for (const auto& e : kKey)
            if (arg("key:") == e.n) {
                ImGui::GetIO().AddKeyEvent(e.k, true);
                ImGui::GetIO().AddKeyEvent(e.k, false);
            }
    } else if (c674_script(m, s)) {   // C674 / C675 test hooks
    } else if (s == "prep:check") {
        c653::prep_check_async();
    } else if (s == "prep:build") {
        c670_pass_bios(m);
        c653::prep_build_async();
    } else if (c762_script(m, s)) {   // C762 test hooks
    } else if (s == "tools:install") {   // C670 test hooks (install mode)
        c653::tools_install_async();
    } else if (s == "tools:check") {
        c653::tools_check();
    } else {
        return 0;
    }
    return 1;
}

// ---- CHI_C653_DIAG=1: in-process back / front buffer dumps at 0 / 1 / 3 / 10 s + window facts -------------------------
static double g_diag_t0 = -1.0;
static int g_diag_next = 0, g_diag_frames = 0;
static bool g_diag_front_due = false;
static const double kDiagT[4] = {0.0, 1.0, 3.0, 10.0};
static void* diag_hwnd(LauncherPlatform* p) {
#if defined(LNG_SDL3) && defined(_WIN32)
    return SDL_GetPointerProperty(SDL_GetWindowProperties(p->window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
#else
    (void)p;
    return nullptr;
#endif
}
static std::string diag_dump(int w, int h, bool front, const char* name) {
    if (w <= 0 || h <= 0) return "no size";
    std::vector<unsigned char> px((size_t)w * h * 4);
    glReadBuffer(front ? GL_FRONT : GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    const GLenum err = glGetError();
    glReadBuffer(GL_BACK);
    const size_t stride = (size_t)w * 4;
    std::vector<unsigned char> row(stride);
    for (int y = 0; y < h / 2; ++y) {
        std::memcpy(row.data(), &px[(size_t)y * stride], stride);
        std::memcpy(&px[(size_t)y * stride], &px[(size_t)(h - 1 - y) * stride], stride);
        std::memcpy(&px[(size_t)(h - 1 - y) * stride], row.data(), stride);
    }
    double rgb = 0, a = 0;
    int amin = 255;
    for (size_t i = 0; i < px.size(); i += 4) {
        rgb += px[i] + px[i + 1] + px[i + 2];
        a += px[i + 3];
        amin = std::min<int>(amin, px[i + 3]);
    }
    const double n = (double)w * h;
    stbi_write_png(c653::diag_path(name).c_str(), w, h, 4, px.data(), (int)stride);
    const unsigned char* c = &px[((size_t)(h / 2) * w + w / 2) * 4];
    char b[256];
    std::snprintf(b, sizeof(b), "%s %s %dx%d glerr=0x%X mean_rgb=%.1f mean_alpha=%.1f min_alpha=%d center=(%d,%d,%d,%d)",
                  front ? "FRONT" : "BACK ", name, w, h, (unsigned)err, rgb / (3 * n), a / n, amin, c[0], c[1], c[2], c[3]);
    return b;
}
static void diag_before_present(LauncherPlatform* p, const LauncherTheme* th) {
    if (!c653::cfg().diag) return;
    ++g_diag_frames;
    const double now = (double)SDL_GetTicks() / 1000.0;
    if (g_diag_t0 < 0) {
        g_diag_t0 = now;
        int alpha = -1, dbl = -1, srgb = -1;
        SDL_GL_GetAttribute(SDL_GL_ALPHA_SIZE, &alpha);
        SDL_GL_GetAttribute(SDL_GL_DOUBLEBUFFER, &dbl);
        SDL_GL_GetAttribute(SDL_GL_FRAMEBUFFER_SRGB_CAPABLE, &srgb);
        char b[640];
        std::snprintf(b, sizeof(b),
                      "START c653=%d safe=%d offscreen=%d gl='%s' / '%s' / '%s' alpha_bits=%d doublebuffer=%d srgb=%d "
                      "window_flags=0x%llX logical=%dx%d pixel=%dx%d display_scale=%.2f canvas_u=%.3f clear=(%.3f,%.3f,%.3f,%.3f)",
                      (int)c653::active(), (int)c653::cfg().safe, (int)launcher_platform_offscreen(),
                      (const char*)glGetString(GL_VENDOR), (const char*)glGetString(GL_RENDERER),
                      (const char*)glGetString(GL_VERSION), alpha, dbl, srgb,
                      (unsigned long long)SDL_GetWindowFlags(p->window), p->logical_w, p->logical_h, p->pixel_w, p->pixel_h,
                      p->display_scale, g.u, th->background.r, th->background.g, th->background.b, th->background.a);
        c653::diag_log(b);
        c653::diag_log("window " + c653::diag_window_info(diag_hwnd(p)));
    }
    if (g_diag_next < 4 && now - g_diag_t0 >= kDiagT[g_diag_next]) {
        char name[64];
        std::snprintf(name, sizeof(name), "c653_diag_%02ds_back.png", (int)kDiagT[g_diag_next]);
        char hd[96];
        std::snprintf(hd, sizeof(hd), "t=%.2fs frame=%d ", now - g_diag_t0, g_diag_frames);
        c653::diag_log(std::string(hd) + diag_dump(p->pixel_w, p->pixel_h, false, name));
        g_diag_front_due = true;
    }
}
static void diag_after_present(LauncherPlatform* p) {
    if (!c653::cfg().diag || !g_diag_front_due) return;
    char name[64];
    std::snprintf(name, sizeof(name), "c653_diag_%02ds_front.png", (int)kDiagT[g_diag_next]);
    c653::diag_log(diag_dump(p->pixel_w, p->pixel_h, true, name));
    c653::diag_log("window " + c653::diag_window_info(diag_hwnd(p)));
    g_diag_front_due = false;
    ++g_diag_next;
}

// ---- offscreen framebuffer for LNG_HIDDEN=1 (never a visible window in tests) ---------------------------------------------
#ifndef APIENTRY
#define APIENTRY
#endif
typedef void(APIENTRY* PfnGen)(GLsizei, GLuint*);
typedef void(APIENTRY* PfnBind)(GLenum, GLuint);
typedef void(APIENTRY* PfnStore)(GLenum, GLenum, GLsizei, GLsizei);
typedef void(APIENTRY* PfnAttach)(GLenum, GLenum, GLenum, GLuint);
static void offscreen_bind(int w, int h) {
    static PfnGen gen_fb = nullptr, gen_rb = nullptr;
    static PfnBind bind_fb = nullptr, bind_rb = nullptr;
    static PfnStore store = nullptr;
    static PfnAttach attach = nullptr;
    static GLuint fb = 0, rb = 0;
    static int cw = 0, ch = 0;
    if (!gen_fb) {
        gen_fb = (PfnGen)SDL_GL_GetProcAddress("glGenFramebuffers");
        gen_rb = (PfnGen)SDL_GL_GetProcAddress("glGenRenderbuffers");
        bind_fb = (PfnBind)SDL_GL_GetProcAddress("glBindFramebuffer");
        bind_rb = (PfnBind)SDL_GL_GetProcAddress("glBindRenderbuffer");
        store = (PfnStore)SDL_GL_GetProcAddress("glRenderbufferStorage");
        attach = (PfnAttach)SDL_GL_GetProcAddress("glFramebufferRenderbuffer");
        if (!gen_fb || !gen_rb || !bind_fb || !bind_rb || !store || !attach) { gen_fb = nullptr; return; }
        gen_fb(1, &fb);
        gen_rb(1, &rb);
    }
    if (!fb) return;
    if (w != cw || h != ch) {
        bind_rb(0x8D41 /*GL_RENDERBUFFER*/, rb);
        store(0x8D41, 0x8058 /*GL_RGBA8*/, w, h);
        bind_fb(0x8D40 /*GL_FRAMEBUFFER*/, fb);
        attach(0x8D40, 0x8CE0 /*GL_COLOR_ATTACHMENT0*/, 0x8D41, rb);
        cw = w;
        ch = h;
    }
    bind_fb(0x8D40, fb);
}

}  // namespace c6

// hooks used by launcher_backend_run()
static bool c653_draw_ui(LauncherModel* m, const LauncherTheme& th) {
    if (!c653::active()) return false;
    c6::draw(m, th);
    return true;
}
