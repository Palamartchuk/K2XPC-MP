// The launcher's knowledge of the player's copy: finding the game and its updates, judging them, putting them together. Part of launcher.cpp, inside its namespace, on Windows and
// (linux/src/launcher.cpp) on Linux; what draws and what asks the player is in those.
std::wstring wide(const std::string& s) { if (s.empty()) return {}; int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n); return w; }

// ---- the game folder
// A chosen folder may be any folder on the PC (CHOOSE FOLDER): what cannot be read is passed over, never thrown. The range-for of a
// directory_iterator throws when a step fails, even with an error_code given to the constructor, so the steps are taken here.
bool there(const fs::path& p) { std::error_code ec; return fs::exists(p, ec); }
std::vector<fs::path> subdirs(const fs::path& d) {
    std::vector<fs::path> out; std::error_code ec; fs::directory_iterator it(d, fs::directory_options::skip_permission_denied, ec);
    for (int n = 0; !ec && it != fs::directory_iterator() && n < 100000; it.increment(ec), n++) { std::error_code e2; if (it->is_directory(e2)) out.push_back(it->path()); }
    std::sort(out.begin(), out.end()); return out;
}
struct Sfo { std::string title, title_id, app_ver, version; };
bool parse_sfo(const std::string& d, Sfo& o) {
    if (d.size() < 20 || d.compare(0, 4, "\0PSF", 4)) return false;
    auto u32 = [&](size_t a) { return a + 4 <= d.size() ? (uint32_t)(uint8_t)d[a] | (uint8_t)d[a + 1] << 8 | (uint8_t)d[a + 2] << 16 | (uint32_t)(uint8_t)d[a + 3] << 24 : 0u; };
    const uint32_t keys = u32(8), data = u32(12), n = u32(16);
    for (uint32_t i = 0; i < n && 20 + i * 16 + 16 <= d.size(); i++) {
        const size_t e = 20 + i * 16; const uint32_t ko = (uint8_t)d[e] | (uint8_t)d[e + 1] << 8, fmt = (uint8_t)d[e + 2] | (uint8_t)d[e + 3] << 8, len = u32(e + 4), dof = u32(e + 12);
        if (keys + ko >= d.size() || data + dof + len > d.size() || fmt == 0x0404) continue;
        const std::string k = d.c_str() + keys + ko; std::string v = d.substr(data + dof, len); v = v.substr(0, v.find('\0'));
        for (char& c : v) if (c == '\n' || c == '\r') c = ' ';
        if (k == "TITLE") o.title = v; else if (k == "TITLE_ID") o.title_id = v; else if (k == "APP_VER") o.app_ver = v; else if (k == "VERSION") o.version = v;
    }
    return !o.title_id.empty();
}
bool read_sfo(const fs::path& p, Sfo& o) { std::ifstream f(p, std::ios::binary); return parse_sfo(std::string((std::istreambuf_iterator<char>(f)), {}), o); }
// The disc's PS3_GAME folder for whatever the player picked: the game's folder, PS3_GAME itself or its USRDIR
fs::path find_ps3_game(const fs::path& picked) {
    for (const fs::path& c : { picked / "PS3_GAME", picked, picked.parent_path() }) if (c.filename() == "PS3_GAME" && there(c / "PARAM.SFO") && there(c / "USRDIR")) return c;
    return {};
}
// A folder that may be an update of the game: a USRDIR (not a disc's) with an EBOOT or the updates' data. What it is, is told by what is in it (look_at): its PARAM.SFO, which has version and region in
// writing, is missing or another update's when players extract one package over the other, and an update for the other region has the same files (GitHub issues 28 and 31).
bool may_be_update(const fs::path& f) { const fs::path u = f / "USRDIR"; return !f.empty() && f.filename() != "PS3_GAME" && there(u) && !there(u / "data_ps3.psarc") && (there(u / "EBOOT.elf") || there(u / "EBOOT.BIN") || there(u / "added_data_ps3.psarc") || there(u / "patch_data_ps3")); }
struct Update { fs::path folder, elf; Sfo sfo; EbootState eboot = EbootState::missing; bool data = false; }; // elf: the decrypted EBOOT; sfo: empty without a PARAM.SFO; data: 1.28's, of this game
Update look_at(const fs::path& f, const std::string& disc_id) {
    Update u; u.folder = f; read_sfo(f / "PARAM.SFO", u.sfo); const fs::path d = f / "USRDIR"; std::error_code ec; const bool ours = u.sfo.title_id.empty() || u.sfo.title_id == disc_id || game_version(u.sfo.title_id);
    u.data = update_has_data(f) && (ours && !u.sfo.title_id.empty() ? true : there(d / "patch_data_ps3/4BED44A9CA1A7BE25E6EBA1AC9FF5928.pspatch")); // without a title: one of this game's patches
    for (const char* n : { "EBOOT.elf", "EBOOT.BIN" }) { const fs::path e = d / n; const auto size = fs::file_size(e, ec); if (ec || (!ours && (size < 15u << 20 || size > 18u << 20))) { ec.clear(); continue; } // another game's EBOOT is not read
        const EbootState st = eboot_check(e); if (st == EbootState::ok) { u.eboot = st; u.elf = e; return u; } if (u.eboot == EbootState::missing || (u.eboot == EbootState::encrypted && st != EbootState::encrypted)) { u.eboot = st; u.elf = e; } } // EBOOT.BIN too: decrypted, but not renamed
    return u;
}
fs::path chosen_data; // k2xpc.cfg: data_folder
unsigned build_threads = 0; // k2xpc.cfg: build_threads; THREADS in the launcher, 0 = AUTO
std::wstring threads_label() { const std::wstring n = std::to_wstring(game_build_threads()); return build_threads ? L"THREADS: " + std::to_wstring(build_threads) + L" OF " + n : L"THREADS: AUTO (" + std::to_wstring(game_build_auto_jobs()) + L" OF " + n + L")"; }
void next_threads() { unsigned& v = build_threads; const unsigned n = game_build_threads(); v = v == 0 ? n : v == 1 ? 0 : v == 2 ? 1 : v % 2 ? v - 1 : v - 2; } // AUTO, all, then fewer down to 1
// 1.29 and 1.28 put together where the game can use them, without changing the player's folders: <install>/userdata/update/<TITLE_ID> holds 1.29's PARAM.SFO and the
// rest of its top level, 1.29's USRDIR (EBOOT.elf and anything else) and 1.28's data and trophies under it. Files are hard links where the drive allows (no space, no time), else copies.
// combined.txt records the sources; it is made again when they change. With `sfo` the PARAM.SFO there is written anew, as update 1.29 of the disc's region: the player's says something else, or there is none.
std::string utf8(const fs::path& p) { const auto u = p.u8string(); return std::string(reinterpret_cast<const char*>(u.data()), u.size()); }
std::string update_sfo_for(const std::string& title_id) { // PARAM.SFO: header, index, sorted keys, values
    const std::pair<const char*, std::string> v[] = { { "APP_VER", kGameRequired.app_ver }, { "CATEGORY", "GD" }, { "TITLE", "Killzone\xC2\xAE" "2" }, { "TITLE_ID", title_id }, { "VERSION", "01.00" } }; const size_t n = std::size(v); std::string index, keys, data; auto le = [](std::string& o, uint32_t x, int b) { while (b--) { o += (char)x; x >>= 8; } };
    for (auto& [k, x] : v) { le(index, (uint32_t)keys.size(), 2); le(index, 0x0204, 2); le(index, (uint32_t)x.size() + 1, 4); const uint32_t room = (uint32_t)(x.size() + 4) & ~3u; le(index, room, 4); le(index, (uint32_t)data.size(), 4); keys += k; keys += '\0'; data += x; data.append(room - x.size(), '\0'); } while (keys.size() % 4) keys += '\0';
    std::string f("\0PSF\1\1\0\0", 8); le(f, (uint32_t)(20 + n * 16), 4); le(f, (uint32_t)(20 + n * 16 + keys.size()), 4); le(f, (uint32_t)n, 4); return f + index + keys + data; }
