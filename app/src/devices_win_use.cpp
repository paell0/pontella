// What programs on this Windows see when using another computer's devices: sound, microphone and camera
#include "devices.h"
#include "audio_win.h"
#include "camera_win.h"
#include "display.h"
#include <QFile>
#include <QTimer>
#include <atomic>
#include <thread>
#include <audiopolicy.h>
#include <endpointvolume.h>
#include <functiondiscoverykeys_devpkey.h>
#include <mfapi.h>
#include <mfvirtualcamera.h>
extern "C" {
#include <libavutil/frame.h>
#include <libswscale/swscale.h>
}

namespace {
// VB-CABLE, if installed: audio played to "CABLE Input" comes out of the "CABLE Output" microphone
bool isCable(IMMDevice *d)
{
    ComPtr<IPropertyStore> p;
    PROPVARIANT v{};
    if (FAILED(d->OpenPropertyStore(STGM_READ, &p)) || FAILED(p->GetValue(PKEY_DeviceInterface_FriendlyName, &v))) return false;
    const bool ok = v.vt == VT_LPWSTR && fromWide(v.pwszVal).contains("VB-Audio Virtual Cable");
    PropVariantClear(&v);
    return ok;
}
QString findCable(EDataFlow flow, ComPtr<IMMDevice> *out = nullptr)
{
    ComPtr<IMMDeviceEnumerator> e;
    ComPtr<IMMDeviceCollection> c;
    UINT n = 0;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&e))) || FAILED(e->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &c)) || FAILED(c->GetCount(&n))) return {};
    for (UINT i = 0; i < n; ++i) {
        ComPtr<IMMDevice> d;
        LPWSTR id = nullptr;
        if (FAILED(c->Item(i, &d)) || !isCable(d.Get()) || FAILED(d->GetId(&id))) continue;
        const QString s = fromWide(id);
        CoTaskMemFree(id);
        if (out) *out = d;
        return s;
    }
    return {};
}

