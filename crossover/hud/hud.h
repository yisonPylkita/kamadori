#ifndef KAMIHUD_H
#define KAMIHUD_H

#include <windows.h>

#define HUD_MAX_CORES 64
#define HUD_GRAPH_FRAMES 180
#define HUD_PRESET_FULL 0
#define HUD_PRESET_COMPACT 1
#define HUD_PRESET_MINIMAL 2
#define HUD_PRESET_COUNT 3

typedef struct {
    double fps;
    double frame_ms;
    double low1;
    double low01;
    int cpu_pct;
    int sys_pct;
    int core_count;
    int core_pct[HUD_MAX_CORES];
    int max_core_idx;
    int max_core_pct;
    int ram_mb;
    unsigned long long sys_ram_used_mb;
    unsigned long long sys_ram_total_mb;
    int sys_ram_pct;
    double hist_ms[HUD_GRAPH_FRAMES];
    int hist_n;
    int visible;
    int preset;
    HWND game_hwnd;
} HudState;

void hud_log(const char *msg);
void hud_overlay_init(void);
void hud_overlay_start(HINSTANCE inst, HWND game_hwnd);
void hud_overlay_publish(const HudState *state);

#endif
