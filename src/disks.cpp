// What takes up the room on a disk, and how the disks are doing. It only looks and shows: nothing is deleted here.
#include "filewin.h"
#include <atomic>
#include <winioctl.h>
#include <nvme.h>

// ================================================================ what takes the room
struct Node { wstring name; double size = 0; unsigned files = 0; bool file = false; vector<Node> kids; };
static std::atomic<unsigned> scan_job{0};
static std::atomic<double> scan_bytes{0};
static std::atomic<unsigned> scan_files{0};
static constexpr double LEAST = 1e6; // what is smaller is only counted: a whole disk would not fit into a few MB otherwise
static constexpr DWORD FAR_ = FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS | FILE_ATTRIBUTE_RECALL_ON_OPEN | FILE_ATTRIBUTE_OFFLINE; // in the cloud, takes no room here

static bool scan(const wstring& dir, Node& at, int depth, unsigned job) {
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileExW((dir + L"\\*").c_str(), FindExInfoBasic, &f, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE) return true; // not ours to look into
    bool ok = true;
    do {
        if (!(ok = scan_job == job)) break;
        if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..")) continue;
        DWORD a = f.dwFileAttributes;
        if ((a & FILE_ATTRIBUTE_REPARSE_POINT) && IsReparseTagNameSurrogate(f.dwReserved0)) continue; // a link: it is somewhere else
        Node n;
        n.name = f.cFileName;
        if (a & FILE_ATTRIBUTE_DIRECTORY) {
            if (a & FILE_ATTRIBUTE_RECALL_ON_OPEN) continue; // only the cloud knows what is in it, and asking would fetch the list
            ok = depth > 200 || scan(dir + L"\\" + n.name, n, depth + 1, job);
            at.files += n.files;
        } else {
            n.file = true, n.files = 1, ++at.files, ++scan_files;
            n.size = (double)((ULONGLONG)f.nFileSizeHigh << 32 | f.nFileSizeLow);
            if (a & FAR_) n.size = 0;
            else if (a & (FILE_ATTRIBUTE_SPARSE_FILE | FILE_ATTRIBUTE_COMPRESSED)) { // takes less than it says
                DWORD hi = 0, lo = GetCompressedFileSizeW((dir + L"\\" + n.name).c_str(), &hi);
                if (lo != INVALID_FILE_SIZE || GetLastError() == NO_ERROR) n.size = (double)((ULONGLONG)hi << 32 | lo);
            }
            scan_bytes = scan_bytes + n.size;
        }
        at.size += n.size;
        if (n.size >= LEAST || (depth < 2 && n.size > 0)) at.kids.push_back(std::move(n));
    } while (ok && FindNextFileW(h, &f));
    FindClose(h);
    std::sort(at.kids.begin(), at.kids.end(), [](auto& x, auto& y) { return x.size > y.size; });
    if (at.kids.size() > 400) at.kids.resize(400);
    at.kids.shrink_to_fit();
    return ok;
}
// Boxes whose area says how large something is, as square as they can be (Bruls, Huizing, van Wijk).
static vector<Rc> boxes(vector<double> v, Rc r) {
    vector<Rc> o;
    double sum = 0;
    for (double x : v) sum += x;
    if (sum <= 0) return o;
    for (auto& x : v) x *= (double)r.w * r.h / sum;
    for (size_t i = 0; i < v.size();) {
        double side = std::min(r.w, r.h), row = 0, best = 1e30;
        size_t n = i;
        while (n < v.size()) {
            double s = row + v[n], worst = std::max(side * side * v[i] / (s * s), s * s / (side * side * std::max(1e-9, v[n])));
            if (n > i && worst > best) break;
            best = worst, row = s, ++n;
        }
        float t = side > 0 ? (float)(row / side) : 0, at = 0;
        bool wide_ = r.w >= r.h;
        for (; i < n; ++i) {
            float l = t > 0 ? (float)(v[i] / t) : 0;
            o.push_back(wide_ ? Rc{r.x, r.y + at, t, l} : Rc{r.x + at, r.y, l, t}), at += l;
        }
        if (wide_) r.x += t, r.w = std::max(0.f, r.w - t); else r.y += t, r.h = std::max(0.f, r.h - t);
    }
    return o;
}
struct Big { const Node* n; wstring path; };
static void biggest(const Node& n, const wstring& path, vector<Big>& v) {
    for (auto& k : n.kids) if (k.file) v.push_back({&k, path + L"\\" + k.name}); else biggest(k, path + L"\\" + k.name, v);
}

