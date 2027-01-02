#pragma once
#include "target_linux.h"
#include <wayland-client.h>
#include <memory>

namespace Hypr {
struct Connection {
    wl_display *display = wl_display_connect(nullptr);
    wl_registry *registry = display ? wl_display_get_registry(display) : nullptr;
    Connection() = default;
    Connection(const Connection &) = delete;
    ~Connection()
    {
        if (registry) wl_registry_destroy(registry);
        if (display) wl_display_disconnect(display);
    }
    template<class P>
    void bind(P *&proxy, uint32_t id, const char *name, const wl_interface &iface, uint32_t version, uint32_t need = 1)
    {
        if (!proxy && version >= need && !strcmp(name, iface.name))
            proxy = static_cast<P *>(wl_registry_bind(registry, id, &iface, need));
    }
};

struct Input {
    virtual ~Input() = default;
    virtual void move(QPoint pos, QRect desktop) = 0;
    virtual void button(quint16 code, bool down) = 0;
    virtual void wheel(int v, int h) = 0;
    virtual void key(quint16 code, bool down) = 0;
    virtual void release() = 0;
};
std::unique_ptr<Input> input();

class Stream : public QObject {
    Q_OBJECT
public:
    explicit Stream(QString output);
    ~Stream() override;
    void play(bool on);
    void pause(bool paused);
Q_SIGNALS:
    void encoded(bool keyframe, const QByteArray &data);
    void failed();
private:
    struct Worker;
    std::unique_ptr<Worker> worker;
};
}
