// Keep SDL2's ABI local. Jet2 uses SDL3 for events, audio and gamepads.
// Only KNULLI's SDL2 has the Mali framebuffer video backend.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <SDL2/SDL.h>

static SDL_Window *window;
static SDL_GLContext context;
#define VIDEO_API(F) F(InitSubSystem) F(GetError) F(GetCurrentVideoDriver) \
    F(GL_SetAttribute) F(CreateWindow) F(GL_CreateContext) F(GL_SetSwapInterval) \
    F(GL_SwapWindow) F(GL_DeleteContext) F(DestroyWindow) F(QuitSubSystem) \
    F(GL_GetDrawableSize) F(PollEvent) F(ShowCursor)
#define DECLARE(name) static __typeof__(&SDL_##name) video_##name;
VIDEO_API(DECLARE)

void display_close(void) {
    if (context) video_GL_DeleteContext(context);
    if (window) video_DestroyWindow(window);
    video_QuitSubSystem(SDL_INIT_VIDEO);
    window = NULL;
    context = NULL;
}

int display_open(void) {
    void *lib = dlopen("libSDL2-2.0.so.0", RTLD_NOW | RTLD_LOCAL | RTLD_DEEPBIND);
    if (!lib) { fprintf(stderr, "SDL2 load failed %s\n", dlerror()); return 0; }
#define LOAD(name) if (!(video_##name = dlsym(lib, "SDL_" #name))) { fprintf(stderr, "%s\n", dlerror()); return 0; }
    VIDEO_API(LOAD)
    if (video_InitSubSystem(SDL_INIT_VIDEO) < 0) goto fail;
    video_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    video_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    video_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    video_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    window = video_CreateWindow("Jet Set Radio Future", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                640, 480, SDL_WINDOW_FULLSCREEN | SDL_WINDOW_OPENGL);
    if (!window || !(context = video_GL_CreateContext(window))) goto fail;
    video_ShowCursor(SDL_DISABLE);
    return 1;
fail:
    fprintf(stderr, "SDL2 video failed %s\n", video_GetError());
    display_close();
    return 0;
}

void display_size(int *w, int *h) { video_GL_GetDrawableSize(window,w,h); }
void display_vsync(int on) { video_GL_SetSwapInterval(on); }
int display_present(void) {
    video_GL_SwapWindow(window);
    SDL_Event event;
    while (video_PollEvent(&event)) if (event.type == SDL_QUIT) return 0;
    return 1;
}
