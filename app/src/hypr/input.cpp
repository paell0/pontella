#include "backend.h"
#include "virtual-keyboard.h"
#include "wlr-virtual-pointer.h"
#include <QFile>
#include <unistd.h>
#include <QSocketNotifier>
#include <QElapsedTimer>
#include <xkbcommon/xkbcommon.h>

namespace Hypr {
namespace {
class VirtualSeat final : public Input, private Connection {
    wl_seat *seat = nullptr;
    zwp_virtual_keyboard_manager_v1 *keys = nullptr;
    zwlr_virtual_pointer_manager_v1 *pointers = nullptr;
    zwp_virtual_keyboard_v1 *keyboard = nullptr;
    zwlr_virtual_pointer_v1 *pointer = nullptr;
    xkb_state *state = nullptr;
    QElapsedTimer clock;
    QList<quint16> pressed, buttons;
    std::unique_ptr<QSocketNotifier> notifier;

    void keymap(uint32_t format, int fd, uint32_t length)
    {
        QFile file;
        if (!file.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) { ::close(fd); return; }
        if (format != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1 || !length || length > 16 * 1024 * 1024) return;
        const QByteArray text = file.read(length);
        if (text.size() != length || !file.seek(0)) return;
        auto *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
        if (!context) return;
        auto *map = xkb_keymap_new_from_string(context, text.constData(), XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);
        xkb_context_unref(context);
        if (!map) return;
        state = xkb_state_new(map);
        xkb_keymap_unref(map);
        if (state) zwp_virtual_keyboard_v1_keymap(keyboard, format, fd, length);
    }

    void flush()
    {
        zwlr_virtual_pointer_v1_frame(pointer);
        wl_display_flush(display);
    }

public:
    bool setup()
    {
        if (!registry) return false;
        static const wl_registry_listener globals = {
            [](void *p, auto *, uint32_t id, const char *type, uint32_t v) {
                auto &s = *static_cast<VirtualSeat *>(p);
                s.bind(s.seat, id, type, wl_seat_interface, v, 4);
                s.bind(s.keys, id, type, zwp_virtual_keyboard_manager_v1_interface, v);
                s.bind(s.pointers, id, type, zwlr_virtual_pointer_manager_v1_interface, v);
            }, [](void *, auto *, uint32_t) {}
        };
        wl_registry_add_listener(registry, &globals, this);
        if (wl_display_roundtrip(display) < 0 || !seat || !keys || !pointers) return false;
        // Reuse the compositor's keymap. Never process physical keyboard events.
        auto *source = wl_seat_get_keyboard(seat);
        static const wl_keyboard_listener events = {
            [](void *p, auto *, uint32_t f, int fd, uint32_t size) { static_cast<VirtualSeat *>(p)->keymap(f, fd, size); },
            [](void *, auto *, uint32_t, wl_surface *, wl_array *) {},
            [](void *, auto *, uint32_t, wl_surface *) {},
            [](void *, auto *, uint32_t, uint32_t, uint32_t, uint32_t) {},
            [](void *, auto *, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {},
            [](void *, auto *, int, int) {}
        };
        wl_keyboard_add_listener(source, &events, this);
        keyboard = zwp_virtual_keyboard_manager_v1_create_virtual_keyboard(keys, seat);
        pointer = zwlr_virtual_pointer_manager_v1_create_virtual_pointer(pointers, seat);
        const int result = wl_display_roundtrip(display);
        wl_keyboard_release(source);
        if (result < 0 || !state || wl_display_roundtrip(display) < 0) return false;
        notifier = std::make_unique<QSocketNotifier>(wl_display_get_fd(display), QSocketNotifier::Read);
        QObject::connect(notifier.get(), &QSocketNotifier::activated, notifier.get(), [this] {
            if (wl_display_dispatch(display) < 0) notifier->setEnabled(false);
        });
        clock.start();
        return true;
    }

    ~VirtualSeat() override
    {
        release();
        if (state) xkb_state_unref(state);
        if (keyboard) zwp_virtual_keyboard_v1_destroy(keyboard);
        if (pointer) zwlr_virtual_pointer_v1_destroy(pointer);
        if (keys) zwp_virtual_keyboard_manager_v1_destroy(keys);
        if (pointers) zwlr_virtual_pointer_manager_v1_destroy(pointers);
        if (seat) wl_seat_destroy(seat);
        if (display) wl_display_flush(display);
    }

    void move(QPoint pos, QRect desktop) override
    {
        if (!desktop.contains(pos)) return;
        const auto offset = pos - desktop.topLeft();
        zwlr_virtual_pointer_v1_motion_absolute(pointer, clock.elapsed(), offset.x(), offset.y(),
                                                desktop.width(), desktop.height());
        flush();
    }

    void button(quint16 code, bool down) override
    {
        if (buttons.contains(code) == down) return;
        if (down) buttons.append(code); else buttons.removeOne(code);
        zwlr_virtual_pointer_v1_button(pointer, clock.elapsed(), code, down);
        flush();
    }

    void wheel(int v, int h) override
    {
        if (v) zwlr_virtual_pointer_v1_axis(pointer, clock.elapsed(), WL_POINTER_AXIS_VERTICAL_SCROLL, wl_fixed_from_double(-v / 12.));
        if (h) zwlr_virtual_pointer_v1_axis(pointer, clock.elapsed(), WL_POINTER_AXIS_HORIZONTAL_SCROLL, wl_fixed_from_double(h / 12.));
        flush();
    }

    void key(quint16 code, bool down) override
    {
        if (pressed.contains(code) == down) return;
        if (down) pressed.append(code); else pressed.removeOne(code);
        zwp_virtual_keyboard_v1_key(keyboard, clock.elapsed(), code, down);
        if (xkb_state_update_key(state, code + 8, down ? XKB_KEY_DOWN : XKB_KEY_UP))
            zwp_virtual_keyboard_v1_modifiers(keyboard,
                xkb_state_serialize_mods(state, XKB_STATE_MODS_DEPRESSED),
                xkb_state_serialize_mods(state, XKB_STATE_MODS_LATCHED),
                xkb_state_serialize_mods(state, XKB_STATE_MODS_LOCKED),
                xkb_state_serialize_layout(state, XKB_STATE_LAYOUT_EFFECTIVE));
        wl_display_flush(display);
    }

    void release() override
    {
        while (!buttons.empty()) button(buttons.last(), false);
        while (!pressed.empty()) key(pressed.last(), false);
    }
};
}
std::unique_ptr<Input> input()
{
    auto seat = std::make_unique<VirtualSeat>();
    if (!seat->setup()) return {};
    return seat;
}
}