bool combine(const fs::path& upd, const fs::path& elf, const fs::path& data, const fs::path& out, const std::string& sfo, std::string& why) {
    std::error_code ec; std::string sig; auto note = [&](const fs::path& f) { sig += utf8(f) + " " + std::to_string(fs::file_size(f, ec)) + " " + std::to_string(fs::last_write_time(f, ec).time_since_epoch().count()) + "\n"; };
    std::vector<std::pair<fs::path, fs::path>> files; // from, to: 1.28's data first, so that 1.29's own files of the same name win
    if (data != upd) for (auto& f : fs::recursive_directory_iterator(data / "USRDIR", ec)) if (f.is_regular_file(ec)) { const fs::path rel = fs::relative(f.path(), data / "USRDIR", ec); const std::string top = rel.begin()->string(); if (top == "added_data_ps3.psarc" || top == "patch_data_ps3") files.push_back({ f.path(), out / "USRDIR" / rel }); }
    if (data != upd) for (auto& f : fs::recursive_directory_iterator(data / "TROPDIR", ec)) if (f.is_regular_file(ec)) files.push_back({ f.path(), out / fs::relative(f.path(), data, ec) }); // the update's trophies, with those of the map packs: the 1.29 package has only the empty folder
    for (auto& f : fs::recursive_directory_iterator(upd, ec)) if (f.is_regular_file(ec)) { const fs::path rel = fs::relative(f.path(), upd, ec); if (rel.filename() != "EBOOT.BIN" && rel != "USRDIR/EBOOT.elf" && !(rel == "PARAM.SFO" && !sfo.empty())) files.push_back({ f.path(), out / rel }); } files.push_back({ elf, out / "USRDIR/EBOOT.elf" });
    for (auto& [a, b] : files) note(a); if (!sfo.empty()) sig += "PARAM.SFO written for " + out.filename().string() + "\n"; const fs::path mark = out / "combined.txt";
    { std::ifstream m(mark, std::ios::binary); std::string old((std::istreambuf_iterator<char>(m)), {}); if (old == sig && update_has_data(out) && fs::exists(out / "USRDIR/EBOOT.elf")) return true; }
    fs::remove_all(out, ec); if (ec) { why = "cannot clear " + utf8(out); return false; } // K2XPC's own folder
    for (auto& [a, b] : files) { fs::create_directories(b.parent_path(), ec); fs::remove(b, ec); ec.clear(); fs::create_hard_link(a, b, ec); if (ec) { ec.clear(); fs::copy_file(a, b, fs::copy_options::overwrite_existing, ec); if (ec) { why = "cannot copy " + utf8(a) + ": " + ec.message(); return false; } } }
    if (!sfo.empty()) { fs::remove(out / "PARAM.SFO", ec); std::ofstream f(out / "PARAM.SFO", std::ios::binary); f << sfo; if (!f.flush()) { why = "cannot write " + utf8(out / "PARAM.SFO"); return false; } } // a new file, never through a link into the player's folder
    std::ofstream(mark, std::ios::binary) << sig; return true;
}

