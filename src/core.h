// Chat Window: the chat itself, without Windows, Steam or drawing, so it can be tested on its own.
//
// Every game sends to the players it has a Steam link with, and passes on what it has not seen before. In a session
// where the guests are linked only to the host, the host's copy carries their messages to each other.
#pragma once
#include <cstdint>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace chat {
constexpr size_t kMaxText = 400, kMaxName = 64, kMaxLines = 200;
constexpr uint64_t kGoneMs = 20000;                       // no hello for this long: not in the chat any more

// Text from another computer: whole UTF-8 only, no control characters, none that reverse the reading direction.
inline std::string Clean(const char* s, size_t n, size_t max) {
    std::string out;
    for (size_t i = 0; i < n;) {
        unsigned char c = (unsigned char)s[i];
        int len = c < 0x80 ? 1 : (c >= 0xC2 && c <= 0xDF) ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c >= 0xF0 && c <= 0xF4) ? 4 : 0;
        if (!len || i + len > n) { i++; continue; }
        uint32_t cp = len == 1 ? c : len == 2 ? c & 0x1Fu : len == 3 ? c & 0x0Fu : c & 0x07u;
        bool ok = true;
        for (int k = 1; k < len; k++) {
            unsigned char d = (unsigned char)s[i + k];
            if ((d & 0xC0) != 0x80) { ok = false; break; }
            cp = cp << 6 | (d & 0x3Fu);
        }
        if (!ok) { i++; continue; }
        const bool overlong = (len == 3 && cp < 0x800) || (len == 4 && (cp < 0x10000 || cp > 0x10FFFF)) || (cp >= 0xD800 && cp < 0xE000);
        const bool control = cp < 0x20 || (cp >= 0x7F && cp < 0xA0) || cp == 0x061C || cp == 0x200E || cp == 0x200F ||
                             (cp >= 0x2028 && cp <= 0x202E) || (cp >= 0x2066 && cp <= 0x2069) || cp == 0xFEFF;
        if (cp == '\t' || cp == '\n' || cp == '\r') { if (out.size() + 1 <= max) out += ' '; }
        else if (!overlong && !control) { if (out.size() + len > max) break; out.append(s + i, len); }
        i += len;
    }
    size_t a = out.find_first_not_of(' ');
    if (a == std::string::npos) return "";
    return out.substr(a, out.find_last_not_of(' ') - a + 1);
}

enum Kind : uint8_t { kHello = 1, kText = 2 };
struct Packet { uint8_t kind = 0; uint64_t from = 0; uint32_t seq = 0; std::string name, text; };

// "DTCW" 1 kind from(8) seq(4) namelen(1) name textlen(2) text, little endian
inline std::string Pack(const Packet& p) {
    std::string b("DTCW\x01", 5);
    b += (char)p.kind;
    for (int i = 0; i < 8; i++) b += (char)(p.from >> (8 * i));
    for (int i = 0; i < 4; i++) b += (char)(p.seq >> (8 * i));
    b += (char)p.name.size(); b += p.name;
    b += (char)(p.text.size() & 255); b += (char)(p.text.size() >> 8); b += p.text;
    return b;
}
inline bool Unpack(const void* data, size_t n, Packet& p) {
    auto b = (const unsigned char*)data;
    if (n < 21 || n > 21 + kMaxName + kMaxText || memcmp(b, "DTCW\x01", 5)) return false;
    p.kind = b[5];
    p.from = 0; for (int i = 0; i < 8; i++) p.from |= (uint64_t)b[6 + i] << (8 * i);
    p.seq = 0; for (int i = 0; i < 4; i++) p.seq |= (uint32_t)b[14 + i] << (8 * i);
    size_t nl = b[18];
    if (nl > kMaxName || 21 + nl > n) return false;
    size_t tl = b[19 + nl] | (size_t)b[20 + nl] << 8;
    if (tl > kMaxText || 21 + nl + tl != n) return false;
    p.name = Clean((const char*)b + 19, nl, kMaxName);
    p.text = Clean((const char*)b + 21 + nl, tl, kMaxText);
    if (p.name.empty()) p.name = "Player";
    return p.kind == kHello || p.kind == kText;
}

struct Line { std::string name, text; bool mine = false, note = false; };