class WinVirtualAudio : public VirtualAudio
{
    Q_OBJECT
public:
    explicit WinVirtualAudio(const QString &dir) : m_marker(dir + "/muted") {}
    ~WinVirtualAudio() override
    {
        m_stop = true;
        for (auto *h : {&m_loopback, &m_voice, &m_watch}) if (h->joinable()) h->join();
    }
    bool open(const QString &) override
    {
        m_loopback = std::thread([this] {
            const Com com;
            unmute(); // in case it was left half-done last time
            ComPtr<IMMDevice> cur;
            bool warned = false;
            audioLoop(m_stop, AudioMode::Loopback, [&](ComPtr<IMMDevice> *d) {
                ComPtr<IMMDevice> q;
                const auto id = defaultDevice(eRender, eConsole, &q);
                if (id.isEmpty()) return id;
                if (isCable(q.Get())) { // otherwise the other computer would hear itself
                    if (!std::exchange(warned, true)) qWarning("audio: Windows has VB-CABLE as output; pick another one to hear it on the other computer");
                    return QString();
                }
                if (d) *d = cur = q;
                return id;
            }, 2, false, [this](IUnknown *s, UINT32) {
                auto *r = static_cast<IAudioCaptureClient *>(s);
                for (;;) {
                    BYTE *b;
                    UINT32 n;
                    DWORD f;
                    const HRESULT h = r->GetBuffer(&b, &n, &f, nullptr, nullptr);
                    if (h == AUDCLNT_S_BUFFER_EMPTY) return true;
                    if (FAILED(h)) return false;
                    const QByteArray q = f & AUDCLNT_BUFFERFLAGS_SILENT ? QByteArray(n * 4, 0) : QByteArray(reinterpret_cast<char *>(b), n * 4);
                    r->ReleaseBuffer(n);
                    QMetaObject::invokeMethod(this, [this, q] { Q_EMIT audioOut(q); }, Qt::QueuedConnection);
                }
            }, [&](IAudioClient *) { mute(cur.Get()); return true; }, [this] { unmute(); });
        });
        m_voice = std::thread([this] {
            audioLoop(m_stop, AudioMode::Render, [](ComPtr<IMMDevice> *d) { return findCable(eRender, d); }, 2, true, [this](IUnknown *s, UINT32 n) {
                auto *r = static_cast<IAudioRenderClient *>(s);
                BYTE *b = nullptr;
                if (!n) return true;
                if (FAILED(r->GetBuffer(n, &b))) return false;
                m_buf.pop(reinterpret_cast<float *>(b), int(n));
                return SUCCEEDED(r->ReleaseBuffer(n, 0));
            }, [](IAudioClient *) { return true; });
        });
        m_watch = std::thread([this] {
            const Com com;
            while (!m_stop) {
                const bool on = micBusy();
                if (m_inUse.exchange(on) != on) QMetaObject::invokeMethod(this, [this, on] { Q_EMIT micActive(on); }, Qt::QueuedConnection);
                for (int i = 0; i < 5 && !m_stop; ++i) Sleep(100);
            }
        });
        return true;
    }
    void pushVoice(const QByteArray &pcm) override
    {
        QByteArray stereo(pcm.size() / 2 * 4, Qt::Uninitialized);
        const auto *in = reinterpret_cast<const qint16 *>(pcm.constData());
        auto *out = reinterpret_cast<qint16 *>(stereo.data());
        for (qsizetype i = 0; i < pcm.size() / 2; ++i) out[i * 2] = out[i * 2 + 1] = in[i];
        m_buf.push(stereo);
    }
    bool micInUse() const override { return m_inUse; }

private:
    // Audio should play on the other computer, not both. Saved in case Pontella exits before restoring it
    void mute(IMMDevice *d)
    {
        ComPtr<IAudioEndpointVolume> v;
        LPWSTR id = nullptr;
        BOOL muted = FALSE;
        if (!d || FAILED(d->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, &v)) || FAILED(v->GetMute(&muted)) || muted || FAILED(d->GetId(&id))) return;
        QFile f(m_marker);
        if (f.open(QIODevice::WriteOnly) && f.write(fromWide(id).toUtf8()) > 0) { f.close(); v->SetMute(TRUE, nullptr); }
        CoTaskMemFree(id);
    }
    void unmute()
    {
        QFile f(m_marker);
        if (!f.open(QIODevice::ReadOnly)) return;
        const auto id = QString::fromUtf8(f.readAll());
        ComPtr<IMMDeviceEnumerator> e;
        ComPtr<IMMDevice> d;
        ComPtr<IAudioEndpointVolume> v;
        if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&e))) && SUCCEEDED(e->GetDevice(reinterpret_cast<LPCWSTR>(id.utf16()), &d)) && SUCCEEDED(d->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, &v))) v->SetMute(FALSE, nullptr);
        f.remove();
    }
    static bool micBusy()
    {
        ComPtr<IMMDevice> d;
        ComPtr<IAudioSessionManager2> m;
        ComPtr<IAudioSessionEnumerator> l;
        int n = 0;
        if (findCable(eCapture, &d).isEmpty() || FAILED(d->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, &m)) || FAILED(m->GetSessionEnumerator(&l)) || FAILED(l->GetCount(&n))) return false;
        for (int i = 0; i < n; ++i) {
            ComPtr<IAudioSessionControl> s;
            AudioSessionState e;
            if (SUCCEEDED(l->GetSession(i, &s)) && SUCCEEDED(s->GetState(&e)) && e == AudioSessionStateActive) return true;
        }
        return false;
    }
    const QString m_marker;
    std::atomic<bool> m_stop = false, m_inUse = false;
    AudioJitterBuffer m_buf;
    std::thread m_loopback, m_voice, m_watch;
};