// ---- the folder the player puts everything in: <install>/UPDATE AND GAME DATA HERE
// The disc (a folder holding PS3_GAME), update 1.29 (PARAM.SFO and USRDIR with the decrypted EBOOT.elf) and update 1.28's data are looked for anywhere in it,
// four folders deep, whatever the folders are called: a PS3_GAME or an update folder is not looked into, nor is any USRDIR. Links to folders elsewhere count.
const wchar_t* const kDataFolderName = L"UPDATE AND GAME DATA HERE";
struct Scan { std::vector<fs::path> discs, updates, isos, packed, inside; }; // packed: an update or a game that has to be unpacked first; inside: what belongs in PS3_GAME, in a folder of another name
bool may_be_packed(const fs::path& f) { // a .pkg is an update; an archive only counts when its name says that it is the game: the folder may be the player's downloads
    std::wstring n = f.filename().wstring(); for (wchar_t& c : n) c = (wchar_t)towlower(c); const size_t dot = n.rfind(L'.'); const std::wstring e = dot == n.npos ? L"" : n.substr(dot); const bool named = n.find(L"killzone") != n.npos || n.find(L"bces00081") != n.npos || n.find(L"bcus98116") != n.npos || n.find(L"bcas20066") != n.npos;
    return named && (e == L".pkg" || e == L".rar" || e == L".zip" || e == L".7z"); }
