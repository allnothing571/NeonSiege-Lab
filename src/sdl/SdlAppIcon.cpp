#include "sdl/SdlAppIcon.h"

#include <SDL.h>
#include <SDL_image.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <limits>

#include "windows/AppIconResources.h"
#endif

namespace neon::sdl {

    bool applyAppWindowIcon(SDL_Window* window) {
#if defined(_WIN32)
        if (window == nullptr) {
            SDL_SetError("Cannot apply an icon to a null window");
            return false;
        }

        const HMODULE module = GetModuleHandleW(nullptr);
        if (module == nullptr) {
            SDL_SetError("Cannot locate the executable module for its window icon");
            return false;
        }
        const HRSRC resource = FindResourceW(
            module, MAKEINTRESOURCEW(IDR_NEONSIEGE_WINDOW_ICON_PNG),
            MAKEINTRESOURCEW(10)); // RT_RCDATA, explicitly wide-character.
        if (resource == nullptr) {
            SDL_SetError("Embedded window icon PNG resource is missing");
            return false;
        }
        const DWORD byteCount = SizeofResource(module, resource);
        if (byteCount == 0 ||
            byteCount > static_cast<DWORD>(std::numeric_limits<int>::max())) {
            SDL_SetError("Embedded window icon PNG has an invalid size");
            return false;
        }
        const HGLOBAL loadedResource = LoadResource(module, resource);
        const void* bytes = loadedResource == nullptr
            ? nullptr : LockResource(loadedResource);
        if (bytes == nullptr) {
            SDL_SetError("Cannot access embedded window icon PNG bytes");
            return false;
        }
        SDL_RWops* stream = SDL_RWFromConstMem(bytes, static_cast<int>(byteCount));
        if (stream == nullptr) {
            return false;
        }
        // IMG_Load_RW owns the stream; resource bytes belong to the module.
        SDL_Surface* surface = IMG_Load_RW(stream, 1);
        if (surface == nullptr) {
            return false;
        }
        SDL_SetWindowIcon(window, surface);
        SDL_FreeSurface(surface);
#else
        (void)window;
#endif
        return true;
    }

}
