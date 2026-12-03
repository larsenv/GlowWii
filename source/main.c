#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <ogcsys.h>
#include <wiiuse/wpad.h>
#include <ogc/usb.h>
#include <wiikeyboard/usbkeyboard.h>
#ifdef HAVE_WIIDRC
#include <wiidrc/wiidrc.h>
#endif
#ifdef HAVE_WUPC
#include <wupc/wupc.h>
#endif
#ifdef HAVE_SICKSAXIS
#include <sicksaxis.h>
#endif
#include "patterns.h"

#define DI_BUTTONS_DOWN 0
#define DI_BUTTONS_HELD 1

#define resetscreen() printf("\x1b[2J")

struct timespec _wiilight_timeOn;
struct timespec _wiilight_timeOff;

volatile int WIILIGHT_IsOn;
int WIILIGHT_Level;

void _wiilight_turn(int enable);
static void *_wiilight_loop(void *arg);
static vu32 *_wiilight_reg = (u32 *)0xCD0000C0;
lwp_t _wiilight_thread = LWP_THREAD_NULL;

void WIILIGHT_Init();
void WIILIGHT_TurnOn();
int WIILIGHT_GetLevel();
int WIILIGHT_SetLevel(int level);

void WIILIGHT_Toggle();
void WIILIGHT_TurnOff();

int pattern_selectionmenu(int selection);
int solidlightmenu();

static void *xfb = NULL;
static GXRModeObj *rmode = NULL;

void WIILIGHT_Init()
{
    _wiilight_timeOn.tv_sec = (time_t)0;
    _wiilight_timeOff.tv_sec = (time_t)0;
    WIILIGHT_IsOn = 0;
    WIILIGHT_SetLevel(0);
}

int WIILIGHT_GetLevel()
{
    return WIILIGHT_Level;
}

bool isDolphin(void)
{
    s32 checkDolphin;
    checkDolphin = IOS_Open("/dev/dolphin", IPC_OPEN_NONE);
    if (checkDolphin >= 0)
    {
        IOS_Close(checkDolphin);
        return true;
    }
    return false;
}

bool isvWii(void)
{ // Function taken from priiloader
    s32 ret;
    u32 x;

    // check if the vWii NandLoader is installed ( 0x200 & 0x201)
    ret = ES_GetTitleContentsCount(0x0000000100000200ll, &x);

    if (ret < 0)
        return false; // title was never installed

    if (x <= 0)
        return false; // title was installed but deleted via Channel Management

    return true;
}

//
// here is where we set the light intensity
// it turns on the light and
// waits level*40000 nanoseconds
// (so, if it is 255 it will wait for 10200000 nanoseconds)
// (that means ~ 1/100secs)
//
// for the time turned off it is 10200000-level_on
// (so, if level is 255, it will wait for 0 seconds)
// (that means full light intensity)
//

int WIILIGHT_SetLevel(int level)
{
    // 0 to 255
    long level_on;
    long level_off;
    if (level > 255)
        level = 255;
    if (level < 0)
        level = 0;
    level_on = level * 40000;
    level_off = 10200000 - level_on;
    _wiilight_timeOn.tv_nsec = level_on;
    _wiilight_timeOff.tv_nsec = level_off;
    WIILIGHT_Level = level;
    return level;
}

//
// just turn one bit
//

void _wiilight_turn(int enable)
{
    u32 val = (*_wiilight_reg & ~0x20);
    if (enable)
        val |= 0x20;
    *_wiilight_reg = val;
}

void WIILIGHT_TurnOff()
{
    WIILIGHT_IsOn = 0;
    if (_wiilight_thread != LWP_THREAD_NULL)
    {
        LWP_JoinThread(_wiilight_thread, NULL);
        _wiilight_thread = LWP_THREAD_NULL;
    }
    _wiilight_turn(0);
}

//
// Set the var on, and start the looping thread
//

void WIILIGHT_TurnOn()
{
    if (WIILIGHT_IsOn || _wiilight_thread != LWP_THREAD_NULL)
        return;
    WIILIGHT_IsOn = 1;
    if (LWP_CreateThread(&_wiilight_thread, _wiilight_loop, NULL, NULL, 0, 80) < 0)
    {
        WIILIGHT_IsOn = 0;
        _wiilight_thread = LWP_THREAD_NULL;
    }
}

