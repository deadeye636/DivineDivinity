#include "gpu_times.h"
#include "hd_world.h"
#include "presenter.h"
#include "panel.h"
#include "settings.h"
#include "skin.h"
#include "videos.h"

#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace {

HWND g_window;
ComPtr<ID3D11Device> g_device;
ComPtr<ID3D11DeviceContext> g_context;
ComPtr<IDXGISwapChain1> g_chain;
HANDLE g_ready;                 // signalled when the swap chain accepts another picture
ComPtr<ID3D11RenderTargetView> g_target;
ComPtr<ID3D11VertexShader> g_vertexShader;
ComPtr<ID3D11PixelShader> g_pixelShader;
ComPtr<ID3D11SamplerState> g_sampler;
ComPtr<ID3D11Buffer> g_constants;
struct Texture {
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    SIZE size{};
    bool raw = false;   // RGB565 as the game draws it, converted by the GPU
};
Texture g_onBlack, g_onWhite, g_world, g_panel, g_clock, g_brightness;
Texture g_picture;                  // the interface with its opacity, made from the two above by the graphics card
ComPtr<ID3D11RenderTargetView> g_pictureTarget;
ComPtr<ID3D11PixelShader> g_unpackShader;
// The page in small and blurred, for what is left beside it. The second one holds the step in between.
constexpr int kSoftWidth = 128, kSoftHeight = 96;
struct { ComPtr<ID3D11ShaderResourceView> view; ComPtr<ID3D11RenderTargetView> target; } g_soft[2];
ComPtr<ID3D11PixelShader> g_shrinkShader, g_blurShader;
struct { ComPtr<ID3D11Texture2D> texture; ComPtr<ID3D11ShaderResourceView> view; } g_video[3];    // brightness, red and blue difference
SIZE g_videoSize{};
ComPtr<ID3D11PixelShader> g_videoShader;
WorldLayer g_layer;
int g_frames = 0, g_captures = 0, g_skipped = 0;
HRESULT g_lastPresent = S_OK;
bool g_captureRequested = false;
uint32_t g_colors[65536];       // RGB565 to output colour, including the brightness
WORD g_ramp[3][256];
bool g_colorsValid = false, g_rampSet = false;
bool g_brightnessUploaded = false;
bool g_brightnessChanged = false; // the ramp differs from the neutral one

struct Constants {
    float origin[2], extent[2]; // visible part of the picture, in its pixels
    float size[2], scale, hasWorld;
    float worldSize[2], worldOrigin[2]; // origin: place of the centre of the picture in the world picture
    float zoom, hasHd, hdInterface, rawWorld; // raw: the brightness is not in the world picture yet
    float rawTop, hasSoft, blurStep[2];       // raw: the same for the interface. Soft: there is something to fill beside the page
    float page[4];                            // left, top, width and height in the picture
};

