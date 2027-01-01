// Included after the Win32 loader in the Windows unity build.
static void win_fullscreen() { toggle_fullscreen(hwnd); }
static void win_load_index(uint32_t index) { start_image_load(index); }

static const ViewerPlatform win_platform = {
    win_clock_ms, win_fullscreen, refresh_folder, win_load_index
};

static void win_command(ViewerCommand cmd)
{
    viewer_command(&G->viewer, &win_platform, cmd, (uint32_t)G->files.Count);
}