void WIILIGHT_Toggle()
{
    if (WIILIGHT_IsOn)
    {
        WIILIGHT_TurnOff();
    }
    else
    {
        WIILIGHT_TurnOn();
    }
}

//
// This is the looping thread.. it just loops
// turning on and off the light depending on the timing
// specified by SetLevel()
//

static void *_wiilight_loop(void *arg)
{
    struct timespec timeOn;
    struct timespec timeOff;
    while (WIILIGHT_IsOn)
    {
        timeOn = _wiilight_timeOn;
        timeOff = _wiilight_timeOff;
        _wiilight_turn(1);
        nanosleep(&timeOn, &timeOn);
        if (timeOff.tv_nsec > 0)
            _wiilight_turn(0);
        nanosleep(&timeOff, &timeOff);
    }

    return NULL;
}

#ifdef HAVE_SICKSAXIS
static struct ss_device ds3;
static int ds3_initialized;
static u32 ds3_previous;
#endif

static u32 map_classic(u32 buttons)
{
    u32 out = 0;
    if (buttons & WPAD_CLASSIC_BUTTON_ZR) out |= WPAD_BUTTON_PLUS;
    if (buttons & WPAD_CLASSIC_BUTTON_ZL) out |= WPAD_BUTTON_MINUS;
    if (buttons & WPAD_CLASSIC_BUTTON_PLUS)  out |= WPAD_BUTTON_PLUS;
    if (buttons & WPAD_CLASSIC_BUTTON_MINUS) out |= WPAD_BUTTON_MINUS;
    if (buttons & WPAD_CLASSIC_BUTTON_A)     out |= WPAD_BUTTON_A;
    if (buttons & WPAD_CLASSIC_BUTTON_B)     out |= WPAD_BUTTON_B;
    if (buttons & WPAD_CLASSIC_BUTTON_X)     out |= WPAD_BUTTON_2;
    if (buttons & WPAD_CLASSIC_BUTTON_Y)     out |= WPAD_BUTTON_1;
    if (buttons & WPAD_CLASSIC_BUTTON_HOME)  out |= WPAD_BUTTON_HOME;
    if (buttons & WPAD_CLASSIC_BUTTON_UP)    out |= WPAD_BUTTON_UP;
    if (buttons & WPAD_CLASSIC_BUTTON_DOWN)  out |= WPAD_BUTTON_DOWN;
    if (buttons & WPAD_CLASSIC_BUTTON_LEFT)  out |= WPAD_BUTTON_LEFT;
    if (buttons & WPAD_CLASSIC_BUTTON_RIGHT) out |= WPAD_BUTTON_RIGHT;
    return out;
}

#ifdef HAVE_WIIDRC
static u32 map_drc(u32 buttons)
{
    u32 out = 0;
    if (buttons & (WIIDRC_BUTTON_R | WIIDRC_BUTTON_ZR)) out |= WPAD_BUTTON_PLUS;
    if (buttons & (WIIDRC_BUTTON_L | WIIDRC_BUTTON_ZL)) out |= WPAD_BUTTON_MINUS;
    if (buttons & WIIDRC_BUTTON_PLUS)  out |= WPAD_BUTTON_PLUS;
    if (buttons & WIIDRC_BUTTON_MINUS) out |= WPAD_BUTTON_MINUS;
    if (buttons & WIIDRC_BUTTON_A)     out |= WPAD_BUTTON_A;
    if (buttons & WIIDRC_BUTTON_B)     out |= WPAD_BUTTON_B;
    if (buttons & WIIDRC_BUTTON_X)     out |= WPAD_BUTTON_2;
    if (buttons & WIIDRC_BUTTON_Y)     out |= WPAD_BUTTON_1;
    if (buttons & WIIDRC_BUTTON_HOME)  out |= WPAD_BUTTON_HOME;
    if (buttons & WIIDRC_BUTTON_UP)    out |= WPAD_BUTTON_UP;
    if (buttons & WIIDRC_BUTTON_DOWN)  out |= WPAD_BUTTON_DOWN;
    if (buttons & WIIDRC_BUTTON_LEFT)  out |= WPAD_BUTTON_LEFT;
    if (buttons & WIIDRC_BUTTON_RIGHT) out |= WPAD_BUTTON_RIGHT;
    return out;
}
#endif

