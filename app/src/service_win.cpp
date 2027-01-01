// Windows service (and installer helper, along with the virtual camera) that creates and removes virtual monitors (needs admin, so it's only asked at install time).
// Pontella writes "1920x1080 1080x1920" to it and the monitors exist while connected: if Pontella closes or crashes, they disappear.
// Provided by Virtual Display Driver (MIT), which reads resolutions from a file only when its device starts.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cfgmgr32.h>
#include <sddl.h>
#include <swdevice.h>
#include <wincrypt.h>
#include <cstdio>
#include <string>
#include <vector>
#include "camera_win.h"
#include "service_win.h"

namespace {
const wchar_t *VddRegKey = L"SOFTWARE\\MikeTheTech\\VirtualDisplayDriver";
SERVICE_STATUS_HANDLE g_status = nullptr;
HANDLE g_stopEvent = nullptr;

std::wstring exeDir()
{
    wchar_t p[MAX_PATH * 4];
    const DWORD n = GetModuleFileNameW(nullptr, p, ARRAYSIZE(p));
    std::wstring s(p, n);
    return s.substr(0, s.find_last_of(L'\\'));
}

// Reasonable sizes only: requested by an unprivileged process
std::vector<SIZE> parseSizes(const char *t)
{
    std::vector<SIZE> l;
    int n = 0, w = 0, h = 0;
    while (sscanf_s(t, " %5dx%5d%n", &w, &h, &n) == 2) {
        if (w < 320 || h < 320 || w > 8192 || h > 8192 || l.size() == 4) return {};
        l.push_back({w, h});
        t += n;
    }
    return *t ? std::vector<SIZE>{} : l;
}
bool writeConfig(const std::wstring &dir, const std::vector<SIZE> &l)
{
    std::string x = "<?xml version='1.0' encoding='utf-8'?>\r\n<vdd_settings>\r\n<monitors><count>" + std::to_string(l.size()) + "</count></monitors>\r\n<gpu><friendlyname>default</friendlyname></gpu>\r\n<resolutions>\r\n";
    for (const auto &s : l) for (const int hz : {60, 120}) {
        const auto r = "<resolution><width>" + std::to_string(s.cx) + "</width><height>" + std::to_string(s.cy) + "</height><refresh_rate>" + std::to_string(hz) + "</refresh_rate></resolution>\r\n";
        if (x.find(r) == std::string::npos) x += r;
    }
    x += "</resolutions>\r\n</vdd_settings>\r\n";
    const HANDLE f = CreateFileW((dir + L"\\vdd_settings.xml").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD n = 0;
    const bool ok = WriteFile(f, x.data(), DWORD(x.size()), &n, nullptr) && n == x.size();
    CloseHandle(f);
    return ok;
}

// A session's monitors. Closing the handle makes Windows remove the device
class Displays
{
public:
    ~Displays()
    {
        if (m_dev) SwDeviceClose(m_dev);
        // Whatever was in the registry, in case the user installed the same driver themselves
        if (m_regSet) {
            if (m_prevPath.empty()) RegDeleteKeyValueW(HKEY_LOCAL_MACHINE, VddRegKey, L"VDDPATH");
            else RegSetKeyValueW(HKEY_LOCAL_MACHINE, VddRegKey, L"VDDPATH", REG_SZ, m_prevPath.c_str(), DWORD((m_prevPath.size() + 1) * sizeof(wchar_t)));
        }
        if (m_ready) CloseHandle(m_ready);
    }
    HRESULT create(const std::vector<SIZE> &l)
    {
        const auto dir = exeDir() + L"\\pantallas";
        CreateDirectoryW(dir.c_str(), nullptr);
        if (!writeConfig(dir, l)) return HRESULT_FROM_WIN32(GetLastError());
        wchar_t v[MAX_PATH * 4];
        DWORD n = sizeof v;
        if (RegGetValueW(HKEY_LOCAL_MACHINE, VddRegKey, L"VDDPATH", RRF_RT_REG_SZ, nullptr, v, &n) == ERROR_SUCCESS && dir != v) m_prevPath = v;
        if (const auto e = RegSetKeyValueW(HKEY_LOCAL_MACHINE, VddRegKey, L"VDDPATH", REG_SZ, dir.c_str(), DWORD((dir.size() + 1) * sizeof(wchar_t)))) return HRESULT_FROM_WIN32(e);
        m_regSet = true;
        m_ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        SW_DEVICE_CREATE_INFO c{};
        c.cbSize = sizeof c;
        c.pszInstanceId = L"Pantallas";
        c.pszzHardwareIds = c.pszzCompatibleIds = PONTELLA_DRIVER L"\0";
        c.pszDeviceDescription = L"Pantallas de Pontella";
        c.CapabilityFlags = SWDeviceCapabilitiesRemovable | SWDeviceCapabilitiesSilentInstall | SWDeviceCapabilitiesDriverRequired;
        HRESULT r = SwDeviceCreate(L"Pontella", L"HTREE\\ROOT\\0", &c, 0, nullptr, &onCreated, this, &m_dev);
        if (FAILED(r)) return r;
        const HANDLE q[] = {m_ready, g_stopEvent};
        return WaitForMultipleObjects(2, q, FALSE, 20000) == WAIT_OBJECT_0 ? m_result : HRESULT_FROM_WIN32(ERROR_TIMEOUT);
    }

private:
    static void WINAPI onCreated(HSWDEVICE, HRESULT r, PVOID ctx, PCWSTR)
    {
        static_cast<Displays *>(ctx)->m_result = r;
        SetEvent(static_cast<Displays *>(ctx)->m_ready);
    }
    HSWDEVICE m_dev = nullptr;
    HANDLE m_ready = nullptr;
    HRESULT m_result = E_FAIL;
    std::wstring m_prevPath;
    bool m_regSet = false;
};

// Waits until the operation completes, times out or shutdown is requested
bool waitIo(HANDLE pipe, OVERLAPPED &o, BOOL done, DWORD ms, DWORD *n)
{
    if (!done && GetLastError() == ERROR_PIPE_CONNECTED) return true;
    if (!done && GetLastError() != ERROR_IO_PENDING) return false;
    const HANDLE q[] = {o.hEvent, g_stopEvent};
    if (WaitForMultipleObjects(2, q, FALSE, ms) != WAIT_OBJECT_0) { CancelIoEx(pipe, &o); GetOverlappedResult(pipe, &o, n, TRUE); return false; }
    return GetOverlappedResult(pipe, &o, n, FALSE);
}

DWORD serve()
{
    // Only interactive local session users, never over the network
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, FALSE};
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;;GA;;;SY)(A;;GA;;;BA)(A;;GRGW;;;IU)", SDDL_REVISION_1, &sa.lpSecurityDescriptor, nullptr)) return GetLastError();
    const HANDLE pipe = CreateNamedPipeW(PONTELLA_PIPE, PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE, PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_REJECT_REMOTE_CLIENTS, 1, 256, 256, 0, &sa);
    LocalFree(sa.lpSecurityDescriptor);
    if (pipe == INVALID_HANDLE_VALUE) return GetLastError();
    OVERLAPPED o{};
    o.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    DWORD n = 0;
    // Idle for a while, shut down: Pontella starts it again when needed
    while (waitIo(pipe, o, ConnectNamedPipe(pipe, &o), 60000, &n)) {
        char b[128]{};
        if (waitIo(pipe, o, ReadFile(pipe, b, sizeof b - 1, nullptr, &o), 5000, &n)) {
            b[std::min<DWORD>(n, sizeof b - 1)] = 0;
            Displays p;
            const auto l = parseSizes(b);
            const HRESULT r = l.empty() ? E_INVALIDARG : p.create(l);
            const int k = sprintf_s(b, "%08lx", static_cast<unsigned long>(r));
            if (waitIo(pipe, o, WriteFile(pipe, b, DWORD(k), nullptr, &o), 5000, &n) && SUCCEEDED(r)) waitIo(pipe, o, ReadFile(pipe, b, sizeof b, nullptr, &o), INFINITE, &n); // until disconnect
        }
        DisconnectNamedPipe(pipe);
        if (WaitForSingleObject(g_stopEvent, 0) == WAIT_OBJECT_0) break;
    }
    CloseHandle(o.hEvent);
    CloseHandle(pipe);
    return 0;
}

