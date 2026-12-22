// External smoke-test driver. Never linked into the game or included in the ZIP.
#define _GNU_SOURCE
#include <SDL3/SDL.h>
#include <dlfcn.h>
#include <stdio.h>

// One drained event queue per frame. Exercise a normal close without
// depending on Jet2's timed exit, logs or screenshot instrumentation.
bool SDL_PollEvent(SDL_Event *event) {
    static unsigned frames;
    static __typeof__(&SDL_PollEvent) poll;
    if (!poll) poll = dlsym(RTLD_NEXT, "SDL_PollEvent");
    if (poll(event)) return true;
    if (event && ++frames == 360) {
        FILE *marker = fopen("/tmp/reached-frame", "w");
        if (marker) fclose(marker);
        *event = (SDL_Event){.type = SDL_EVENT_QUIT};
        return true;
    }
    return false;
}