// Each picture pixel keeps a flat centre and blends only over the width of one output pixel at its border. That looks
// sharp at uneven factors such as 3.125 without pixels of visibly different size.
const char kShader[] = R"(
cbuffer Constants : register(b0) {
    float2 origin, extent, size; float scale, hasWorld;
    float2 worldSize, worldOrigin; float zoom, hasHd, hdInterface, rawWorld;
    float rawTop, hasSoft; float2 blurStep;
    float4 page;
};
Texture2D picture : register(t0);
Texture2D world : register(t1);
Texture2D hdPicture : register(t2);
Texture2D brightness : register(t3);
Texture2D interfaceHd : register(t4);
Texture2D soft : register(t5);
SamplerState smooth : register(s0);
struct Varying { float4 position : SV_Position; float2 pixel : TEXCOORD; };
Varying vertexMain(uint id : SV_VertexID) {
    float2 corner = float2((id << 1) & 2, id & 2);
    Varying v;
    v.position = float4(corner * float2(2, -2) + float2(-1, 1), 0, 1);
    v.pixel = origin + corner * extent;
    return v;
}
float4 sharp(Texture2D image, float2 pixel, float2 imageSize, float factor) {
    if (any(pixel < 0) || any(pixel >= imageSize)) return float4(0, 0, 0, 1);
    float2 base = floor(pixel - 0.5) + 0.5;
    float2 blend = saturate((pixel - base - 0.5) * max(factor, 1) + 0.5);
    return image.Sample(smooth, (base + blend) / imageSize);
}
// The brightness set in the game. The window of the renderer does not get it.
float3 brightened(float3 c) {
    int3 at = saturate(c) * 255 + 0.5;
    return float3(brightness.Load(int3(at.r, 0, 0)).r, brightness.Load(int3(at.g, 0, 0)).g, brightness.Load(int3(at.b, 0, 0)).b);
}
// The interface was drawn on black (t0) and on white (t1). The difference says how open a pixel is. Green has the finest steps.
float4 unpackMain(float4 position : SV_Position) : SV_Target {
    int3 at = int3(position.xy, 0);
    float3 colour = picture.Load(at).rgb;
    return float4(colour, hasWorld == 0 ? 1 : 1 - saturate(world.Load(at).g - colour.g));
}
// The page once more in small. Four by four samples between the pixels cover all of them.
float4 shrinkMain(Varying v) : SV_Target {
    float3 sum = 0;
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) sum += picture.SampleLevel(smooth, (v.pixel + (float2(x, y) - 1.5) / 4 * page.zw * blurStep) / size, 0).rgb;
    return float4(sum / 16, 1);
}
float4 blurMain(Varying v) : SV_Target {
    float3 sum = 0;
    float weights = 0;
    for (int i = -12; i <= 12; ++i) {
        float weight = exp(-i * i / 50.0);
        sum += picture.SampleLevel(smooth, v.pixel / size + i * blurStep, 0).rgb * weight;
        weights += weight;
    }
    return float4(sum / weights, 1);
}
// Beside the page: its mirror image, blurred, and darker towards the border of the screen. The noise hides the steps of dark colours.
float3 beside(float2 pixel, float2 position) {
    float2 at = (pixel - page.xy) / page.zw;
    float2 outside = max(-at, at - 1);
    float away = max(outside.x, outside.y);
    if (hasSoft == 0 || away <= 0) return 0;
    float3 c = soft.SampleLevel(smooth, 1 - abs(1 - abs(at)), 0).rgb * lerp(0.5, 0.2, saturate(away * 5));
    float noise = frac(52.9829189 * frac(dot(position, float2(0.06711056, 0.00583715))));
    return brightened(c) + (noise - 0.5) / 255;
}
// Catmull-Rom between the pixels of a video. Nine samples, two weights at a time come from the filter of the graphics card.
float enlarged(Texture2D image, float2 pixel, float2 imageSize) {
    float2 middle = floor(pixel - 0.5) + 0.5, t = pixel - middle;
    float2 w0 = t * (-0.5 + t * (1 - 0.5 * t)), w1 = 1 + t * t * (-2.5 + 1.5 * t), w2 = t * (0.5 + t * (2 - 1.5 * t)), w3 = t * t * (-0.5 + 0.5 * t);
    float2 places[3] = {middle - 1, middle + w2 / (w1 + w2), middle + 2}, weights[3] = {w0, w1 + w2, w3};
    float sum = 0;
    for (int y = 0; y < 3; ++y)
        for (int x = 0; x < 3; ++x) sum += image.SampleLevel(smooth, float2(places[x].x, places[y].y) / imageSize, 0).r * weights[x].x * weights[y].y;
    return sum;
}
// A video. t0: brightness, t1: red difference, t2: blue difference
float4 videoMain(Varying v) : SV_Target {
    if (any(v.pixel < 0) || any(v.pixel >= size)) return float4(0, 0, 0, 1);
    float y = 0;
    if (scale > 0.99) y = enlarged(picture, v.pixel, size);     // exactly the pixels of the video if it is as large as the monitor
    else for (int i = 0; i < 4; ++i) y += picture.SampleLevel(smooth, (v.pixel + (float2(i & 1, i >> 1) - 0.5) / (2 * scale)) / size, 0).r / 4;
    float r = world.SampleLevel(smooth, v.pixel / size, 0).r - 128 / 255.0, b = hdPicture.SampleLevel(smooth, v.pixel / size, 0).r - 128 / 255.0;
    y = 1.164 * (y - 16 / 255.0);
    return float4(brightened(float3(y + 1.596 * r, y - 0.813 * r - 0.392 * b, y + 2.017 * b)), 1);
}
float4 pixelMain(Varying v) : SV_Target {
    float4 top = sharp(picture, v.pixel, size, scale);
    if (rawTop != 0 && all(v.pixel >= 0) && all(v.pixel < size)) top.rgb = brightened(top.rgb);     // borders stay black
    if (hdInterface != 0 && all(v.pixel >= 0) && all(v.pixel < size)) {
        float4 hd = interfaceHd.Load(int3(v.position.xy, 0));
        hd.rgb = brightened(hd.rgb);
        // Without a world below, soft outlines show the original.
        top = hasWorld == 0 ? float4(hd.rgb + top.rgb * (1 - hd.a), 1) : hd;
    }
    // What the game draws beside the page lies on black, which counts as empty.
    if (hasWorld == 0) return float4(top.rgb + beside(v.pixel, v.position.xy) * (1 - saturate(4 * max(top.r, max(top.g, top.b)))), 1);
    float2 place = (v.pixel - size / 2) / zoom + worldOrigin;
    float3 below = 0;
    if (hasHd == 0) below = sharp(world, place, worldSize, scale * zoom).rgb;
    else if (all(place >= 0) && all(place < worldSize)) below = hdPicture.Load(int3(v.position.xy, 0)).rgb;
    if (rawWorld != 0) below = brightened(below);   // with HD always, except for hd_view
    return float4(top.rgb + below * (1 - top.a), 1);
}
)";

ComPtr<ID3DBlob> compile(const char *entry, const char *profile) {
    ComPtr<ID3DBlob> code, errors;
    if (FAILED(D3DCompile(kShader, sizeof kShader - 1, nullptr, nullptr, nullptr, entry, profile,
                          D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors)))
        logLine("shader %s: %s", entry, errors ? static_cast<char *>(errors->GetBufferPointer()) : "failed");
    return code;
}

SIZE clientSize() {
    RECT r{};
    GetClientRect(g_window, &r);
    return {std::max<LONG>(r.right, 1), std::max<LONG>(r.bottom, 1)};
}

// The picture keeps square pixels. Our own size covers the output, its few surplus columns are cropped evenly. Any other
// size is shown completely with black borders.
struct Mapping { double scale, left, top; };

bool g_fullPage = false, g_widePage = false;

