/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <stdlib.h>
#include "platform/sdl2/input.h"
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%d: %s (%s)\n", __LINE__, #x, SDL_GetError()); exit(1); } } while (0)
static void pump(void) {
    SDL_Event ev;
    SDL_PumpEvents();
    while (SDL_PollEvent(&ev)) if (input_event_allowed(&ev)) input_handle_event(&ev);
}
static int connect_pad(int sony) {
    SDL_VirtualJoystickDesc d;
    SDL_zero(d); d.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
    d.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
    if (sony==1) { d.vendor_id = 0x054c; d.product_id = 0x0ce6; d.name = "PS5 Controller"; }
    if(sony==2){d.vendor_id=0x1234;d.product_id=0x5678;d.name="Replacement controller";}
    d.naxes = SDL_CONTROLLER_AXIS_MAX; d.nbuttons = SDL_CONTROLLER_BUTTON_MAX;
    int index = SDL_JoystickAttachVirtualEx(&d); CHECK(index >= 0); pump(); return index;
}
int main(void) {
    SDL_Event ev; int devices[2] = { DEV_PAD1, (DEV_PAD1 + 1) };
    const Uint32 excluded[] = { SDL_KEYDOWN, SDL_KEYUP, SDL_TEXTINPUT, SDL_TEXTEDITING,
        SDL_MOUSEMOTION, SDL_MOUSEBUTTONDOWN, SDL_MOUSEBUTTONUP, SDL_MOUSEWHEEL,
        SDL_FINGERDOWN, SDL_FINGERUP, SDL_FINGERMOTION };
    input_hints();
    CHECK(!SDL_GetHintBoolean(SDL_HINT_TV_REMOTE_AS_JOYSTICK, SDL_TRUE));
    CHECK(!SDL_GetHintBoolean(SDL_HINT_APPLE_TV_CONTROLLER_UI_EVENTS, SDL_TRUE));
    CHECK(!SDL_Init(SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS)); input_init(NULL);
    for (unsigned i = 0; i < sizeof excluded / sizeof excluded[0]; i++) {
        SDL_zero(ev); ev.type = excluded[i]; CHECK(!input_event_allowed(&ev));
    }
    SDL_zero(ev); ev.type = SDL_CONTROLLERBUTTONDOWN; ev.cbutton.button = SDL_CONTROLLER_BUTTON_A;
    CHECK(input_event_allowed(&ev) && input_handle_event(&ev) == PAD_A);
    ev.type = SDL_QUIT; CHECK(input_event_allowed(&ev));
    CHECK(!input_device_key(DEV_KEYS1, SDL_SCANCODE_UP));
    CHECK(!input_device_present(DEV_KEYS1) && !input_gamepads_ready(1));
    connect_pad(0); CHECK(input_gamepads_ready(1) && !input_gamepads_ready(2));
    connect_pad(1); input_assign(devices, 2); CHECK(input_gamepads_ready(2));
    CHECK(!strcmp(input_select_name(DEV_PAD1), "A") && !strcmp(input_back_name(DEV_PAD1), "B"));
    CHECK(!strcmp(input_select_name(DEV_PAD1 + 1), "CROSS") && !strcmp(input_back_name(DEV_PAD1 + 1), "CIRCLE"));
    CHECK(!strcmp(input_button_name(DEV_PAD1 + 1, SDL_CONTROLLER_BUTTON_X), "SQUARE"));
    devices[1] = DEV_KEYS1; input_assign(devices, 2); CHECK(!input_gamepads_ready(2));
    devices[1] = DEV_PAD1; input_assign(devices, 2); CHECK(!input_gamepads_ready(2));
    devices[1] = (DEV_PAD1 + 1); input_assign(devices, 2);
    CHECK(!SDL_JoystickDetachVirtual(0)); pump();
    CHECK(!input_gamepads_ready(1) && !input_gamepads_ready(2));
    connect_pad(0); CHECK(input_gamepads_ready(2));
    input_assign(NULL, 0); CHECK(input_gamepads_ready(2));
    /* Both devices reconnect in reverse order: player devices keep their models. */
    while(SDL_NumJoysticks())CHECK(!SDL_JoystickDetachVirtual(0));pump();
    connect_pad(1);CHECK(!input_device_present(DEV_PAD1)&&input_device_present(DEV_PAD1+1));
    connect_pad(0);CHECK(!strcmp(input_select_name(DEV_PAD1),"A")&&!strcmp(input_select_name(DEV_PAD1+1),"CROSS"));
    CHECK(!input_device(DEV_PAD1));
    CHECK(!SDL_JoystickDetachVirtual(1));pump();int replacement=connect_pad(2);SDL_zero(ev);ev.type=SDL_CONTROLLERBUTTONDOWN;ev.cbutton.which=SDL_JoystickGetDeviceInstanceID(replacement);ev.cbutton.button=SDL_CONTROLLER_BUTTON_START;
    CHECK(input_device_of_event(&ev)==DEV_PAD1+2);CHECK(input_claim_missing(&ev,DEV_PAD1));CHECK(input_device_present(DEV_PAD1));
    SDL_Joystick *joystick=SDL_JoystickOpen(replacement);CHECK(joystick);CHECK(!SDL_JoystickSetVirtualButton(joystick,SDL_CONTROLLER_BUTTON_A,SDL_PRESSED));pump();CHECK(!input_device(DEV_PAD1));
    CHECK(!SDL_JoystickSetVirtualButton(joystick,SDL_CONTROLLER_BUTTON_A,SDL_RELEASED));pump();CHECK(!input_device(DEV_PAD1));
    CHECK(!SDL_JoystickSetVirtualButton(joystick,SDL_CONTROLLER_BUTTON_A,SDL_PRESSED));pump();CHECK(input_device(DEV_PAD1)&IN_FIRE);SDL_JoystickClose(joystick);
    input_shutdown();
    while (SDL_NumJoysticks()) CHECK(!SDL_JoystickDetachVirtual(0));
    SDL_Quit(); puts("Apple TV: remote rejected, separate gamepads required, disconnect and reconnect passed"); return 0;
}
