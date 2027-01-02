#pragma once
enum Key_ID
{
    Key_Right,
    Key_Left,
    Key_Up,
    Key_Down,
    Key_Enter,
    Key_A,
    Key_B,
    Key_C,
    Key_D,
    Key_E,
    Key_F,
    Key_G,
    Key_H,
    Key_I,
    Key_J,
    Key_K,
    Key_L,
    Key_M,
    Key_N,
    Key_O,
    Key_P,
    Key_Q,
    Key_R,
    Key_S,
    Key_T,
    Key_U,
    Key_V,
    Key_W,
    Key_X,
    Key_Y,
    Key_Z,
    Key_0,
    Key_1,
    Key_2,
    Key_3,
    Key_4,
    Key_5,
    Key_6,
    Key_7,
    Key_8,
    Key_9,
    Key_num_0,
    Key_num_1,
    Key_num_2,
    Key_num_3,
    Key_num_4,
    Key_num_5,
    Key_num_6,
    Key_num_7,
    Key_num_8,
    Key_num_9,
    Key_LBracket,
    Key_RBracket,
    Key_Quote,
    Key_Colon,
    Key_Comma,
    Key_Period,
    Key_FSlash,
    Key_BSlash,
    Key_Return,
    Key_Minus,
    Key_Plus,
    Key_Multiply,
    Key_Equals,
    Key_Backspace,
    Key_Delete,
    Key_F1,
    Key_F2,
    Key_F3,
    Key_F4,
    Key_F5,
    Key_F6,
    Key_F7,
    Key_F8,
    Key_F9,
    Key_F10,
    Key_F11,
    Key_F12,
    Key_Esc,
    Key_Backquote,
    MouseL,
    MouseR,
    MouseM,
    MouseX1,
    MouseX2,
    MouseFr,
    MouseBk,
    Key_Shift,
    Key_LShift,
    Key_RShift,
    Key_Tab,
    Key_Space,
    Key_Ctrl,
    Key_LCtrl,
    Key_RCtrl,
    Key_Alt,
    Key_LAlt,
    Key_RAlt,
    Key_Pause,
    Key_CapsLock,
    Key_PgUp,
    Key_PgDn,
    Key_Home,
    Key_End,
    Key_Select,
    Key_Print,
    Key_Insert,
    Key_LWIN,
    Key_RWIN,
    Key_NumLock,
    Key_ScrollLock,

    key_COUNT
};

struct Key_Data
{
    bool up;
    bool dn;
    bool on;
};


struct Keys
{
    Key_Data K[key_COUNT];
    bool disconnect = false;

	bool double_click = false;

    v2 Mouse;
    v2 Mouse_rel;
    int ScrollY = 0;
    int scroll_y_diff = 0;
};

enum Alert_Type {
	Alert_Error,
	Alert_Info
};

struct Alert
{
    uint64_t expires_at_ms = 0;
    char string[265];
	Alert_Type type;
};

struct Signals
{
    bool init_step_2 = false;
    bool update_orientation_step_2 = false;
    bool update_blending = false;
    bool next_image = false;
    bool reload_file = false;
    bool prev_image = false;
    bool update_truescale = false;
    bool setting_applied = false;
	bool update_scale_ui = false;
	bool delete_current_image = false;
};

enum UI_Theme_Type {
	UI_Theme_Cactus_Green,
	UI_Theme_Cyber_Blue,
	UI_Theme_Dark_Purple,
	UI_Theme_Crimson_Black,
	UI_Theme_Polar_White,

	UI_Theme_Count,
};
const char *themes_str[] {"Cactus Green", "Cyber Blue", "Dark Purple", "Crimson Black", "Ice White"};

struct UI_Theme {
	UI_Color4 bg_main_0;
	UI_Color4 bg_main_1;
	UI_Color4 bg_main_1_d;
	UI_Color4 bg_main_2;
	UI_Color4 bg_main_2_d;
	UI_Color4 bg_main_3;
	UI_Color4 bg_main_4;
	UI_Color4 bg_sub;
	UI_Color4 border_main;
	UI_Color4 separator;
	UI_Color4 text_reg_main;
	UI_Color4 text_reg_main_d;
	UI_Color4 text_reg_light;
	UI_Color4 text_reg_mid;
	UI_Color4 text_error;
	UI_Color4 text_info;

	UI_Color4 text_header_0;
	UI_Color4 text_header_1;
	UI_Color4 text_header_2;

	UI_Color4 text_slider_0;
	UI_Color4 text_slider_1;
	UI_Color4 text_slider_2;

	UI_Color4 pos_btn_0;
	UI_Color4 pos_btn_1;
	UI_Color4 pos_btn_2;

	UI_Color4 neg_btn_0;
	UI_Color4 neg_btn_1;
	UI_Color4 neg_btn_2;
};

struct Histogram {
    u64 r[256], g[256], b[256], total[256];
    u64 peak;
};

struct ViewerUI
{
    Keys keys;
    u32 req_file_index;
    Signals signals;
    Alert alert;
    bool keep_menu = false;
    bool loaded = false;
    bool scanning_folder = false;
    bool show_gui = false;
	bool gui_disabled = false; //inter-frame value, not cross-frame! used by gui functions
	bool gui_disabled_backup = false;
    float truescale = 1;
    float truescale_edit = 1;
    float req_truescale = 1;
	bool force_loop;
	i32 force_loop_frames;
	UI_Context *ui;
	UI_Font* ui_font;
	UI_Block* tooltip_block;
	bool ui_want_capture_mouse;
	Dynarray<u32> check_mouse_hashes;
	i32 shapes_texture_id;
	bool ui_mouse_hit_test;
	u32 mouse_dn_hash;
	v4 read_px;
    v2 position = v2(0, 0);
    v2 pixel_mouse;
    float inspect_colors[4];
	f32 hue = 0;
	f32 saturation = 0;
	f32 contrast = 1;
	f32 brightness = 1;
	f32 gamma;
	bool srgb = 0;
	b32 do_blur;
	i32 blur_samples;
	i32 blur_lod;
	f32 blur_scale;
    bool settings_visible;
	bool mouse_dragging = false;
    bool paint_mode = false;
    bool edit_panel_visible = false;
	bool crop_mode = false;
	iv2 crop_a;
	iv2 crop_b;
    Histogram histogram;
	v2 p_histo_r[265];
	v2 p_histo_g[265];
	v2 p_histo_b[265];
	v2 p_histo_t[265];
	bool draw_histo_r = 1;
	bool draw_histo_g = 1;
	bool draw_histo_b = 1;
	bool draw_histo_t = 1;
	u64 histo_max_edit;
	UI_Block* histo_block;
    v2            paint_last_mouse = { -1.0f, -1.0f };
    v4            paint_brush_color;
    float         paint_brush_size; // In pixels.
    bool          paint_brush_aa;
    bool          paint_mode_toggled;
};