class Chat {
public:
    std::function<void(uint64_t to, const std::string& bytes, bool reliable)> send;
    std::function<void(const Line&)> arrived;             // a line from somebody else
    std::deque<Line> lines;
    unsigned added = 0;                                   // counts lines, so the window knows when to scroll

    void Me(uint64_t id, const std::string& name, uint32_t firstSeq) {
        me_ = id; name_ = Clean(name.data(), name.size(), kMaxName); if (name_.empty()) name_ = "Player";
        if (!seq_) seq_ = firstSeq ? firstSeq : 1;
    }
    uint64_t Id() const { return me_; }

    // the players this game has a link with now
    void Links(const std::vector<uint64_t>& ids, uint64_t now) {
        for (auto it = peers_.begin(); it != peers_.end();) {
            bool still = false;
            for (uint64_t id : ids) still |= id == it->first;
            if (still) { ++it; continue; }
            if (it->second.heard) Note(it->second.name + " left the chat");
            it = peers_.erase(it);
        }
        for (uint64_t id : ids) if (id && id != me_ && !peers_.count(id)) { Peer p; p.since = now; peers_[id] = p; }
    }
    int Linked() const { return (int)peers_.size(); }
    int InChat() const { int n = 0; for (auto& [id, p] : peers_) n += p.heard != 0; return n; }

    void Tick(uint64_t now) {
        for (auto& [id, p] : peers_) {
            if (p.heard && now - p.heard > kGoneMs) { p.heard = 0; p.since = now; Note(p.name + " left the chat"); }
            // someone without the mod never answers: ask less often after a minute
            const uint64_t every = p.heard || now - p.since < 60000 ? 4000 : 20000;
            if (p.asked && now - p.asked < every) continue;
            p.asked = now ? now : 1;
            Hello(id);
        }
    }
    // false: nobody is there to read it (the text is kept in the box)
    bool Say(const std::string& raw) {
        std::string t = Clean(raw.data(), raw.size(), kMaxText);
        if (t.empty() || !me_ || !InChat()) return false;
        Packet p; p.kind = kText; p.from = me_; p.seq = seq_++; p.name = name_; p.text = t;
        const std::string b = Pack(p);
        for (auto& [id, q] : peers_) if (q.heard) send(id, b, true);
        Add({ name_, t, true, false });
        return true;
    }
    void Receive(uint64_t sender, const void* data, size_t n, uint64_t now) {
        auto it = peers_.find(sender);
        Packet p;
        if (it == peers_.end() || !Unpack(data, n, p)) return;      // only players in this session
        Peer& q = it->second;
        if (p.kind == kHello) {
            if (p.from != sender) return;
            const bool fresh = !q.heard;
            q.heard = now ? now : 1; q.name = p.name;
            if (fresh) { Note(p.name + " joined the chat"); Hello(sender); }
            return;
        }
        if (p.text.empty() || !p.from || p.from == me_) return;
        for (auto& s : seen_) if (s.first == p.from && s.second == p.seq) return;
        if (now - q.windowStart > 5000) { q.windowStart = now; q.count = 0; }
        if (++q.count > 20) return;                                  // a flood
        seen_.push_back({ p.from, p.seq }); if (seen_.size() > 512) seen_.pop_front();
        const std::string b = Pack(p);
        for (auto& [id, r] : peers_) if (r.heard && id != sender && id != p.from) send(id, b, true);
        Line l{ p.name, p.text, false, false };
        Add(l);
        if (arrived) arrived(l);
    }
    void Note(const std::string& t) { Add({ "", t, false, true }); }

private:
    struct Peer { std::string name = "A player"; uint64_t since = 0, heard = 0, asked = 0, windowStart = 0; int count = 0; };
    void Hello(uint64_t to) { Packet p; p.kind = kHello; p.from = me_; p.name = name_; send(to, Pack(p), false); }
    void Add(const Line& l) { lines.push_back(l); if (lines.size() > kMaxLines) lines.pop_front(); added++; }
    std::map<uint64_t, Peer> peers_;
    std::deque<std::pair<uint64_t, uint32_t>> seen_;
    uint64_t me_ = 0; std::string name_ = "Player"; uint32_t seq_ = 0;
};
}  // namespace chat