#ifdef HAVE_SICKSAXIS
static u32 poll_ds3(int down)
{
    if (!ds3_initialized) return 0;
    if (!ss_is_connected(&ds3)) {
        ds3_previous = 0;
        if (ss_open(&ds3) > 0) ss_start_reading(&ds3);
        else return 0;
    }
    const struct SS_BUTTONS *b = &ds3.pad.buttons;
    u32 held = 0;
    if (b->start || b->R1 || b->R2) held |= WPAD_BUTTON_PLUS;
    if (b->select || b->L1 || b->L2) held |= WPAD_BUTTON_MINUS;
    if (b->cross) held |= WPAD_BUTTON_A;
    if (b->circle) held |= WPAD_BUTTON_B;
    if (b->triangle) held |= WPAD_BUTTON_2;
    if (b->square) held |= WPAD_BUTTON_1;
    if (b->PS) held |= WPAD_BUTTON_HOME;
    if (b->up) held |= WPAD_BUTTON_UP;
    if (b->down) held |= WPAD_BUTTON_DOWN;
    if (b->left) held |= WPAD_BUTTON_LEFT;
    if (b->right) held |= WPAD_BUTTON_RIGHT;
    u32 pressed = held & ~ds3_previous;
    ds3_previous = held;
    return down ? pressed : held;
}
#endif

/* USB Keyboard support */
static lwp_t kbd_thread_hndl = LWP_THREAD_NULL;
static volatile bool kbd_thread_should_run = false;
static volatile u32 kbd_buttons;

// from Priiloader (/tools/Dacoslove/source/Input.cpp)
static void KBEventHandler(USBKeyboard_event event)
{
    if (event.type != USBKEYBOARD_PRESSED && event.type != USBKEYBOARD_RELEASED)
        return;

    u32 button = 0;

    switch (event.keyCode)
    {
    case 0x52: // Up
        button = WPAD_BUTTON_UP;
        break;
    case 0x51: // Down
        button = WPAD_BUTTON_DOWN;
        break;
    case 0x50: // Left
        button = WPAD_BUTTON_LEFT;
        break;
    case 0x4F: // Right
        button = WPAD_BUTTON_RIGHT;
        break;
    case 0x28: // Enter
    case 0x58: // Enter (Numpad)
        button = WPAD_BUTTON_A;
        break;
    case 0x2A: // Backspace
        button = WPAD_BUTTON_B;
        break;
    case 0x1B: // X
        button = WPAD_BUTTON_1;
        break;
    case 0x1C: // Y
        button = WPAD_BUTTON_2;
        break;
    case 0x4C: // Delete
        button = WPAD_BUTTON_MINUS;
        break;
    case 0x29: // ESC
    case 0x4A: // Home
        button = WPAD_BUTTON_HOME;
        break;

    default:
        break;
    }

    if (event.type == USBKEYBOARD_PRESSED)
        kbd_buttons |= button;
    else
        kbd_buttons &= ~button;
}

static void *kbd_thread(void *userp)
{
    while (kbd_thread_should_run)
    {
        if (!USBKeyboard_IsConnected() && USBKeyboard_Open(KBEventHandler))
        {
            for (int i = 0; i < 3; i++)
            {
                USBKeyboard_SetLed(i, 1);
                usleep(250000);
            }
        }

        USBKeyboard_Scan();
        usleep(400);
    }

    return NULL;
}

static void input_shutdown(void)
{
    WIILIGHT_TurnOff();
    kbd_thread_should_run = false;
    // join first: the thread still calls USBKeyboard_Scan until it sees the flag
    if (kbd_thread_hndl != LWP_THREAD_NULL)
        LWP_JoinThread(kbd_thread_hndl, 0);
    kbd_thread_hndl = LWP_THREAD_NULL;
    USBKeyboard_Close();
    USBKeyboard_Deinitialize();

#ifdef HAVE_SICKSAXIS
    if (ds3_initialized) {
        if (ss_is_connected(&ds3)) ss_stop_reading(&ds3);
        ss_close(&ds3);
    }
#endif
#ifdef HAVE_WUPC
    WUPC_Shutdown();
#endif
}

