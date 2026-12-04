#include <array>
#include <cstdint>
#include <filesystem>

#include <d3d11.h>
#include <tchar.h>

#include <ImAnim/im_anim.h>
#include <imgui/backends/imgui_impl_dx11.h>
#include <imgui/backends/imgui_impl_win32.h>
#include <imgui/imgui.h>
#define STB_IMAGE_IMPLEMENTATION
#include <stb/stb_image.h>

#include "demo/demo.h"
#include "ui/app.h"
#include "ui/context.h"

static ID3D11Device*             g_device                 = nullptr;
static ID3D11DeviceContext*      g_device_context         = nullptr;
static IDXGISwapChain*           g_swap_chain             = nullptr;
static ID3D11RenderTargetView*   g_render_target          = nullptr;
static ID3D11ShaderResourceView* g_icon_atlas             = nullptr;
static bool                      g_is_swap_chain_occluded = false;
static UINT                      g_resize_width           = 0;
static UINT                      g_resize_height          = 0;

bool           create_device(HWND window);
void           cleanup_device();
void           create_render_target();
void           cleanup_render_target();
LRESULT WINAPI window_proc(HWND window, UINT message, WPARAM w_param, LPARAM l_param);

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND window, UINT message, WPARAM w_param, LPARAM l_param);
extern ImGuiKey               ImGui_ImplWin32_KeyEventToImGuiKey(WPARAM w_param, LPARAM l_param);

ID3D11ShaderResourceView* load_texture(const char* image_path)
{
    int      width    = 0;
    int      height   = 0;
    int      channels = 0;
    stbi_uc* pixels   = stbi_load(image_path, &width, &height, &channels, STBI_rgb_alpha);
    if (!pixels)
    {
        return nullptr;
    }
    D3D11_TEXTURE2D_DESC description = {};
    description.Width                = static_cast<UINT>(width);
    description.Height               = static_cast<UINT>(height);
    description.MipLevels            = 1;
    description.ArraySize            = 1;
    description.Format               = DXGI_FORMAT_R8G8B8A8_UNORM;
    description.SampleDesc.Count     = 1;
    description.Usage                = D3D11_USAGE_DEFAULT;
    description.BindFlags            = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA data      = {};
    data.pSysMem                     = pixels;
    data.SysMemPitch                 = static_cast<UINT>(width) * 4u;
    ID3D11Texture2D* texture         = nullptr;
    const HRESULT    texture_result  = g_device->CreateTexture2D(&description, &data, &texture);
    stbi_image_free(pixels);
    if (FAILED(texture_result))
    {
        return nullptr;
    }
    ID3D11ShaderResourceView* resource    = nullptr;
    const HRESULT             view_result = g_device->CreateShaderResourceView(texture, nullptr, &resource);
    texture->Release();
    if (FAILED(view_result))
    {
        return nullptr;
    }
    return resource;
}

bool create_device(HWND window)
{
    DXGI_SWAP_CHAIN_DESC description               = {};
    description.BufferCount                        = 2;
    description.BufferDesc.Format                  = DXGI_FORMAT_R8G8B8A8_UNORM;
    description.BufferDesc.RefreshRate.Numerator   = 60;
    description.BufferDesc.RefreshRate.Denominator = 1;
    description.Flags                              = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    description.BufferUsage                        = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    description.OutputWindow                       = window;
    description.SampleDesc.Count                   = 1;
    description.Windowed                           = TRUE;
    description.SwapEffect                         = DXGI_SWAP_EFFECT_DISCARD;
    D3D_FEATURE_LEVEL           feature_level      = D3D_FEATURE_LEVEL_11_0;
    constexpr D3D_FEATURE_LEVEL feature_levels[]   = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    HRESULT                     result             = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, feature_levels, 2, D3D11_SDK_VERSION, &description, &g_swap_chain, &g_device, &feature_level, &g_device_context);
    if (result == DXGI_ERROR_UNSUPPORTED)
    {
        result = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, feature_levels, 2, D3D11_SDK_VERSION, &description, &g_swap_chain, &g_device, &feature_level, &g_device_context);
    }
    if (FAILED(result))
    {
        return false;
    }
    create_render_target();
    return g_render_target != nullptr;
}

