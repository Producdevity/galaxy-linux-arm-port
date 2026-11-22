#include "platform/overlay.hpp"
#ifdef PORT_HAS_OVERLAY
#include "platform/second_screen_frame.hpp"
#include "platform/second_screen_status.hpp"
#include "platform/second_screen_view.hpp"
#include <SDL.h>
#include <spo.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <memory>
#include <mutex>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace galaxy::platform::overlay {
namespace {
std::mutex lock;
bool running = false, save_failed = false;
std::atomic<bool> home_requested{false};
std::string config_path;
std::unique_ptr<second_screen::View> screen_view;
second_screen::FrameCopy frame_copy;
std::chrono::steady_clock::time_point last_copy;
// The backdrop follows the game at this interval while the status is shown.
constexpr std::chrono::milliseconds copy_interval{100};
std::uint32_t touch_finger = 0;
bool touch_tracked = false;
// A status nobody republished for a second belongs to a scene that has ended.
constexpr std::uint64_t status_lifetime_ns = 1000000000;

void* resolve(const char* name, void*) { return SDL_GL_GetProcAddress(name); }

void ask_for_home(spo_id, void*) { home_requested.store(true); }

// The port's folder holds the executable, and the launcher starts in it too.
std::string game_directory() {
    char path[4096];
    const auto size = readlink("/proc/self/exe", path, sizeof path - 1);
    if (size <= 0) return ".";
    std::string exe(path, static_cast<std::size_t>(size));
    const auto slash = exe.rfind('/');
    return slash == std::string::npos ? "." : exe.substr(0, slash);
}

void draw_screen(const spo_screen_info* info, void*) {
    second_screen::Status status;
    const bool shown = second_screen::current(status);
    screen_view->draw(info->width, info->height, shown ? &status : nullptr, shown ? frame_copy.acquire() : second_screen::FrameCopy::Image{});
}

// Runs inside spo_handle_sdl_event, under the lock. The first finger down drives the pointer.
void touch_screen(std::uint32_t finger, std::uint32_t phase, float x, float y, void*) {
    if (phase == SPO_TOUCH_DOWN && !touch_tracked) { touch_tracked = true; touch_finger = finger; }
    if (!touch_tracked || finger != touch_finger) return;
    if (phase == SPO_TOUCH_UP) touch_tracked = false;
    second_screen::touch(phase != SPO_TOUCH_UP, std::clamp(x, 0.f, 1.f), std::clamp(y, 0.f, 1.f));
}

void redraw_screen() { spo_screen_invalidate(); }

void save_if_closed() {
    if (save_failed || spo_menu_is_open() || !spo_config_dirty()) return;
    if (spo_config_save() != SPO_OK) {
        save_failed = true;
        std::printf("Overlay: cannot save %s (error %d)\n", config_path.c_str(), int(spo_last_error()));
    }
}
}

void init(const char* version) {
    std::lock_guard<std::mutex> guard(lock);
    const std::string folder = game_directory() + "/conf";
    mkdir(folder.c_str(), 0755);
    config_path = folder + "/overlay.ini";
    spo_config config = {};
    config.struct_size = sizeof config;
    config.abi_version = SPO_ABI_VERSION;
    config.get_proc_address = resolve;
    config.config_path = config_path.c_str();
    config.port_name = "Super Mario Galaxy";
    config.port_version = version;
    const spo_result result = spo_init(&config);
    if (result != SPO_OK) {
        std::printf("Overlay: disabled, spo_init failed (%d)\n", int(result));
        return;
    }
    spo_id page = 0;
    const spo_page_desc game{sizeof(spo_page_desc), "game", "Game"};
    if (spo_register_page(&game, &page) == SPO_OK) {
        spo_option_desc home = {};
        home.struct_size = sizeof home;
        home.page = page;
        home.type = SPO_ACTION;
        home.key = "home";
        home.label = "HOME menu";
        home.help = "Opens the game's HOME menu (pause, quit) once this menu closes.";
        home.on_action = ask_for_home;
        spo_id id = 0;
        if (spo_register_option(&home, &id) != SPO_OK) std::printf("Overlay: HOME menu action not registered\n");
    }
    running = true;
    std::printf("Overlay: %s, settings in %s\n", spo_version(), config_path.c_str());
}

void open_second_screen(const char* gamedata) {
    std::lock_guard<std::mutex> guard(lock);
    if (!running) return;
    screen_view = std::make_unique<second_screen::View>(gamedata);
    spo_screen_desc desc = {};
    desc.struct_size = sizeof desc;
    desc.draw = draw_screen;
    desc.touch = touch_screen;
    desc.max_hz = 30;
    const spo_result result = spo_screen_open(&desc);
    if (result != SPO_OK) {
        screen_view.reset();
        if (result != SPO_UNSUPPORTED) std::printf("Second screen: not opened (%d)\n", int(result));
        return;
    }
    second_screen::open(redraw_screen);
    spo_screen_info info = {};
    info.struct_size = sizeof info;
    if (spo_screen_info_get(&info) == SPO_OK) std::printf("Second screen: %ux%u\n", info.width, info.height);
}

bool handle_event(const SDL_Event& event) {
    std::lock_guard<std::mutex> guard(lock);
    if (!running) return false;
    const bool consumed = spo_handle_sdl_event(&event) != 0;
    save_if_closed();
    return consumed;
}

bool captured() {
    std::lock_guard<std::mutex> guard(lock);
    return running && spo_input_captured() != 0;
}

void frame(int width, int height) {
    std::lock_guard<std::mutex> guard(lock);
    if (!running || width <= 0 || height <= 0) return;
    if (screen_view) second_screen::expire(status_lifetime_ns);
    spo_frame(static_cast<uint32_t>(width), static_cast<uint32_t>(height));
    second_screen::Status status;
    const auto now = std::chrono::steady_clock::now();
    if (screen_view && now - last_copy >= copy_interval && second_screen::current(status)) {
        last_copy = now;
        frame_copy.capture(width, height);
        spo_screen_invalidate();
    }
}

bool take_home_request() { return home_requested.exchange(false); }

void shutdown() {
    std::lock_guard<std::mutex> guard(lock);
    if (!running) return;
    running = false;
    second_screen::open(nullptr);
    if (spo_config_dirty() && spo_config_save() != SPO_OK) std::printf("Overlay: cannot save %s\n", config_path.c_str());
    spo_shutdown();
    screen_view.reset();
}
}
#endif