// The camera is provided by camera_dll.cpp, loaded by Windows. Here we create it and leave frames in shared memory
class Win11Camera : public VirtualCamera
{
    Q_OBJECT
public:
    using CreateFn = decltype(&MFCreateVirtualCamera);
    static CreateFn createFn() // Windows 11 or later
    {
        static const auto f = [] { const HMODULE m = LoadLibraryExW(L"mfsensorgroup.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); return m ? reinterpret_cast<CreateFn>(GetProcAddress(m, "MFCreateVirtualCamera")) : nullptr; }();
        return f;
    }
    static bool isInstalled() { return RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Classes\\CLSID\\" PONTELLA_CAMERA_CLSID L"\\InprocServer32", nullptr, RRF_RT_REG_SZ, nullptr, nullptr, nullptr) == ERROR_SUCCESS; }
    ~Win11Camera() override
    {
        m_stop = true;
        if (m_thread.joinable()) m_thread.join();
        release();
        sws_freeContext(m_sws);
    }
    bool open() override
    {
        // Tests read the DLL directly without creating the camera
        if (qEnvironmentVariableIsEmpty("PONTELLA_CAMERA")) m_thread = std::thread([this] {
            const Com com;
            MFStartup(MF_VERSION, MFSTARTUP_LITE);
            {
                ComPtr<IMFVirtualCamera> c;
                HRESULT r = createFn()(MFVirtualCameraType_SoftwareCameraSource, MFVirtualCameraLifetime_Session, MFVirtualCameraAccess_CurrentUser, L"Pontella", PONTELLA_CAMERA_CLSID, nullptr, 0, &c);
                if (SUCCEEDED(r)) r = c->Start(nullptr);
                if (FAILED(r)) qWarning("camera: Windows refused to create virtual camera (0x%08lx)", static_cast<unsigned long>(r));
                while (!m_stop) Sleep(50);
                if (c) c->Remove();
            }
            MFShutdown();
        });
        connect(&m_watcher, &QTimer::timeout, this, [this] { poll(); });
        m_watcher.start(300);
        return true;
    }
    void pushFrame(const QByteArray &h264) override
    {
        if (!m_mem || !m_inUse) return;
        bool error;
        const AVFrame *f = m_dec.decode(h264, &error);
        if (!f) return;
        // Whole and centered, letterboxed if not 16:9
        constexpr int OutW = CameraFrames::Width, OutH = CameraFrames::Height;
        const double s = std::min(double(OutW) / f->width, double(OutH) / f->height);
        const int w = int(f->width * s) & ~1, h = int(f->height * s) & ~1, x = ((OutW - w) / 2) & ~1, y = ((OutH - h) / 2) & ~1;
        m_sws = sws_getCachedContext(m_sws, f->width, f->height, AVPixelFormat(f->format), w, h, AV_PIX_FMT_NV12, SWS_BILINEAR, nullptr, nullptr, nullptr);
        if (!m_sws) return;
        m_slot = (m_slot + 1) % 3;
        BYTE *p = m_mem->nv12[m_slot];
        if (w < OutW || h < OutH) { memset(p, 16, size_t(OutW) * OutH); memset(p + OutW * OutH, 128, size_t(OutW) * OutH / 2); }
        uint8_t *out[4] = {p + y * OutW + x, p + OutW * OutH + y / 2 * OutW + x};
        const int stride[4] = {OutW, OutW};
        sws_scale(m_sws, f->data, f->linesize, 0, f->height, out, stride);
        InterlockedExchange(&m_mem->ready, m_slot);
        InterlockedExchange64(&m_mem->written, LONG64(GetTickCount64()));
    }
    void onReport(const QJsonObject &o) override { if (o.contains("error")) qWarning("remote camera: %s", qPrintable(o["error"].toString())); }
    bool inUse() const override { return m_inUse; }

private:
    void release()
    {
        if (m_mem) UnmapViewOfFile(m_mem);
        if (m_handle) CloseHandle(m_handle);
        m_mem = nullptr;
        m_handle = nullptr;
    }
    // The memory only exists while an app is using the camera
    void poll()
    {
        if (!m_mem) for (const auto *n : CameraSharedMem) {
            if ((m_handle = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, n))) { m_mem = static_cast<CameraFrames *>(MapViewOfFile(m_handle, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(CameraFrames))); break; }
        }
        const LONG64 p = m_mem ? InterlockedCompareExchange64(&m_mem->requested, 0, 0) : 0;
        const bool used = p && LONG64(GetTickCount64()) - p < 2000;
        if (!used) release();
        if (std::exchange(m_inUse, used) != used) Q_EMIT needed(used);
    }
    std::atomic<bool> m_stop = false;
    std::thread m_thread;
    QTimer m_watcher;
    HANDLE m_handle = nullptr;
    CameraFrames *m_mem = nullptr;
    LONG m_slot = 0;
    bool m_inUse = false;
    Decoder m_dec{false};
    SwsContext *m_sws = nullptr;
};
}

std::unique_ptr<VirtualAudio> VirtualAudio::create(const QString &dir) { return std::make_unique<WinVirtualAudio>(dir); }
std::unique_ptr<VirtualCamera> VirtualCamera::create(const QString &)
{
    if (qEnvironmentVariableIsEmpty("PONTELLA_CAMERA") && (!Win11Camera::createFn() || !Win11Camera::isInstalled())) return nullptr;
    return std::make_unique<Win11Camera>();
}
#include "devices_win_use.moc"