u32 DetectInput(u8 DownOrHeld)
{
    const int down = DownOrHeld == DI_BUTTONS_DOWN;
    u32 pressed = 0, buttons = 0, gcpressed = 0;
    VIDEO_WaitVSync();

#ifdef HAVE_WUPC
    WUPC_UpdateButtonStats();
    for (int chan = 0; chan < 4; chan++)
        buttons |= down ? WUPC_ButtonsDown(chan) : WUPC_ButtonsHeld(chan);
    pressed |= map_classic(buttons);
#endif

    buttons = 0;
    if (WPAD_ScanPads() > WPAD_ERR_NONE) {
        for (int chan = 0; chan < 4; chan++)
            buttons |= down ? WPAD_ButtonsDown(chan) : WPAD_ButtonsHeld(chan);
        pressed |= buttons | map_classic(buttons);
    }

#ifdef HAVE_WIIDRC
    if (WiiDRC_Inited() && WiiDRC_Connected() && WiiDRC_ScanPads()) {
        buttons = down ? WiiDRC_ButtonsDown() : WiiDRC_ButtonsHeld();
        pressed |= map_drc(buttons);
    }
#endif
#ifdef HAVE_SICKSAXIS
    pressed |= poll_ds3(down);
#endif

    if (PAD_ScanPads() > PAD_ERR_NONE) {
        for (int chan = 0; chan < 4; chan++)
            gcpressed |= down ? PAD_ButtonsDown(chan) : PAD_ButtonsHeld(chan);
        if (gcpressed & PAD_TRIGGER_R) pressed |= WPAD_BUTTON_PLUS;
        if (gcpressed & PAD_TRIGGER_L) pressed |= WPAD_BUTTON_MINUS;
        if (gcpressed & PAD_BUTTON_A) pressed |= WPAD_BUTTON_A;
        if (gcpressed & PAD_BUTTON_B) pressed |= WPAD_BUTTON_B;
        if (gcpressed & PAD_BUTTON_X) pressed |= WPAD_BUTTON_2;
        if (gcpressed & PAD_BUTTON_Y) pressed |= WPAD_BUTTON_1;
        if (gcpressed & PAD_BUTTON_MENU) pressed |= WPAD_BUTTON_HOME;
        if (gcpressed & PAD_BUTTON_UP) pressed |= WPAD_BUTTON_UP;
        if (gcpressed & PAD_BUTTON_DOWN) pressed |= WPAD_BUTTON_DOWN;
        if (gcpressed & PAD_BUTTON_LEFT) pressed |= WPAD_BUTTON_LEFT;
        if (gcpressed & PAD_BUTTON_RIGHT) pressed |= WPAD_BUTTON_RIGHT;
    }

    // USB keyboard: kbd_buttons is consumed here so a physical key press
    // fires once (edge-triggered), matching the DI_BUTTONS_DOWN semantics
    // every DetectInput() caller in this file actually uses.
    pressed |= kbd_buttons;
    kbd_buttons = 0;

    return pressed;
}

char *PatternNames[17] = {
    "Bush Warbler v1.1 - Default          ",
    "Bush Warbler v1.0                      ",
    "Disc Drive - Open                      ",
    "Disc Drive - Close                     ",
    "Blink 3 Times                           ",
    "Fast - 1 Time - Bright                ",
    "Special                                  ",
    "Special - Fast                          ",
    "Special - Slow                          ",
    "Blink and Loop Fast                     ",
    "Blink and Loop Fast - Bright           ",
    "Blink and Loop Fast - Special          ",
    "Blink and Loop Fast - Slow - Bright   ",
    "Blink and Loop Fast - Slow - Bright 2 ",
    "Blink and Loop Fast - Slow - Special  ",
    "Breathing of a Sleeper                   ",
    "Bell Cricket                               ",
};

