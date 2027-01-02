#pragma once
#include "main.h"
#include "viewer/viewer.h"
#include "viewer/ui_shared.h"

enum File_Types
{
	File_Type_Regular,
	File_Type_GIF,
	File_Type_HEIC
};

struct Color
{
    union
    {
        float E[4];
        struct
        {
            float r, g, b, a;
        };
    };
    Color() : E{0, 0, 0, 255} {}
	Color(float r, float g, float b, float a) : E{r, g, b, a} {}
};

struct Vertex
{
    v2 pos;
    v2 uv;
    Color col;
    float z;
};

struct glrect
{
    Vertex V[6];
};

#define RENDER_MODE_VEIWER	0
#define RENDER_MODE_ENCODER	1

struct Shader_Constants_Main { //packed to 16 byte alignment
	f32 aspect_img;
	f32 aspect_wnd;
	f32 scale;
	f32 _padding;

	v2 position;
	i32 pixel_grid;
	f32 true_scale;

	v2 image_dim;
	v2 window;

	v4 rgba_flags;
	
	i32 rotation;
	f32 hue;
	f32 saturation;
	f32 contrast;

	f32 brightness;
	f32 gamma;
	i32 srgb;
	i32 render_mode;

	i32 do_blur;
	u32 blur_samples;
	u32 blur_lod;
	f32 blur_scale;

	v2 crop_a;
	v2 crop_b;
	i32 crop_mode;
};

struct Shader_Constants_BG { //packed to 16 byte alignment
	v2 window;
	f32 size;
	f32 _padding0;

	v3 color1;
	f32 _padding1;

	v3 color2;
	f32 _padding2;

	v4 bg;
};

struct Shader_Constants_Crop { //packed to 16 byte alignment
	v2 window;
	v2 image_pos;

	v2 crop_a;
	v2 crop_b;

	v2 image_dim;

	f32 scale;
};

struct Shader_Constants_Lines { //packed to 16 byte alignment
	v4 color;

	v2 window;
	v2 offset;
};

struct Shader_Constants_Paint {
    v2    point_a;      // Previous mouse position in pixels.
    v2    point_b;      // Current mouse position in pixels.
    v4    color;        // Brush color (rgb) and base alpha in .a.
    iv2   canvas_size;  // Canvas size in pixels (width, height).
    float radius;       // Brush radius in pixels.
    float smoothness;   // In pixels. 0.0f means hard edge (no AA).
    int   erase;
    v3    padding;
};

struct Texture {
	v2                          size;
	ID3D11Texture2D*            d3d_texture;
	ID3D11ShaderResourceView*   srv;
	ID3D11ShaderResourceView*   srv_srgb;
};

enum Encoder_Format {
	Format_Bmp,
	Format_Png,
	//Format_Ico,
	//Format_Jpeg,
	Format_Tiff,
	//Format_Gif,
	//Format_Wmp,
	Format_Dds,
	//Format_Adng,
	Format_Heif,
	//Format_Webp,
	//Format_Raw,

	Format_Count
};

char* encoder_formats_str[] = {
	"BMP",
	"PNG",
	//"Ico",
	//"Jpeg",
	"TIFF",
	//"Gif",
	//"Wmp",
	"DDS",
	//"Adng",
	"HEIF",
	//"Webp",
	//"Raw"
};

COMDLG_FILTERSPEC encoder_formats_filter[] = {
	{ L"BMP", 	L"*.bmp;*.dib" },
	{ L"PNG", 	L"*.png" },
	// ICO
	// JPEG
	{ L"TIFF",	L"*.tiff;*.tif" },
	// GIF
	// WMP
	{ L"DDS",	L"*.dds" },
	// ADNG
	{ L"HEIF",	L"*.heif;*.heifs;*.heic;*.heics;*.avci;*.avcs;*.avif;*.HIF" },
	// WEBP
	// RAW
};

struct Image
{
	int w;
	int h;
	int n;
	unsigned char *data;
	int orientation = 0;
	bool has_histo;
	easyexif::EXIFInfo exif_info;
	bool has_exif;
	Texture texture;
	int frac1, frac2;
	float aspect_ratio;
};