void reportStatus(DWORD state, DWORD error = 0)
{
    SERVICE_STATUS s{SERVICE_WIN32_OWN_PROCESS, state, DWORD(state == SERVICE_RUNNING ? SERVICE_ACCEPT_STOP | SERVICE_ACCEPT_SHUTDOWN : 0), error, 0, 0, DWORD(state == SERVICE_STOP_PENDING ? 10000 : 0)};
    SetServiceStatus(g_status, &s);
}
DWORD WINAPI controlHandler(DWORD c, DWORD, LPVOID, LPVOID)
{
    if (c == SERVICE_CONTROL_STOP || c == SERVICE_CONTROL_SHUTDOWN) { reportStatus(SERVICE_STOP_PENDING); SetEvent(g_stopEvent); }
    return c == SERVICE_CONTROL_STOP || c == SERVICE_CONTROL_SHUTDOWN || c == SERVICE_CONTROL_INTERROGATE ? NO_ERROR : ERROR_CALL_NOT_IMPLEMENTED;
}
void WINAPI serviceMain(DWORD, LPWSTR *)
{
    g_status = RegisterServiceCtrlHandlerExW(PONTELLA_SERVICE, &controlHandler, nullptr);
    if (!g_status) return;
    reportStatus(SERVICE_RUNNING);
    reportStatus(SERVICE_STOPPED, serve());
}