void scan(const fs::path& d, int depth, Scan& out) {
    { std::error_code ec; std::vector<fs::path> l; fs::directory_iterator it(d, fs::directory_options::skip_permission_denied, ec); for (int n = 0; !ec && it != fs::directory_iterator() && n < 100000; it.increment(ec), n++) { std::error_code e2; if (!_wcsicmp(it->path().extension().c_str(), L".iso") && it->is_regular_file(e2)) l.push_back(it->path()); else if (may_be_packed(it->path())) out.packed.push_back(it->path()); } std::sort(l.begin(), l.end()); out.isos.insert(out.isos.end(), l.begin(), l.end()); }
    for (const fs::path& x : subdirs(d)) {
        const std::wstring n = x.filename().wstring();
        if (n == L"PS3_GAME") { if (there(x / "PARAM.SFO") && there(x / "USRDIR")) out.discs.push_back(d); continue; }
        if (n == L"USRDIR") continue;
        if (may_be_update(x)) { out.updates.push_back(x); continue; }
        if (there(x / "PARAM.SFO") && there(x / "USRDIR/data_ps3.psarc")) { out.inside.push_back(x); continue; }
        if (depth < 4) scan(x, depth + 1, out);
    }
}
struct Found { fs::path disc; Sfo sfo; std::vector<fs::path> updates, isos, packed, inside; };
Found find_in(const std::vector<fs::path>& folders) {
    Scan sc; for (const fs::path& folder : folders) { if (may_be_update(folder)) sc.updates.push_back(folder); scan(folder, 1, sc); } Found f; f.updates = sc.updates; f.isos = sc.isos; f.packed = sc.packed; f.inside = sc.inside;
    for (const fs::path& d : sc.discs) { Sfo s; if (!read_sfo(d / "PS3_GAME/PARAM.SFO", s)) continue; if (f.disc.empty() || (game_version(s.title_id) && !game_version(f.sfo.title_id))) { f.disc = d; f.sfo = s; } } // a disc K2XPC knows first
    return f;
}
// The disc as an .iso, for players who have it that way: looked for in the same places, and used when there is no game folder there. Decrypted ones only; about any other, `problem` says what is wrong.
struct Iso { fs::path file; Sfo sfo; std::string problem; };
Iso find_iso(const std::vector<fs::path>& isos) {
    Iso best; int most = 0; for (const fs::path& f : isos) {
        const IsoLook l = iso_look(f); Iso i; i.file = f; const bool titled = parse_sfo(l.sfo, i.sfo), known = titled && game_version(i.sfo.title_id); const std::string name = "\"" + utf8(f.filename()) + "\"";
        kz_log("launcher: iso %s: %s, %s", utf8(f).c_str(), titled ? i.sfo.title_id.c_str() : "no PS3 game", l.state == IsoState::game ? "decrypted" : l.state == IsoState::encrypted ? "still encrypted" : l.state == IsoState::incomplete ? "incomplete" : "not used");
        if (l.state == IsoState::encrypted) i.problem = name + " is still encrypted, and K2XPC does not decrypt anything. Decrypt it with your own tools, or put the game here as a folder.";
        else if (l.state == IsoState::incomplete) i.problem = name + " is not complete. If it is still being copied, wait and press SCAN AGAIN. If not, copy it again.";
        else if (l.state == IsoState::other) i.problem = name + " is not a Killzone 2 disc. If it is still being copied, wait and press SCAN AGAIN.";
        const int n = l.state == IsoState::game ? (known ? 6 : 4) : l.state == IsoState::other ? 1 : known ? 5 : 2; if (n > most) { most = n; best = i; } }
    return best;
}
// The map packs (DLC): dlc_1_data_ps3.psarc to dlc_9, in any folder, also in the update's or the game's USRDIR. Optional: without them everything else works the same. The game needs them decrypted, and
// the packs are the same files for every region, so any region's will do. What a file is, is told by what is in it (pack_check), not by its name (a decrypted one may still be called .psarc.edat).
struct Dlc { fs::path file[10], locked[10]; bool odd[10] = {}; }; // file: usable; locked: still encrypted; odd: there, but neither (damaged)
void find_dlc(const fs::path& d, int depth, Dlc& out) {
    std::error_code ec; for (fs::directory_iterator it(d, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        std::wstring n = it->path().filename().wstring(); for (wchar_t& c : n) c = (wchar_t)towlower(c); if (n.size() < 20 || n.compare(0, 4, L"dlc_") || n[4] < L'1' || n[4] > L'9' || n.compare(5, 15, L"_data_ps3.psarc") || (n.size() > 20 && n[20] != L'.')) continue;
        std::error_code e; if (!it->is_regular_file(e)) continue; const int k = n[4] - L'0'; if (!out.file[k].empty()) continue; const PackState st = pack_check(it->path());
        if (st == PackState::whole) { out.file[k] = it->path(); } else if (st == PackState::encrypted) { if (out.locked[k].empty()) out.locked[k] = it->path(); } else out.odd[k] = true; }
    for (const fs::path& x : subdirs(d)) { const std::wstring n = x.filename().wstring(); if (n == L"PS3_GAME") { if (there(x / "USRDIR")) find_dlc(x / "USRDIR", 0, out); } else if (n == L"USRDIR") find_dlc(x, 0, out); else if (depth > 0) find_dlc(x, depth - 1, out); }
}
std::string dlc_list(const Dlc& d, int what) { std::string s; for (int n = 1; n <= 9; n++) if (what == 0 ? !d.file[n].empty() : d.file[n].empty() && (what == 1 ? !d.locked[n].empty() : d.locked[n].empty() && d.odd[n])) s += (s.empty() ? "" : ", ") + std::to_string(n); return s; } // 0 usable, 1 encrypted, 2 damaged
fs::path chosen_update; // update_folder: the update, when it is not next to the game
// For a game chosen with an earlier launcher: the folders chosen for its updates (themselves, or up to two levels in), and those beside the disc
std::vector<fs::path> updates_near(const fs::path& disc) {
    std::vector<fs::path> r; auto add = [&](const fs::path& f) { if (may_be_update(f) && std::find(r.begin(), r.end(), f) == r.end()) { r.push_back(f); return true; } return false; };
    for (const fs::path& c : { chosen_update, chosen_data }) if (!c.empty() && !add(c)) for (const fs::path& a : subdirs(c)) if (!add(a)) for (const fs::path& b : subdirs(a)) add(b);
    for (const fs::path& d : subdirs(disc.parent_path())) if (d != disc) add(d); return r;
}
// Which of the folders is 1.29, which has 1.28's data, and when something does not fit, what
struct Picked { Update update, data; bool found = false; };
Picked pick(const std::vector<fs::path>& folders, const std::string& disc_id) {
    std::vector<Update> all; for (const fs::path& f : folders) all.push_back(look_at(f, disc_id)); Picked p; auto best = [&](auto&& points) { const Update* b = nullptr; int most = 0; for (auto& u : all) if (const int n = points(u); n > most) { most = n; b = &u; } return b; };
    auto own = [&](const Update& u) { return u.sfo.title_id == disc_id; }; auto ours = [&](const Update& u) { return own(u) || game_version(u.sfo.title_id) || (u.sfo.title_id.empty() && u.eboot != EbootState::missing); }; auto is129 = [&](const Update& u) { return u.sfo.app_ver == kGameRequired.app_ver; };
    // the right EBOOT decides; without one, the folder that comes closest is what the messages are about
    const Update* u = best([&](const Update& u) { return !ours(u) && u.eboot != EbootState::ok ? 0 : (u.eboot == EbootState::ok ? 100 : 0) + (is129(u) ? 40 : 0) + (own(u) ? 8 : 0) + (u.data ? 4 : 0) + (u.eboot != EbootState::missing ? 2 : 0) + 1; }); if (!u) return p; p.found = true; p.update = *u;
    if (u->data) p.data = *u; else if (const Update* d = best([&](const Update& u) { return !u.data ? 0 : (own(u) ? 4 : 0) + (u.sfo.app_ver == "01.28" ? 2 : 0) + 1; })) p.data = *d; return p;
}
const char* const kDataFolderNote =
    "Put your own copy of Killzone 2 in this folder, in folders of any name:\r\n"
    "\r\n"
    "  1. The game: the disc copied to your PC, the folder that holds PS3_GAME (BCES00081 from Europe, BCUS98116 from the USA or BCAS20066 from Asia).\r\n"
    "     A decrypted .iso of the disc works too. Leave it as it is, K2XPC reads the game from it.\r\n"
    "  2. Update 1.29, extracted (a folder with PARAM.SFO and USRDIR), with its EBOOT decrypted and saved as USRDIR\\EBOOT.elf.\r\n"
    "     K2XPC does not decrypt anything.\r\n"
    "  3. Update 1.28, extracted (a folder with PARAM.SFO and USRDIR holding added_data_ps3.psarc and patch_data_ps3).\r\n"
    "     1.28 and 1.29 may be in one folder, as a PS3 or RPCS3 leaves them.\r\n"
    "\r\n"
    "If your updates are .pkg files, RPCS3 does both steps: File > Install Packages (1.28, then 1.29), then Utilities > Decrypt PS3 Binaries\r\n"
    "with USRDIR\\EBOOT.BIN of its folder dev_hdd0\\game\\BCES00081. Copy that folder here.\r\n"
    "\r\n"
    "For example:\r\n"
    "  UPDATE AND GAME DATA HERE\\Killzone 2\\PS3_GAME\r\n"
    "  UPDATE AND GAME DATA HERE\\Update 1.29\\USRDIR\\EBOOT.elf\r\n"
    "  UPDATE AND GAME DATA HERE\\Update 1.28\\USRDIR\\added_data_ps3.psarc\r\n"
    "\r\n"
    "Optional: the map packs (DLC), dlc_1_data_ps3.psarc, dlc_2_data_ps3.psarc and dlc_3_data_ps3.psarc, decrypted, in any folder in here.\r\n"
    "They are the same for every region. Everything else works without them. Their maps appear in Skirmish's map list.\r\n"
    "\r\n"
    "Then press SCAN AGAIN in K2XPC (or start it again). K2XPC only reads these files: it never changes them.\r\n";
void make_data_folder(const fs::path& f) {
    std::error_code ec; fs::create_directories(f, ec); const fs::path note = f / "READ ME - WHAT GOES HERE.txt";
    if (!fs::exists(note, ec)) std::ofstream(note, std::ios::binary) << kDataFolderNote;
}

// ---- what the launcher knows about the copy
enum class Status { checking, combining, no_place, no_folder, no_game, iso_problem, other_disc, bad_archive, no_update, no_update_data, no_eboot, encrypted, not_elf, other_copy, needs_build, needs_shaders, building, build_failed, ready };
struct Info {
    bool from_data_folder = false; // found in UPDATE AND GAME DATA HERE (else in the folders k2xpc.cfg names, from before)
    Status status = Status::checking; fs::path folder, iso, ps3_game, update, eboot, data, combined; Sfo sfo, update_sfo; std::string detail; bool have_update = false; Dlc dlc; std::string note, hint; int hint_is = 0; // hint: the name of what looks like the missing part: 1 an update to extract (.pkg), 2 an archive to unpack, 3 the inside of PS3_GAME in a folder of another name; no_place: K2XPC itself is where it cannot work. have_update: 1.29 is there, by its EBOOT or by its papers; note: what is odd about it, though it works. folder: the disc's (holding PS3_GAME); iso: the file it was opened from, if it is one; update: update 1.29's; data: 1.28's, when the update lacks it; combined: both together, what the game runs
};
std::mutex info_lock; Info info; std::atomic<int> check_serial{ 0 };
std::unique_ptr<GameBuild> build; std::thread build_thread; ULONGLONG build_started = 0;
fs::path root, config_file, data_folder; // data_folder: where the launcher looks, root / kDataFolderName unless the player chose another (k2xpc.cfg: scan_folder)
fs::path chosen_scan; // k2xpc.cfg: scan_folder; empty: the default one
std::vector<fs::path> scan_also; // the folders chosen before it, while something was still missing: the game can be on one drive and the updates on another
fs::path default_data_folder() { return root / kDataFolderName; }
LaunchChoice ready_choice() { LaunchChoice c{ true, info.eboot, root / "userdata", info.folder }; std::copy(std::begin(info.dlc.file), std::end(info.dlc.file), c.dlc); return c; } // with info_lock held
// The default folder is looked through as well, so that a game of 12 GB can stay where it is
std::vector<fs::path> scan_folders() { std::vector<fs::path> r{ data_folder }; r.insert(r.end(), scan_also.begin(), scan_also.end()); if (std::find(r.begin(), r.end(), default_data_folder()) == r.end()) r.push_back(default_data_folder()); return r; }
bool missing_something() { std::lock_guard g(info_lock); return info.status == Status::no_folder || info.status == Status::no_game || info.status == Status::iso_problem || info.status == Status::no_update || info.status == Status::no_update_data || info.status == Status::no_eboot; }
void use_folder(fs::path f) { // chosen or dropped on the window. PS3_GAME and USRDIR stand for the folder that has them
    std::error_code ec; f = f.lexically_normal(); if (!f.has_filename()) f = f.parent_path().has_filename() ? f.parent_path() : f; if (f.filename() == "USRDIR") f = f.parent_path(); if (f.filename() == "PS3_GAME") f = f.parent_path(); const bool add = missing_something(); const fs::path was = chosen_scan;
    if (!add) scan_also.clear(); std::erase_if(scan_also, [&](const fs::path& x) { return x == f; });
    if (fs::equivalent(f, default_data_folder(), ec)) { chosen_scan.clear(); scan_also.clear(); } else { if (add && !was.empty() && was != f) { scan_also.insert(scan_also.begin(), was); if (scan_also.size() > 3) scan_also.pop_back(); } chosen_scan = f; }
    data_folder = chosen_scan.empty() ? default_data_folder() : chosen_scan;
}
// What keeps K2XPC from working where it was started, in a sentence for the player; empty: nothing. Found out before the player copies 12 GB there
std::string place_problem() {
#ifdef _WIN32
    if (!there(root / "tools") && !there(root / "game/k2xpc_game.dll")) return "K2XPC.exe is alone here: it was probably started from inside the .zip. Close it, extract the whole .zip into a folder, for example C:\\Games, and start K2XPC.exe there.";
    std::error_code ec; const fs::path d = root / "userdata", t = d / "can write.tmp"; fs::create_directories(d, ec); bool ok = false; { std::ofstream f(t); f << "1"; ok = (bool)f.flush(); } fs::remove(t, ec);
    if (!ok) return "Windows does not let K2XPC write in its own folder. Close it, move the whole folder to another place, for example C:\\Games, and start it there. Program Files does not work.";
#endif
    return {};
}
// The note goes only into K2XPC's own folder: a folder the player chose is theirs, and K2XPC only reads it.
void ensure_data_folder() { if (data_folder == default_data_folder()) make_data_folder(data_folder); }

// Folders chosen with launchers before the data folder (k2xpc.cfg): used when the data folder holds no game, so that an existing install keeps working.
fs::path chosen_game;   // game_folder
bool look_up = true;    // update_check 0 in k2xpc.cfg: the launcher does not ask GitHub for a newer version
fs::path load_folder() { std::ifstream f(config_file); std::string k, v; fs::path game; while (f >> k && std::getline(f >> std::ws, v)) { if (k == "game_folder") chosen_game = game = fs::u8path(v); else if (k == "update_folder") chosen_update = fs::u8path(v); else if (k == "data_folder") chosen_data = fs::u8path(v); else if (k == "scan_folder") { if (!chosen_scan.empty()) scan_also.insert(scan_also.begin(), chosen_scan); chosen_scan = fs::u8path(v); } /* the last one is the newest, and the only one that versions before 0.1.3 use */ else if (online::key(k, v)) {} else if (k == "update_check") look_up = v != "0"; else if (k == "build_threads") build_threads = std::min((unsigned)atoi(v.c_str()), game_build_threads()); } data_folder = chosen_scan.empty() ? default_data_folder() : chosen_scan; return game; }
void save_folder(const fs::path& p = chosen_game) {
    std::ofstream f(config_file, std::ios::trunc); auto put = [&](const char* k, const fs::path& v) { const auto u = v.u8string(); if (!u.empty()) f << k << " " << std::string(reinterpret_cast<const char*>(u.data()), u.size()) << "\n"; };
    put("game_folder", p); put("update_folder", chosen_update); put("data_folder", chosen_data); for (size_t i = scan_also.size(); i--;) put("scan_folder", scan_also[i]); put("scan_folder", chosen_scan); if (build_threads) f << "build_threads " << build_threads << "\n"; if (!look_up) f << "update_check 0\n"; online::keys(f);
}

void check() {
    const int serial = ++check_serial; { std::lock_guard g(info_lock); info = {}; info.status = Status::checking; }
    std::thread([serial] { try {
        Info r; if (r.detail = place_problem(); !r.detail.empty()) { kz_log("launcher: %s", r.detail.c_str()); r.status = Status::no_place; std::lock_guard g(info_lock); if (serial == check_serial) info = r; return; }
        ensure_data_folder(); const Found f = find_in(scan_folders()); std::vector<fs::path> folders;
        if (!f.disc.empty()) { r.folder = f.disc; r.ps3_game = f.disc / "PS3_GAME"; r.sfo = f.sfo; folders = f.updates; r.from_data_folder = true; }
        else if (!chosen_game.empty() && !find_ps3_game(chosen_game).empty()) { r.ps3_game = find_ps3_game(chosen_game); r.folder = r.ps3_game.parent_path(); read_sfo(r.ps3_game / "PARAM.SFO", r.sfo); folders = updates_near(r.folder); }
        if (r.ps3_game.empty() || (r.from_data_folder && !game_version(r.sfo.title_id))) if (const Iso i = find_iso(f.isos); !i.file.empty() && (r.ps3_game.empty() || (i.problem.empty() && game_version(i.sfo.title_id)))) {
            std::string why = i.problem; fs::path at; if (why.empty()) if (at = iso_open(i.file, why); at.empty()) why = SYSTEM + std::string(" could not open \"") + utf8(i.file.filename()) + "\" (" + why + "). Unpack it into a folder in the DATA FOLDER, then SCAN AGAIN.";
            r.iso = i.file; folders = f.updates; if (at.empty()) { r.status = Status::iso_problem; r.detail = why; kz_log("launcher: %s", why.c_str()); if (game_version(i.sfo.title_id)) r.sfo = i.sfo; } else { r.folder = at; r.ps3_game = at / "PS3_GAME"; r.sfo = i.sfo; r.from_data_folder = true; } }
        if (r.iso.empty() || r.ps3_game.empty()) iso_close(); // not needed, or not any more
        for (const fs::path& d : scan_folders()) find_dlc(d, 4, r.dlc); if (!r.from_data_folder && !r.folder.empty()) find_dlc(r.folder.parent_path(), 2, r.dlc); // beside a game chosen with an earlier launcher too, as with its updates
        for (int n = 1; n <= 9; n++) if (!r.dlc.file[n].empty() || !r.dlc.locked[n].empty() || r.dlc.odd[n]) kz_log("launcher: map pack %d: %s", n, !r.dlc.file[n].empty() ? utf8(r.dlc.file[n]).c_str() : !r.dlc.locked[n].empty() ? ("still encrypted, not used: " + utf8(r.dlc.locked[n])).c_str() : "damaged, not used");
        const GameVersion* gv = game_version(r.sfo.title_id); std::vector<fs::path> fit = folders; // a disc whose data was not compared with the European one's: only updates of its own, or without papers
        if (!gv || !gv->alike) std::erase_if(fit, [&](const fs::path& x) { Sfo s; read_sfo(x / "PARAM.SFO", s); return !s.title_id.empty() && s.title_id != r.sfo.title_id; });
        const Picked p = pick(fit, r.sfo.title_id); const Update& u = p.update;
        r.update = u.folder; r.update_sfo = u.sfo; r.have_update = p.found && (u.eboot == EbootState::ok || u.sfo.app_ver == kGameRequired.app_ver); if (p.found && p.data.folder != u.folder) r.data = p.data.folder;
        for (const fs::path& x : folders) { Sfo s; read_sfo(x / "PARAM.SFO", s); kz_log("launcher: update folder %s: %s %s%s", utf8(x).c_str(), s.title_id.empty() ? "no PARAM.SFO" : s.title_id.c_str(), s.app_ver.c_str(), x == u.folder ? u.eboot == EbootState::ok ? ", its EBOOT is 1.29's" : u.eboot == EbootState::encrypted ? ", its EBOOT is encrypted" : u.eboot == EbootState::missing ? ", no EBOOT" : ", its EBOOT is another one" : ""); }
        const bool papers = u.sfo.title_id == r.sfo.title_id && u.sfo.app_ver == kGameRequired.app_ver; const std::string called = u.sfo.title_id.empty() ? "has no PARAM.SFO" : "says it is version " + (u.sfo.app_ver.empty() ? std::string("?") : u.sfo.app_ver) + (u.sfo.title_id != r.sfo.title_id ? " of " + u.sfo.title_id : ""), name = "\"" + utf8(u.folder.filename()) + "\"";
        if (r.status == Status::iso_problem) {} // said already
        else if (r.ps3_game.empty() || r.sfo.title_id.empty()) r.status = Status::no_game;
        else if (!gv && u.eboot != EbootState::ok) { r.status = Status::other_disc; r.detail = u.eboot == EbootState::other_copy ? "other" : ""; } // a disc K2XPC does not know: its update's EBOOT tells whether it is the same game
        else if (std::string why = archive_problem(r.ps3_game / "USRDIR/data_ps3.psarc"); !why.empty()) { r.status = Status::bad_archive; r.detail = why + (why.ends_with('.') ? " Then SCAN AGAIN." : ""); kz_log("launcher: %s: %s", utf8(r.folder).c_str(), why.c_str()); }
        else if (!p.found) r.status = Status::no_update;
        else if (u.eboot != EbootState::ok && !r.have_update) { r.status = Status::no_update; if (u.sfo.app_ver != "01.28" || !u.data) /* that one is only the other half */ r.detail = name + " " + called + ", and " + (u.eboot == EbootState::missing ? "it has no EBOOT" : u.eboot == EbootState::encrypted ? "its EBOOT is still encrypted" : "its EBOOT is not update 1.29's"); }
        else if (u.eboot == EbootState::missing) r.status = Status::no_eboot;
        else if (u.eboot == EbootState::encrypted) r.status = Status::encrypted;
        else if (u.eboot == EbootState::other_copy) r.status = Status::other_copy;
        else if (u.eboot != EbootState::ok) r.status = Status::not_elf;
        else if (p.data.folder.empty()) r.status = Status::no_update_data;
        else {
            if (!papers) r.note = name + " " + called + ", but its EBOOT is update 1.29's, so K2XPC uses it.";
            r.eboot = u.elf; bool ok = true; // the update's EBOOT is the game; the disc keeps the data the update patches
            if (!r.data.empty() || !papers || _wcsicmp(u.elf.filename().c_str(), L"EBOOT.elf")) { // 1.28's data from another folder, other papers or another name: put together as the game wants it
                { std::lock_guard g(info_lock); if (serial == check_serial) { info = r; info.status = Status::combining; } }
                r.combined = root / "userdata/update" / r.sfo.title_id; const ULONGLONG t0 = GetTickCount64(); ok = combine(u.folder, u.elf, p.data.folder, r.combined, papers ? "" : update_sfo_for(r.sfo.title_id), r.detail); kz_log("launcher: combined in %.1f s%s%s", (GetTickCount64() - t0) / 1000.0, ok ? "" : ": ", ok ? "" : r.detail.c_str()); if (!ok) r.status = Status::no_update_data; r.eboot = r.combined / "USRDIR/EBOOT.elf"; }
            if (ok) r.status = !game_build_current(root, r.eboot, root / "game") ? Status::needs_build : game_shaders_ready(root / "game", root / "userdata/gpu", packs_id(r.dlc.file)) ? Status::ready : Status::needs_shaders;
        }
        if ((r.status == Status::no_game && !f.inside.empty()) || !f.packed.empty()) { // something is missing, and here is what could be it
            const bool game = r.status == Status::no_game, update = r.detail.empty() && (r.status == Status::no_update || r.status == Status::no_update_data); auto pkg = [](const fs::path& p) { return p.extension().wstring().size() == 4 && towlower(p.extension().wstring()[1]) == L'p'; };
            if (game && !f.inside.empty()) { r.hint = utf8(f.inside[0].filename()); r.hint_is = 3; } else for (const fs::path& p : f.packed) if (game ? !pkg(p) : update && (r.hint.empty() || (pkg(p) && r.hint_is != 1))) { r.hint = utf8(p.filename()); r.hint_is = pkg(p) ? 1 : 2; } }
        std::lock_guard g(info_lock); if (serial == check_serial) info = r;
    } catch (const std::exception& e) { kz_log("launcher: looking through %s failed: %s", utf8(data_folder).c_str(), e.what()); Info r; r.status = Status::no_game; std::lock_guard g(info_lock); if (serial == check_serial) info = r; } }).detach();
}