// ================================================================ health
// Read without an administrator: NVMe disks tell their wear, spare room and warnings, SATA disks whether they expect to fail,
// and many their temperature. What Windows keeps to itself is said as plainly.
struct Health { int no = 0, bus = 0, spin = -1, temp = -1000, hot = 0, used = -1, spare = -1, state = 0; bool cooked = false; double size = 0; wstring model, letters, key; }; // state: 0 not told, 1 good, 2 worn, 3 bad
static vector<Health> healths() {
    vector<Health> v;
    std::map<int, wstring> on;
    for (wchar_t c = L'A'; c <= L'Z'; ++c) {
        wchar_t root[] = {c, L':', L'\\', 0}, vol[] = {L'\\', L'\\', L'.', L'\\', c, L':', 0};
        UINT t = GetDriveTypeW(root);
        if (t != DRIVE_FIXED && t != DRIVE_REMOVABLE) continue;
        HANDLE h = CreateFileW(vol, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        STORAGE_DEVICE_NUMBER n{};
        DWORD got;
        if (h != INVALID_HANDLE_VALUE) { if (DeviceIoControl(h, IOCTL_STORAGE_GET_DEVICE_NUMBER, nullptr, 0, &n, sizeof n, &got, nullptr) && n.DeviceType == FILE_DEVICE_DISK) on[n.DeviceNumber] += wstring(on[n.DeviceNumber].empty() ? L"" : L" ") + c + L":"; CloseHandle(h); }
    }
    for (int i = 0; i < 32; ++i) {
        HANDLE h = CreateFileW(fmt(L"\\\\.\\PhysicalDrive%d", i).c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) continue;
        alignas(8) BYTE b[4096]{};
        DWORD got = 0;
        Health d;
        d.no = i;
        auto ask = [&](STORAGE_PROPERTY_ID p, void* o, DWORD n) { STORAGE_PROPERTY_QUERY q{p, PropertyStandardQuery}; return DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, o, n, &got, nullptr) != 0; };
        bool ok = ask(StorageDeviceProperty, b, sizeof b);
        auto* dd = (STORAGE_DEVICE_DESCRIPTOR*)b;
        d.bus = ok ? dd->BusType : 0;
        if (!ok || d.bus == BusTypeSpaces || d.bus == BusTypeVirtual || d.bus == BusTypeFileBackedVirtual) { CloseHandle(h); continue; } // no disk one could touch
        for (DWORD at : {dd->VendorIdOffset, dd->ProductIdOffset}) if (at && at < sizeof b - 1) if (wstring s = trim(wide((char*)b + at)); !s.empty()) d.model += (d.model.empty() ? L"" : L" ") + s;
        DISK_GEOMETRY_EX g{};
        if (DeviceIoControl(h, IOCTL_DISK_GET_DRIVE_GEOMETRY_EX, nullptr, 0, &g, sizeof g, &got, nullptr)) d.size = (double)g.DiskSize.QuadPart;
        DEVICE_SEEK_PENALTY_DESCRIPTOR sp{};
        if (ask(StorageDeviceSeekPenaltyProperty, &sp, sizeof sp)) d.spin = sp.IncursSeekPenalty != 0;
        memset(b, 0, sizeof b);
        if (ask(StorageDeviceTemperatureProperty, b, sizeof b)) if (auto* t = (STORAGE_TEMPERATURE_DATA_DESCRIPTOR*)b; t->InfoCount && t->TemperatureInfo[0].Temperature > -60 && t->TemperatureInfo[0].Temperature < 150) d.temp = t->TemperatureInfo[0].Temperature, d.hot = t->WarningTemperature;
        if (d.bus == BusTypeNvme) {
            memset(b, 0, sizeof b);
            auto* q = (STORAGE_PROPERTY_QUERY*)b;
            auto* ps = (STORAGE_PROTOCOL_SPECIFIC_DATA*)q->AdditionalParameters;
            q->PropertyId = StorageDeviceProtocolSpecificProperty, q->QueryType = PropertyStandardQuery;
            ps->ProtocolType = ProtocolTypeNvme, ps->DataType = NVMeDataTypeLogPage, ps->ProtocolDataRequestValue = NVME_LOG_PAGE_HEALTH_INFO;
            ps->ProtocolDataOffset = sizeof(STORAGE_PROTOCOL_SPECIFIC_DATA), ps->ProtocolDataLength = sizeof(NVME_HEALTH_INFO_LOG);
            if (DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, b, sizeof b, b, sizeof b, &got, nullptr)) {
                auto& a = ((STORAGE_PROTOCOL_DATA_DESCRIPTOR*)b)->ProtocolSpecificData;
                if (a.ProtocolDataLength >= sizeof(NVME_HEALTH_INFO_LOG) && a.ProtocolDataOffset < 512) {
                    auto* l = (NVME_HEALTH_INFO_LOG*)((BYTE*)&a + a.ProtocolDataOffset);
                    d.used = l->PercentageUsed, d.spare = l->AvailableSpare, d.cooked = l->CriticalWarning.TemperatureThreshold;
                    d.state = l->CriticalWarning.AvailableSpaceLow || l->CriticalWarning.ReliabilityDegraded || l->CriticalWarning.ReadOnly || l->CriticalWarning.VolatileMemoryBackupDeviceFailed ? 3 : d.used >= 90 ? 2 : 1;
                }
            }
        } else {
            STORAGE_PREDICT_FAILURE f{};
            if (DeviceIoControl(h, IOCTL_STORAGE_PREDICT_FAILURE, nullptr, 0, &f, sizeof f, &got, nullptr)) d.state = f.PredictFailure ? 3 : 1;
        }
        CloseHandle(h);
        if (auto l = on.find(i); l != on.end()) d.letters = l->second;
        d.key = fmt(L"%016llx", idw("disk", d.model + fmt(L"%.0f", d.size))); // no name and no number of the disk is kept
        v.push_back(d);
    }
    return v;
}
static wstring kind_words(const Health& d) {
    wstring b = d.bus == BusTypeNvme ? L"NVMe" : d.bus == BusTypeSata || d.bus == BusTypeAta ? L"SATA" : d.bus == BusTypeUsb ? L"USB" : d.bus == BusTypeSd || d.bus == BusTypeMmc ? T(L"card", L"كرت") : L"";
    wstring k = d.bus == BusTypeNvme || d.spin == 0 ? L"SSD" : d.spin == 1 ? T(L"Hard disk", L"هارد ديسك") : T(L"Disk", L"قرص");
    return k + (b.empty() ? L"" : L" · " + b);
}
static const wchar_t* state_words(int s) {
    return s == 3 ? T(L"Not healthy: copy your files now", L"مش سليم: انسخ ملفاتك هسا") : s == 2 ? T(L"Works, but is nearly worn out", L"شغّال، بس قرّب يخلص عمره") : s == 1 ? T(L"Healthy", L"سليم") : T(L"Windows does not tell", L"ويندوز ما بيحكي");
}
static vector<wstring> news_of(const vector<Health>& v, vector<wstring>& told) { // whose bad news is new; a disk that is well again is forgotten
    vector<wstring> o;
    for (auto& d : v) {
        auto i = std::find(told.begin(), told.end(), d.key);
        if (d.state == 3 && i == told.end()) told.push_back(d.key), o.push_back(d.model.empty() ? T(L"A disk", L"قرص") : d.model);
        if (d.state == 1 && i != told.end()) told.erase(i);
    }
    return o;
}
static void tell_bad(const wstring& model) {
    note_ask({L"", 0xE7BA, T(L"A disk is no longer healthy", L"في قرص ما عاد سليم"), ltr(model), rgb(0xe5484d, .35f)}, 20000, {{T(L"Show", L"ورجيني"), [] { note_drop(), disks_open(1); }, true}, {T(L"Later", L"بعدين"), [] { note_drop(); }}}, [] { note_drop(), disks_open(1); });
}
void disks_tick() { // two minutes after the start, then every six hours
    static ULONGLONG next = GetTickCount64() + 120000;
    static bool busy = false;
    if (GetTickCount64() < next || busy || demo || !cfg.b("disk.watch", true)) return;
    if (note_busy() || play.on) return; // it can wait a little
    next = GetTickCount64() + 6 * 3600000ull, busy = true;
    bg([] {
        auto v = healths();
        ui([v] {
            busy = false;
            auto told = cfg.list("disk.told", L"", L'|'), was = told;
            auto n = news_of(v, told);
            if (told != was) { wstring o; for (auto& t : told) o += t + L"|"; cfg.keep("disk.told", o); }
            if (!n.empty()) tell_bad(n[0]);
        });
    });
}

