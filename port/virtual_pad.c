// Input test. Never packaged. Attach after SDL3 starts the gamepad subsystem.
#define _GNU_SOURCE
#include <SDL3/SDL.h>
#include <dlfcn.h>
#include <unistd.h>
#include <stdio.h>
static SDL_Joystick *pad;
static void drive(void *unused) {
    if (!pad) return;
    bool move = !access("shot001.bmp",F_OK) && access("shot002.bmp",F_OK);
    // Select + Start must reach the game without ending the test.
    bool select_start = !access("shot002.bmp",F_OK) && access("shot003.bmp",F_OK);
    bool quit = !access("shot004.bmp",F_OK);
    SDL_SetJoystickVirtualAxis(pad, SDL_GAMEPAD_AXIS_LEFTY, move ? -32767 : 0);
    SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_SOUTH, move);
    SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_BACK, select_start);
    SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_START, select_start || quit);
    SDL_SetJoystickVirtualButton(pad, SDL_GAMEPAD_BUTTON_GUIDE, quit);
}
bool SDL_InitSubSystem(SDL_InitFlags flags) {
    __typeof__(&SDL_InitSubSystem) init=dlsym(RTLD_NEXT,"SDL_InitSubSystem");
    if (!init(flags)) return false;
    if ((flags & SDL_INIT_GAMEPAD) && !pad) {
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.type=SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.name="JSRF virtual controller";
        desc.naxes=SDL_GAMEPAD_AXIS_COUNT;
        desc.nbuttons=SDL_GAMEPAD_BUTTON_COUNT;
        desc.Update=drive;
        pad=SDL_OpenJoystick(SDL_AttachVirtualJoystick(&desc));
        if (!pad) fprintf(stderr,"Virtual pad failed %s\n",SDL_GetError());
    }
    return true;
}
