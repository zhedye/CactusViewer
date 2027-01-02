// The original CactusViewer layout. Both hosts compile this same function.
static void update_gui() {
    if (G->alert.expires_at_ms <= ui_clock_ms()) G->alert.expires_at_ms = 0;
	UI_Context* ctx = G->ui;

	bool disabled_prv = false;

	UI_Theme* theme = UI_get_theme();

	u32 font_size_status = 13;
	u32 font_size_btn = 12;

	u32 status_bar_height = 0;
	bool fullscreen = ui_fullscreen();
	bool draw_status = !fullscreen || (fullscreen && !G->viewer.prefs.settings_hide_status_fullscreen);
	if (!G->show_gui && G->viewer.prefs.settings_hide_status_with_gui)
		draw_status = false;
	if (G->viewer.prefs.settings_always_show_gui)
		draw_status = true;

	if (draw_status) {
		UI_Block *status_bar = UI_push_block(ctx, 0);
		status_bar->flags |= UI_Block_Flags_draw_background;
		status_bar->style.size[axis_x] = { UI_Size_t::pixels, f32(WW) + 2, 1 };
		status_bar->style.size[axis_y] = { UI_Size_t::pixels, f32(32), 1 };
		status_bar->style.color[c_background] = theme->bg_main_0;
		status_bar->style.position[axis_x] = { UI_Position_t::absolute, -1.f };
		status_bar->style.position[axis_y] = { UI_Position_t::absolute, WH - f32(30) };
		status_bar->style.layout.padding = v2(3);
		status_bar->style.layout.align[axis_y] = align_center;
		status_bar->style.layout.axis = axis_x;
		status_bar_height = 30;

		UI_push_parent(ctx, status_bar);
		if (G->alert.expires_at_ms > ui_clock_ms()) {
			if (G->alert.type == Alert_Error)
				UI_text(theme->text_error, G->ui_font, font_size_status, "Error: %s", G->alert.string);
			else if (G->alert.type == Alert_Info)
				UI_text(theme->text_info, G->ui_font, font_size_status, "Info: %s", G->alert.string);
		} else {
			if (ui_file_count() > 0) {
				// Variable data in white, static labels in mid-gray for visual distinction
				UI_Color4 col_value = theme->text_reg_main;   // white for dynamic values
				UI_Color4 col_label = theme->text_reg_mid;    // gray for static labels/separators

				UI_text(col_value, G->ui_font, font_size_status, "%i", G->viewer.current_file_index + 1);
				UI_text(col_label, G->ui_font, font_size_status, " / ");
				UI_text(col_value, G->ui_font, font_size_status, "%i", ui_file_count());
				UI_text(col_label, G->ui_font, font_size_status, "          ");

				UI_text(col_value, G->ui_font, font_size_status, "%d", G->graphics.main_image.w);
				UI_text(col_label, G->ui_font, font_size_status, " x ");
				UI_text(col_value, G->ui_font, font_size_status, "%d", G->graphics.main_image.h);

				if (G->viewer.anim_frames > 0) {
					UI_text(col_label, G->ui_font, font_size_status, " - frames: ");
					UI_text(col_value, G->ui_font, font_size_status, "%i", G->viewer.anim_frames);
				}

				UI_text(col_label, G->ui_font, font_size_status, "          ");
				UI_text(col_value, G->ui_font, font_size_status, "%i", G->graphics.main_image.frac1);
				UI_text(col_label, G->ui_font, font_size_status, ":");
				UI_text(col_value, G->ui_font, font_size_status, "%i", G->graphics.main_image.frac2);
				UI_text(col_label, G->ui_font, font_size_status, " = ");
				UI_text(col_value, G->ui_font, font_size_status, "%.3f", G->graphics.main_image.aspect_ratio);
				UI_text(col_label, G->ui_font, font_size_status, " - zoom: ");
				UI_text(col_value, G->ui_font, font_size_status, "%.0f%%", G->truescale * 100);
				UI_text(col_label, G->ui_font, font_size_status, " - Mouse: ");
				UI_text(col_value, G->ui_font, font_size_status, "%i", (int)G->pixel_mouse.x);
				UI_text(col_label, G->ui_font, font_size_status, " , ");
				UI_text(col_value, G->ui_font, font_size_status, "%i", (int)G->pixel_mouse.y);
			} else {
				UI_text(theme->text_reg_mid, G->ui_font, font_size_status, "No file open. Click \"Open\" or drag and drop an image file to view it.");
			}
		}
		UI_pop_parent(ctx);
	}

	if (ui_loading()) {
		UI_Block *frame = UI_push_block(ctx, 0);
		frame->style.size[axis_x] = { UI_Size_t::pixels, f32(WW), 1 };
		frame->style.size[axis_y] = { UI_Size_t::pixels, f32(WH), 1 };
		frame->style.layout.align[axis_y] = align_start;
		frame->style.layout.align[axis_x] = align_start;

		UI_push_parent(ctx, frame);

		UI_Block *loading = UI_push_block(ctx);
		loading->style.size[axis_x] = { UI_Size_t::sum_of_children, 0, 1 };
		loading->style.size[axis_y] = { UI_Size_t::sum_of_children, 0, 1 };
		loading->style.layout.padding = v2(5);
		loading->style.roundness = v4(6.f);
		loading->style.color[c_background] = theme->bg_main_0;
		loading->flags |= UI_Block_Flags_draw_background;

		UI_push_parent(ctx, loading);
		UI_text(theme->text_info, G->ui_font, font_size_status, "Loading image...");
		UI_pop_parent(ctx);

		UI_pop_parent(ctx);
	}
	if (G->crop_mode) {
		UI_Block *poup = UI_push_block(ctx, 0);
		poup->style.size[axis_x] = { UI_Size_t::pixels, 200, 1 };
		poup->style.size[axis_y] = { UI_Size_t::sum_of_children, 0, 1 };
		poup->style.position[axis_x] = { UI_Position_t::absolute, WW - 200 - 5.f };
		poup->style.position[axis_y] = { UI_Position_t::absolute, 5};
		poup->style.layout.padding = v2(5);
		poup->style.roundness = v4(6.f);
		poup->style.color[c_background] = theme->bg_main_0;
		poup->flags |= UI_Block_Flags_draw_background;
		poup->style.layout.spacing = v2(4);

		UI_push_parent(ctx, poup);
		iv2 dim = G->crop_b - G->crop_a;
		UI_Color4 col_0 = theme->text_header_2;
		UI_Color4 col_1 = theme->text_reg_main;
		UI_text(theme->text_header_1, G->ui_font, 14, "Crop:");
		UI_push_parent_defer(ctx, UI_bar(axis_x)) {
			UI_text(col_0, G->ui_font, 12, "Dimenstions: ");
			UI_text(col_1, G->ui_font, 12, "%i x %i", dim.x, dim.y);
		}
		UI_push_parent_defer(ctx, UI_bar(axis_x)) {
			UI_text(col_0, G->ui_font, 12, "Offset top-left: ");
			UI_text(col_1, G->ui_font, 12, "%i, %i", G->crop_a.x, G->crop_a.y);
		}
		UI_push_parent_defer(ctx, UI_bar(axis_x)) {
			UI_text(col_0, G->ui_font, 12, "Offset bottom-right: ");
			UI_text(col_1, G->ui_font, 12, "%i, %i", G->crop_b.x, G->crop_b.y);
		}
		UI_pop_parent(ctx);

	}

	if (keypress(Key_Ctrl) || keypress(MouseM)) {
		v4 px = G->read_px;
		v2 mouse = UI_get_mouse();
		UI_Block *inspector_menu = UI_push_block(ctx, 0);
		inspector_menu->depth_level += 100;
		inspector_menu->hash = UI_hash_djb2(ctx, "inspector menu");
		inspector_menu->style.position[axis_x] = { UI_Position_t::absolute, mouse.x };
		inspector_menu->style.position[axis_y] = { UI_Position_t::absolute, mouse.y };
		inspector_menu->style.size[axis_x] = { UI_Size_t::pixels, 220, 1 };
		inspector_menu->style.size[axis_y] = { UI_Size_t::pixels, 155, 1 };
		inspector_menu->style.color[c_background] = theme->bg_main_0;
		inspector_menu->style.layout.spacing = v2(5, 3);
		inspector_menu->style.layout.axis = axis_y;
		inspector_menu->style.roundness = v4(8);
		inspector_menu->flags |= UI_Block_Flags_draw_background;
		UI_push_parent_defer(ctx, inspector_menu) {
			UI_Block* color_box = UI_push_block(ctx);
			color_box->style.color[c_background] = UI_color4_sld_v4(px);
			color_box->flags |= UI_Block_Flags_draw_background;
			color_box->style.size[axis_x] = { UI_Size_t::pixels, 220, 1 };
			color_box->style.size[axis_y] = { UI_Size_t::pixels, 50, 1 };
			color_box->style.roundness[UI_Corner_tl] = 8;
			color_box->style.roundness[UI_Corner_tr] = 8;
			color_box->style.softness = 0;
			UI_push_parent_defer(ctx, UI_bar(axis_y)) {
				UI_Block* bar = UI_get_current_parent(ctx);
				bar->style.layout.spacing = v2(3);
				bar->style.layout.padding = v2(10, 5);
				unsigned char r = px[0] * 255;
				unsigned char g = px[1] * 255;
				unsigned char b = px[2] * 255;
				unsigned char a = px[3] * 255;
				UI_text(theme->text_reg_light, G->ui_font, 13, "R : %i", r);
				UI_text(theme->text_reg_light, G->ui_font, 13, "G : %i", g);
				UI_text(theme->text_reg_light, G->ui_font, 13, "B : %i", b);
				UI_text(theme->text_reg_light, G->ui_font, 13, "A : %i", a);
                char color_str[64];
                bool copy_alpha = G->viewer.prefs.settings_copy_color_include_alpha;
                if (G->viewer.prefs.settings_copy_color_format == 0) {
                    // Hex
                    if (copy_alpha) sprintf(color_str, "#%02X%02X%02X%02X", r, g, b, a);
                    else            sprintf(color_str, "#%02X%02X%02X", r, g, b);
                } else {
                    int32_t t = G->viewer.prefs.settings_copy_color_enclose_type;
                    char e0 = t == 0 ? '(' : t == 1 ? '[' : t == 2 ? '{' : ' ';
                    char e1 = t == 0 ? ')' : t == 1 ? ']' : t == 2 ? '}' : '\0';
                    char alpha_str[16] = "";
                    if (G->viewer.prefs.settings_copy_color_format == 1) {
                        // RGB
                        if (copy_alpha) {
                            if (G->viewer.prefs.settings_copy_color_normalize_rgb) sprintf(alpha_str, ", %.4f", px.a);
                            else                                      sprintf(alpha_str, ", %d", a);
                        }
                        if (G->viewer.prefs.settings_copy_color_normalize_rgb)
                            sprintf(color_str, "%c%.4f, %.4f, %.4f%s%c", e0, px.r, px.g, px.b, alpha_str, e1);
                        else
                            sprintf(color_str, "%c%d, %d, %d%s%c", e0, r, g, b, alpha_str, e1);

                    } else if (G->viewer.prefs.settings_copy_color_format == 2) {
                        // HSV
                        if (copy_alpha) sprintf(alpha_str, ", %.4f", px.a);
                        u32 rgb = UI_v4_to_u32(px);
                        v3 hsv  = UI_rgb_to_hsv(rgb);
                        sprintf(color_str, "%c%.4f, %.4f, %.4f%s%c", e0, hsv[0], hsv[1], hsv[2], alpha_str, e1);
                    }
                }
                if (keyup(MouseR)) {
                    set_clipboard_text(color_str);
                    G->paint_brush_color = px;
                }
                UI_text(theme->text_info, G->ui_font, 13, color_str);
		UI_text(theme->text_reg_mid, G->ui_font, 9, "Right click to copy");
			}
		}

	}

	UI_Button_Style btn_default = {};
	btn_default.dots = false;
	btn_default.color_bg = {
		theme->bg_main_2,
		theme->bg_main_3,
		theme->bg_main_4,
		theme->bg_main_2_d
	};
	btn_default.color_inner = {
		theme->text_reg_main,
		theme->text_reg_main,
		theme->text_slider_2,
		theme->text_reg_main_d
	};
	btn_default.font = G->ui_font;
	btn_default.font_size = font_size_btn;
	btn_default.roundness = v4(4);

	UI_Checkbox_Style checkbox_default;
	checkbox_default.color = {
		theme->bg_main_2,
		theme->bg_main_3,
		theme->bg_main_4,
		theme->bg_main_2_d
	};
	checkbox_default.color_text = {
		theme->text_reg_main,
		theme->text_reg_main,
		theme->text_reg_main,
		theme->bg_main_2_d
	};
	checkbox_default.border = G->viewer.prefs.settings_selected_theme == UI_Theme_Polar_White ? 0.5 : 2;
	checkbox_default.font = G->ui_font;
	checkbox_default.font_size = font_size_btn;
	checkbox_default.roundness = 4;
	checkbox_default.line_height = 20;
	checkbox_default.box_dim = 18;

	UI_Color_Picker_Style picker_style = { 0 };
	picker_style.roundness = 4;
	picker_style.font_size = btn_default.font_size;
	sprintf(picker_style.label, "BG");
	picker_style.col_border = {
		theme->border_main,
		theme->text_reg_main,
		theme->bg_main_0,
		theme->bg_main_2_d
	};
	picker_style.col_bg = theme->bg_sub;
	UI_Slider_Style slider_style = {};
	slider_style.bar_long_axis = 155;
	slider_style.bar_short_axis = slider_style.pad_min_size = 20;
	slider_style.roundness = 4;
	slider_style.font = G->ui_font;
	slider_style.font_size = font_size_btn - 1;
	slider_style.pad_style = true;
	slider_style.logarithmic = false;
	slider_style.snap = false;
	slider_style.col_button = {
		theme->bg_main_2,
		theme->bg_main_3,
		theme->bg_main_4,
		theme->bg_main_2_d
	};
	slider_style.col_background = {
		theme->bg_main_1,
		theme->bg_main_2,
		theme->bg_main_2,
		theme->bg_main_1_d
	};
	slider_style.col_text = {
		theme->text_slider_0,
		theme->text_slider_1,
		theme->text_slider_2,
		theme->text_reg_main_d
	};
	UI_Combo_Style default_combo_style;
	default_combo_style.btn_size = default_combo_style.item_size = v2(237.5, 25);
	default_combo_style.show_selected_item = true;
	default_combo_style.font_size = font_size_btn;
	default_combo_style.col_box = {
		theme->bg_main_2,
		theme->bg_main_3,
		theme->bg_main_4,
		theme->bg_main_2_d
	};
	default_combo_style.col_item = {
		theme->bg_main_1,
		theme->bg_main_3,
		theme->bg_main_4,
		theme->bg_main_2_d
	};
	default_combo_style.col_text = {
		theme->text_reg_main,
		theme->text_reg_main,
		theme->text_reg_main,
		theme->text_reg_main_d
	};
	default_combo_style.roundness = 4;

	if (ui_file_count() == 0)
		G->gui_disabled = true;
	static bool popup_open = false;

	// Tab key toggles edit/paint panel (runs every frame, independent of status bar)
	if (keydn(Key_Tab) && ui_file_count() > 0 && !ctx->want_capture_keyboard) {
		G->edit_panel_visible = !G->edit_panel_visible;
		G->force_loop_frames += 2;
	}

	// Edit/Paint Panel (decoupled from status bar)
	{
		UI_Image_Edit_Style image_value_style;
		image_value_style.checkbox_style = checkbox_default;
		image_value_style.button_style = btn_default;
		image_value_style.button_style.size = v2(75, 27);
		image_value_style.slider_style = slider_style;
		image_value_style.slider_style.pad_style = false;
		image_value_style.slider_style.logarithmic = false;
		image_value_style.color_text = theme->text_reg_main;
		image_value_style.color_frame_bg = theme->bg_sub;
		UI_edit_paint_panel(&image_value_style);
	}

	if ((G->show_gui || popup_open) || G->viewer.prefs.settings_always_show_gui) {
		popup_open = false;

		UI_Block *main_bar = UI_push_block(ctx, 0);
		main_bar->style.position[axis_x] = { UI_Position_t::absolute, 0 };
		main_bar->style.position[axis_y] = { UI_Position_t::absolute, 0 };
		main_bar->style.size[axis_x] = { UI_Size_t::pixels, f32(WW), 1 };
		main_bar->style.size[axis_y] = { UI_Size_t::pixels, f32(WH - status_bar_height - 2), 1 };
		main_bar->style.layout.spacing = v2(2);
		main_bar->style.layout.align[axis_y] = align_end;
		main_bar->style.layout.axis = axis_y;
		UI_push_parent_defer(ctx, main_bar)
		{
			UI_Block *main_h_bar = UI_push_block(ctx);
			main_h_bar->style.size[axis_x] = { UI_Size_t::pixels, f32(WW), 1 };
			main_h_bar->style.size[axis_y] = { UI_Size_t::pixels, 100, 1 };
			main_h_bar->style.layout.axis = axis_x;
			main_h_bar->style.layout.align[axis_x] = align_center;
			main_h_bar->style.layout.align[axis_y] = align_end;
			main_h_bar->style.layout.spacing = v2(5);
			UI_push_parent_defer(ctx, main_h_bar)
			{
				UI_Block *left_menu = UI_push_block(ctx);
				left_menu->style.size[axis_x] = { UI_Size_t::sum_of_children, 0, 1 };
				left_menu->style.size[axis_y] = { UI_Size_t::sum_of_children, 0, 1 };
				left_menu->style.color[c_background] = theme->bg_main_0;
				left_menu->style.layout.padding = v2(8);
				left_menu->style.layout.spacing = v2(5, 3);
				left_menu->style.layout.axis = axis_x;
				left_menu->style.roundness = v4(8);
				left_menu->flags |= UI_Block_Flags_draw_background;
				left_menu->hash = UI_hash_djb2(ctx, "left_menu");
				G->check_mouse_hashes.push_back(left_menu->hash);
				UI_push_parent_defer(ctx, left_menu)
				{
					UI_push_parent_defer(ctx, UI_bar(axis_y))
					{
						v2 btn_size = v2(75, 27);
						UI_get_current_parent(ctx)->style.layout.spacing = v2(5);

						// Edit button - toggles the edit/paint panel
						UI_Button_Style edit_btn_style = btn_default;
						edit_btn_style.size = btn_size;
						UI_image_edit_button(&edit_btn_style, "edit");

						UI_Histogram_Style histogram_style;
						histogram_style.button_style = btn_default;
						histogram_style.button_style.size = btn_size;
						histogram_style.color_text = theme->text_reg_main;
						histogram_style.checkbox_style = checkbox_default;
						histogram_style.color_frame_bg = theme->bg_sub;

						UI_set_disabled_defer((!G->viewer.prefs.settings_calculate_histograms || !G->graphics.main_image.has_histo))
						{
							popup_open |= UI_histogram(&histogram_style, "histogram");
						}

						UI_Button_Style style = btn_default;
						style.color_bg.base = theme->pos_btn_0;
						style.color_bg.hot = theme->pos_btn_1;
						style.color_bg.active = theme->pos_btn_2;
						style.size = btn_size;
						if (UI_button(&style, "save as")) {
							ui_save_as();
						}
					}
					UI_push_parent_defer(ctx, UI_bar(axis_y))
					{
						UI_get_current_parent(ctx)->style.layout.spacing = v2(3);
						UI_checkbox(&checkbox_default, (bool *) & RGBAflags[0], "R"); UI_tooltip("Toggle red channel");
						UI_checkbox(&checkbox_default, (bool *) & RGBAflags[1], "G"); UI_tooltip("Toggle green channel");
						UI_checkbox(&checkbox_default, (bool *) & RGBAflags[2], "B"); UI_tooltip("Toggle blue channel");
						UI_checkbox(&checkbox_default, (bool *) & RGBAflags[3], "A"); UI_tooltip("Toggle alpha channel");
					}
					UI_push_parent_defer(ctx, UI_bar(axis_y))
					{
						UI_get_current_parent(ctx)->style.layout.spacing = v2(5);
						btn_default.size = v2(50, 19);
						if (UI_button(&btn_default, "fit in")) {
							G->position = v2(0, 0);
							fit_image_in();
							send_signal(G->signals.update_truescale);
						}
						UI_tooltip("Fit image within window size");
						if (UI_button(&btn_default, "fit W")) {
							fit_image_w();
							send_signal(G->signals.update_truescale);
						}
						UI_tooltip("Zoom image to fit its width to the window width");
						if (UI_button(&btn_default, "fit H")) {
							fit_image_h();
							send_signal(G->signals.update_truescale);
						}
						UI_tooltip("Zoom image to fit its height to the window height");
						if (UI_button(&btn_default, "1:1")) {
							fit_image_1();
							send_signal(G->signals.update_truescale);
						}
					}
				}

				UI_Block *control_menu = UI_push_block(ctx);
				control_menu->style.size[axis_x] = { UI_Size_t::sum_of_children, 0, 1 };
				control_menu->style.size[axis_y] = { UI_Size_t::sum_of_children, 0, 1 };
				control_menu->style.color[c_background] = theme->bg_main_0;
				control_menu->style.layout.padding = v2(8);
				control_menu->style.layout.spacing = v2(5);
				control_menu->style.layout.axis = axis_y;
				control_menu->style.roundness = v4(8);
				control_menu->flags |= UI_Block_Flags_draw_background;
				control_menu->hash = UI_hash_djb2(ctx, "control_menu");
				G->check_mouse_hashes.push_back(control_menu->hash);
				UI_push_parent_defer(ctx, control_menu)
				{
					if (G->loaded && G->viewer.anim_frames > 1) {
						UI_Button_Style style_main = btn_default;
						UI_Button_Style style_side = btn_default;
						style_side.size = v2(35, 30);
						style_main.size = v2(75, 30);
						const char *str_play = "Play";
						const char *str_pause = "Pause";
						const char *str_button = G->viewer.anim_play ? str_pause : str_play;
						f32 req_index_f = G->viewer.anim_index;
						sprintf(slider_style.string, "frame: %i \\ %i", G->viewer.anim_index, G->viewer.anim_frames - 1);
						UI_slider(&slider_style, axis_x,  &req_index_f, 0, G->viewer.anim_frames - 1, UI_hash_djb2(ctx, "gif_slider"));
						if ((int)req_index_f != G->viewer.anim_index)
							viewer_seek(&G->viewer, (int)req_index_f, ui_clock_ms());
						int req_index_i = G->viewer.anim_index;
						UI_push_parent_defer(ctx, UI_bar(axis_x))
						{
							UI_get_current_parent(ctx)->style.layout.spacing = v2(5);
							UI_set_disabled_defer((G->viewer.anim_play || G->viewer.anim_index == 0)) {
								if (UI_button(&style_side, "<<")) req_index_i--;
							}
							if (UI_button(&style_main, str_button)) ui_play_pause();
							UI_set_disabled_defer((G->viewer.anim_play || G->viewer.anim_index == G->viewer.anim_frames - 1)) {
								if (UI_button(&style_side, ">>")) req_index_i++;
							}
							if (req_index_i != G->viewer.anim_index)
								viewer_seek(&G->viewer, req_index_i, ui_clock_ms());
						}
					}
					static float testnr = 0.1;
					slider_style.bar_short_axis = slider_style.pad_min_size = 25;
					slider_style.logarithmic = true;
					sprintf(slider_style.string, "zoom: %.0f%%%%", G->truescale * 100);

					if (UI_slider(&slider_style, axis_x, &G->truescale_edit, 0.1, 500, UI_hash_djb2(ctx, "zoom slider"))) {
						send_signal(G->signals.update_scale_ui);
					}

					slider_style.logarithmic = false;
					UI_push_parent_defer(ctx, UI_bar(axis_x))
					{
						UI_get_current_parent(ctx)->style.layout.spacing = v2(5);
						UI_Button_Style style = btn_default;
						style.size = v2(75, 42);
						UI_set_disabled_defer((ui_file_count() == 0) || G->scanning_folder || !(G->viewer.current_file_index > 0)) {
							if (UI_button(&style, "<< Prev")) {
								send_signal(G->signals.prev_image);
							}
						}
						UI_set_disabled_defer((ui_file_count() == 0) || G->scanning_folder || !(G->viewer.current_file_index < ui_file_count() - 1)) {
							if (UI_button(&style, "Next >>")) {
								send_signal(G->signals.next_image);
							}
						}

					}
					float file = G->viewer.current_file_index;
					slider_style.string[0] = 0;
					slider_style.col_text = {
						theme->text_reg_main_d,
						theme->text_reg_main_d,
						theme->text_reg_main_d,
						theme->text_reg_main_d
					};
					slider_style.bar_long_axis -= 30;
					sprintf(slider_style.string, "file: %i \\ %i", G->viewer.current_file_index + 1, ui_file_count());
					slider_style.bar_short_axis = slider_style.pad_min_size = 15;
					UI_push_parent_defer(ctx, UI_bar(axis_x))
					{
						UI_set_disabled_defer(true)
						{
							UI_slider(&slider_style, axis_x, &file, 0, max(1, ui_file_count() - 1), UI_hash_djb2(ctx, "file slider"));
						}
						UI_Button_Style bs = btn_default;
						bs.size = v2(30, 15);
						bs.dots = true;
						UI_Button_Style bsi = btn_default;
						bsi.size = v2(125, 25);
						UI_set_disabled_defer(ui_file_count() == 0)
						{
							popup_open |= UI_files_reload_menu(&bs, &bsi, "files order");
						}
					}
                    UI_push_parent_defer(ctx, UI_bar(axis_x))
                    {
                        UI_get_current_parent(ctx)->style.layout.spacing = v2(5);
                        UI_Button_Style style = btn_default;
                        v2 btn_size = v2(75, 20);
                        style.size = btn_size;
                        if (UI_button(&style, "copy")) {
                            ui_copy();
                        }
                        UI_tooltip("Copy image to clipboard (Ctrl+C)");
                        UI_Button_Style del_style = btn_default;
                        del_style.color_bg.base = theme->neg_btn_0;
                        del_style.color_bg.hot = theme->neg_btn_1;
                        del_style.color_bg.active = theme->neg_btn_2;
                        del_style.size = btn_size;
                        if (UI_button(&del_style, "delete")) {
                            send_signal(G->signals.delete_current_image);
				}
                        UI_tooltip("Delete current image (Del)");
                    }
				}

				UI_Block *right_menu = UI_push_block(ctx);
				right_menu->style.size[axis_x] = { UI_Size_t::sum_of_children, 0, 1 };
				right_menu->style.size[axis_y] = { UI_Size_t::sum_of_children, 0, 1 };
				right_menu->style.color[c_background] = theme->bg_main_0;
				right_menu->style.layout.padding = v2(8);
				right_menu->style.layout.spacing = v2(5, 3);
				right_menu->style.layout.axis = axis_y;
				right_menu->style.roundness = v4(8);
				right_menu->flags |= UI_Block_Flags_draw_background;
				right_menu->hash = UI_hash_djb2(ctx, "right_menu");
				G->check_mouse_hashes.push_back(right_menu->hash);
				UI_push_parent_defer(ctx, right_menu)
				{
					UI_push_parent_defer(ctx, UI_bar(axis_x))
					{
						UI_get_current_parent(ctx)->style.layout.spacing = v2(5);
						UI_Button_Style style = btn_default;
						style.size = v2(62.5, 20);
						style.font_size -= 2;
						if (UI_button(&style, "Rotate L")) {
							G->graphics.main_image.orientation++;
							iv2 prev_a = G->crop_a;
							iv2 prev_b = G->crop_b;
							G->crop_a = iv2(prev_a.y, G->graphics.main_image.w - prev_b.x);
							G->crop_b = iv2(prev_b.y, G->graphics.main_image.w - prev_a.x);
							swap(int, G->graphics.main_image.w, G->graphics.main_image.h);
						}
						UI_tooltip("rotate image 90 degrees anticlockwise (doesn't change original file)");
						if (UI_button(&style, "Rotate R")) {
							G->graphics.main_image.orientation--;
							iv2 prev_a = G->crop_a;
							iv2 prev_b = G->crop_b;
							G->crop_a = iv2(G->graphics.main_image.h - prev_b.y, prev_a.x);
							G->crop_b = iv2(G->graphics.main_image.h - prev_a.y, prev_b.x);
							swap(int, G->graphics.main_image.w, G->graphics.main_image.h);
						}
						UI_tooltip("rotate image 90 degrees clockwise (doesn't change original file)");
						G->graphics.main_image.orientation = clamp_circular(G->graphics.main_image.orientation, 0, 3);
					}
					UI_push_parent_defer(ctx, UI_bar(axis_y))
					{
						UI_get_current_parent(ctx)->style.layout.spacing = v2(5);
						UI_push_parent_defer(ctx, UI_bar(axis_x))
						{
							UI_get_current_parent(ctx)->style.layout.spacing = v2(19);
							UI_push_parent_defer(ctx, UI_bar(axis_y))
							{
								UI_checkbox(&checkbox_default, &G->viewer.prefs.nearest_filtering, "nrst");
								UI_tooltip("Toggle between nearest-neighbor and linear filtering");
								if (!G->viewer.prefs.nearest_filtering) UI_set_disabled(true);
								UI_checkbox(&checkbox_default, &G->viewer.prefs.pixel_grid, "grid");
								UI_tooltip("Show pixel grid");
								UI_reset_disabled();
							}

							UI_set_disabled_defer(false) {
								static u32 tmp_bg_color = UI_v4_to_u32(v4(G->viewer.prefs.bg_color));
								UI_push_parent_defer(ctx, UI_bar(axis_y))
								{
									UI_Block* bar = UI_get_current_parent(ctx);
									bar->style.layout.spacing = v2(3);
									picker_style.button_size = v2(65, 40);
									popup_open |= UI_color_picker(&picker_style, &tmp_bg_color, true, 15);
									UI_tooltip("Set background color");
									v4 new_bg_color = UI_u32_to_v4(tmp_bg_color);
									G->viewer.prefs.bg_color[0] = new_bg_color[0];
									G->viewer.prefs.bg_color[1] = new_bg_color[1];
									G->viewer.prefs.bg_color[2] = new_bg_color[2];
									G->viewer.prefs.bg_color[3] = new_bg_color[3];
								}
							}
						}
						UI_push_parent_defer(ctx, UI_bar(axis_x))
						{
							UI_get_current_parent(ctx)->style.layout.spacing = v2(5);
							UI_Button_Style style = btn_default;
							style.color_bg.base = theme->pos_btn_0;
							style.color_bg.hot = theme->pos_btn_1;
							style.color_bg.active = theme->pos_btn_2;
							v2 btn_size = v2(50, 25);
							UI_set_disabled_defer(false) {
								style.size = btn_size;
								if (UI_button(&style, "open")) {
									file_open_dialogue();
								}
								UI_tooltip("Open image file");
								style = btn_default;
								style.size = btn_size;
								if (UI_button(&style, "config")) {
									G->settings_visible = true;
									G->viewer.exif_data_visible = false;
								}
								UI_tooltip("Open settings menu");
							}
							style.size = v2(20, 25);
							UI_set_disabled_defer(!G->graphics.main_image.has_exif) {
								if (UI_button(&style, "i")) {
									G->viewer.exif_data_visible = true;
									G->settings_visible = false;
								}
								if (!G->graphics.main_image.has_exif)
									UI_tooltip("No EXIF metadata found on this image!");
								else
									UI_tooltip("Open image EXIF metadata");
							}

						}
					}
				}
			}
			if (ui_file_count() && G->viewer.prefs.settings_preview_thumbs) {
				i32 thumb_dim = THUMBS_DIM;
				UI_Block *thumbs_bar = UI_push_block(ctx);
				thumbs_bar->style.size[axis_x] = { UI_Size_t::pixels, f32(WW), 1 };
				thumbs_bar->style.size[axis_y] = { UI_Size_t::pixels, f32(thumb_dim), 1 };
				thumbs_bar->style.layout.axis = axis_x;
				thumbs_bar->style.layout.align[axis_x] = align_center;
				thumbs_bar->style.softness = 0;
				thumbs_bar->hash = UI_hash_djb2(ctx, "thumbs_bar");
				G->check_mouse_hashes.push_back(thumbs_bar->hash);
				UI_push_parent_defer(ctx, thumbs_bar)
				{
					// Animate only the local displacement. The first frame is already
					// centered, and large file indexes never become pixel coordinates.
					static int previous_index = 0;
					static f32 displacement = 0;
					int selected = int(G->viewer.current_file_index);
					displacement += f32(selected - previous_index) * thumb_dim;
					previous_index = selected;
					if (!UI_find_block(ctx, thumbs_bar->hash, UI_PREVIOUS) ||
						fabsf(displacement) > (f32(WW) - thumb_dim) * 0.5f || fabsf(displacement) <= 3.f)
						displacement = 0;
					else
						displacement = UI_lerp_f32(displacement, 0.f, 0.2f);
					int selected_x = (int(WW) - thumb_dim) / 2 + int(roundf(displacement));
					int start_index = max(0, selected - max(0, selected_x / thumb_dim + 1));
					int end_index = selected + min(ui_file_count() - selected, (int(WW) - selected_x) / thumb_dim + 1);
					int offset_begin = selected_x - (selected - start_index) * thumb_dim;

					UI_Block *thumbs_scroll = UI_push_block(ctx);
					thumbs_scroll->style.position[axis_x] = { UI_Position_t::absolute, f32(offset_begin) };
					thumbs_scroll->style.layout.axis = axis_x;
					thumbs_bar->style.color[c_background] = theme->bg_sub;
					thumbs_bar->flags |= UI_Block_Flags_draw_background;
					UI_push_parent_defer(ctx, thumbs_scroll)
					{
						UI_push_hash(ctx, UI_hash_djb2(ctx, "thumbs"));
						for (int i = start_index; i < end_index; i++) {
							UI_Button_Style thumb_style = {};
							thumb_style.color_bg.base = theme->bg_main_2;
							thumb_style.color_bg.hot = theme->bg_main_3;
							thumb_style.color_bg.active = theme->bg_main_4;
							thumb_style.color_inner.base = UI_color4_sld_u32(0);
							thumb_style.color_inner.hot = theme->pos_btn_1;
							thumb_style.color_inner.active = theme->pos_btn_2;
							thumb_style.roundness = v4(0.f);
							thumb_style.size = v2(thumb_dim);
							thumb_style.thumb_button = true;
							thumb_style.thumb_index = i;
							if (UI_button(&thumb_style, "%i", i)) {
								send_signal(G->signals.reload_file);
								G->req_file_index = i;
							}
						}
						UI_pop_hash(ctx);
					}
				}
			}
		}
	}

	static bool exif_popup_open = false;
	if (G->viewer.exif_data_visible || exif_popup_open) {
		UI_set_disabled(false);

		UI_Block *frame = UI_push_block(ctx, 0);
		frame->style.size[axis_x] = { UI_Size_t::pixels, f32(WW), 1 };
		frame->style.size[axis_y] = { UI_Size_t::pixels, f32(WH), 1 };
		frame->style.layout.align[axis_y] = align_center;
		frame->style.layout.align[axis_x] = align_center;

		UI_Block *exif_menu = UI_push_block(ctx, frame);
		exif_menu->style.size[axis_x] = { UI_Size_t::pixels, 350, 1 };
		exif_menu->style.size[axis_y] = { UI_Size_t::sum_of_children, 0, 1 };
		exif_menu->style.color[c_background] = theme->bg_main_0;
		exif_menu->style.layout.padding = v2(8);
		exif_menu->style.layout.spacing = v2(5);
		exif_menu->style.layout.axis = axis_y;
		exif_menu->style.roundness = v4(8);
		exif_menu->flags |= UI_Block_Flags_draw_background;
		exif_menu->hash = UI_hash_djb2(ctx, "settings_menu");
		exif_menu->depth_level += 200;
		G->check_mouse_hashes.push_back(exif_menu->hash);
		UI_Block *menu_ref = UI_find_block(ctx, exif_menu->hash, UI_PREVIOUS);
		if (menu_ref) {
			if (!UI_point_in_rect(menu_ref->position, menu_ref->position + menu_ref->size, UI_get_mouse())) {
				if (keydn(MouseL))
					G->viewer.exif_data_visible = false;
			}
		}
		UI_Color4 col_0 = theme->text_header_2;
		UI_Color4 col_1 = theme->text_reg_main;
		UI_push_parent_defer(ctx, exif_menu) {
			UI_text(theme->text_header_1, G->ui_font, 14, "Image Metadata");
			UI_separator(2.5, theme->separator);
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(col_0, G->ui_font, 12, "Camera make: ");
				UI_text(col_1, G->ui_font, 12, "%s", G->graphics.main_image.exif_info.Make.c_str());
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(col_0, G->ui_font, 12, "Camera model: ");
				UI_text(col_1, G->ui_font, 12, "%s", G->graphics.main_image.exif_info.Model.c_str());
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(col_0, G->ui_font, 12, "Software: ");
				UI_text(col_1, G->ui_font, 12, "%s", G->graphics.main_image.exif_info.Software.c_str());
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(col_0, G->ui_font, 12, "Bits per sample: ");
				UI_text(col_1, G->ui_font, 12, "%d", G->graphics.main_image.exif_info.BitsPerSample);
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(col_0, G->ui_font, 12, "Image width: ");
				UI_text(col_1, G->ui_font, 12, "%d", G->graphics.main_image.exif_info.ImageWidth);
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(col_0, G->ui_font, 12, "Image height: ");
				UI_text(col_1, G->ui_font, 12, "%d", G->graphics.main_image.exif_info.ImageHeight);
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(col_0, G->ui_font, 12, "Image description: ");
				UI_text(col_1, G->ui_font, 12, "%s", G->graphics.main_image.exif_info.ImageDescription.c_str());
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(col_0, G->ui_font, 12, "Image orientation: ");
				UI_text(col_1, G->ui_font, 12, "%d", G->graphics.main_image.exif_info.Orientation);
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(col_0, G->ui_font, 12, "Image copyright: ");
				UI_text(col_1, G->ui_font, 12, "%s", G->graphics.main_image.exif_info.Copyright.c_str());
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(col_0, G->ui_font, 12, "Image date/time: ");
				UI_text(col_1, G->ui_font, 12, "%s", G->graphics.main_image.exif_info.DateTime.c_str());
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(col_0, G->ui_font, 12, "Original date/time: ");
				UI_text(col_1, G->ui_font, 12, "%s", G->graphics.main_image.exif_info.DateTimeOriginal.c_str());
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(col_0, G->ui_font, 12, "Digitize date/time: ");
				UI_text(col_1, G->ui_font, 12, "%s", G->graphics.main_image.exif_info.DateTimeDigitized.c_str());
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(col_0, G->ui_font, 12, "Subsecond time: ");
				UI_text(col_1, G->ui_font, 12, "%s", G->graphics.main_image.exif_info.SubSecTimeOriginal.c_str());
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(col_0, G->ui_font, 12, "Exposure time: ");
				UI_text(col_1, G->ui_font, 12, "1/%d s", (unsigned)(1.0 / G->graphics.main_image.exif_info.ExposureTime));
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(col_0, G->ui_font, 12, "F-stop: ");
				UI_text(col_1, G->ui_font, 12, "f/%.1f", G->graphics.main_image.exif_info.FNumber);
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(col_0, G->ui_font, 12, "ISO speed: ");
				UI_text(col_1, G->ui_font, 12, "%d", G->graphics.main_image.exif_info.ISOSpeedRatings);
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(col_0, G->ui_font, 12, "Subject distance: ");
				UI_text(col_1, G->ui_font, 12, "%f m", G->graphics.main_image.exif_info.SubjectDistance);
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(col_0, G->ui_font, 12, "Exposure bias: ");
				UI_text(col_1, G->ui_font, 12, "%f EV", G->graphics.main_image.exif_info.ExposureBiasValue);
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(col_0, G->ui_font, 12, "Flash used?: ");
				UI_text(col_1, G->ui_font, 12, "%d", G->graphics.main_image.exif_info.Flash);
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(col_0, G->ui_font, 12, "Metering mode: ");
				UI_text(col_1, G->ui_font, 12, "%d", G->graphics.main_image.exif_info.MeteringMode);
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(col_0, G->ui_font, 12, "Lens focal length: ");
				UI_text(col_1, G->ui_font, 12, "%f mm", G->graphics.main_image.exif_info.FocalLength);
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(col_0, G->ui_font, 12, "35mm focal length: ");
				UI_text(col_1, G->ui_font, 12, "%u mm", G->graphics.main_image.exif_info.FocalLengthIn35mm);
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(col_0, G->ui_font, 12, "GPS Latitude: ");
				UI_text(col_1, G->ui_font, 12, "%f deg", G->graphics.main_image.exif_info.GeoLocation.Latitude);
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(col_0, G->ui_font, 12, "GPS Longitude: ");
				UI_text(col_1, G->ui_font, 12, "%f deg", G->graphics.main_image.exif_info.GeoLocation.Longitude);
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(col_0, G->ui_font, 12, "GPS Altitude: ");
				UI_text(col_1, G->ui_font, 12, "%f m", G->graphics.main_image.exif_info.GeoLocation.Altitude);
			}
		}
		UI_reset_disabled();
	}
	static bool save_as_popup_open = false;

	static bool settings_popup_open = false;
	if (G->settings_visible || settings_popup_open) {
		UI_set_disabled(false);

		UI_Block *frame = UI_push_block(ctx, 0);
		frame->style.size[axis_x] = {UI_Size_t::pixels, f32(WW), 1};
		frame->style.size[axis_y] = {UI_Size_t::pixels, f32(WH), 1};
		frame->style.layout.align[axis_y] = align_center;
		frame->style.layout.align[axis_x] = align_center;

		UI_Block *settings_menu = UI_push_block(ctx, frame);
		settings_menu->style.size[axis_x] = { UI_Size_t::pixels, 500, 1 };
		settings_menu->style.size[axis_y] = { UI_Size_t::sum_of_children, 0, 1 };
		settings_menu->style.color[c_background] = theme->bg_main_0;
		settings_menu->style.layout.padding = v2(8);
		settings_menu->style.layout.spacing = v2(5);
		settings_menu->style.layout.axis = axis_y;
		settings_menu->style.roundness = v4(8);
		settings_menu->flags |= UI_Block_Flags_draw_background;
		settings_menu->hash = UI_hash_djb2(ctx, "settings_menu");
		settings_menu->depth_level += 200;
		G->check_mouse_hashes.push_back(settings_menu->hash);
		UI_Block *menu_ref = UI_find_block(ctx, settings_menu->hash, UI_PREVIOUS);
		ui_settings_position(settings_menu, menu_ref);
		if (menu_ref) {
			if (!UI_point_in_rect(menu_ref->position, menu_ref->position + menu_ref->size, UI_get_mouse())) {
				if (keydn(MouseL))
					G->settings_visible = false;
			}
		}
		UI_push_parent_defer(ctx, settings_menu) {
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_push_parent_defer(ctx, UI_bar(axis_x)) {
					UI_get_current_parent(ctx)->style.size[axis_x] = { UI_Size_t::percent_of_parent, 0.5, 0 };
					UI_text(theme->text_header_0, G->ui_font, 20, "Cactus Image Viewer");
				}
				UI_push_parent_defer(ctx, UI_bar(axis_x)) {
					UI_get_current_parent(ctx)->style.size[axis_x] = { UI_Size_t::percent_of_parent, 0.5, 0 };
					UI_get_current_parent(ctx)->style.layout.align[axis_x] = align_end;
					btn_default.size = v2(20);
					if (UI_button(&btn_default, "X")) {
						G->settings_visible = false;
					}
				}
			}
			UI_text(theme->text_header_1, G->ui_font, 14,"version %s", VERSION);
			UI_text(theme->text_header_2, G->ui_font, 13,"by Wassim Alhajomar @wassimulator");
			UI_separator(2.5, theme->separator);
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(theme->text_header_1, G->ui_font, 12,"Supported codecs: ");
				UI_text(theme->text_reg_main, G->ui_font, 12,"%s", ui_codecs);
			}
			UI_text(theme->text_reg_main, G->ui_font, 10,"%s", ui_codec_note);
			UI_separator(2, theme->separator);
			UI_text(theme->text_header_1, G->ui_font, 13,"Controls:");
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(theme->text_header_2, G->ui_font, 12,"Left Mouse button / WASD keys: ");
				UI_text(theme->text_reg_main, G->ui_font, 12,"pan image.");
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(theme->text_header_2, G->ui_font, 12,"Mouse wheel / Q/E keys: ");
				UI_text(theme->text_reg_main, G->ui_font, 12,"zoom image.");
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(theme->text_header_2, G->ui_font, 12,"Shift key: ");
				UI_text(theme->text_reg_main, G->ui_font, 12,"fine pan and zoom mode.");
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(theme->text_header_2, G->ui_font, 12,"Middle Mouse button/ Ctrl key (hold): ");
				UI_text(theme->text_reg_main, G->ui_font, 12,"pixel inspector (right click to copy).");
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(theme->text_header_2, G->ui_font, 12,"Left/Right Arrow keys: ");
				UI_text(theme->text_reg_main, G->ui_font, 12,"next/ previous image.");
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(theme->text_header_2, G->ui_font, 12,"Up/Down Arrow keys: ");
				UI_text(theme->text_reg_main, G->ui_font, 12,"GIF control: next/ previous image.");
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(theme->text_header_2, G->ui_font, 12,"Space key: ");
				UI_text(theme->text_reg_main, G->ui_font, 12,"GIF control: play/ pause.");
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(theme->text_header_2, G->ui_font, 12,"F key: ");
				UI_text(theme->text_reg_main, G->ui_font, 12,"Toggle between linear and nearest neighbor filtering.");
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(theme->text_header_2, G->ui_font, 12,"G key: ");
				UI_text(theme->text_reg_main, G->ui_font, 12,"Toggle pixel grid (if in nearest neighbor filtering is on).");
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(theme->text_header_2, G->ui_font, 12,"F11 key: ");
				UI_text(theme->text_reg_main, G->ui_font, 12,"Toggle fullscreen mode.");
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(theme->text_header_2, G->ui_font, 12,"Esc key: ");
				UI_text(theme->text_reg_main, G->ui_font, 12,"Exit fullscreen mode. Otherwise, quit.");
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_text(theme->text_header_2, G->ui_font, 12,"R key: ");
				UI_text(theme->text_reg_main, G->ui_font, 12,"Reload current folder, and scan for new files in it.");
			}
			UI_separator(2, theme->separator);
			UI_text(theme->text_header_1, G->ui_font, 13,"Settings:");

			const char *resetzoom_options[]  {"Do not reset zoom", "Save zoom for each file", "Fit Width", "Fit Height", "Zoom to 1:1"};
			const char *resetpos_options[] { "Do not reset position", "Save position for each file", "Reset to center" };
			const char *new_file_zoom_options[] { "Fit window", "zoom to 1:1" };
			UI_text(theme->text_reg_main, G->ui_font, 12,"Persistent zoom and position settings upon file change: ");
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_Block* bar = UI_get_current_parent(ctx);
				bar->style.layout.spacing = v2(5);
				bar->style.layout.align[axis_x] = align_center;
				UI_combo(&default_combo_style, "reset position options",  &G->viewer.prefs.settings_resetpos, resetpos_options, array_size(resetpos_options));
				UI_combo(&default_combo_style, "reset zoom options", &G->viewer.prefs.settings_resetzoom, resetzoom_options, array_size(resetzoom_options));
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_Block* bar = UI_get_current_parent(ctx);
				bar->style.size[axis_x].type = UI_Size_t::pixels;
				bar->style.size[axis_x].value = 482;
				bar->style.layout.align[axis_y] = align_center;
				UI_text(theme->text_reg_main, G->ui_font, 12,"Upon opening a new file: ");
				UI_push_parent_defer(ctx, UI_bar(axis_x)) {
					bar = UI_get_current_parent(ctx);
					bar->style.size[axis_x].type = UI_Size_t::percent_of_parent;
					bar->style.size[axis_x].value = 1;
					bar->style.size[axis_x].strictness = 0;
					bar->style.layout.align[axis_x] = align_end;
					UI_combo(&default_combo_style, "new file zoom options", &G->viewer.prefs.settings_newfilezoom, new_file_zoom_options, array_size(new_file_zoom_options));
				}
			}
            const char *copy_color_format_options[] {"Hex", "RGB", "HSV"};
            const char *copy_color_enclose_options[] {"(Parenthesis)", "[Brackets]", "{Braces}", "Don't enclose"};
			UI_text(theme->text_reg_main, G->ui_font, 12,"Copied color format settings: ");
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_Block* bar = UI_get_current_parent(ctx);
				bar->style.layout.spacing = v2(5);
                UI_Combo_Style combo_style = default_combo_style;
                combo_style.btn_size.x *= 0.5;
                combo_style.item_size.x *= 0.5;
				UI_combo(&combo_style, "copy color format options", &G->viewer.prefs.settings_copy_color_format, copy_color_format_options, array_size(copy_color_format_options));
                UI_checkbox(&checkbox_default, &G->viewer.prefs.settings_copy_color_include_alpha, "Include alpha");
                if (G->viewer.prefs.settings_copy_color_format != 0) // Only show if format is NOT hex
                    UI_combo(&combo_style, "copy color enclose options", &G->viewer.prefs.settings_copy_color_enclose_type, copy_color_enclose_options, array_size(copy_color_enclose_options));
                if (G->viewer.prefs.settings_copy_color_format == 1) // Only show if format is RGB.
                    UI_checkbox(&checkbox_default, &G->viewer.prefs.settings_copy_color_normalize_rgb, "Normalize RGB");
			}
			f32 line_h = 20;
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_push_parent_defer(ctx, UI_bar(axis_x)) {
					UI_Block* bar = UI_get_current_parent(ctx);
					bar->style.size[axis_x] = { UI_Size_t::percent_of_parent, 0.5, 1 };
					bar->style.size[axis_y] = { UI_Size_t::pixels, line_h, 1 };
					bar->style.layout.align[axis_y] = align_center;
					bar->style.layout.spacing = v2(5);
					UI_text(theme->text_reg_main, G->ui_font, 12, "Checkerboard colors: ");
				}
				UI_push_parent_defer(ctx, UI_bar(axis_x)) {
					UI_Block* bar = UI_get_current_parent(ctx);
					bar->style.size[axis_x] = { UI_Size_t::percent_of_parent, 0.5, 1 };
					bar->style.layout.spacing = v2(5);
					u32 c1 = UI_v4_to_u32(v4(G->viewer.prefs.checkerboard_color_1[0], G->viewer.prefs.checkerboard_color_1[1], G->viewer.prefs.checkerboard_color_1[2], 1));
					u32 c2 = UI_v4_to_u32(v4(G->viewer.prefs.checkerboard_color_2[0], G->viewer.prefs.checkerboard_color_2[1], G->viewer.prefs.checkerboard_color_2[2], 1));
					picker_style.button_size = v2(115, line_h);
					picker_style.label[0] = 0;
					settings_popup_open = false;
					if (UI_color_picker(&picker_style, &c1, false, UI_hash_djb2(ctx, "checkbrd first"))) settings_popup_open = true;
					if (UI_color_picker(&picker_style, &c2, false, UI_hash_djb2(ctx, "checkbrd second"))) settings_popup_open = true;
					v4 vc1 = UI_u32_to_v4(c1);
					v4 vc2 = UI_u32_to_v4(c2);
					for (int i = 0; i < 3; i++) {
						G->viewer.prefs.checkerboard_color_1[i] = vc1[i];
						G->viewer.prefs.checkerboard_color_2[i] = vc2[i];
					}
				}
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_push_parent_defer(ctx, UI_bar(axis_x)) {
					UI_Block* bar = UI_get_current_parent(ctx);
					bar->style.size[axis_x] = { UI_Size_t::percent_of_parent, 0.5, 1 };
					bar->style.size[axis_y] = { UI_Size_t::pixels, line_h, 1 };
					bar->style.layout.align[axis_y] = align_center;
					bar->style.layout.spacing = v2(5);
					UI_text(theme->text_reg_main, G->ui_font, 12, "Theme: ");
				}
				UI_push_parent_defer(ctx, UI_bar(axis_x)) {
					UI_Block* bar = UI_get_current_parent(ctx);
					bar->style.size[axis_x] = { UI_Size_t::percent_of_parent, 0.5, 1 };
					bar->style.layout.spacing = v2(5);
					default_combo_style.btn_size = v2(235, line_h);
					UI_combo(&default_combo_style, "Theme selector", &G->viewer.prefs.settings_selected_theme, themes_str, array_size(themes_str));
				}
			}
			UI_push_parent_defer(ctx, UI_bar(axis_y)) {
				UI_checkbox(&checkbox_default, &G->viewer.prefs.settings_autoplayGIFs, "Autoplay GIF files upon loading");
				if (!ui_windows_shell) UI_set_disabled(true);
				UI_checkbox(&checkbox_default, &G->viewer.prefs.settings_sort, "Sort files according to folder's sorting order (otherwise it's alphabetical)");
				UI_checkbox(&checkbox_default, &G->viewer.prefs.settings_sort_filepilot, "Check FilePilot for sort order (before Windows Explorer)");
				if (!ui_windows_shell) UI_reset_disabled();
				UI_checkbox(&checkbox_default, &G->viewer.prefs.settings_movementinvert, "Inverted pan movement with WASD");
				UI_checkbox(&checkbox_default, &G->viewer.prefs.settings_exif, "Parse EXIF data from JPEGs");
				UI_tooltip("Parses image orientation, disablable for optional performance improvement");
				UI_checkbox(&checkbox_default, &G->viewer.prefs.settings_hide_status_fullscreen, "Hide status bar in fullscreen mode");
				UI_checkbox(&checkbox_default, &G->viewer.prefs.settings_start_in_fullscreen, "Start Cactus Viewer in fullscreen mode");
				UI_checkbox(&checkbox_default, &G->viewer.prefs.settings_hide_status_with_gui, "Only show status bar on hover");
				UI_checkbox(&checkbox_default, &G->viewer.prefs.settings_always_show_gui, "Always show GUI");
				UI_checkbox(&checkbox_default, &G->viewer.prefs.settings_dont_resize, "Don't resize window on image change");
				UI_checkbox(&checkbox_default, &G->viewer.prefs.settings_calculate_histograms, "Calculate image histograms (relatively performance intensive on load)");
                bool previews_before = G->viewer.prefs.settings_preview_thumbs;
				UI_checkbox(&checkbox_default, &G->viewer.prefs.settings_preview_thumbs, "Show thumbnail bar of images in folder.");
                if (previews_before != G->viewer.prefs.settings_preview_thumbs) G->force_loop = true;
				UI_tooltip("Generates thumbnails for images in the folder (can be performance intensive with large folders and is limited to 25.600 images.)");
				UI_checkbox(&checkbox_default, &G->viewer.prefs.settings_esc_to_quit, "Pressing ESC exits the application (when not in fullscreen)");

			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_push_parent_defer(ctx, UI_bar(axis_x)) {
					UI_Block*bar = UI_get_current_parent(ctx);
					bar->style.size[axis_x] = { UI_Size_t::percent_of_parent, 0.5, 1 };
					bar->style.size[axis_y] = { UI_Size_t::pixels, line_h, 1 };
					bar->style.layout.align[axis_y] = align_center;
					UI_text(theme->text_reg_main, G->ui_font, 12, "Keyboard (WASD) pan speed: ");
				}
				UI_push_parent_defer(ctx, UI_bar(axis_x)) {
					UI_get_current_parent(ctx)->style.size[axis_x] = { UI_Size_t::percent_of_parent, 0.5, 1 };
					slider_style.string[0] = 0;
					slider_style.bar_long_axis = 235;
					slider_style.bar_short_axis = line_h;
					UI_slider(&slider_style, axis_x, &G->viewer.prefs.settings_movementmag, 0.1, 20, UI_hash_djb2(ctx, "pan speed slider"));
				}
			}
			UI_push_parent_defer(ctx, UI_bar(axis_x)) {
				UI_push_parent_defer(ctx, UI_bar(axis_x)) {
					UI_Block*bar = UI_get_current_parent(ctx);
					bar->style.size[axis_x] = { UI_Size_t::percent_of_parent, 0.5, 1 };
					bar->style.size[axis_y] = { UI_Size_t::pixels, 25, 1 };
					bar->style.layout.align[axis_y] = align_center;
					UI_text(theme->text_reg_main, G->ui_font, 12, "Shift slow mode magnitude: ");
				}
				UI_push_parent_defer(ctx, UI_bar(axis_x)) {
					UI_get_current_parent(ctx)->style.size[axis_x] = { UI_Size_t::percent_of_parent, 0.5, 1 };
					slider_style.string[0] = 0;
					slider_style.bar_long_axis = 235;
					slider_style.bar_short_axis = line_h;
					UI_slider(&slider_style, axis_x, &G->viewer.prefs.settings_shiftslowmag, 0.1, 20, UI_hash_djb2(ctx, " slow mode slider"));
					UI_tooltip("adjusts how much slower the pan and zoom speed is when holding SHIFT");
				}
			}
			UI_reset_disabled();
		}
	}

	G->gui_disabled = false;
}
