// SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef WAYLANDVIEWPORTER_H
#define WAYLANDVIEWPORTER_H

#include <wayland-client.h>
#include <cstring>

/**
 * @brief wp_viewporter 的最小客户端绑定。
 *
 * 只实现截图预览需要的两个请求：
 *  - wp_viewporter.get_viewport(surface) 为每个预览子表面创建 viewport
 *  - wp_viewport.set_source / set_destination 把原生帧映射到逻辑尺寸
 *
 * 不引入 wayland-scanner 生成的整套协议文件；Wayland 的 buffer scale 只能是
 * 整数，分数倍率（150%/175%/225%）必须靠 viewport 表达。
 */
namespace WaylandViewporter {

namespace detail {

inline const wl_interface &viewportInterface()
{
    static const wl_message requests[] = {
        {"destroy", "", nullptr},
        {"set_source", "ffff", nullptr},
        {"set_destination", "ii", nullptr},
    };
    static const wl_interface iface = {"wp_viewport", 1, 3, requests, 0, nullptr};
    return iface;
}

inline const wl_interface &viewporterInterface()
{
    static const wl_interface *types[] = {&viewportInterface(), &wl_surface_interface};
    static const wl_message requests[] = {
        {"destroy", "", nullptr},
        {"get_viewport", "no", types},
    };
    static const wl_interface iface = {"wp_viewporter", 1, 2, requests, 0, nullptr};
    return iface;
}

} // namespace detail

struct Viewporter {
    wl_proxy *proxy = nullptr;

    bool isValid() const { return proxy != nullptr; }
};

// 在 Qt 已使用的 wl_display 上绑定 wp_viewporter 全局。
inline Viewporter bind(wl_display *display)
{
    struct Binder {
        Viewporter result;
        static void global(void *data, wl_registry *registry, uint32_t name,
                           const char *interface, uint32_t version)
        {
            auto *self = static_cast<Binder *>(data);
            if (self->result.proxy || version < 1
                    || std::strcmp(interface, detail::viewporterInterface().name) != 0) {
                return;
            }
            self->result.proxy = static_cast<wl_proxy *>(
                wl_registry_bind(registry, name, &detail::viewporterInterface(), 1));
        }
        static void remove(void *, wl_registry *, uint32_t) {}
    } binder;

    wl_registry *registry = wl_display_get_registry(display);
    if (!registry) {
        return {};
    }
    static const wl_registry_listener listener = {Binder::global, Binder::remove};
    wl_registry_add_listener(registry, &listener, &binder);
    wl_display_roundtrip(display);
    wl_registry_destroy(registry);
    return binder.result;
}

inline wl_proxy *getViewport(const Viewporter &viewporter, wl_surface *surface)
{
    if (!viewporter.isValid() || !surface) {
        return nullptr;
    }
    return static_cast<wl_proxy *>(wl_proxy_marshal_constructor(
        viewporter.proxy, 1, &detail::viewportInterface(), nullptr, surface));
}

inline void setSource(wl_proxy *viewport, int x, int y, int width, int height)
{
    if (viewport) {
        wl_proxy_marshal(viewport, 1, wl_fixed_from_int(x), wl_fixed_from_int(y),
                         wl_fixed_from_int(width), wl_fixed_from_int(height));
    }
}

inline void setDestination(wl_proxy *viewport, int width, int height)
{
    if (viewport) {
        wl_proxy_marshal(viewport, 2, width, height);
    }
}

inline void destroyViewport(wl_proxy *viewport)
{
    if (viewport) {
        wl_proxy_marshal(viewport, 0);   // wp_viewport.destroy
        wl_proxy_destroy(viewport);
    }
}

inline void destroyViewporter(wl_proxy *viewporter)
{
    if (viewporter) {
        wl_proxy_marshal(viewporter, 0); // wp_viewporter.destroy
        wl_proxy_destroy(viewporter);
    }
}

} // namespace WaylandViewporter

#endif // WAYLANDVIEWPORTER_H
