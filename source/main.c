#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <ogcsys.h>
#include <ogc/lwp_watchdog.h>
#include <wiiuse/wpad.h>
#include <input_wii.h>
#include <wiiupdate.h>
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

static void input_shutdown(void)
{
    WIILIGHT_TurnOff();
    INPUT_Shutdown();
}

// Controllers, GameCube pads and USB keyboards, all folded onto WPAD_BUTTON_*
// by libwiiinput (the optional HAVE_* controllers are built into it).
u32 DetectInput(u8 DownOrHeld)
{
    VIDEO_WaitVSync();
    INPUT_Update();
    return DownOrHeld == DI_BUTTONS_DOWN ? INPUT_ButtonsDown() : INPUT_ButtonsHeld();
}

static u32 UpdateButtons(void)
{
    INPUT_Update();
    return INPUT_ButtonsDown();
}

// Sleep for ms milliseconds but keep reading input, so A/B/HOME work during
// long pattern steps. Returns the A/B/HOME buttons pressed meanwhile, or 0.
static u32 wait_ms(u32 ms)
{
    const u32 mask = WPAD_BUTTON_A | WPAD_BUTTON_B | WPAD_BUTTON_HOME;
    u64 start = gettime();
    do
    {
        INPUT_Update();
        u32 down = INPUT_ButtonsDown() & mask;
        if (down)
            return down;
        usleep(4000);
    } while (diff_msec(start, gettime()) < ms);
    return 0;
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
        sleep(4);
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
        sleep(4);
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
    INPUT_InitEx(INPUT_INIT_NO_POINTER | INPUT_INIT_NO_MOUSE);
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

    // One update check at boot: B skips it, failures are silent.
    printf("\x1b[2;0H");
    WIIUPDATE_SetAppPath(argc > 0 ? argv[0] : NULL);
    if (WIIUPDATE_CheckConsole("larsenv", "GlowWii", APP_VERSION, UpdateButtons) == WIIUPDATE_UPDATED)
        return 0;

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
            for (int i = 0; i < sizeof(LightPatterns[pattern_num]) / sizeof(u16); i++)
            {
                u16 pattern = LightPatterns[pattern_num][i];

                if (IS_LOOP(pattern)) // I don't think any of the patterns need a loop command.
                    continue;

                // duration is measured in 20 milliseconds
                WIILIGHT_SetLevel(GET_GAIN(pattern));
                WIILIGHT_TurnOn();
                u32 pressed = wait_ms(GET_DURATION(pattern) * 20);
                WIILIGHT_TurnOff();

                if (pressed & WPAD_BUTTON_HOME)
                {
                    printf("\n\nExiting...");
                    return 0;
                }

                if (pressed & WPAD_BUTTON_B)
                    goto PICK;

                if (pressed & WPAD_BUTTON_A)
                    break;
            }
        }
    }

    return 0;
}
