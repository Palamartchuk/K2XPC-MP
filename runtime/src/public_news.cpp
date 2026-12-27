// See public_news.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "public_news.h"
#include "invite.h"
#include "json.h"
#include <cctype>
#include <cstdio>
#include <cstdlib>

static std::vector<int> numbers(const std::string& v) { std::vector<int> r; size_t i = 0; while (i < v.size()) { if (!isdigit((unsigned char)v[i]) || r.size() > 3) return {}; int n = 0; while (i < v.size() && isdigit((unsigned char)v[i])) n = n > 9999 ? n : n * 10 + (v[i++] - '0'); if (n > 9999) return {}; r.push_back(n); if (i < v.size() && (v[i++] != '.' || i == v.size())) return {}; } return r; }
bool version_newer(const std::string& a, const std::string& b) { const auto x = numbers(a), y = numbers(b); return !x.empty() && !y.empty() && x > y; }
PublicNews public_news_in(const std::string& text) {
    PublicNews r; for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find('\n', at), text.size()); std::string l = text.substr(at, end - at); at = end + 1; while (!l.empty() && (unsigned char)l.back() <= ' ') l.pop_back();
        if (l.empty() || l[0] != '#') { if (InviteLink k; invite_link_find(l, k) && k.code.empty()) r.keys.push_back(k.tunnel.substr(0, 64)); continue; }
        if (l.rfind("# newest ", 0) == 0) { if (const std::string v = l.substr(9); !numbers(v).empty()) r.newest = v; continue; }
        char day[16] = "", rest = 0; int h = -1, m = -1; if (sscanf(l.c_str(), "# meet %15[A-Za-z] %d:%d%c", day, &h, &m, &rest) != 3 || h < 0 || h > 23 || m < 0 || m > 59) continue;
        static const char* const days[] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" }; for (int d = 0; d < 7; d++) if (std::string(day) == days[d]) { r.day = d; r.minute = h * 60 + m; } }
    return r; }
PublicNews public_news(const std::filesystem::path& folder) { std::string t; return files_json::slurp(folder / "servers_public.txt", t, 16384) == files_json::Got::yes ? public_news_in(t) : PublicNews{}; }
int64_t next_meeting(const PublicNews& n, int64_t now, int64_t lasts) { // 1 January 1970 was a Thursday
    if (n.day < 0) return 0; constexpr int64_t DAY = 86400, WEEK = 7 * DAY; const int64_t first = ((n.day + 3) % 7) * DAY + n.minute * 60ll, since = ((now - first) % WEEK + WEEK) % WEEK; return since < lasts ? now - since : now - since + WEEK; }
