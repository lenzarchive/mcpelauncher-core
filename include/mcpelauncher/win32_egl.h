#pragma once

#include <functional>
#include <string>
#include <unordered_map>

namespace win32egl {

struct Callbacks {
    std::function<void(int *, int *)> getSize;
    std::function<void()> swapBuffers;
    std::function<void(int)> setSwapInterval;
};

void setCallbacks(Callbacks cb);
std::unordered_map<std::string, void *> hostSymbols();
std::unordered_map<std::string, void *> symbols(Callbacks cb);

}
