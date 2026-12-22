// fm_pick_folder.h: the modern Explorer-style folder picker (IFileOpenDialog, FOS_PICKFOLDERS) for the launcher and
// the setup exe. Header only; elsewhere than Windows it is tinyfd's picker. On Windows it falls back to tinyfd_selectFolderDialog (the old tree dialog) if the
// modern dialog can't be created, so the player can always pick.
#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <string>
#include "tinyfiledialogs.h"

static inline std::wstring fm_pick_u8_to_w(const std::string &s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), NULL, 0);
    if (n <= 0) return std::wstring();
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

static inline std::string fm_pick_w_to_u8(const wchar_t *w) {
    if (!w || !*w) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    if (n <= 1) return std::string();
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, NULL, NULL);
    s.resize((size_t)n - 1);
    return s;
}

// title and start_dir are UTF-8 (start_dir may be empty). owner may be NULL. Returns the picked folder (UTF-8), empty on cancel.
static inline std::string fm_pick_folder(const std::string &title, const std::string &start_dir, HWND owner) {
    // COM: apartment-threaded; undo only if our call succeeded (S_OK / S_FALSE). RPC_E_CHANGED_MODE = COM is already
    // up in another mode on this thread: use the dialog anyway, and do not uninitialise.
    HRESULT hrInit = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    const bool ownInit = SUCCEEDED(hrInit);
    bool shown = false;           // the modern dialog actually ran (picked or cancelled)
    std::string result;
    if (ownInit || hrInit == RPC_E_CHANGED_MODE) {
        IFileOpenDialog *dlg = NULL;
        HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg));
        if (SUCCEEDED(hr) && dlg) {
            DWORD opts = 0;
            if (SUCCEEDED(dlg->GetOptions(&opts)))
                dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
            std::wstring wt = fm_pick_u8_to_w(title);
            if (!wt.empty()) dlg->SetTitle(wt.c_str());
            std::wstring ws = fm_pick_u8_to_w(start_dir);
            if (!ws.empty()) {
                IShellItem *folder = NULL;
                if (SUCCEEDED(SHCreateItemFromParsingName(ws.c_str(), NULL, IID_PPV_ARGS(&folder))) && folder) {
                    dlg->SetFolder(folder);   // SetFolder (not SetDefaultFolder): opens here even if Windows remembers another folder
                    folder->Release();
                }
            }
            hr = dlg->Show(owner);
            if (SUCCEEDED(hr)) {
                shown = true;
                IShellItem *item = NULL;
                if (SUCCEEDED(dlg->GetResult(&item)) && item) {
                    PWSTR path = NULL;
                    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
                        result = fm_pick_w_to_u8(path);
                        CoTaskMemFree(path);
                    }
                    item->Release();
                }
            } else if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) {
                shown = true;             // the player cancelled: no fallback
            }
            dlg->Release();
        }
        if (ownInit) CoUninitialize();
    }
    if (shown) return result;
    const char *d = tinyfd_selectFolderDialog(title.c_str(), start_dir.empty() ? NULL : start_dir.c_str());
    return (d && *d) ? std::string(d) : std::string();
}
#else
// Not Windows: tinyfd's folder picker, same call shape (owner is unused).
#include <string>
#include "tinyfiledialogs.h"
static inline std::string fm_pick_folder(const std::string &title, const std::string &start_dir, void *owner) {
    (void)owner;
    const char *d = tinyfd_selectFolderDialog(title.c_str(), start_dir.empty() ? NULL : start_dir.c_str());
    return (d && *d) ? std::string(d) : std::string();
}
#endif
