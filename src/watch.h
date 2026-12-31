// Windows tells when a key of the registry or a folder has changed: nobody has to ask again and again.
#pragma once
#include "core.h"

struct Watch {
    HKEY key = nullptr;
    HANDLE ring = nullptr, wait = nullptr;
    bool dir = false;
    int n = 0;
    std::function<void()> f;               // on the UI thread
    static std::map<int, Watch*>& all() { static std::map<int, Watch*> m; return m; }
    void arm() {
        if (dir) FindNextChangeNotification(ring);
        else RegNotifyChangeKeyValue(key, TRUE, REG_NOTIFY_CHANGE_NAME | REG_NOTIFY_CHANGE_LAST_SET | REG_NOTIFY_THREAD_AGNOSTIC, ring, TRUE);
    }
    static void CALLBACK rang(void* p, BOOLEAN) {
        ui([i = (int)(INT_PTR)p] { // by its number: it may be gone by now
            auto w = all().find(i);
            if (w == all().end()) return;
            w->second->arm(); // first this, then look: nothing is missed in between
            auto g = w->second->f;
            g();
            if ((w = all().find(i)) != all().end() && w->second->dir) w->second->hold();
        });
    }
    void hold() { UnregisterWaitEx(wait, nullptr), wait = nullptr, RegisterWaitForSingleObject(&wait, ring, rang, (void*)(INT_PTR)n, INFINITE, WT_EXECUTEONLYONCE); }
    bool begin(std::function<void()> g) {
        static int count = 0;
        f = std::move(g), n = ++count, all()[n] = this;
        if (!dir) arm();
        return RegisterWaitForSingleObject(&wait, ring, rang, (void*)(INT_PTR)n, INFINITE, dir ? WT_EXECUTEONLYONCE : WT_EXECUTEDEFAULT) != 0;
    }
    bool on_key(HKEY root, const wstring& path, std::function<void()> g) { // with everything below it
        stop();
        if (RegOpenKeyExW(root, path.c_str(), 0, KEY_READ, &key)) return key = nullptr, false;
        dir = false, ring = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        return begin(std::move(g));
    }
    bool on_dir(const wstring& path, std::function<void()> g) {
        stop();
        HANDLE h = FindFirstChangeNotificationW(path.c_str(), FALSE, FILE_NOTIFY_CHANGE_FILE_NAME);
        if (h == INVALID_HANDLE_VALUE) return false;
        dir = true, ring = h;
        return begin(std::move(g));
    }
    void stop() {
        if (!n) return;
        all().erase(n), n = 0;
        if (wait) UnregisterWaitEx(wait, INVALID_HANDLE_VALUE);
        if (key) RegCloseKey(key);
        if (ring) dir ? FindCloseChangeNotification(ring) : CloseHandle(ring);
        key = nullptr, ring = wait = nullptr;
    }
    ~Watch() { stop(); }
};