// ================================================================ the window
struct Disks : FileWin {
    int tab = 0, side = 0;
    std::shared_ptr<Node> root;
    wstring base;          // what was looked at, without a \ at its end
    double used = 0;       // of the whole drive, 0: only a folder
    vector<size_t> at;     // the way down from there
    vector<Big> big;
    bool busy = false, asked = false;
    vector<Health> h_;
    void closed() override;
    const Node* now() const { const Node* n = root.get(); for (size_t i : at) n = &n->kids[i]; return n; }
    wstring path(size_t n = 1000) const { wstring p = base; const Node* q = root.get(); for (size_t i = 0; i < at.size() && i < n; ++i) q = &q->kids[at[i]], p += L"\\" + q->name; return p; }
    void go(vector<size_t> v) { at = v, scroll = 0, big.clear(); if (root) { biggest(*now(), path(), big); std::sort(big.begin(), big.end(), [](auto& a, auto& b) { return a.n->size > b.n->size; }); if (big.size() > 100) big.resize(100); } touch(); }
    bool key(WPARAM k) override {
        if (k == VK_BACK && !at.empty()) { auto v = at; v.pop_back(), go(v); return true; }
        return FileWin::key(k);
    }
    void files(vector<wstring> v) override { if (!v.empty() && PathIsDirectoryW(v[0].c_str())) look(v[0]); }
    void look(wstring dir);
    void stop() { ++scan_job, busy = false; KillTimer(host, 200); }
    static void show_in(const wstring& p, bool file) { if (file) run(L"explorer.exe", L"/select,\"" + p + L"\""); else run(p + (p.size() == 2 ? L"\\" : L"")); }