int pattern_selectionmenu(int selection)
{
    u32 pressed;
    u32 pattern_count = 17;

    if (isDolphin())
    {
        resetscreen();
        printf("\x1B[%d;%dH", 5, 0);
        printf("GlowWii v1.1 - By Larsenv\n\n");
        printf("This tool doesn't work on Dolphin Emulator.\n");
        printf("Dolphin Emulator doesn't emulate the disc drive light.\n");
        printf("\nExiting...");
        return 255;
    }

    if (isvWii())
    {
        resetscreen();
        printf("\x1B[%d;%dH", 5, 0);
        printf("GlowWii v1.1 - By Larsenv\n\n");
        printf("This tool doesn't work on a Wii U.\n");
        printf("The Wii U doesn't have a disc drive light.\n");
        printf("\nExiting...");
        return 255;
    }

MENU:
    while (true)
    {
        pressed = DetectInput(DI_BUTTONS_DOWN);

        resetscreen();

        printf("\x1B[%d;%dH", 5, 0); // move console cursor to y/x
        printf("GlowWii v1.1 - By Larsenv\n\n");

        printf("Select the pattern to use:       \b\b\b\b\b\b");

        printf("%s\n\n", PatternNames[selection]);

        printf("Press +Left/Right to change the pattern.\n");
        printf("Press A to load the pattern.\n");
        printf("Press 1 if you want to illuminate a solid light.\n");
        printf("Press HOME to exit.");

        if (pressed & WPAD_BUTTON_LEFT)
        {
            if (selection > 0)
            {
                selection--;
            }

            else
            {
                selection = pattern_count - 1;
            }
        }

        if (pressed & WPAD_BUTTON_RIGHT)
        {
            if (selection < pattern_count - 1)
            {
                selection++;
            }

            else
            {
                selection = 0;
            }
        }

        if (pressed & WPAD_BUTTON_A)
        {
            break;
        }

        if (pressed & WPAD_BUTTON_1)
        {
            int cmd = solidlightmenu();

            if (cmd == 255)
            {
                return 255;
            }

            else if (cmd == 0)
            {
                goto MENU;
            }
        }

        if (pressed & WPAD_BUTTON_HOME)
        {
            printf("\n\nExiting...");
            return 255;
        }
    }

    return selection;
}

int solidlightmenu()
{
    u32 pressed;

    int brightness = 0;

    while (true)
    {
        pressed = DetectInput(DI_BUTTONS_DOWN);

        resetscreen();

        printf("\x1B[%d;%dH", 5, 0); // move console cursor to y/x
        printf("GlowWii v1.1 - By Larsenv\n\n");

        printf("Brightness: %d\n\n", brightness);

        printf("Press +Left/Right to change the brightness.\n");
        printf("Press A to toggle the light with the given brightness.\n");
        printf("Press B to toggle the light with maximum brightness.\n");
        printf("Press 1 if you want to illuminate a pattern.\n");
        printf("Press HOME to exit.");

        if (pressed & WPAD_BUTTON_LEFT)
        {
            if (brightness > 0)
            {
                brightness--;
                WIILIGHT_SetLevel(brightness);
                WIILIGHT_TurnOn();
            }

            else
            {
                brightness = 254; // weird stuff happens with 255 as a brightness level, I can't toggle the brightness. the difference between 254 and 255 is unnoticeable
                WIILIGHT_SetLevel(brightness);
                WIILIGHT_TurnOn();
            }
        }

        if (pressed & WPAD_BUTTON_RIGHT)
        {
            if (brightness < 254)
            {
                brightness++;
                WIILIGHT_SetLevel(brightness);
                WIILIGHT_TurnOn();
            }

            else
            {
                brightness = 0;
                WIILIGHT_SetLevel(brightness);
                WIILIGHT_TurnOn();
            }
        }

        if (pressed & WPAD_BUTTON_A)
        {
            WIILIGHT_SetLevel(brightness);
            WIILIGHT_Toggle();
        }

        if (pressed & WPAD_BUTTON_B)
        {
            brightness = 254;
            WIILIGHT_SetLevel(brightness);
            WIILIGHT_Toggle();
        }

        if (pressed & WPAD_BUTTON_1)
        {
            WIILIGHT_TurnOff(); // don't leave the solid light on in the pattern menu
            return 0;
        }

        if (pressed & WPAD_BUTTON_HOME)
        {
            printf("\n\nExiting...");
            return 255;
        }
    }
}