void cleanup_device()
{
    cleanup_render_target();
    if (g_swap_chain)
    {
        g_swap_chain->Release();
        g_swap_chain = nullptr;
    }
    if (g_device_context)
    {
        g_device_context->Release();
        g_device_context = nullptr;
    }
    if (g_device)
    {
        g_device->Release();
        g_device = nullptr;
    }
}

void create_render_target()
{
    ID3D11Texture2D* back_buffer = nullptr;
    if (SUCCEEDED(g_swap_chain->GetBuffer(0, IID_PPV_ARGS(&back_buffer))))
    {
        g_device->CreateRenderTargetView(back_buffer, nullptr, &g_render_target);
        back_buffer->Release();
    }
}

void cleanup_render_target()
{
    if (g_render_target)
    {
        g_render_target->Release();
        g_render_target = nullptr;
    }
}

LRESULT WINAPI window_proc(HWND window, UINT message, WPARAM w_param, LPARAM l_param)
{
    const LRESULT handled = ImGui_ImplWin32_WndProcHandler(window, message, w_param, l_param);
    if (ImGui::GetCurrentContext())
    {
        const bool is_print_screen = (message == WM_KEYUP || message == WM_SYSKEYUP) && w_param == VK_SNAPSHOT;
        if (((message == WM_KEYDOWN || message == WM_SYSKEYDOWN) && (l_param & (1LL << 30)) == 0) || is_print_screen)
        {
            WPARAM key_code = w_param;
            if (key_code == VK_SHIFT)
            {
                key_code = MapVirtualKeyW(static_cast<UINT>((l_param >> 16) & 0xFF), MAPVK_VSC_TO_VK_EX);
            }
            else if (key_code == VK_CONTROL)
            {
                key_code = (HIWORD(l_param) & KF_EXTENDED) ? VK_RCONTROL : VK_LCONTROL;
            }
            else if (key_code == VK_MENU)
            {
                key_code = (HIWORD(l_param) & KF_EXTENDED) ? VK_RMENU : VK_LMENU;
            }
            ui::submit_key_press(ImGui_ImplWin32_KeyEventToImGuiKey(key_code, l_param));
        }
        else
        {
            switch (message)
            {
                case WM_LBUTTONDOWN:
                case WM_LBUTTONDBLCLK: ui::submit_key_press(ImGuiKey_MouseLeft); break;
                case WM_RBUTTONDOWN:
                case WM_RBUTTONDBLCLK: ui::submit_key_press(ImGuiKey_MouseRight); break;
                case WM_MBUTTONDOWN:
                case WM_MBUTTONDBLCLK: ui::submit_key_press(ImGuiKey_MouseMiddle); break;
                case WM_XBUTTONDOWN:
                case WM_XBUTTONDBLCLK:
                    ui::submit_key_press(GET_XBUTTON_WPARAM(w_param) == XBUTTON1 ? ImGuiKey_MouseX1 : ImGuiKey_MouseX2);
                    break;
                default: break;
            }
        }
    }
    if (handled)
    {
        return true;
    }
    switch (message)
    {
        case WM_DPICHANGED:
        {
            if (ImGui::GetCurrentContext())
            {
                ui::set_scale(static_cast<float>(HIWORD(w_param)) / 96.0f);
            }
            const RECT& suggested = *reinterpret_cast<const RECT*>(l_param);
            SetWindowPos(window, nullptr, suggested.left, suggested.top, suggested.right - suggested.left, suggested.bottom - suggested.top, SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_SIZE:
            if (w_param == SIZE_MINIMIZED)
            {
                return 0;
            }
            g_resize_width  = LOWORD(l_param);
            g_resize_height = HIWORD(l_param);
            return 0;
        case WM_SYSCOMMAND:
            if ((w_param & 0xFFF0) == SC_KEYMENU)
            {
                return 0;
            }
            break;
        case WM_DESTROY: PostQuitMessage(0); return 0;
        default:         break;
    }
    return DefWindowProcW(window, message, w_param, l_param);
}

int main(int, char**)
{
    ImGui_ImplWin32_EnableDpiAwareness();
    const float       scale        = ImGui_ImplWin32_GetDpiScaleForMonitor(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY));
    const WNDCLASSEXW window_class = {sizeof(WNDCLASSEXW), CS_CLASSDC, window_proc, 0L, 0L, GetModuleHandleW(nullptr), nullptr, nullptr, nullptr, nullptr, L"LiquidBounce ClickGUI", nullptr};
    RegisterClassExW(&window_class);
    HWND window = CreateWindowW(window_class.lpszClassName, L"LiquidBounce ClickGUI - ImGui", WS_OVERLAPPEDWINDOW, 100, 100, static_cast<int>(1280 * scale), static_cast<int>(800 * scale), nullptr, nullptr, window_class.hInstance, nullptr);
    if (!create_device(window))
    {
        cleanup_device();
        DestroyWindow(window);
        UnregisterClassW(window_class.lpszClassName, window_class.hInstance);
        return 1;
    }
    ShowWindow(window, SW_SHOWDEFAULT);
    UpdateWindow(window);
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io    = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    ImGui::StyleColorsDark();
    ImGui::GetStyle().ScaleAllSizes(scale);
    ImGui::GetStyle().FontScaleDpi = 1.0f;
    ImGui_ImplWin32_Init(window);
    ImGui_ImplDX11_Init(g_device, g_device_context);
    g_icon_atlas        = load_texture("assets/icon_atlas/icon_atlas.png");
    ImFont*     regular = io.Fonts->AddFontFromFileTTF("assets/font/MapleMono-NF-CN-Regular.ttf");
    ImFont*     medium  = io.Fonts->AddFontFromFileTTF("assets/font/MapleMono-NF-CN-Medium.ttf");
    ImFont*     light   = io.Fonts->AddFontFromFileTTF("assets/font/MapleMono-NF-CN-Light.ttf");
    ImFont*     bold    = io.Fonts->AddFontFromFileTTF("assets/font/MapleMono-NF-CN-Bold.ttf");
    ui::context context = {};
    context.set_icon_atlas(reinterpret_cast<ImTextureID>(g_icon_atlas));
    context.set_scale(scale);
    std::array<wchar_t, 32768> executable        = {};
    const DWORD                executable_length = GetModuleFileNameW(nullptr, executable.data(), static_cast<DWORD>(executable.size()));
    if (executable_length > 0 && executable_length < executable.size())
    {
        context.set_configs_directory(std::filesystem::path(executable.data()).parent_path() / L"configs");
    }
    context.set_font(ui::font_weight::light, light);
    context.set_font(ui::font_weight::regular, regular);
    context.set_font(ui::font_weight::medium, medium);
    context.set_font(ui::font_weight::bold, bold);
    ui::init(context, demo::make_categories());
    constexpr float clear_color[4] = {0.45f, 0.55f, 0.60f, 1.00f};
    bool            is_done        = false;
    while (!is_done)
    {
        MSG message = {};
        while (PeekMessageW(&message, nullptr, 0U, 0U, PM_REMOVE))
        {
            TranslateMessage(&message);
            DispatchMessageW(&message);
            if (message.message == WM_QUIT)
            {
                is_done = true;
            }
        }
        if (is_done)
        {
            break;
        }
        if (g_is_swap_chain_occluded && g_swap_chain->Present(0, DXGI_PRESENT_TEST) == DXGI_STATUS_OCCLUDED)
        {
            Sleep(10);
            continue;
        }
        g_is_swap_chain_occluded = false;
        if (g_resize_width && g_resize_height)
        {
            cleanup_render_target();
            g_swap_chain->ResizeBuffers(0, g_resize_width, g_resize_height, DXGI_FORMAT_UNKNOWN, 0);
            g_resize_width = g_resize_height = 0;
            create_render_target();
        }
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        ui::render();
        ImGui::Render();
        g_device_context->OMSetRenderTargets(1, &g_render_target, nullptr);
        g_device_context->ClearRenderTargetView(g_render_target, clear_color);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_is_swap_chain_occluded = g_swap_chain->Present(1, 0) == DXGI_STATUS_OCCLUDED;
    }
    ui::shutdown();
    iam_pool_clear();
    iam_clip_shutdown();
    if (g_icon_atlas)
    {
        g_icon_atlas->Release();
        g_icon_atlas = nullptr;
    }
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    cleanup_device();
    DestroyWindow(window);
    UnregisterClassW(window_class.lpszClassName, window_class.hInstance);
    return 0;
}