Mapping mapping() {
    const SIZE out = clientSize();
    const SIZE in = g_picture.size.cx ? g_picture.size : viewSize();
    const SIZE view = viewSize();
    if (g_fullPage && in.cx == view.cx && in.cy == view.cy) {
        const SIZE page = pageSize(view);
        const double scale = std::min(double(out.cx) / page.cx, double(out.cy) / page.cy);
        return {scale, (in.cx - out.cx / scale) / 2, (in.cy - out.cy / scale) / 2};
    }
    const double x = double(out.cx) / in.cx, y = double(out.cy) / in.cy;
    const double scale = in.cx == view.cx && in.cy == view.cy ? std::max(x, y) : std::min(x, y);
    return {scale, (in.cx - out.cx / scale) / 2, (in.cy - out.cy / scale) / 2};
}

// Where the page lies in the picture of the game.
RECT pagePlace(SIZE picture) {
    const SIZE page = pageSize(viewSize());
    const LONG left = (picture.cx - page.cx) / 2, top = (picture.cy - page.cy) / 2;
    return {left, top, left + page.cx, top + page.cy};
}

bool ensureTexture(Texture &t, const char *name, int width, int height, bool raw = false) {
    if (t.texture && t.raw == raw && t.size.cx == width && t.size.cy == height) return true;
    t = {};
    D3D11_TEXTURE2D_DESC d{};
    d.Width = width;
    d.Height = height;
    d.MipLevels = d.ArraySize = 1;
    d.Format = raw ? DXGI_FORMAT_B5G6R5_UNORM : DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_DYNAMIC;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    HRESULT hr = g_device->CreateTexture2D(&d, nullptr, &t.texture);
    if (SUCCEEDED(hr)) hr = g_device->CreateShaderResourceView(t.texture.Get(), nullptr, &t.view);
    if (FAILED(hr)) {
        logLine("%s texture %dx%d failed: %08lx", name, width, height, hr);
        t = {};
        return false;
    }
    t.size = {width, height};
    t.raw = raw;
    logLine("%s %dx%d", name, width, height);
    return true;
}

void buildColors() {
    for (uint32_t c = 0; c < 65536; ++c) {
        const uint32_t r = c >> 11, g = (c >> 5) & 63, b = c & 31;
        uint32_t rgb[3] = {r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2};
        if (g_rampSet)
            for (int i = 0; i < 3; ++i) rgb[i] = g_ramp[i][rgb[i]] >> 8;
        g_colors[c] = 0xff000000u | rgb[0] << 16 | rgb[1] << 8 | rgb[2];
    }
    g_colorsValid = true;
}

