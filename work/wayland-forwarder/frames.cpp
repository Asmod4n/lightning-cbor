// A client for the test: it attaches one buffer of shared memory to a surface and commits it, again and again,
// and waits for the answer of the compositor after each commit. It prints how many commits one second took.
#include <wayland-client.h>

#include <sys/mman.h>
#include <unistd.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>

namespace
{
wl_compositor *compositor = nullptr;
wl_shm *shm = nullptr;

void global_added(void *, wl_registry *registry, std::uint32_t name, const char *interface, std::uint32_t)
{
    if (std::string_view{interface} == wl_compositor_interface.name)
        compositor = static_cast<wl_compositor *>(wl_registry_bind(registry, name, &wl_compositor_interface, 4));
    if (std::string_view{interface} == wl_shm_interface.name)
        shm = static_cast<wl_shm *>(wl_registry_bind(registry, name, &wl_shm_interface, 1));
}
void global_removed(void *, wl_registry *, std::uint32_t) {}
constexpr wl_registry_listener registry_listener{global_added, global_removed};
}

int main(int argc, char **argv)
{
    const double seconds = argc > 1 ? std::atof(argv[1]) : 2.0;
    constexpr int width = 256, height = 256, bytes_of_a_pixel = 4;
    wl_display *display = wl_display_connect(nullptr);
    if (display == nullptr) {
        std::fputs("frames: no display\n", stderr);
        return 1;
    }
    wl_registry *registry = wl_display_get_registry(display);
    wl_registry_add_listener(registry, &registry_listener, nullptr);
    wl_display_roundtrip(display);
    if (compositor == nullptr || shm == nullptr) {
        std::fputs("frames: the compositor has no wl_compositor or no wl_shm\n", stderr);
        return 1;
    }
    const int size = width * height * bytes_of_a_pixel;
    const int memory = memfd_create("frames", MFD_CLOEXEC);
    if (memory < 0 || ftruncate(memory, size) != 0)
        return 1;
    auto *pixels = static_cast<std::uint32_t *>(mmap(nullptr, static_cast<std::size_t>(size), PROT_READ | PROT_WRITE, MAP_SHARED, memory, 0));
    wl_shm_pool *pool = wl_shm_create_pool(shm, memory, size);
    wl_buffer *buffer = wl_shm_pool_create_buffer(pool, 0, width, height, width * bytes_of_a_pixel, WL_SHM_FORMAT_XRGB8888);
    wl_surface *surface = wl_compositor_create_surface(compositor);
    std::uint64_t commits = 0;
    const auto start = std::chrono::steady_clock::now();
    const auto end = start + std::chrono::duration<double>(seconds);
    while (std::chrono::steady_clock::now() < end) {
        pixels[commits % (width * height)] = static_cast<std::uint32_t>(commits);
        wl_surface_attach(surface, buffer, 0, 0);
        wl_surface_damage_buffer(surface, 0, 0, width, height);
        wl_surface_commit(surface);
        if (wl_display_roundtrip(display) < 0) {
            std::fprintf(stderr, "frames: the connection broke after %llu commits\n", static_cast<unsigned long long>(commits));
            return 1;
        }
        ++commits;
    }
    const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("%llu commits with their answers in %.2f s: %.0f each second\n", static_cast<unsigned long long>(commits), took, static_cast<double>(commits) / took);
    wl_display_disconnect(display);
    return 0;
}