    void p_room(Rc a) {
        float x = a.x;
        for (auto& d : stats.disks) { // the drives
            wstring n = fmt(L"%c:", d.letter);
            Rc c{x, a.y, 150, 52};
            uint64_t k = id("dd", d.letter);
            bool on = base == n;
            float f = (float)(1 - d.free_ / std::max(1., d.total));
            if (x + 150 > a.r() - 160) break;
            fill(c, 14 * th.radius, mix(th.fill, th.fill2, on ? 1.f : hov(k)));
            text(ltr(n), {c.x + 14, c.y + 6, 40, 22}, 14, on ? th.accent : th.text, LEFT, 700), text(fmt(T(L"%s free", L"فاضي %s"), sz(d.free_).c_str()), {c.x + 48, c.y + 6, c.w - 60, 22}, 12, th.dim, RIGHT);
            fill({c.x + 14, c.y + 34, c.w - 28, 6}, 3, th.fill2), fill({c.x + 14, c.y + 34, (c.w - 28) * f, 6}, 3, f > .92f ? rgb(0xff6b6b) : th.accent);
            hit(k, c, [this, n](const Ev&) { look(n); }), x += 158;
        }
        button(id("dfold"), {a.r() - 150, a.y + 7, 150, 38}, 0xE8B7, T(L"A folder...", L"مجلد..."), [this] { auto v = files_ask(h, false); if (!v.empty()) look(v[0]); });
        a.y += 64, a.h -= 64;
        if (busy) {
            double b = scan_bytes;
            float f = used > 0 ? (float)std::min(.99, b / used) : 0;
            ring(a.cx(), a.cy() - 40, 34, 6, used > 0 ? f : .25f, th.accent, th.fill2);
            if (used > 0) text(fmt(L"%.0f%%", f * 100), {a.cx() - 40, a.cy() - 52, 80, 24}, 14, th.text, CENTER, 650);
            text(fmt(T(L"%u files, %s so far", L"%u ملف، %s لهسا"), (unsigned)scan_files, sz(b).c_str()), {a.x, a.cy() + 14, a.w, 26}, 14, th.dim, CENTER);
            button(id("dstop"), {a.cx() - 70, a.cy() + 50, 140, 38}, 0, T(L"Stop", L"وقّف"), [this] { stop(), touch(); }, true);
            return;
        }
        if (!root) {
            glyph(0xEDA2, {a.x, a.cy() - 56, a.w, 40}, 32, th.dim);
            text(T(L"Choose a drive or a folder", L"اختار قرص أو مجلد"), {a.x, a.cy() - 6, a.w, 26}, 15, th.text, CENTER, 600);
            text(T(L"It only looks. Nothing is deleted here, and nothing is fetched from the cloud.", L"بس بيشوف. ما بينحذف إشي من هون، وما بينزل إشي من السحابة."), {a.x, a.cy() + 20, a.w, 22}, 12.5f, th.dim, CENTER);
            return;
        }
        const Node& n = *now();
        // the way here
        if (!at.empty()) iconbtn(id("dup"), {a.x, a.y, 34, 34}, rtl ? 0xE72A : 0xE72B, [this] { auto v = at; v.pop_back(), go(v); }, T(L"Back", L"رجوع"), 13);
        float tx = a.x + (at.empty() ? 4 : 42);
        wstring way = path();
        for (size_t b; tw(way, 14, 650) > a.w * .58f - 40 && (b = way.find(L'\\', way[0] == L'…' ? 2 : 0)) != wstring::npos && b + 1 < way.size();) way = L"…" + way.substr(b); // its end says more
        text(ltr(way), {tx, a.y, a.w * .6f, 34}, 14, th.text, LEFT, 650);
        text(sz(n.size) + L"  ·  " + fmt(T(L"%u files", L"%u ملف"), n.files), {a.r() - 330, a.y, 286, 34}, 13, th.dim, RIGHT);
        iconbtn(id("dopen"), {a.r() - 34, a.y, 34, 34}, 0xE838, [p = path()] { show_in(p, false); }, T(L"Open in Explorer", L"افتحه بالملفات"), 14);
        a.y += 42, a.h -= 42;
        // the boxes
        Rc m{a.x, a.y, a.w * .58f, a.h - 24};
        vector<double> v;
        double rest = n.size;
        for (auto& k : n.kids) { if (v.size() >= 36 || k.size < n.size * .004) break; v.push_back(k.size), rest -= k.size; }
        size_t named = v.size();
        if (rest > n.size * .002) v.push_back(rest);
        auto bx = boxes(v, m);
        for (size_t i = 0; i < bx.size(); ++i) {
            Rc c = bx[i].in(1.5f);
            if (c.w < 1 || c.h < 1) continue;
            bool small_ = i >= named, file = !small_ && n.kids[i].file;
            uint64_t k = id("box", i);
            float part = (float)(v[i] / n.size);
            Col q = small_ ? th.fill : file ? th.fill2 : fade(th.accent, .22f + .5f * std::min(1.f, part * 1.6f));
            fill(c, 9 * th.radius, small_ ? q : mix(q, file ? fade(th.text, .28f) : th.accent, hov(k) * .55f));
            wstring nm = small_ ? T(L"smaller things", L"أشياء أصغر") : n.kids[i].name;
            if (c.w > 46 && c.h > 22) text(nm, {c.x + 8, c.y + 4, c.w - 14, 18}, 12.5f, th.text, LEFT, 600);
            if (c.w > 46 && c.h > 40) text(sz(v[i]), {c.x + 8, c.y + 21, c.w - 14, 16}, 11.5f, th.dim);
            if (!small_) hit(k, c, [this, i, file, p = path() + L"\\" + nm](const Ev&) { if (file) return show_in(p, true); auto w = at; w.push_back(i), go(w); }, CLICK, nm + L"  ·  " + sz(v[i]));
        }
        if (n.size <= 0) text(T(L"Nothing in here", L"ما في إشي هون"), m, 14, th.dim, CENTER);
        // the list
        Rc l{m.r() + 16, a.y, a.r() - m.r() - 16, a.h - 24};
        segs(id("dside"), {l.x, l.y, l.w, 34}, {T(L"In here", L"هون"), T(L"Biggest files", L"أكبر الملفات")}, side, [this](int i) { side = i, scroll = 0; });
        l.y += 42, l.h -= 42;
        double top = side ? big.empty() ? 1 : big[0].n->size : n.kids.empty() ? 1 : n.kids[0].size;
        rows(l, side ? big.size() : n.kids.size(), 42, [&](size_t i, Rc c) {
            const Node& q = side ? *big[i].n : n.kids[i];
            wstring p = side ? big[i].path : path() + L"\\" + q.name;
            c.h -= 4;
            uint64_t k = id("dr", i);
            fill(c, 11 * th.radius, mix(th.fill, th.fill2, hov(k)));
            glyph(q.file ? 0xE8A5 : 0xE8B7, {c.x + 8, c.y, 22, c.h}, 14, q.file ? th.dim : th.accent);
            text(q.name, {c.x + 36, c.y + 2, c.w - 36 - 116, 22}, 12.5f, th.text, LEFT, 600), text(sz(q.size), {c.r() - 114, c.y + 2, 74, 22}, 12.5f, th.text, RIGHT, 600);
            float bw_ = c.w - 36 - 40;
            fill({c.x + 36, c.y + 27, bw_, 4}, 2, th.fill2), fill({c.x + 36, c.y + 27, bw_ * (float)(q.size / std::max(1., top)), 4}, 2, th.accent);
            hit(k, c, [this, i, p, file = q.file](const Ev&) { if (file) return show_in(p, true); auto w = at; w.push_back(i), go(w); }, CLICK, side ? p : L"");
            iconbtn(k ^ 5, {c.r() - 34, c.cy() - 14, 28, 28}, 0xE838, [p, file = q.file] { show_in(p, file); }, T(L"Open in Explorer", L"افتحه بالملفات"), 12);
        });
        wstring foot = T(L"Links and what is only in the cloud are left out.", L"الروابط واللي بس بالسحابة مش محسوبين.");
        if (used > 0 && at.empty() && used - root->size > used * .01) foot = fmt(T(L"%s more are in places only Windows may look into. ", L"وفي كمان %s بأماكن بس ويندوز بيقدر يشوفها. "), sz(used - root->size).c_str()) + foot;
        text(foot, {a.x, a.b() - 18, a.w, 20}, 12, th.dim);
    }
    void p_health(Rc a) {
        if (h_.empty()) { text(asked ? T(L"Windows shows no disk", L"ويندوز ما ورجى أي قرص") : T(L"Looking...", L"بشوف..."), a, 14, th.dim, CENTER); return; }
        Rc l{a.x, a.y, a.w, a.h - 30};
        rows(l, h_.size(), 118, [&](size_t i, Rc c) {
            auto& d = h_[i];
            c.h -= 8;
            Col q = d.state == 3 ? rgb(0xe5484d) : d.state == 2 ? rgb(0xf5a524) : d.state == 1 ? rgb(0x3fb950) : th.dim;
            fill(c, 16 * th.radius, th.fill);
            Rc g{c.x + 16, c.y + 14, 42, 42};
            fill(g, 13 * th.radius, fade(q, .2f)), glyph(0xEDA2, g, 19, q);
            text(d.model.empty() ? fmt(T(L"Disk %d", L"قرص %d"), d.no) : ltr(d.model), {c.x + 72, c.y + 12, c.w - 350, 24}, 15, th.text, LEFT, 650);
            text(sz(d.size) + L"  ·  " + kind_words(d) + (d.letters.empty() ? L"" : L"  ·  " + ltr(d.letters)), {c.x + 72, c.y + 35, c.w - 350, 20}, 12.5f, th.dim);
            text(state_words(d.state), {c.r() - 280, c.y + 14, 262, 24}, 13.5f, q, RIGHT, 650);
            float y = c.y + 68, w = (c.w - 32) / 3;
            auto fact = [&](int n, const wchar_t* nm, const wstring& v, bool known, bool warn) {
                Rc f{c.x + 16 + n * w, y, w - 12, 30};
                text(nm, {f.x, f.y, f.w * .56f, f.h}, 12.5f, th.dim), text(v, {f.x + f.w * .56f, f.y, f.w * .44f, f.h}, 13, warn ? rgb(0xf5a524) : known ? th.text : th.dim, LEFT, known ? 650 : 400);
            };
            const wchar_t* no = T(L"not told", L"مش معروف");
            fact(0, T(L"Temperature", L"الحرارة"), d.temp > -1000 ? ltr(fmt(L"%d °C", d.temp)) : no, d.temp > -1000, d.cooked || (d.hot > 0 && d.temp >= d.hot));
            fact(1, T(L"Lifetime used", L"راح من عمره"), d.used >= 0 ? ltr(fmt(L"%d%%", d.used)) : no, d.used >= 0, d.used >= 90);
            fact(2, T(L"Spare room left", L"الاحتياط الباقي"), d.spare >= 0 ? ltr(fmt(L"%d%%", d.spare)) : no, d.spare >= 0, d.spare >= 0 && d.spare < 20);
        });
        text(T(L"\"Not told\": Windows gives that number only to an administrator, or the disk has none.", L"«مش معروف»: ويندوز بيعطي هالرقم بس للمسؤول، أو القرص ما عنده إياه."), {a.x, a.b() - 20, a.w, 20}, 12, th.dim);
    }
    void paint() override {
        face(0xEDA2, T(L"Disks", L"الأقراص"), tab ? T(L"How they are doing", L"كيف وضعهم") : T(L"What takes up the room", L"شو ماخذ المساحة"));
        segs(id("dtab"), {r.r() - 62 - 280, r.y + 17, 280, 36}, {T(L"Room", L"المساحة"), T(L"Health", L"الصحة")}, tab, [this](int i) { go_tab(i); });
        Rc a{r.x + 22, r.y + 78, r.w - 44, r.h - 78 - 16};
        tab ? p_health(a) : p_room(a);
    }
    void go_tab(int t);
};
static Disks* win = nullptr;
void Disks::closed() { dead = true, stop(); if (win == this) win = nullptr; }
void Disks::go_tab(int t) {
    tab = t, scroll = 0, touch();
    if (t) bg([] { auto v = healths(); ui([v] { if (win) win->h_ = v, win->asked = true, win->touch(); }); });
}
void Disks::look(wstring dir) {
    while (dir.size() > 2 && dir.back() == L'\\') dir.pop_back();
    unsigned job = ++scan_job;
    root.reset(), big.clear(), at.clear(), scroll = 0, base = dir, used = 0, busy = true, tab = 0, scan_bytes = 0, scan_files = 0;
    if (dir.size() == 2) for (auto& d : stats.disks) if (d.letter == dir[0]) used = d.total - d.free_;
    SetTimer(host, 200, 250, [](HWND h, UINT, UINT_PTR t, DWORD) { if (win && win->busy) win->touch(); else KillTimer(h, t); });
    bg([dir, job] {
        auto n = std::make_shared<Node>();
        bool ok = scan((dir.rfind(L"\\\\", 0) == 0 ? L"" : L"\\\\?\\") + dir, *n, 0, job); // so that long paths work as well
        ui([=] { if (ok && win && scan_job == job) win->root = n, win->busy = false, win->go({}); });
    });
    touch();
}
void disks_open(int tab) {
    if (!win) win = new Disks, win->open_as(1000, 700, T(L"Disks", L"الأقراص"), true);
    win->go_tab(tab), win->show(true), activate(win->h);
}