void upload(Texture &t, const void *pixels, int pitch) {
    if (!t.raw && !g_colorsValid) buildColors();
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(g_context->Map(t.texture.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    const int width = t.size.cx, height = t.size.cy;
    for (int y = 0; y < height; ++y) {
        auto *in = reinterpret_cast<const uint16_t *>(static_cast<const uint8_t *>(pixels) + y * pitch);
        if (t.raw) {
            memcpy(static_cast<uint8_t *>(m.pData) + y * m.RowPitch, in, size_t(width) * 2);
            continue;
        }
        // Never read from `out`: with a graphics card of its own that memory is not cached, and reading it back took 100 ms.
        auto *out = reinterpret_cast<uint32_t *>(static_cast<uint8_t *>(m.pData) + y * m.RowPitch);
        for (int x = 0; x < width; ++x) out[x] = g_colors[in[x]];
    }
    g_context->Unmap(t.texture.Get(), 0);
}

bool ensurePicture(int width, int height) {
    if (g_picture.texture && g_picture.size.cx == width && g_picture.size.cy == height) return true;
    g_picture = {};
    g_pictureTarget.Reset();
    D3D11_TEXTURE2D_DESC d{};
    d.Width = width;
    d.Height = height;
    d.MipLevels = d.ArraySize = 1;
    d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    HRESULT hr = g_device->CreateTexture2D(&d, nullptr, &g_picture.texture);
    if (SUCCEEDED(hr)) hr = g_device->CreateShaderResourceView(g_picture.texture.Get(), nullptr, &g_picture.view);
    if (SUCCEEDED(hr)) hr = g_device->CreateRenderTargetView(g_picture.texture.Get(), nullptr, &g_pictureTarget);
    if (FAILED(hr)) {
        logLine("picture %dx%d failed: %08lx", width, height, hr);
        g_picture = {};
        return false;
    }
    g_picture.size = {width, height};
    logLine("picture %dx%d", width, height);
    return true;
}

// Uploads the picture of the game and puts it into g_picture. `white` is the same picture drawn on white, or null.
void unpackPicture(const void *pixels, int pitch, const WORD *white) {
    upload(g_onBlack, pixels, pitch);
    if (white) upload(g_onWhite, white, g_picture.size.cx * 2);
    ID3D11ShaderResourceView *const none[2]{};
    ID3D11ShaderResourceView *views[] = {g_onBlack.view.Get(), white ? g_onWhite.view.Get() : nullptr};
    g_context->PSSetShaderResources(0, 2, none);
    g_context->OMSetRenderTargets(1, g_pictureTarget.GetAddressOf(), nullptr);
    const float width = float(g_picture.size.cx), height = float(g_picture.size.cy);
    const D3D11_VIEWPORT viewport{0, 0, width, height, 0, 1};
    const Constants c{{0, 0}, {width, height}, {width, height}, 1, white ? 1.0f : 0.0f};
    g_context->UpdateSubresource(g_constants.Get(), 0, nullptr, &c, 0, 0);
    g_context->RSSetViewports(1, &viewport);
    g_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    g_context->VSSetShader(g_vertexShader.Get(), nullptr, 0);
    g_context->VSSetConstantBuffers(0, 1, g_constants.GetAddressOf());
    g_context->PSSetShader(g_unpackShader.Get(), nullptr, 0);
    g_context->PSSetConstantBuffers(0, 1, g_constants.GetAddressOf());
    g_context->PSSetShaderResources(0, 2, views);
    g_context->Draw(3, 0);
    g_context->OMSetRenderTargets(0, nullptr, nullptr);
    g_context->PSSetShaderResources(0, 2, none);
}

bool ensureSoft() {
    if (g_soft[1].target) return true;
    for (auto &s : g_soft) {
        const CD3D11_TEXTURE2D_DESC d(DXGI_FORMAT_R16G16B16A16_FLOAT, kSoftWidth, kSoftHeight, 1, 1, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET);
        ComPtr<ID3D11Texture2D> texture;
        if (FAILED(g_device->CreateTexture2D(&d, nullptr, &texture)) || FAILED(g_device->CreateShaderResourceView(texture.Get(), nullptr, &s.view)) ||
            FAILED(g_device->CreateRenderTargetView(texture.Get(), nullptr, &s.target))) {
            g_soft[0] = g_soft[1] = {};
            return false;
        }
    }
    return true;
}

// Blurs the page for what is left beside it.
bool softenPage(const RECT &page) {
    if (!ensureSoft()) return false;
    const float left = float(page.left), top = float(page.top), width = float(page.right - page.left), height = float(page.bottom - page.top);
    ID3D11ShaderResourceView *const none = nullptr;
    const D3D11_VIEWPORT viewport{0, 0, float(kSoftWidth), float(kSoftHeight), 0, 1};
    g_context->RSSetViewports(1, &viewport);
    g_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    g_context->VSSetShader(g_vertexShader.Get(), nullptr, 0);
    g_context->VSSetConstantBuffers(0, 1, g_constants.GetAddressOf());
    g_context->PSSetConstantBuffers(0, 1, g_constants.GetAddressOf());
    g_context->PSSetSamplers(0, 1, g_sampler.GetAddressOf());
    auto draw = [&](ID3D11PixelShader *shader, ID3D11ShaderResourceView *from, ID3D11RenderTargetView *to, const Constants &c) {
        g_context->UpdateSubresource(g_constants.Get(), 0, nullptr, &c, 0, 0);
        g_context->PSSetShaderResources(0, 1, &none);
        g_context->OMSetRenderTargets(1, &to, nullptr);
        g_context->PSSetShader(shader, nullptr, 0);
        g_context->PSSetShaderResources(0, 1, &from);
        g_context->Draw(3, 0);
    };
    Constants c{{left, top}, {width, height}, {float(g_picture.size.cx), float(g_picture.size.cy)}};
    c.page[2] = width;
    c.page[3] = height;
    c.blurStep[0] = 1.f / kSoftWidth;
    c.blurStep[1] = 1.f / kSoftHeight;
    draw(g_shrinkShader.Get(), g_picture.view.Get(), g_soft[0].target.Get(), c);
    Constants across{{0, 0}, {1, 1}, {1, 1}}, down = across;
    across.blurStep[0] = 1.f / kSoftWidth;
    down.blurStep[1] = 1.f / kSoftHeight;
    draw(g_blurShader.Get(), g_soft[0].view.Get(), g_soft[1].target.Get(), across);
    draw(g_blurShader.Get(), g_soft[1].view.Get(), g_soft[0].target.Get(), down);
    g_context->PSSetShaderResources(0, 1, &none);
    g_context->OMSetRenderTargets(0, nullptr, nullptr);
    return true;
}

void capture() {
    ComPtr<ID3D11Texture2D> back, copy;
    if (FAILED(g_chain->GetBuffer(0, IID_PPV_ARGS(&back)))) return;
    D3D11_TEXTURE2D_DESC d;
    back->GetDesc(&d);
    d.Usage = D3D11_USAGE_STAGING;
    d.BindFlags = 0;
    d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    d.MiscFlags = 0;
    if (FAILED(g_device->CreateTexture2D(&d, nullptr, &copy))) return;
    g_context->CopyResource(copy.Get(), back.Get());
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(g_context->Map(copy.Get(), 0, D3D11_MAP_READ, 0, &m))) return;
    char number[32];
    snprintf(number, sizeof number, "\\dd_capture_%02d.bmp", g_captures++ % 20);
    const std::string name = g_settings.captureDir + number;
    CreateDirectoryA(g_settings.captureDir.c_str(), nullptr);
    if (FILE *f = fopen(name.c_str(), "wb")) {
        BITMAPFILEHEADER file{0x4d42, DWORD(54 + d.Width * d.Height * 4), 0, 0, 54};
        BITMAPINFOHEADER info{sizeof info, LONG(d.Width), -LONG(d.Height), 1, 32, BI_RGB};
        fwrite(&file, sizeof file, 1, f);
        fwrite(&info, sizeof info, 1, f);
        for (UINT y = 0; y < d.Height; ++y)
            fwrite(static_cast<uint8_t *>(m.pData) + y * m.RowPitch, 4, d.Width, f);
        fclose(f);
        logLine("frame %d saved as %s", g_frames, name.c_str());
    } else {
        logLine("frame %d not saved, %s cannot be written", g_frames, name.c_str());
    }
    g_context->Unmap(copy.Get(), 0);
}

// The brightness ramp as a row of 256 pixels, one table per channel.
bool updateBrightness() {
    if (g_brightness.texture && g_brightnessUploaded) return true;
    if (!ensureTexture(g_brightness, "brightness", 256, 1)) return false;
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(g_context->Map(g_brightness.texture.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return false;
    for (uint32_t i = 0; i < 256; ++i) {
        uint32_t rgb[3] = {i, i, i};
        if (g_rampSet)
            for (int c = 0; c < 3; ++c) rgb[c] = g_ramp[c][i] >> 8;
        static_cast<uint32_t *>(m.pData)[i] = 0xff000000u | rgb[0] << 16 | rgb[1] << 8 | rgb[2];
    }
    g_context->Unmap(g_brightness.texture.Get(), 0);
    return g_brightnessUploaded = true;
}

// The panel uses the same shader with one texture pixel per output pixel.
void drawPanel(const PanelImage &image, Texture &texture) {
    if (!image.pixels) return;
    const int width = image.place.right - image.place.left, height = image.place.bottom - image.place.top;
    const bool fresh = !texture.texture;
    if (!ensureTexture(texture, "panel", width, height)) return;
    if (fresh || image.changed) {
        D3D11_MAPPED_SUBRESOURCE m;
        if (FAILED(g_context->Map(texture.texture.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
        for (int y = 0; y < height; ++y)
            memcpy(static_cast<uint8_t *>(m.pData) + y * m.RowPitch, image.pixels + size_t(y) * width, size_t(width) * 4);
        g_context->Unmap(texture.texture.Get(), 0);
    }
    ID3D11ShaderResourceView *const none[7]{};
    g_context->PSSetShaderResources(1, 7, none);
    const Constants c{{0, 0}, {float(width), float(height)}, {float(width), float(height)}, 1, 0, {}, {}, 1, 0, 0, 0};
    g_context->UpdateSubresource(g_constants.Get(), 0, nullptr, &c, 0, 0);
    const D3D11_VIEWPORT viewport{float(image.place.left), float(image.place.top), float(width), float(height), 0, 1};
    g_context->RSSetViewports(1, &viewport);
    g_context->PSSetShaderResources(0, 1, texture.view.GetAddressOf());
    g_context->Draw(3, 0);
}

} // namespace

SIZE pageSize(SIZE view) {
    for (const SIZE page : {SIZE{1024, 768}, SIZE{800, 600}})
        if (view.cx >= page.cx && view.cy >= page.cy) return page;
    return {640, 480};
}

bool startPresenter(HWND window) {
    if (g_device && window == g_window) return true;
    stopPresenter();
    g_window = window;
    const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    ComPtr<IDXGIFactory6> choice;
    ComPtr<IDXGIAdapter1> preferred;
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&choice))))
        choice->EnumAdapterByGpuPreference(0, g_settings.integratedGpu ? DXGI_GPU_PREFERENCE_MINIMUM_POWER
                                                                      : DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,
                                           IID_PPV_ARGS(&preferred));
    HRESULT hr = D3D11CreateDevice(preferred.Get(), preferred ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, &level, 1,
                                   D3D11_SDK_VERSION, &g_device, nullptr, &g_context);
    if (FAILED(hr)) {
        logLine("no Direct3D 11 device: %08lx", hr);
        return false;
    }
    ComPtr<IDXGIDevice1> device;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory2> factory;
    g_device.As(&device);
    device->GetAdapter(&adapter);
    adapter->GetParent(IID_PPV_ARGS(&factory));
    DXGI_ADAPTER_DESC about{};
    adapter->GetDesc(&about);

    const SIZE out = clientSize();
    DXGI_SWAP_CHAIN_DESC1 d{};
    d.Width = out.cx;
    d.Height = out.cy;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    d.BufferCount = 3;
    d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    d.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
    hr = factory->CreateSwapChainForHwnd(g_device.Get(), window, &d, nullptr, nullptr, &g_chain);
    if (FAILED(hr)) {
        logLine("no swap chain: %08lx", hr);
        stopPresenter();
        return false;
    }
    ComPtr<IDXGISwapChain2> waitable;
    if (SUCCEEDED(g_chain.As(&waitable))) {
        // With 1, processor and graphics card take turns and miss every other refresh when zoomed out.
        waitable->SetMaximumFrameLatency(2);
        g_ready = waitable->GetFrameLatencyWaitableObject();
    }
    factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);

    ComPtr<ID3D11Texture2D> back;
    g_chain->GetBuffer(0, IID_PPV_ARGS(&back));
    g_device->CreateRenderTargetView(back.Get(), nullptr, &g_target);
    auto vertex = compile("vertexMain", "vs_5_0"), pixel = compile("pixelMain", "ps_5_0"), unpack = compile("unpackMain", "ps_5_0"),
         shrink = compile("shrinkMain", "ps_5_0"), blur = compile("blurMain", "ps_5_0"), video = compile("videoMain", "ps_5_0");
    if (!g_target || !vertex || !pixel || !unpack || !shrink || !blur || !video) {
        stopPresenter();
        return false;
    }
    g_device->CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(), nullptr, &g_vertexShader);
    g_device->CreatePixelShader(pixel->GetBufferPointer(), pixel->GetBufferSize(), nullptr, &g_pixelShader);
    g_device->CreatePixelShader(unpack->GetBufferPointer(), unpack->GetBufferSize(), nullptr, &g_unpackShader);
    g_device->CreatePixelShader(shrink->GetBufferPointer(), shrink->GetBufferSize(), nullptr, &g_shrinkShader);
    g_device->CreatePixelShader(blur->GetBufferPointer(), blur->GetBufferSize(), nullptr, &g_blurShader);
    g_device->CreatePixelShader(video->GetBufferPointer(), video->GetBufferSize(), nullptr, &g_videoShader);
    D3D11_SAMPLER_DESC s{};
    s.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    s.MaxLOD = D3D11_FLOAT32_MAX;
    g_device->CreateSamplerState(&s, &g_sampler);
    D3D11_BUFFER_DESC b{sizeof(Constants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER};
    g_device->CreateBuffer(&b, nullptr, &g_constants);
    logLine("output %ldx%ld on %ls", out.cx, out.cy, about.Description);
    if (!startHdWorld(g_device.Get())) logLine("no HD textures");
    startSkin(g_device.Get(), g_context.Get());
    startGpuTimes(g_device.Get());
    return g_vertexShader && g_pixelShader && g_unpackShader && g_shrinkShader && g_blurShader && g_videoShader && g_sampler && g_constants;
}