#define GET_GAIN(cmd) (((u32)(cmd)) & 0xff) // brightness
#define GET_DURATION(cmd) ((((u32)(cmd)) >> 12) << ((((u32)(cmd)) >> 8) & 0x0f))
#define IS_LOOP(cmd) ((((u32)(cmd)) >> 12) == 0)
#define GET_LOOP_INDEX(cmd) (((u32)(cmd)) & 0xff)
#define GET_LOOP_COUNT(cmd) ((((u32)(cmd)) >> 8) & 0x0f)

int main(int argc, char **argv)
{
    VIDEO_Init();
    PAD_Init();
#ifdef HAVE_WUPC
    WUPC_Init();
#endif
    WPAD_Init();
#ifdef HAVE_WIIDRC
    WiiDRC_Init();
#endif
    USB_Initialize();
#ifdef HAVE_SICKSAXIS
    if (ss_init() >= 0 && ss_initialize(&ds3) >= 0) {
        ds3_initialized = 1;
        if (ss_open(&ds3) > 0) ss_start_reading(&ds3);
    }
#endif

    USBKeyboard_Initialize();
    kbd_thread_should_run = true;
    LWP_CreateThread(&kbd_thread_hndl, kbd_thread, 0, 0, 0x4000, 0x7F);

    atexit(input_shutdown);

    rmode = VIDEO_GetPreferredMode(NULL);

    xfb = MEM_K0_TO_K1(SYS_AllocateFramebuffer(rmode));

    console_init(xfb, 20, 20, rmode->fbWidth, rmode->xfbHeight, rmode->fbWidth * VI_DISPLAY_PIX_SZ);
    VIDEO_Configure(rmode);
    VIDEO_SetNextFramebuffer(xfb);
    VIDEO_SetBlack(FALSE);
    VIDEO_Flush();
    VIDEO_WaitVSync();
    if (rmode->viTVMode & VI_NON_INTERLACE)
        VIDEO_WaitVSync();

    // Inits
    WIILIGHT_Init();

    int selection = 0;

PICK:
    while (1)
    {
        int pattern_num = pattern_selectionmenu(selection);

        selection = pattern_num;

        if (selection == 255)
        {
            return 0;
        }

        resetscreen();

        printf("\x1B[%d;%dH", 5, 0); // move console cursor to y/x
        printf("Illuminating Pattern: %s\n\n", PatternNames[pattern_num]);

        printf("Press A to restart the pattern.\n");
        printf("Press B to pick a different pattern.\n");
        printf("Press HOME to exit.");

        // Main App
        while (1)
        {
            for (int i = 0; i < sizeof(LightPatterns[pattern_num]) / 2; i++)
            {
                u32 pressed = DetectInput(DI_BUTTONS_DOWN);

                if (pressed & WPAD_BUTTON_A)
                {
                    break;
                }

                if (pressed & WPAD_BUTTON_B)
                {
                    goto PICK;
                }

                if (pressed & WPAD_BUTTON_HOME)
                {
                    printf("\n\nExiting...");
                    return 0;
                }

                u16 pattern = LightPatterns[pattern_num][i];

                if (!IS_LOOP(pattern)) // I don't think any of the patterns need a loop command.
                {
                    int milliseconds = GET_DURATION(pattern) * 20; // duration is measured in 20 milliseconds
                    struct timespec duration;
                    duration.tv_sec = (time_t)(int)(milliseconds / 1000);
                    duration.tv_nsec = (time_t)(milliseconds % 1000) * 1000000;
                    WIILIGHT_SetLevel(GET_GAIN(pattern));
                    if (duration.tv_nsec >= 0)
                    {
                        WIILIGHT_TurnOn();
                        nanosleep(&duration, &duration);
                        WIILIGHT_TurnOff();
                    }

                    struct timespec sleeper; // sleep for 1 millisecond
                    sleeper.tv_sec = (time_t)0;
                    sleeper.tv_nsec = (time_t)1000000;
                    nanosleep(&sleeper, &sleeper);
                }
            }
        }

        struct timespec pause; // sleep for 1 second
        pause.tv_sec = (time_t)1;
        pause.tv_nsec = (time_t)0;
        nanosleep(&pause, &pause);
    }

    return 0;
}