struct Shader_Program {
	ID3D11VertexShader 	*vertex_shader;
	ID3D11PixelShader 	*pixel_shader;
	ID3D11InputLayout 	*input_layout; // may be NULL
	ID3D11Buffer 		*constants_buffer; // may be NULL
	size_t				constants_buffer_size;
};

struct Graphics
{
	ID3D11Device1 				*device;
	ID3D11DeviceContext1 		*device_ctx;
	IDXGISwapChain1 			*swap_chain;
	ID3D11Texture2D 			*frame_buffer;
	ID3D11Texture2D 			*depth_buffer;
	ID3D11DepthStencilView 		*depth_buffer_view;
	ID3D11RenderTargetView 		*frame_buffer_view;
	IDXGIFactory               	*factory;
	ID3D11DepthStencilState		*depth_stencil_state;
	ID3D11RasterizerState		*raster_state;
	ID3D11BlendState			*blend_state;
	ID3D11SamplerState			*sampler_linear;
	ID3D11SamplerState			*sampler_nearest;

	iv2							viewport_size;

	Shader_Program 				main_program;
	Shader_Program 				bg_program;
	Shader_Program 				crop_program;
	Shader_Program 				lines_program;

    Shader_Program             paint_program; // For blending paint canvas on top of backbuffer.
    ID3D11ComputeShader       *paint_cs_shader;
    ID3D11Buffer              *paint_constants_buffer;
    ID3D11ShaderResourceView  *paint_canvas_srv;
    ID3D11UnorderedAccessView *paint_canvas_uav;
    ID3D11ShaderResourceView  *paint_canvas_preview_srv;
    ID3D11UnorderedAccessView *paint_canvas_preview_uav;
    ID3D11BlendState          *paint_blend_state;
    
	ID3D11Buffer				*lines_vertex_buffer;

    i32 MAX_GPU = 0;

    Image main_image;
	Texture logo_image;
	Texture thumbs;

    float aspect_wnd;
    float aspect_img;
};

#define TYPE_UNKNOWN -1
#define TYPE_STB_IMAGE 0
#define TYPE_GIF 1
#define TYPE_WEBP 2
#define TYPE_WEBP_ANIM 3
#define TYPE_PPM 4
#define TYPE_MISC 5
#define TYPE_HEIF 6

enum Sort_Order {
    Sort_Order_Name_Asc = 0,
    Sort_Order_Name_Desc,
    Sort_Order_Date_Asc,
    Sort_Order_Date_Desc,
    Sort_Order_Size_Asc,
    Sort_Order_Size_Desc,
    Sort_Order_Type_Asc,
    Sort_Order_Type_Desc,
    Sort_Order_Count
};

struct File_Data
{
    cf_file_t file;
    bool loading = false;
    int type = 0;
    bool failed = false;
    v2 pos = v2();
    float scale = 0;
	bool scaled = false;
    int index;
    
    // Metadata for sorting
    FILETIME modified_time;
    size_t file_size;
};

enum Cursor_Type {
	Cursor_Type_arrow,
	Cursor_Type_resize_h,
	Cursor_Type_resize_v,
	Cursor_Type_resize_dr,
	Cursor_Type_resize_dl,
	Cursor_Type_text,
	Cursor_Type_pen,

	Cursor_Type_count
};

struct Pending_Thumb_Upload {
    BYTE* buffer;
    i32 index;
};

struct Global : ViewerUI
{
    ViewerState viewer = viewer_defaults(false, true);
    Graphics graphics;
    dynarray <File_Data> files;
    CRITICAL_SECTION thumb_upload_mutex;
    dynarray<Pending_Thumb_Upload> pending_thumb_uploads;
    bool pending_folder_scan = false;
    bool settings_applied = false;
    bool imgui_in_frame = false;
    HANDLE scan_worker = nullptr;
    HANDLE image_worker = nullptr;
    HANDLE thumb_worker = nullptr;
    float scale = 1;
	HCURSOR hcursor[Cursor_Type_count];
	bool minimized = false;
    HANDLE thumb_ready = nullptr;
	LPVOID main_loop_fiber = NULL;
	LPVOID message_loop_fiber = NULL;
    cf_file_t file;
    unsigned char *anim_buffer;
	Texture anim_texture;
    bool anim_loaded;
};

Global global = {};
Global *G = &global;
