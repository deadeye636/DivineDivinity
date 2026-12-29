#include "pictures.h"
#include "hd_images.h"
#include "hd_world.h"
#include "settings.h"

#include <wincodec.h>
#include <cmath>
#include <cstdio>
#include <cstring>

using Microsoft::WRL::ComPtr;

bool readResource(int number, int width, int height, Pixels *to) {
    const HRSRC place = FindResourceA(g_self, MAKEINTRESOURCEA(number), MAKEINTRESOURCEA(10));      // RT_RCDATA
    const HGLOBAL loaded = place ? LoadResource(g_self, place) : nullptr;
    if (!loaded) return false;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapSource> converted;
    UINT w = 0, h = 0;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateStream(&stream)) ||
        FAILED(stream->InitializeFromMemory(static_cast<BYTE *>(LockResource(loaded)), SizeofResource(g_self, place))) ||
        FAILED(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) ||
        FAILED(decoder->GetFrame(0, &frame)) || FAILED(WICConvertBitmapSource(GUID_WICPixelFormat32bppRGBA, frame.Get(), &converted)) ||
        FAILED(converted->GetSize(&w, &h)) || int(w) != width || int(h) != height)
        return false;
    to->width = width;
    to->height = height;
    to->data.resize(size_t(width) * height);
    return SUCCEEDED(converted->CopyPixels(nullptr, w * 4, w * h * 4, reinterpret_cast<BYTE *>(to->data.data())));
}

bool readTga(const std::string &file, Pixels *to) {
    FILE *f = fopen(file.c_str(), "rb");
    if (!f) return false;
    uint8_t head[18];
    std::vector<uint8_t> data;
    int width = 0, height = 0;
    bool whole = fread(head, sizeof head, 1, f) == 1 && head[2] == 2 && head[16] == 24;
    if (whole) {
        width = head[12] | head[13] << 8;
        height = head[14] | head[15] << 8;
        const int64_t start = 18 + head[0], size = int64_t(width) * height * 3;
        whole = size && !fseek(f, 0, SEEK_END) && ftell(f) >= start + size && !fseek(f, long(start), SEEK_SET);     // a broken file could ask for any size
        if (whole) data.resize(size_t(size));
        whole = whole && fread(data.data(), data.size(), 1, f) == 1;
    }
    fclose(f);
    if (!whole) return false;
    to->width = width;
    to->height = height;
    to->data.resize(size_t(width) * height);
    const bool downwards = head[17] & 0x20;
    for (int y = 0; y < height; ++y) {
        const uint8_t *in = data.data() + size_t(downwards ? y : height - 1 - y) * width * 3;
        for (int x = 0; x < width; ++x, in += 3) to->data[size_t(y) * width + x] = 0xff000000u | in[0] << 16 | in[1] << 8 | in[2];
    }
    return true;
}

float maskAt(const Pixels &masks, int channel, double x, double y) {
    const int left = int(std::floor(x)), top = int(std::floor(y));
    float sum = 0;
    for (int j = 0; j < 2; ++j)
        for (int i = 0; i < 2; ++i) {
            if (left + i < 0 || top + j < 0 || left + i >= masks.width || top + j >= masks.height) continue;
            sum += float((masks.at(left + i, top + j) >> 8 * channel & 255) * (i ? x - left : 1 - x + left) * (j ? y - top : 1 - y + top) / 255);
        }
    return sum;
}

const uint16_t *spriteRow(const uint8_t *image, int y, int width) {
    int16_t runs, run[2];
    uint32_t pixels;
    const uint8_t *row = image + 12 + size_t(y) * 12;
    memcpy(&runs, row, 2);
    memcpy(&pixels, row + 2, 4);
    memcpy(run, row + 6, 4);
    return runs == 1 && !run[0] && run[1] == width ? reinterpret_cast<const uint16_t *>(pixels) : nullptr;
}

uint64_t spriteSum(const uint8_t *image, int width, int height) {
    for (int y = 0; y < height; ++y)
        if (!spriteRow(image, y, width)) return 0;
    uint64_t sum = 0xcbf29ce484222325;
    for (int y = 0; y < height; y += 8)
        for (int x = 0; x < width; x += 8) sum = (sum ^ spriteRow(image, y, width)[x]) * 0x100000001b3;
    return sum;
}

