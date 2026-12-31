// The first page of a PDF, drawn by Windows. It happens in a process of its own that is gone afterwards: the part of Windows that
// reads PDFs is large, and a broken file can not take Barq with it.
#include "core.h"
#include <shcore.h>
#include <winrt/Windows.Data.Pdf.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.Streams.h>

int pdf_main(const wstring& file, int side) { // writes the number of pages, a line end, and a PNG
    namespace st = winrt::Windows::Storage::Streams;
    try {
        winrt::init_apartment();
    } catch (...) {} // it is one already
    int bad = 1;
    std::thread([&] { // waiting is not allowed on a thread with windows
        try {
            winrt::init_apartment();
            st::IRandomAccessStream in{nullptr};
            winrt::check_hresult(CreateRandomAccessStreamOnFile(file.c_str(), 0 /* read */, winrt::guid_of<st::IRandomAccessStream>(), winrt::put_abi(in)));
            auto doc = winrt::Windows::Data::Pdf::PdfDocument::LoadFromStreamAsync(in).get();
            if (!doc || !doc.PageCount()) return;
            auto page = doc.GetPage(0);
            auto z = page.Size();
            float k = side / std::max(1.f, std::max(z.Width, z.Height));
            winrt::Windows::Data::Pdf::PdfPageRenderOptions o;
            o.DestinationWidth((uint32_t)std::max(1.f, z.Width * k)), o.DestinationHeight((uint32_t)std::max(1.f, z.Height * k));
            st::InMemoryRandomAccessStream out;
            page.RenderToStreamAsync(out, o).get();
            uint32_t n = (uint32_t)out.Size();
            st::DataReader rd(out.GetInputStreamAt(0));
            rd.LoadAsync(n).get();
            string b(n, 0);
            rd.ReadBytes({(uint8_t*)b.data(), (uint8_t*)b.data() + n});
            b = std::to_string(doc.PageCount()) + "\n" + b;
            DWORD w;
            for (size_t i = 0; i < b.size(); i += w) if (!WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), b.data() + i, (DWORD)std::min<size_t>(b.size() - i, 1 << 16), &w, nullptr) || !w) return;
            bad = 0;
        } catch (...) {}
    }).join();
    TerminateProcess(GetCurrentProcess(), bad); // what WinRT started need not be taken apart
    return bad;
}
bool pdf_page(const wstring& file, int side, string& png, int& pages) { // from bg()
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE r, w;
    if (!CreatePipe(&r, &w, &sa, 1 << 16)) return false;
    SetHandleInformation(r, HANDLE_FLAG_INHERIT, 0);
    // only this one handle goes along
    SIZE_T n = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &n);
    vector<BYTE> mem(n);
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof si, si.StartupInfo.dwFlags = STARTF_USESTDHANDLES, si.StartupInfo.hStdOutput = w;
    si.lpAttributeList = (LPPROC_THREAD_ATTRIBUTE_LIST)mem.data();
    InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &n), UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &w, sizeof w, nullptr, nullptr);
    PROCESS_INFORMATION pi{};
    wstring c = L"\"" + exe_path() + L"\" --pdf \"" + file + L"\" " + std::to_wstring(side);
    bool ok = CreateProcessW(nullptr, c.data(), nullptr, nullptr, TRUE, EXTENDED_STARTUPINFO_PRESENT | BELOW_NORMAL_PRIORITY_CLASS, nullptr, nullptr, &si.StartupInfo, &pi);
    CloseHandle(w), DeleteProcThreadAttributeList(si.lpAttributeList);
    if (!ok) return CloseHandle(r), false;
    HANDLE kill = nullptr; // it gets ten seconds
    DuplicateHandle(GetCurrentProcess(), pi.hProcess, GetCurrentProcess(), &kill, 0, FALSE, DUPLICATE_SAME_ACCESS);
    bg([kill] { if (WaitForSingleObject(kill, 10000) == WAIT_TIMEOUT) TerminateProcess(kill, 1); CloseHandle(kill); });
    char b[16384];
    DWORD got;
    png.clear();
    while (ReadFile(r, b, sizeof b, &got, nullptr) && got && png.size() < (64u << 20)) png.append(b, got);
    CloseHandle(r), CloseHandle(pi.hThread), CloseHandle(pi.hProcess);
    size_t nl = png.find('\n');
    if (nl == string::npos || nl > 8) return false;
    pages = atoi(png.c_str()), png.erase(0, nl + 1);
    return pages > 0 && png.size() > 60;
}