namespace {

struct { int width = 0, height = 0; bool zoomed = false, wantHd = false, canCompare = false, brightness = false; } g_shown;  // zeroes while there is nothing that fits together
ComPtr<ID3D11ShaderResourceView> g_shownInterface;

} // namespace

void stopPresenter() {
    if (g_context) g_context->ClearState();
    stopGpuTimes();
    stopSkin();
    stopHdWorld();
    g_shown = {};
    g_shownInterface.Reset();
    g_brightness = {};
    g_picture = {};
    g_pictureTarget.Reset();
    g_onBlack = {};
    g_onWhite = {};
    g_unpackShader.Reset();
    g_shrinkShader.Reset();
    g_blurShader.Reset();
    g_videoShader.Reset();
    for (auto &plane : g_video) plane = {};
    g_videoSize = {};
    g_soft[0] = g_soft[1] = {};
    g_world = {};
    g_panel = g_clock = {};
    g_constants.Reset();
    g_sampler.Reset();
    g_pixelShader.Reset();
    g_vertexShader.Reset();
    g_target.Reset();
    g_chain.Reset();
    if (g_ready) CloseHandle(g_ready);
    g_ready = nullptr;
    if (g_context) g_context->Flush();
    g_context.Reset();
    g_device.Reset();
    g_window = nullptr;
}

