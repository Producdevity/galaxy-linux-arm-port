#pragma once

#include <typeinfo>

namespace galaxy {
// The game object and model this thread is running, named in reports of bad sources.
struct ExecutingObject {
    const void* object = nullptr;
    const std::type_info& (*type)(const void*) = nullptr;
    const char* model = nullptr;

    template <class T> void set(const T* value) {
        object = value;
        type = [](const void* pointer) -> const std::type_info& { return typeid(*static_cast<const T*>(pointer)); };
    }
};
inline thread_local ExecutingObject executing_object;
}
