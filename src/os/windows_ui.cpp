// Windows owns file dialogs and image-edit coordinates, not the shared
// control layout. Queued selections still go through win_finish.
static CvControls controls;

static void win_ui_action(CvAction a)
{
    if (a == ActNone) return;
    G->force_loop = true;
    switch (a) {
    case ActOpen: file_open_dialogue(); return;
    case ActQuit: post_quit(); return;
    case ActMeta:
        G->settings_visible = false;
        win_command(CV_Metadata);
        return;
    case ActAdvanced:
        G->settings_visible = true;
        G->viewer.exif_data_visible = false;
        return;
    case ActThumbs: return; // start_thumbnails observes the preference next frame.
    case ActPrev: G->signals.prev_image = true; return;
    case ActNext: G->signals.next_image = true; return;
    case ActFirst: case ActLast:
        if (G->files.Count) {
            G->req_file_index = a == ActFirst ? 0 : G->files.Count-1;
            G->signals.reload_file = true;
        }
        return;
    case ActFit: case ActActual: case ActWidth: case ActHeight:
        if (!G->loaded) return;
        win_fit_image(a == ActFit ? CV_Contain : a == ActActual ? CV_Actual :
                      a == ActWidth ? CV_Width : CV_Height);
        G->signals.update_truescale = true;
        return;
    case ActLarger: case ActSmaller:
        G->req_truescale = G->truescale * (a == ActLarger ? G->viewer.prefs.zoom_factor :
                                                         1.f / G->viewer.prefs.zoom_factor);
        G->signals.update_truescale = true;
        return;
    case ActLeft: case ActRight: {
        if (!G->loaded) return;
        auto &image = G->graphics.main_image;
        iv2 p = G->crop_a, q = G->crop_b;
        if (a == ActLeft) {
            G->crop_a = iv2(p.y, image.w-q.x);
            G->crop_b = iv2(q.y, image.w-p.x);
        } else {
            G->crop_a = iv2(image.h-q.y, p.x);
            G->crop_b = iv2(image.h-p.y, q.x);
        }
        image.orientation = clamp_circular(image.orientation + (a == ActLeft ? 1 : -1), 0, 3);
        swap(int, image.w, image.h);
        return;
    }
    default: cv_common_action(a, &G->viewer, &win_platform, (uint32_t)G->files.Count);
    }
}

static void win_controls()
{
    if (keyup(Key_F10)) {
        cv_dismiss(&controls);
        controls.hidden = !controls.hidden;
    }
    if (keyup(Key_Esc) && cv_dismiss(&controls)) G->keys.K[Key_Esc].up = false;
    CvInput in = {WW, WH, (int)G->keys.Mouse.x, (int)G->keys.Mouse.y,
                  keydn(MouseL), keyup(MouseL), keypress(MouseL), G->keys.scroll_y_diff};
    int count = busy_loading() || !pending_drop_path.empty() ? 0 : (int)G->files.Count;
    // Evaluate input before painting, so open/close and color edits apply
    // immediately even when the host's next wait has no timer.
    CvAction action = cv_ui(&controls, &G->viewer, nullptr, in, count, G->truescale, true);
    if (controls.capture) {
        G->ui_want_capture_mouse = true;
        G->keys.K[MouseL].up = G->keys.K[MouseL].dn = false;
        G->keys.double_click = false;
        G->keys.scroll_y_diff = 0;
        G->mouse_dn_hash = 0;
        if (controls.panel) G->settings_visible = false;
    }
    win_ui_action(action);
    CvCanvas canvas = UI_canvas(G->ui, G->ui_font);
    in.press = in.release = in.held = false;
    in.wheel = 0;
    cv_ui(&controls, &G->viewer, &canvas, in, count, G->truescale, true);
}
