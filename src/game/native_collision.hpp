#pragma once
#include "assets/byte_view.hpp"
class JKRHeap;
struct KCLFile;
namespace galaxy::compat {
// The result lives as long as the heap.
KCLFile *load_native_collision(assets::ByteView, JKRHeap *);
}
