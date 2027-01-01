#pragma once
#include <stdint.h>
#include <stdbool.h>

// Single-window hosts. Only the UI thread calls these services. Paths, native
// events, worker handles, renderer resources and file lists stay with the host.
typedef struct ViewerPlatform
{
    uint64_t (*clock_ms)(void);
    void (*toggle_fullscreen)(void);
    void (*reload_folder)(void);
    void (*load_index)(uint32_t index);
} ViewerPlatform;

typedef struct ViewerLoop
{
    bool (*pump)(void);          // false on quit
    bool (*prepare)(void);       // publish worker results; may playback advance?
    void (*present)(void);
    bool (*finish)(int wait_ms); // -1 means no animation deadline
} ViewerLoop;