int fail(const wchar_t *what, DWORD e = GetLastError())
{
    fwprintf(stderr, L"%s: error 0x%08lx\n", what, e);
    return 1;
}
DWORD runPnpUtil(std::wstring args)
{
    wchar_t s[MAX_PATH];
    GetSystemDirectoryW(s, MAX_PATH);
    args = L"\"" + std::wstring(s) + L"\\pnputil.exe\" " + args;
    STARTUPINFOW i{};
    i.cb = sizeof i;
    PROCESS_INFORMATION p{};
    if (!CreateProcessW((std::wstring(s) + L"\\pnputil.exe").c_str(), args.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &i, &p)) return GetLastError();
    WaitForSingleObject(p.hProcess, INFINITE);
    DWORD r = 0;
    GetExitCodeProcess(p.hProcess, &r);
    CloseHandle(p.hProcess);
    CloseHandle(p.hThread);
    return r;
}

// So Windows doesn't prompt whether to trust the driver's signer: trust it only while installing
class TempTrust
{
public:
    explicit TempTrust(const std::wstring &cat)
    {
        HCERTSTORE store = nullptr;
        HCRYPTMSG m = nullptr;
        if (!CryptQueryObject(CERT_QUERY_OBJECT_FILE, cat.c_str(), CERT_QUERY_CONTENT_FLAG_PKCS7_SIGNED, CERT_QUERY_FORMAT_FLAG_ALL, 0, nullptr, nullptr, nullptr, &store, &m, nullptr)) return;
        DWORD n = 0;
        if (CryptMsgGetParam(m, CMSG_SIGNER_CERT_INFO_PARAM, 0, nullptr, &n)) {
            std::vector<BYTE> b(n);
            CryptMsgGetParam(m, CMSG_SIGNER_CERT_INFO_PARAM, 0, b.data(), &n);
            const auto c = CertGetSubjectCertificateFromStore(store, X509_ASN_ENCODING | PKCS_7_ASN_ENCODING, reinterpret_cast<CERT_INFO *>(b.data()));
            m_pubStore = CertOpenStore(CERT_STORE_PROV_SYSTEM_W, 0, 0, CERT_SYSTEM_STORE_LOCAL_MACHINE, L"TrustedPublisher");
            if (c && m_pubStore) CertAddCertificateContextToStore(m_pubStore, c, CERT_STORE_ADD_NEW, &m_cert); // fails if already present: then it isn't ours
            if (c) CertFreeCertificateContext(c);
        }
        CryptMsgClose(m);
        CertCloseStore(store, 0);
    }
    ~TempTrust() { if (m_cert) CertDeleteCertificateFromStore(m_cert); if (m_pubStore) CertCloseStore(m_pubStore, 0); }
private:
    HCERTSTORE m_pubStore = nullptr;
    PCCERT_CONTEXT m_cert = nullptr;
};

void stopService(SC_HANDLE s)
{
    SERVICE_STATUS e{};
    ControlService(s, SERVICE_CONTROL_STOP, &e);
    for (int i = 0; i < 100 && QueryServiceStatus(s, &e) && e.dwCurrentState != SERVICE_STOPPED; ++i) Sleep(100);
}

