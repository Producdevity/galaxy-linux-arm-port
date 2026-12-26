#pragma once
union SDL_Event;

// Every call is a no-op without PORT_HAS_OVERLAY. Events arrive on the game thread and frames on
// the GL thread; one mutex serializes the library.
namespace galaxy::platform::overlay {
#ifdef PORT_HAS_OVERLAY
// With the GL context current, before the first presented frame.
void init(const char* version);
bool handle_event(const SDL_Event& event);
// True while the menu is open or draining held buttons: the game sees neutral input.
bool captured();
// After init, with the GL context current. gamedata holds files/; across:down is the game image's
// shape inside the game window.
void open_second_screen(const char* gamedata, int across, int down);
// Just before every buffer swap, on the GL thread, with the default framebuffer bound.
void frame(int width, int height);
bool take_home_request();
// With the GL context current, before it is destroyed.
void shutdown();
#else
inline void init(const char*) {}
inline bool handle_event(const SDL_Event&) { return false; }
inline bool captured() { return false; }
inline void open_second_screen(const char*, int, int) {}
inline void frame(int, int) {}
inline bool take_home_request() { return false; }
inline void shutdown() {}
#endif
}
