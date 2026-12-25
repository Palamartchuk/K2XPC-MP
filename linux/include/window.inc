// The game's window on Linux, part of gpu/vk.cpp: SDL makes it, for Wayland and X11 (gamescope, the Steam Deck's Game Mode, is either). The window, the keyboard and the mouse belong to one
// thread, as on Windows. DISPLAY MODE's BORDERLESS and FULLSCREEN are the same here: the compositor hands the picture straight to the display by itself when it covers it.
SDL_Window* window; static u32 ev_mode, ev_shape;
static void set_fullscreen(bool on) { if (on == fullscreen) return; fullscreen = on; SDL_SetWindowFullscreen(window, on); }
static void apply_mode(int m) { window_mode = m; set_fullscreen(m != 0); swap_again = true; kz_log("display: %s", m == 0 ? "a window" : m == 1 ? "borderless" : "fullscreen"); }
static void window_shape(int lines) { // a window takes the shape of the picture: its height stays, unless it would be wider than the screen
    if (fullscreen || SDL_GetWindowFlags(window) & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED)) return; int w = 0, h = 0; SDL_GetWindowSize(window, &w, &h); static int want, w0, h0; if (!lines) lines = want && w == w0 && h == h0 ? want : h; want = lines;
    SDL_Rect r{ 0, 0, 1280, 800 }; SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(window), &r); const float shape = picture_shape(); w = (int)(lines * shape + .5f); if (w > r.w) { w = r.w; lines = (int)(w / shape + .5f); } SDL_SetWindowSize(window, w, lines); w0 = w; h0 = lines;
}
static void post(u32 type) { if (!window || !type) return; SDL_Event e{}; e.type = type; SDL_PushEvent(&e); }
void picture_shape_post() { post(ev_shape); } void display_mode_post() { post(ev_mode); }
std::atomic<bool> kz_bug_key{ false };                           // F9: record this moment for diagnosis (rsx_main.cpp)
bool (*kz_window_close)() = nullptr;                             // asks the game to quit; false when it cannot be asked yet
void (*kz_window_event)(SDL_Window* window, const SDL_Event& e) = nullptr; void (*kz_window_tick)(SDL_Window* window) = nullptr; // keyboard and mouse (kbm.cpp)
static void on_event(const SDL_Event& e) {
    if (e.type == ev_mode) { apply_mode(port_settings().display); return; } if (e.type == ev_shape) { window_shape(0); return; }
    if (e.type == SDL_EVENT_KEY_DOWN && (e.key.scancode == SDL_SCANCODE_F11 || (e.key.scancode == SDL_SCANCODE_RETURN && e.key.mod & SDL_KMOD_ALT))) { if (!e.key.repeat) { const int chosen = port_settings().display; apply_mode(fullscreen ? 0 : chosen ? chosen : 1); } return; }
    if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_F9) { if (!e.key.repeat) kz_bug_key = true; return; }
    if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) win_size = (u32)e.window.data1 | (u32)e.window.data2 << 16;
    if (e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED || e.type == SDL_EVENT_QUIT) { // the game gets five seconds to shut down in order; a second attempt ends it at once
        static bool asked; kz_log("window closed"); if (!asked && kz_window_close && kz_window_close()) { asked = true; std::thread([] { Sleep(5000); kz_log("the game did not quit in time"); fflush(nullptr); TerminateProcess(GetCurrentProcess(), 0); }).detach(); return; } fflush(nullptr); TerminateProcess(GetCurrentProcess(), 0); }
    if (kz_window_event) kz_window_event(window, e);
}
static void window_main(std::atomic<bool>* up) {
    ev_mode = SDL_RegisterEvents(2); ev_shape = ev_mode + 1;
    window = SDL_CreateWindow("Killzone 2", 1280, 720, SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (port_settings().display ? SDL_WINDOW_FULLSCREEN : 0)); if (!window) kz_fatal(nullptr, "window: the game window cannot be made (%s)", SDL_GetError()); fullscreen = port_settings().display != 0;
    kz_log("window: %s", SDL_GetCurrentVideoDriver()); display_window(window); window_shape(720); apply_mode(port_settings().display); SDL_DisableScreenSaver(); int w = 0, h = 0; SDL_GetWindowSizeInPixels(window, &w, &h); win_size = (u32)w | (u32)h << 16; *up = true; up->notify_all();
    for (u64 last = 0;;) { sdl_window_turn(); SDL_Event e; if (SDL_WaitEventTimeout(&e, 15)) do on_event(e); while (SDL_PollEvent(&e)); if (const u64 t = GetTickCount64(); t - last >= 15) { last = t; if (kz_window_tick) kz_window_tick(window); } }
}
static void window_start(std::atomic<bool>* up) { if (!sdl_window_thread([up] { window_main(up); }, false)) kz_fatal(nullptr, "window: no display can be opened"); }
void set_window_title(const char*) {} // the window's title belongs to its thread; the counter shows what the title does on Windows
static void surface_make() { if (!SDL_Vulkan_CreateSurface(window, vk.inst, nullptr, &surface)) kz_fatal(nullptr, "vulkan: no surface for the window (%s)", SDL_GetError()); }
static void window_extensions(std::vector<const char*>& ext) { Uint32 n = 0; const char* const* e = SDL_Vulkan_GetInstanceExtensions(&n); if (!e) kz_fatal(nullptr, "vulkan: %s", SDL_GetError()); ext.assign(e, e + n); }