const wchar_t *CameraClsidKey = L"SOFTWARE\\Classes\\CLSID\\" PONTELLA_CAMERA_CLSID;

int install()
{
    // The virtual camera needs no more than this: Pontella creates it on connect (Windows 11 only)
    const auto dll = exeDir() + L"\\pontella-camera.dll", inproc = std::wstring(CameraClsidKey) + L"\\InprocServer32";
    if (RegSetKeyValueW(HKEY_LOCAL_MACHINE, inproc.c_str(), nullptr, REG_SZ, dll.c_str(), DWORD((dll.size() + 1) * sizeof(wchar_t))) || RegSetKeyValueW(HKEY_LOCAL_MACHINE, inproc.c_str(), L"ThreadingModel", REG_SZ, L"Both", 10)) fwprintf(stderr, L"Could not register virtual camera.\n");
    const auto drvDir = exeDir() + L"\\driver\\";
    {
        const TempTrust trust(drvDir + L"MttVDD.cat");
        const DWORD e = runPnpUtil(L"/add-driver \"" + drvDir + L"MttVDD.inf\"");
        if (e && e != ERROR_NO_MORE_ITEMS && e != ERROR_SUCCESS_REBOOT_REQUIRED) return fail(L"Display driver", e); // 259: already installed
    }
    const SC_HANDLE m = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CREATE_SERVICE);
    if (!m) return fail(L"Service manager");
    const auto path = L"\"" + exeDir() + L"\\pontella-displays.exe\"";
    SC_HANDLE s = OpenServiceW(m, PONTELLA_SERVICE, SERVICE_ALL_ACCESS);
    if (s) { stopService(s); ChangeServiceConfigW(s, SERVICE_NO_CHANGE, SERVICE_DEMAND_START, SERVICE_NO_CHANGE, path.c_str(), nullptr, nullptr, nullptr, nullptr, nullptr, nullptr); }
    else s = CreateServiceW(m, PONTELLA_SERVICE, L"Pantallas de Pontella", SERVICE_ALL_ACCESS, SERVICE_WIN32_OWN_PROCESS, SERVICE_DEMAND_START, SERVICE_ERROR_NORMAL, path.c_str(), nullptr, nullptr, nullptr, nullptr, nullptr);
    if (!s) return fail(L"Service");
    wchar_t d[] = L"Creates Pontella virtual monitors while using another computer's.";
    SERVICE_DESCRIPTIONW t{d};
    ChangeServiceConfig2W(s, SERVICE_CONFIG_DESCRIPTION, &t);
    // Like any other service, plus interactive users can start it
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:(A;;CCLCSWRPWPDTLOCRRC;;;SY)(A;;CCDCLCSWRPWPDTLOCRSDRCWDWO;;;BA)(A;;CCLCSWRPLOCRRC;;;IU)(A;;CCLCSWLOCRRC;;;SU)", SDDL_REVISION_1, &sd, nullptr) || !SetServiceObjectSecurity(s, DACL_SECURITY_INFORMATION, sd)) return fail(L"Service permissions");
    LocalFree(sd);
    CloseServiceHandle(s);
    CloseServiceHandle(m);
    return 0;
}
int uninstall()
{
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, CameraClsidKey);
    const SC_HANDLE m = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!m) return fail(L"Service manager");
    if (const SC_HANDLE s = OpenServiceW(m, PONTELLA_SERVICE, SERVICE_ALL_ACCESS)) {
        stopService(s);
        DeleteService(s);
        CloseServiceHandle(s);
    }
    CloseServiceHandle(m);
    // Leave the driver behind: it is third-party and another program may use it. Without the service it does nothing
    return 0;
}
}

int wmain(int argc, wchar_t **argv)
{
    const std::wstring arg = argc > 1 ? argv[1] : L"";
    if (arg == L"--instalar") return install();
    if (arg == L"--quitar") return uninstall();
    g_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    wchar_t name[] = PONTELLA_SERVICE;
    const SERVICE_TABLE_ENTRYW t[] = {{name, &serviceMain}, {nullptr, nullptr}};
    if (StartServiceCtrlDispatcherW(t)) return 0;
    fwprintf(stderr, L"Pontella display service. Usage: pontella-displays --instalar | --quitar\n");
    return 1;
}
