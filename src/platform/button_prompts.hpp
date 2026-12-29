#pragma once

#include "platform/port_options.hpp"
#include <cstddef>

namespace galaxy::assets {
class BmgFile;
}

namespace galaxy::platform {

// Set it before the game boots.
void set_prompt_sticks(unsigned sticks);
// Set it before the game boots. Prompts show each control's first button.
void set_prompt_controls(const ControlMap& controls);

// Call before the font is attached. A font of another shape is left unchanged and reported.
void draw_button_glyphs(void* font, std::size_t size);

// Call before the layout uses it.
void draw_button_texture(const char* name, void* texture, std::size_t size);

void adapt_button_prompts(assets::BmgFile& messages);
}