bool selftest_disks() {
    // boxes: together as large as the place, none outside, none over another
    vector<double> v{60, 25, 10, 4, 1};
    Rc r{10, 20, 300, 200};
    auto b = boxes(v, r);
    bool ok = b.size() == 5;
    double sum = 0;
    for (size_t i = 0; i < b.size(); ++i) {
        sum += (double)b[i].w * b[i].h;
        ok &= std::abs(b[i].w * b[i].h - v[i] * 600) < 30 && b[i].x >= 9.9f && b[i].y >= 19.9f && b[i].r() < 310.5f && b[i].b() < 220.5f;
        for (size_t j = 0; j < i; ++j) ok &= std::min(b[i].r(), b[j].r()) - std::max(b[i].x, b[j].x) < .5f || std::min(b[i].b(), b[j].b()) - std::max(b[i].y, b[j].y) < .5f;
    }
    ok &= std::abs(sum - 60000) < 60 && boxes({}, r).empty() && boxes({0, 0}, r).empty();
    // a small tree, with a link that must not be followed
    wstring d = data_dir() + L"\\dk", o = data_dir() + L"\\dk-out";
    SHCreateDirectoryExW(nullptr, (d + L"\\a\\b").c_str(), nullptr), SHCreateDirectoryExW(nullptr, o.c_str(), nullptr);
    write_file(d + L"\\a\\one", string(3000, 'x')), write_file(d + L"\\a\\b\\two", string(5000, 'x')), write_file(d + L"\\three", string(700, 'x')), write_file(o + L"\\far", string(90000, 'x'));
    wstring link = L"cmd.exe /d /c mklink /J \"" + d + L"\\link\" \"" + o + L"\" >nul";
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, link.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) WaitForSingleObject(pi.hProcess, 5000), CloseHandle(pi.hProcess), CloseHandle(pi.hThread);
    Node n;
    ok &= PathFileExistsW((d + L"\\link\\far").c_str()) && scan(L"\\\\?\\" + d, n, 0, scan_job) && n.size == 8700 && n.files == 3 && n.kids.size() == 2 && n.kids[0].name == L"a" && n.kids[0].size == 8000 && n.kids[0].kids[0].name == L"b";
    vector<Big> g;
    biggest(n, d, g);
    ok &= !g.empty() && std::any_of(g.begin(), g.end(), [&](auto& q) { return q.path == d + L"\\three"; });
    Node m;
    ok &= !scan(d, m, 0, scan_job + 1); // cancelled
    RemoveDirectoryW((d + L"\\link").c_str());
    for (auto& f : {d + L"\\a\\one", d + L"\\a\\b\\two", d + L"\\three", o + L"\\far"}) DeleteFileW(f.c_str());
    for (auto& f : {d + L"\\a\\b", d + L"\\a", d, o}) RemoveDirectoryW(f.c_str());
    // bad news is told once
    vector<wstring> told;
    vector<Health> h(2);
    h[0].key = L"a", h[1].key = L"b", h[0].state = h[1].state = 1;
    ok &= news_of(h, told).empty();
    h[1].state = 3, ok &= news_of(h, told).size() == 1 && news_of(h, told).empty() && told.size() == 1;
    h[1].state = 0, ok &= news_of(h, told).empty() && told.size() == 1;
    h[1].state = 1, news_of(h, told), h[1].state = 3, ok &= news_of(h, told).size() == 1;
    return ok;
}
#ifdef BARQ_PROF
void test_disks(int n) {
    if (n == 0) { if (!win) disks_open(0); win->look(trim(wide(read_file(data_dir() + L"\\type.txt")))); }
    if (n == 1) tell_bad(L"Test disk");
    if (n == 2) bg([] { string o; for (auto& d : healths()) o += utf8(fmt(L"bus %d spin %d temp %d hot %d used %d spare %d state %d size %.0f model %d letters %s\n", d.bus, d.spin, d.temp, d.hot, d.used, d.spare, d.state, d.size, (int)d.model.size(), d.letters.c_str())); write_file(data_dir() + L"\\health.txt", o); });
    if (n == 3 && win) win->side = 1, win->touch();
}
#endif
