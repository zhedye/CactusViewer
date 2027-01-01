#include "main.h"
#include "source.cpp"

static bool win_pump()
{
    if (!Running) return false;
    mouse_detection = WH - 170 - 60 * (G->viewer.anim_frames > 1) - (3 + THUMBS_DIM) * G->viewer.settings_preview_thumbs;
    SwitchToFiber(G->message_loop_fiber);
    UI_begin_frame(G->ui, 60);
    UI_check_mouse();
    G->show_gui = should_show_gui();
    G->ui_mouse_hit_test = false;
    return Running;
}

static bool win_changing_file;
static bool win_prepare()
{
    win_changing_file = busy_loading() || !pending_drop_path.empty();
    process_file_requests();
    // Update slot ownership before building the UI that references those slots.
    process_pending_thumb_uploads();
    start_thumbnails();
    get_window_size();

    update_gui();
    update_logic();
    return G->loaded && !G->signals.init_step_2 && !G->minimized;
}

static bool win_finish(int)
{
    // Win32's fiber waits on worker handles and messages inside win_pump.
    // Do not change the selection while a worker owns a load request.
    if (G->files.Count && !busy_loading() && pending_drop_path.empty()) {
        bool next = keyup(Key_Right) || keyup(MouseFr) || G->signals.next_image;
        bool prev = keyup(Key_Left) || keyup(MouseBk) || G->signals.prev_image;
        bool reload = G->signals.reload_file;
        bool remove = G->signals.delete_current_image;
        G->signals.next_image = G->signals.prev_image = false;
        G->signals.reload_file = G->signals.delete_current_image = false;
        u32 index = G->viewer.current_file_index;
        if (remove && !win_changing_file && !reload) {
            if (delete_current_image()) {
                stop_thumbnails();
                G->pending_folder_scan = false;
                G->files.erase(&G->files[index]);
                if (!G->files.Count) {
                    G->viewer.current_file_index = 0;
                    discard_image();
                    set_to_no_file();
                    SetWindowTextW(hwnd, L"CactusViewer");
                } else {
                    G->viewer.current_file_index = min(index, (u32)G->files.Count - 1);
                    start_thumbnails();
                    start_image_load(G->viewer.current_file_index);
                }
            }
        } else if (reload && G->req_file_index < G->files.Count) {
            start_image_load(G->req_file_index);
        } else if (next && index + 1 < G->files.Count) {
            win_command(CV_Next);
        } else if (prev && index > 0) {
            win_command(CV_Previous);
        }
    } else {
        // Never defer a destructive action to a different displayed file.
        G->signals.delete_current_image = false;
    }
    if (keyup(MouseL)) G->mouse_dn_hash = 0;
    reset_inputs();
    return Running;
}

int wmain(int argc, wchar_t **argv) {
    heic_init(); // Initialize shared decoder tables before either worker starts.

#ifdef _WIN32
#include <fileapi.h>
    const char *appdata = getenv("APPDATA");
    std::string settings_dir = std::string(appdata ? appdata : ".") + "\\CactusViewer";
    APPDATA_FOLDER = &settings_dir[0];
    CreateDirectoryA(APPDATA_FOLDER, NULL);
    
    // Initialize debug logging
    debug_log_init();
    DLOG_INIT("CactusViewer starting up");
    wchar_t exe[1024];
    DWORD length = GetModuleFileNameW(nullptr, exe, array_size(exe));
    if (length && length < array_size(exe)) DLOG_WSTR(INIT, "Executable", exe);
    DLOG_INIT("APPDATA_FOLDER: %s", APPDATA_FOLDER);
    
#else
    APPDATA_FOLDER = "./";
    // TODO(): Store exe folder and current working directory for other platforms.
#endif

	DLOG_INIT("Converting thread to fiber");
	G->main_loop_fiber =  ConvertThreadToFiber(NULL);
	G->message_loop_fiber = CreateFiber(0, poll_events, NULL);
    if (!G->main_loop_fiber || !G->message_loop_fiber) {
        if (G->message_loop_fiber) DeleteFiber(G->message_loop_fiber);
        if (G->main_loop_fiber) ConvertFiberToThread();
        debug_log_close();
        return 1;
    }

    DLOG_INIT("Calling init_all()");
    init_all();
    DLOG_INIT("init_all() completed");
	if (G->settings_start_in_fullscreen) {
		DLOG_INIT("Entering fullscreen mode (from settings)");
		enter_fullscreen(hwnd);
	}
    if (argc > 1) pending_drop_path = argv[1];

    const ViewerLoop loop = {win_pump, win_prepare, render, win_finish};
    viewer_run(&G->viewer, &win_platform, &loop);
    stop_thumbnails();
    reap_worker(G->image_worker, INFINITE);
    reap_worker(G->scan_worker, INFINITE);
    image_job.reset();
    scan_job.reset();
    if (G->thumb_ready) CloseHandle(G->thumb_ready);
    DeleteCriticalSection(&G->thumb_upload_mutex);
    G->pending_thumb_uploads.clear();
    G->files.clear();
    shutdown_graphics();
    if (G->message_loop_fiber) DeleteFiber(G->message_loop_fiber);
    ConvertFiberToThread();
    DLOG_INIT("Main loop ended, saving settings");
    save_settings();
    debug_log_close();
    return 0;
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPWSTR lpCmdLine, int nCmdShow) {
    if(AttachConsole (ATTACH_PARENT_PROCESS) != 0) {
        FILE *  fpstdin = stdin, *fpstdout = stdout, *fpstderr = stderr;  
        freopen_s (&fpstdin,  "CONIN$",  "r", stdin);  
        freopen_s (&fpstdout, "CONOUT$", "w", stdout);  
        freopen_s (&fpstderr, "CONOUT$", "w", stderr);  
    } 
    int argc;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLine(), &argc);
    if (!argv) return 1;
    int result = wmain(argc, argv);
    LocalFree(argv);
    return result;
}