std::vector<uint8_t> buildSprite(const std::vector<uint16_t> &colours, int width, int height, const uint8_t *like) {
    std::vector<uint8_t> sprite(12 + size_t(height) * 12, 0);
    memcpy(sprite.data(), like, 8);
    const int16_t size[] = {int16_t(width), int16_t(height)}, runs = 1, run[] = {0, int16_t(width)};
    memcpy(sprite.data() + 8, size, sizeof size);
    for (int y = 0; y < height; ++y) {
        uint8_t *row = sprite.data() + 12 + size_t(y) * 12;
        const auto pixels = reinterpret_cast<uint32_t>(colours.data() + size_t(y) * width);
        memcpy(row, &runs, 2);
        memcpy(row + 2, &pixels, 4);
        memcpy(row + 6, run, 4);
    }
    return sprite;
}

ComPtr<ID3D11ShaderResourceView> textureOf(ID3D11Device *device, const Pixels &pixels, int mips) {
    std::vector<uint32_t> smaller[kMips - 1];
    D3D11_SUBRESOURCE_DATA levels[kMips]{{pixels.data.data(), UINT(pixels.width) * 4, 0}};
    const uint32_t *from = pixels.data.data();
    for (int level = 1; level < mips; ++level) {
        const int width = pixels.width >> level, height = pixels.height >> level;
        std::vector<uint32_t> &to = smaller[level - 1];
        to.resize(size_t(width) * height);
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) {
                const uint32_t *four = from + size_t(y) * 2 * width * 2 + x * 2;
                uint32_t mean = 0;
                for (int shift = 0; shift < 32; shift += 8)
                    mean |= ((four[0] >> shift & 255) + (four[1] >> shift & 255) + (four[width * 2] >> shift & 255) + (four[width * 2 + 1] >> shift & 255) + 2) / 4 << shift;
                to[size_t(y) * width + x] = mean;
            }
        from = to.data();
        levels[level] = {from, UINT(width) * 4, 0};
    }
    D3D11_TEXTURE2D_DESC d{};
    d.Width = pixels.width;
    d.Height = pixels.height;
    d.MipLevels = mips;
    d.ArraySize = 1;
    d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_IMMUTABLE;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    if (SUCCEEDED(device->CreateTexture2D(&d, levels, &texture))) device->CreateShaderResourceView(texture.Get(), nullptr, &view);
    return view;
}

bool renderPack(ID3D11Device *device, const HdImage &whole, int left, int top, int width, int height, double scale, Pixels *to) {
    auto part = std::make_shared<HdImage>();
    part->hd = whole.hd;
    part->hdWidth = whole.hdWidth;
    part->hdHeight = whole.hdHeight;
    part->left = whole.left - left;
    part->top = whole.top - top;
    ComPtr<ID3D11DeviceContext> context;
    device->GetImmediateContext(&context);
    struct FullDetail {                             // the setting is applied when the picture is shown
        double before = g_settings.hdDetail;
        FullDetail() { g_settings.hdDetail = 1; }
        ~FullDetail() { g_settings.hdDetail = before; }
    } full;
    if (!renderImage(context.Get(), part, {width, height}, scale, &to->data)) return false;
    to->width = width;
    to->height = height;
    for (uint32_t &p : to->data) p = (p & 0xff00ff00) | (p >> 16 & 255) | (p & 255) << 16;      // blue was in the lowest byte
    return true;
}

std::shared_ptr<HdImage> layer(ComPtr<ID3D11ShaderResourceView> hd, int width, int height, double enlarged, double x, double y) {
    auto image = std::make_shared<HdImage>();
    image->width = image->height = 1;       // the original of the whole picture lies in the lowest layer
    image->hd = hd;
    image->hdWidth = width;
    image->hdHeight = height;
    image->enlarged = float(enlarged);
    image->shiftX = float(x);
    image->shiftY = float(y);
    image->ready.store(hd != nullptr, std::memory_order_release);
    return image;
}
