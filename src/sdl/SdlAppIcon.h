#pragma once

struct SDL_Window;

namespace neon::sdl {

    // Windows branding is embedded in NeonSiege.exe, not loaded from assets/.
    // Returns false on a resource/decode failure and leaves details in SDL_GetError.
    // Non-Windows builds keep their existing window icon behavior.
    bool applyAppWindowIcon(SDL_Window* window);

}
