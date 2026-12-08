#include <windows.h>
#include <shlobj.h>
#include <shlwapi.h>

#include <new>
#include <string>

#include "FitsThumbProvider.h"

namespace {

HINSTANCE g_hInst = nullptr;
LONG g_dllRef = 0;

// CATID des thumbnail handlers (IThumbnailProvider).
constexpr wchar_t kThumbHandlerKey[] = L"ShellEx\\{e357fccd-a995-4576-b01f-234630154e96}";
constexpr const wchar_t* kExtensions[] = {L".fits", L".fit", L".fts"};
constexpr wchar_t kFriendlyName[] = L"FitsLens Thumbnail Provider";

class ClassFactory : public IClassFactory {
public:
    ClassFactory() : m_ref(1) { DllAddRef(); }

    IFACEMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (riid == IID_IUnknown || riid == IID_IClassFactory) {
            *ppv = static_cast<IClassFactory*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    IFACEMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_ref); }
    IFACEMETHODIMP_(ULONG) Release() override {
        ULONG r = InterlockedDecrement(&m_ref);
        if (r == 0) delete this;
        return r;
    }
    IFACEMETHODIMP CreateInstance(IUnknown* outer, REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (outer) return CLASS_E_NOAGGREGATION;
        auto* p = new (std::nothrow) FitsThumbProvider();
        if (!p) return E_OUTOFMEMORY;
        HRESULT hr = p->QueryInterface(riid, ppv);
        p->Release();
        return hr;
    }
    IFACEMETHODIMP LockServer(BOOL lock) override {
        lock ? DllAddRef() : DllRelease();
        return S_OK;
    }

private:
    ~ClassFactory() { DllRelease(); }
    LONG m_ref;
};

HRESULT setString(HKEY root, const std::wstring& sub, const wchar_t* name, const std::wstring& value) {
    LSTATUS st = RegSetKeyValueW(root, sub.c_str(), name, REG_SZ, value.c_str(),
                                 DWORD((value.size() + 1) * sizeof(wchar_t)));
    return HRESULT_FROM_WIN32(st);
}

std::wstring readDefault(HKEY root, const std::wstring& sub) {
    wchar_t buf[128] = {};
    DWORD size = sizeof(buf);
    if (RegGetValueW(root, sub.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, buf, &size) != ERROR_SUCCESS)
        return {};
    return buf;
}

// Les clés d'extension sont posées à deux endroits : sous .ext (cas général) et sous
// SystemFileAssociations\.ext (pris en compte même si un logiciel possède l'association).
std::wstring extKey(const wchar_t* ext, bool sysAssoc) {
    std::wstring k = sysAssoc ? L"SystemFileAssociations\\" : L"";
    return k + ext + L"\\" + kThumbHandlerKey;
}

HRESULT registerServer(HKEY classes, bool machine) {
    wchar_t path[MAX_PATH];
    const DWORD len = GetModuleFileNameW(g_hInst, path, MAX_PATH);
    if (len == 0) return HRESULT_FROM_WIN32(GetLastError());
    // Chemin tronqué : ne pas enregistrer un chemin faux.
    if (len >= MAX_PATH) return HRESULT_FROM_WIN32(ERROR_FILENAME_EXCED_RANGE);

    const std::wstring clsidKey = std::wstring(L"CLSID\\") + kClsidString;
    HRESULT hr = setString(classes, clsidKey, nullptr, kFriendlyName);
    if (SUCCEEDED(hr)) hr = setString(classes, clsidKey + L"\\InprocServer32", nullptr, path);
    if (SUCCEEDED(hr)) hr = setString(classes, clsidKey + L"\\InprocServer32", L"ThreadingModel", L"Apartment");
    for (const wchar_t* ext : kExtensions) {
        for (bool sys : {false, true})
            if (SUCCEEDED(hr)) hr = setString(classes, extKey(ext, sys), nullptr, kClsidString);
    }
    if (SUCCEEDED(hr) && machine) {
        setString(HKEY_LOCAL_MACHINE,
                  L"Software\\Microsoft\\Windows\\CurrentVersion\\Shell Extensions\\Approved",
                  kClsidString, kFriendlyName);
    }
    if (SUCCEEDED(hr)) SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    return hr;
}

HRESULT unregisterServer(HKEY classes, bool machine) {
    for (const wchar_t* ext : kExtensions) {
        for (bool sys : {false, true}) {
            std::wstring k = extKey(ext, sys);
            // Ne supprimer que si la clé pointe encore vers notre handler.
            if (_wcsicmp(readDefault(classes, k).c_str(), kClsidString) == 0) RegDeleteTreeW(classes, k.c_str());
        }
    }
    RegDeleteTreeW(classes, (std::wstring(L"CLSID\\") + kClsidString).c_str());
    if (machine) {
        RegDeleteKeyValueW(HKEY_LOCAL_MACHINE,
                           L"Software\\Microsoft\\Windows\\CurrentVersion\\Shell Extensions\\Approved",
                           kClsidString);
    }
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    return S_OK;
}

HRESULT withClasses(bool machine, bool install) {
    HKEY classes = nullptr;
    LSTATUS st = RegCreateKeyExW(machine ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER, L"Software\\Classes", 0,
                                 nullptr, 0, KEY_ALL_ACCESS, nullptr, &classes, nullptr);
    if (st != ERROR_SUCCESS) return HRESULT_FROM_WIN32(st);
    HRESULT hr = install ? registerServer(classes, machine) : unregisterServer(classes, machine);
    RegCloseKey(classes);
    return hr;
}

} // namespace

void DllAddRef() { InterlockedIncrement(&g_dllRef); }
void DllRelease() { InterlockedDecrement(&g_dllRef); }

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_hInst = hModule;
        DisableThreadLibraryCalls(hModule);
    }
    return TRUE;
}

STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, void** ppv) {
    if (!ppv) return E_POINTER;
    *ppv = nullptr;
    if (rclsid != CLSID_FitsThumbProvider) return CLASS_E_CLASSNOTAVAILABLE;
    auto* f = new (std::nothrow) ClassFactory();
    if (!f) return E_OUTOFMEMORY;
    HRESULT hr = f->QueryInterface(riid, ppv);
    f->Release();
    return hr;
}

STDAPI DllCanUnloadNow() { return g_dllRef == 0 ? S_OK : S_FALSE; }

// regsvr32 fitslens.dll : installation pour tous les utilisateurs (admin requis).
STDAPI DllRegisterServer() { return withClasses(true, true); }
STDAPI DllUnregisterServer() { return withClasses(true, false); }

// regsvr32 /n /i:user fitslens.dll : installation pour l'utilisateur courant (sans admin).
STDAPI DllInstall(BOOL install, PCWSTR cmdLine) {
    bool machine = !(cmdLine && _wcsicmp(cmdLine, L"user") == 0);
    return withClasses(machine, install != FALSE);
}