namespace {

// Draws what has been uploaded and shows it. The interface is drawn once per picture of the game, because its list is gone afterwards.
void show(bool again);
void finishShowing();

bool uploadVideo(const VideoPicture &video) {
    if (g_videoSize.cx != video.width || g_videoSize.cy != video.height) {
        g_videoSize = {};
        for (int i = 0; i < 3; ++i) {
            const CD3D11_TEXTURE2D_DESC d(DXGI_FORMAT_R8_UNORM, video.width / (i ? 2 : 1), video.height / (i ? 2 : 1), 1, 1, D3D11_BIND_SHADER_RESOURCE, D3D11_USAGE_DYNAMIC, D3D11_CPU_ACCESS_WRITE);
            g_video[i] = {};
            if (FAILED(g_device->CreateTexture2D(&d, nullptr, &g_video[i].texture)) || FAILED(g_device->CreateShaderResourceView(g_video[i].texture.Get(), nullptr, &g_video[i].view))) return false;
        }
        g_videoSize = {video.width, video.height};
    }
    const uint8_t *from = video.pixels;
    for (int i = 0; i < 3; ++i) {
        const int width = video.width / (i ? 2 : 1), height = video.height / (i ? 2 : 1);
        D3D11_MAPPED_SUBRESOURCE m;
        if (FAILED(g_context->Map(g_video[i].texture.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return false;
        for (int y = 0; y < height; ++y, from += width) memcpy(static_cast<uint8_t *>(m.pData) + size_t(y) * m.RowPitch, from, width);
        g_context->Unmap(g_video[i].texture.Get(), 0);
    }
    return true;
}

// Draws a video as large as the output allows. It keeps its shape, what is left stays black.
bool showVideo(const VideoPicture &video) {
    if (!updateBrightness() || !uploadVideo(video)) {
        static bool said = false;
        if (!said) logLine("a video of %dx%d cannot be shown", video.width, video.height);
        said = true;
        return false;
    }
    const SIZE out = clientSize();
    const PanelImage panel = panelImage(out);
    const float width = float(video.width), height = float(video.height);
    const float scale = std::min(out.cx / width, out.cy / height), shownWidth = out.cx / scale, shownHeight = out.cy / scale;
    const Constants c{{(width - shownWidth) / 2, (height - shownHeight) / 2}, {shownWidth, shownHeight}, {width, height}, scale};
    g_context->UpdateSubresource(g_constants.Get(), 0, nullptr, &c, 0, 0);
    DXGI_SWAP_CHAIN_DESC1 d{};
    g_chain->GetDesc1(&d);
    const D3D11_VIEWPORT viewport{0, 0, float(d.Width), float(d.Height), 0, 1};
    g_context->RSSetViewports(1, &viewport);
    g_context->OMSetRenderTargets(1, g_target.GetAddressOf(), nullptr);
    g_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    g_context->VSSetShader(g_vertexShader.Get(), nullptr, 0);
    g_context->VSSetConstantBuffers(0, 1, g_constants.GetAddressOf());
    g_context->PSSetShader(g_videoShader.Get(), nullptr, 0);
    g_context->PSSetConstantBuffers(0, 1, g_constants.GetAddressOf());
    ID3D11ShaderResourceView *views[] = {g_video[0].view.Get(), g_video[1].view.Get(), g_video[2].view.Get(), g_brightness.view.Get()};
    g_context->PSSetShaderResources(0, 4, views);
    g_context->PSSetSamplers(0, 1, g_sampler.GetAddressOf());
    g_context->Draw(3, 0);
    g_context->PSSetShader(g_pixelShader.Get(), nullptr, 0);
    drawPanel(panel, g_panel);
    finishShowing();
    return true;
}

} // namespace

void presentPicture(const void *pixels, int width, int height, int pitch) {
    g_shown = {};
    const VideoPicture video = takeVideo();
    if (!g_device || !ensurePicture(width, height) || !ensureTexture(g_onBlack, "picture on black", width, height, true)) return;
    // The game must never wait for the graphics: its clock is tied to its pictures, and with a busy GPU Present was seen to
    // block for 46 seconds. A picture that cannot be shown in time is left out.
    if (g_ready && WaitForSingleObject(g_ready, 20) != WAIT_OBJECT_0) {
        if (++g_skipped % 50 == 1) logLine("%d pictures left out so far", g_skipped);
        return;
    }
    // If that fails, the picture of the game follows: whoever has waited must show something, or the monitor accepts nothing more.
    if (video.pixels && showVideo(video)) return;
    if (g_videoSize.cx) {
        for (auto &plane : g_video) plane = {};
        g_videoSize = {};
    }
    beginGpuTimes(g_context.Get());
    // HD compares the picture with the images of the game, so it needs the colours as they were drawn.
    const bool brightness = updateBrightness(), canCompare = hdEnabled() && brightness, wantHd = g_layer.pixels && canCompare;
    const bool zoomed = g_layer.pixels && ensureTexture(g_onWhite, "picture on white", width, height, true) && ensureTexture(g_world, "world", g_layer.width, g_layer.height, wantHd || !g_brightnessChanged);
    unpackPicture(pixels, pitch, zoomed ? g_layer.white : nullptr);
    if (zoomed) upload(g_world, g_layer.pixels, g_layer.width * 2);
    g_shown = {width, height, zoomed, wantHd, canCompare, brightness};
    show(false);
}

bool presentAgain(int patience) {
    if (!g_device || !g_shown.zoomed || !g_shown.wantHd || !g_layer.pixels) return false;
    if (g_ready && WaitForSingleObject(g_ready, patience) != WAIT_OBJECT_0) return false;
    beginGpuTimes(g_context.Get());
    show(true);
    return true;
}

namespace {

void show(bool again) {
    const auto [width, height, zoomed, wantHd, canCompare, brightness] = g_shown;
    const SIZE out = clientSize();
    const Mapping m = mapping();
    DXGI_SWAP_CHAIN_DESC1 d{};
    g_chain->GetDesc1(&d);
    const PanelImage panel = panelImage(out), clock = g_fullPage ? PanelImage{} : clockImage(out);  // may draw, so before everything else
    gpuStep(g_context.Get(), "upload");
    ID3D11ShaderResourceView *hdPicture = nullptr;
    if (zoomed && wantHd) {
        const float zoom = float(g_layer.zoom), whole = float(m.scale) * zoom;
        // The inverse of the calculation in pixelMain.
        const WorldPlacement placement{whole,
            float((width / 2.0 - m.left - (width / 2.0 - g_layer.left) * zoom) * m.scale),
            float((height / 2.0 - m.top - (height / 2.0 - g_layer.top) * zoom) * m.scale)};
        hdPicture = drawHdWorld(g_context.Get(), g_world.view.Get(), {g_layer.width, g_layer.height}, {LONG(d.Width), LONG(d.Height)},
                                placement);
    }
    if (!again) {
        g_shownInterface.Reset();
        if (canCompare && (!g_layer.pixels || zoomed))
            g_shownInterface = drawHdInterface(g_context.Get(), g_picture.view.Get(), {width, height}, {LONG(d.Width), LONG(d.Height)},
                                               {float(m.scale), float(-m.left * m.scale), float(-m.top * m.scale)});
    }
    ID3D11ShaderResourceView *const hdInterface = g_shownInterface.Get();
    const SIZE view = viewSize();
    const RECT page = pagePlace({width, height});
    // Less than one pixel of the page comes from rounding the width of the picture.
    const bool soft = !zoomed && g_fullPage && !g_widePage && width == view.cx && height == view.cy && brightness &&
                      (page.left - m.left >= 1 || page.top - m.top >= 1) && softenPage(page);
    gpuStep(g_context.Get(), "interface");
    const Constants c{{float(m.left), float(m.top)}, {float(out.cx / m.scale), float(out.cy / m.scale)},
                      {float(width), float(height)}, float(m.scale), zoomed ? 1.0f : 0.0f,
                      {float(g_layer.width), float(g_layer.height)},
                      {width / 2.0f - g_layer.left, height / 2.0f - g_layer.top}, float(g_layer.zoom),
                      hdPicture ? 1.0f : 0.0f, hdInterface ? 1.0f : 0.0f,
                      wantHd && !(hdPicture && g_settings.hdView) ? 1.0f : 0.0f,
                      brightness && g_brightnessChanged ? 1.0f : 0.0f, soft ? 1.0f : 0.0f, {},
                      {float(page.left), float(page.top), float(page.right - page.left), float(page.bottom - page.top)}};
    g_context->UpdateSubresource(g_constants.Get(), 0, nullptr, &c, 0, 0);
    const D3D11_VIEWPORT viewport{0, 0, float(d.Width), float(d.Height), 0, 1};
    g_context->RSSetViewports(1, &viewport);
    g_context->OMSetRenderTargets(1, g_target.GetAddressOf(), nullptr);
    g_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    g_context->VSSetShader(g_vertexShader.Get(), nullptr, 0);
    g_context->VSSetConstantBuffers(0, 1, g_constants.GetAddressOf());
    g_context->PSSetShader(g_pixelShader.Get(), nullptr, 0);
    g_context->PSSetConstantBuffers(0, 1, g_constants.GetAddressOf());
    ID3D11ShaderResourceView *views[] = {g_picture.view.Get(), zoomed ? g_world.view.Get() : nullptr, hdPicture,
                                         brightness ? g_brightness.view.Get() : nullptr, hdInterface, soft ? g_soft[0].view.Get() : nullptr};
    g_context->PSSetShaderResources(0, 6, views);
    g_context->PSSetSamplers(0, 1, g_sampler.GetAddressOf());
    g_context->Draw(3, 0);
    drawPanel(clock, g_clock);
    drawPanel(panel, g_panel);
    gpuStep(g_context.Get(), "output");
    endGpuTimes(g_context.Get());
    finishShowing();
}

// Shows what was drawn.
void finishShowing() {
    if (++g_frames % 1000 == 0) logLine("%d frames", g_frames);
    if (g_captureRequested || (g_settings.captureInterval > 0 && g_frames % g_settings.captureInterval == 0)) capture();
    g_captureRequested = false;
    const DWORD before = GetTickCount();
    const HRESULT hr = g_chain->Present(g_settings.syncInterval, 0);
    const DWORD waited = GetTickCount() - before;
    if (waited > 200 || (hr != S_OK && hr != g_lastPresent)) logLine("frame %d: present took %lu ms, %08lx", g_frames, waited, hr);
    g_lastPresent = hr;
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
        logLine("device lost (%08lx), starting again", hr);
        const HWND window = g_window;
        stopPresenter();
        startPresenter(window);
    }
}

} // namespace

void setWorldLayer(const WorldLayer &layer) { g_layer = layer; }
void setFullPage(bool page, bool wide) {
    g_fullPage = page;
    g_widePage = wide;
}

RECT shownOfPage() {
    const SIZE view = viewSize(), page = pageSize(view), out = outputSize();
    const double scale = std::min(double(out.cx) / page.cx, double(out.cy) / page.cy);
    const double left = std::max((view.cx - out.cx / scale) / 2, 0.0), top = std::max((view.cy - out.cy / scale) / 2, 0.0);
    return {LONG(std::floor(left)), LONG(std::floor(top)), LONG(std::ceil(view.cx - left)), LONG(std::ceil(view.cy - top))};
}

void setGammaRamp(const WORD *red, const WORD *green, const WORD *blue) {
    memcpy(g_ramp[0], red, sizeof g_ramp[0]);
    memcpy(g_ramp[1], green, sizeof g_ramp[1]);
    memcpy(g_ramp[2], blue, sizeof g_ramp[2]);
    g_rampSet = true;
    g_brightnessChanged = false;
    for (int i = 0; i < 256; ++i)
        for (const auto &channel : g_ramp) g_brightnessChanged |= std::abs((channel[i] >> 8) - i) > 1;
    g_colorsValid = g_brightnessUploaded = false;
    logLine("brightness: middle grey becomes %d", green[128] >> 8);
}

void requestCapture() { g_captureRequested = true; }

int presentedFrames() { return g_frames; }

POINT outputToPicture(POINT p) {
    const Mapping m = mapping();
    const SIZE in = g_picture.size.cx ? g_picture.size : viewSize();
    const SIZE out = clientSize();
    if (g_fullPage) {   // what lies around the page is not visible, the mouse must not go there
        const POINT exact{LONG(std::floor(m.left + (p.x + 0.5) / m.scale)), LONG(std::floor(m.top + (p.y + 0.5) / m.scale))};
        return {std::clamp<LONG>(exact.x, std::max(0L, LONG(std::ceil(m.left))), std::min(in.cx - 1, LONG(m.left + out.cx / m.scale) - 1)),
                std::clamp<LONG>(exact.y, std::max(0L, LONG(std::ceil(m.top))), std::min(in.cy - 1, LONG(m.top + out.cy / m.scale) - 1))};
    }
    // The edge of the output is the edge of the picture, also where columns are cropped: the game scrolls there.
    auto convert = [&](LONG position, LONG outSize, LONG inSize, double start) {
        if (position <= 0) return 0L;
        if (position >= outSize - 1) return inSize - 1;
        return std::clamp<LONG>(LONG(std::floor(start + (position + 0.5) / m.scale)), 0, inSize - 1);
    };
    return {convert(p.x, out.cx, in.cx, m.left), convert(p.y, out.cy, in.cy, m.top)};
}
