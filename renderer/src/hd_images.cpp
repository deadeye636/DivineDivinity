#include "hd_images.h"
#include "settings.h"
#include "text_images.h"

#include <algorithm>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace {

constexpr int kTile = 64;
constexpr int kLargest = 4096;
constexpr int kIdle = 1200;     // pictures
constexpr int kPlainIdle = 120;  // the same for texts and images without an HD version
constexpr int kTextAtOnce = 10000;   // pixels of all texts of a picture that are enlarged before it is shown
constexpr int kLargestCut = 10000;   // pixels of an image cut for a button; they are kept in memory
constexpr int kLargestText = 250000; // enlarging takes about 250 bytes per pixel for a moment, in the addresses of the game
constexpr uint64_t kReserve = 500ull << 20, kSmallLimit = 512ull << 20;

// --- packs -------------------------------------------------------------------------------------------------------

#pragma pack(push, 1)
struct Header {
    char magic[4];
    uint32_t version, kind, bank, scale, mips, count, unused;
    uint64_t table, meta, metaSize;
    uint8_t rest[8];
};
struct Entry {
    int32_t key[2];
    uint16_t width, height;
    int16_t left, top;
    uint16_t hdWidth, hdHeight;
    uint32_t size;
    uint64_t offset;
    uint64_t source;        // hash of the original pixels
};
#pragma pack(pop)
static_assert(sizeof(Header) == 64 && sizeof(Entry) == 40);

constexpr uint32_t kFloorKind = 1, kFigureKind = 3, kMips = 3;

struct Place { HANDLE file; uint64_t offset; uint32_t size; int16_t left, top; uint16_t width, height, hdWidth, hdHeight; };
std::unordered_map<uint64_t, Place> g_sprites, g_floor;    // by hash of the original pixels
std::unordered_map<uint32_t, Place> g_byNumber;    // images of the banks of the interface, by numberOf
constexpr bool ofInterface(uint32_t bank) { return bank == 8 || bank == 12; }
constexpr uint32_t numberOf(uint32_t bank, uint32_t index) { return bank << 16 | index; }
bool g_opened = false;

// The layers of the figures are a million entries, too many to keep. This only says where to read them.
#pragma pack(push, 4)
struct FigureEntry { uint64_t source; uint32_t pack, number; };
#pragma pack(pop)
struct FigurePack { HANDLE file; uint64_t table, end; };
std::vector<FigureEntry> g_figures;     // sorted by source
std::vector<FigurePack> g_figurePacks;

bool readAt(HANDLE file, uint64_t offset, void *target, uint32_t size) {
    OVERLAPPED at{};
    at.Offset = static_cast<DWORD>(offset);
    at.OffsetHigh = static_cast<DWORD>(offset >> 32);
    DWORD done = 0;
    return ReadFile(file, target, size, &done, &at) && done == size;
}

uint32_t levelSize(uint32_t width, uint32_t height, uint32_t level) {
    return (((width >> level) + 3) / 4) * (((height >> level) + 3) / 4) * 16;
}

bool fits(const Entry &e, uint64_t end) {
    uint32_t expected = 0;
    for (uint32_t level = 0; level < kMips; ++level) expected += levelSize(e.hdWidth, e.hdHeight, level);
    return expected == e.size && e.hdWidth % 4 == 0 && e.hdHeight % 4 == 0 && e.offset <= end && e.size <= end - e.offset;
}

Place placeOf(HANDLE file, const Entry &e) {
    return {file, e.offset, e.size, e.left, e.top, e.width, e.height, e.hdWidth, e.hdHeight};
}

void openPack(const std::string &path) {
    HANDLE file = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                              FILE_FLAG_RANDOM_ACCESS, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        logLine("%s cannot be opened: %lu", path.c_str(), GetLastError());
        return;
    }
    LARGE_INTEGER length{};
    GetFileSizeEx(file, &length);
    const auto end = static_cast<uint64_t>(length.QuadPart);
    Header h;
    std::vector<Entry> entries;
    bool valid = readAt(file, 0, &h, sizeof h) && !memcmp(h.magic, "DDHD", 4) && h.version == 1 && h.scale == 4 &&
                 h.mips == kMips && h.count < 1000000 && h.table <= end && h.count * uint64_t(sizeof(Entry)) <= end - h.table;
    if (valid) {
        entries.resize(h.count);
        valid = !h.count || readAt(file, h.table, entries.data(), h.count * uint32_t(sizeof(Entry)));
    }
    if (!valid) {
        logLine("%s is no pack this renderer can read", path.c_str());
        CloseHandle(file);
        return;
    }
    if (h.kind == kFigureKind) {
        const auto pack = static_cast<uint32_t>(g_figurePacks.size());
        g_figurePacks.push_back({file, h.table, end});
        g_figures.reserve(g_figures.size() + entries.size());
        for (uint32_t i = 0; i < h.count; ++i) g_figures.push_back({entries[i].source, pack, i});
        return;
    }
    auto &target = h.kind == kFloorKind ? g_floor : g_sprites;
    int broken = 0;
    for (const Entry &e : entries) {
        if (!e.size) continue;  // fully transparent
        if (!fits(e, end)) {
            ++broken;
            continue;
        }
        target.emplace(e.source, placeOf(file, e));
        if (h.kind == 0 && ofInterface(h.bank) && !e.key[1]) g_byNumber.emplace(numberOf(h.bank, e.key[0]), placeOf(file, e));
    }
    if (broken) logLine("%s: %d entries do not fit", path.c_str(), broken);
}

// --- hash of the pixels, BLAKE2b with 8 bytes of output (RFC 7693) ---------------------------------------------------

constexpr uint64_t kStart[8] = {0x6a09e667f3bcc908, 0xbb67ae8584caa73b, 0x3c6ef372fe94f82b, 0xa54ff53a5f1d36f1,
                                0x510e527fade682d1, 0x9b05688c2b3e6c1f, 0x1f83d9abfb41bd6b, 0x5be0cd19137e2179};
constexpr uint8_t kOrder[10][16] = {{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15},
                                    {14, 10, 4, 8, 9, 15, 13, 6, 1, 12, 0, 2, 11, 7, 5, 3},
                                    {11, 8, 12, 0, 5, 2, 15, 13, 10, 14, 3, 6, 7, 1, 9, 4},
                                    {7, 9, 3, 1, 13, 12, 11, 14, 2, 6, 5, 10, 4, 0, 15, 8},
                                    {9, 0, 5, 7, 2, 4, 10, 15, 14, 1, 11, 12, 6, 8, 3, 13},
                                    {2, 12, 6, 10, 0, 11, 8, 3, 4, 13, 7, 5, 15, 14, 1, 9},
                                    {12, 5, 1, 15, 14, 13, 4, 10, 0, 7, 6, 3, 9, 2, 8, 11},
                                    {13, 11, 7, 14, 12, 1, 3, 9, 5, 0, 15, 4, 8, 6, 2, 10},
                                    {6, 15, 14, 9, 11, 3, 0, 8, 12, 2, 13, 7, 1, 4, 10, 5},
                                    {10, 2, 8, 4, 7, 6, 1, 5, 15, 11, 9, 14, 3, 12, 13, 0}};

uint64_t rotated(uint64_t v, int n) { return v >> n | v << (64 - n); }

void mixBlock(uint64_t *h, const uint8_t *block, uint64_t count, bool last) {
    uint64_t m[16], v[16];
    memcpy(m, block, sizeof m);
    for (int i = 0; i < 8; ++i) {
        v[i] = h[i];
        v[i + 8] = kStart[i];
    }
    v[12] ^= count;
    if (last) v[14] = ~v[14];
    auto mix = [&](int a, int b, int c, int d, uint64_t x, uint64_t y) {
        v[a] += v[b] + x;
        v[d] = rotated(v[d] ^ v[a], 32);
        v[c] += v[d];
        v[b] = rotated(v[b] ^ v[c], 24);
        v[a] += v[b] + y;
        v[d] = rotated(v[d] ^ v[a], 16);
        v[c] += v[d];
        v[b] = rotated(v[b] ^ v[c], 63);
    };
    for (int round = 0; round < 12; ++round) {
        const uint8_t *s = kOrder[round % 10];
        for (int i = 0; i < 4; ++i) mix(i, i + 4, i + 8, i + 12, m[s[2 * i]], m[s[2 * i + 1]]);
        for (int i = 0; i < 4; ++i) mix(i, 4 + (i + 1) % 4, 8 + (i + 2) % 4, 12 + (i + 3) % 4, m[s[8 + 2 * i]], m[s[9 + 2 * i]]);
    }
    for (int i = 0; i < 8; ++i) h[i] ^= v[i] ^ v[i + 8];
}

uint64_t hashOf(const std::vector<uint8_t> &data) {
    uint64_t h[8];
    memcpy(h, kStart, sizeof h);
    h[0] ^= 0x01010000 ^ 8;
    size_t done = 0;
    for (; data.size() - done > 128; done += 128) mixBlock(h, data.data() + done, done + 128, false);
    uint8_t block[128]{};
    memcpy(block, data.data() + done, data.size() - done);
    mixBlock(h, block, data.size(), true);
    return h[0];
}

// The same bytes as digest() in tools/textures/cut.py: shape as text, then the pixels.
uint64_t digest(const std::vector<uint32_t> &pixels, int width, int height, bool floor) {
    char shape[48];
    const int length = snprintf(shape, sizeof shape, "(%d, %d, %d)", height, width, floor ? 3 : 4);
    std::vector<uint8_t> data(shape, shape + length);
    if (floor) {
        data.reserve(length + pixels.size() * 3);
        for (const uint32_t p : pixels)
            for (int shift : {0, 8, 16}) data.push_back(static_cast<uint8_t>(p >> shift));
    } else {
        const auto *bytes = reinterpret_cast<const uint8_t *>(pixels.data());
        data.insert(data.end(), bytes, bytes + pixels.size() * 4);
    }
    return hashOf(data);
}

// --- images in the memory of the game ----------------------------------------------------------------------------

uint32_t expanded(uint16_t c) {
    const uint32_t r = c >> 11, g = (c >> 5) & 63, b = c & 31;
    return 0xff000000u | (b << 3 | b >> 2) << 16 | (g << 2 | g >> 4) << 8 | (r << 3 | r >> 2);
}

int16_t shortAt(const uint8_t *p) { int16_t v; memcpy(&v, p, 2); return v; }
const uint8_t *pointerAt(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return reinterpret_cast<const uint8_t *>(v); }

// A sprite holds its size at +8 and from +12 on per row: number of runs, address of the pixels, then start and length of
// every run, then two bytes. Returns the size and a value that changes with the content; memory gets reused. No C++
// objects here because of __try: the game may have freed the image.
bool examineSprite(uint32_t address, int *width, int *height, uint64_t *mark) {
    __try {
        const auto *image = reinterpret_cast<const uint8_t *>(address);
        *width = shortAt(image + 8);
        *height = shortAt(image + 10);
        if (*width <= 0 || *height <= 0 || *width > kLargest || *height > kLargest) return false;
        uint64_t m = 0xcbf29ce484222325;
        auto add = [&m](uint32_t v) { m = (m ^ v) * 0x100000001b3; };
        add(*width << 16 | *height);
        const uint8_t *row = image + 12;
        for (int y = 0; y < *height; ++y) {
            const int runs = shortAt(row);
            if (runs < 0 || runs > *width) return false;
            const uint8_t *pixels = pointerAt(row + 2);
            row += 6;
            add(runs);
            int before = 0;
            for (int i = 0; i < runs; ++i, row += 4) {
                const int start = shortAt(row), length = shortAt(row + 2);
                if (start < 0 || length < 0 || start + length > *width) return false;
                if (length) add(start << 16 | length), add(shortAt(pixels + (before + length / 2) * 2));
                before += length;
            }
            if (before) add(shortAt(pixels) << 16 | static_cast<uint16_t>(shortAt(pixels + (before / 3) * 2)));
            row += 2;
        }
        *mark = m;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Whether two sprites cover exactly the same pixels, whatever their colours.
bool sameShape(uint32_t first, uint32_t second) {
    __try {
        const auto *a = reinterpret_cast<const uint8_t *>(first), *b = reinterpret_cast<const uint8_t *>(second);
        if (memcmp(a + 8, b + 8, 4)) return false;
        const int height = shortAt(a + 10);
        a += 12;
        b += 12;
        for (int y = 0; y < height; ++y) {
            const int runs = shortAt(a);
            if (runs < 0 || runs != shortAt(b) || memcmp(a + 6, b + 6, size_t(runs) * 4)) return false;
            a += 8 + runs * 4;
            b += 8 + runs * 4;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Draws a sprite that examineSprite accepted onto `target`, which is at least as large. In the files, and in the layers of the
// figures, rows hold the distance of their pixels from the first one (the image has its place at +4) instead of an address.
bool decodeSprite(uint32_t address, uint32_t *target, int pitch, int maxWidth, int maxHeight, bool distances = false) {
    __try {
        const auto *image = reinterpret_cast<const uint8_t *>(address);
        const uint32_t base = distances ? address + reinterpret_cast<uint32_t>(pointerAt(image + 4)) : 0;
        const int height = std::min<int>(shortAt(image + 10), maxHeight);
        const uint8_t *row = image + 12;
        for (int y = 0; y < height; ++y) {
            const int runs = shortAt(row);
            const uint8_t *pixels = pointerAt(row + 2) + base;
            row += 6;
            for (int i = 0; i < runs; ++i, row += 4) {
                const int start = shortAt(row), length = shortAt(row + 2);
                for (int x = 0; x < length; ++x, pixels += 2)
                    if (start + x >= 0 && start + x < maxWidth) target[size_t(y) * pitch + start + x] = expanded(static_cast<uint16_t>(shortAt(pixels)));
            }
            row += 2;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool examineTile(uint32_t address, uint64_t *mark) {
    __try {
        const auto *pixels = reinterpret_cast<const uint32_t *>(address);
        uint64_t m = 0xcbf29ce484222325;
        for (int i = 0; i < kTile * kTile / 2; i += 31) m = (m ^ pixels[i]) * 0x100000001b3;
        *mark = m;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool decodeTile(uint32_t address, uint32_t *target) {
    __try {
        const auto *pixels = reinterpret_cast<const uint16_t *>(address);
        for (int i = 0; i < kTile * kTile; ++i) target[i] = expanded(pixels[i]);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// --- loading -----------------------------------------------------------------------------------------------------

struct Known { uint64_t mark = 0; std::shared_ptr<HdImage> image; };
std::unordered_map<uint64_t, Known> g_images;   // by address, floor by both addresses
int g_picture = 0;

struct Layer { uint64_t source; int x, y, width, height; };     // place in the figure
struct Figure { uint64_t mark = 0; std::vector<Layer> layers; };
std::unordered_map<uint32_t, Figure> g_stacked;     // by address of the stacked image

std::unordered_map<uint32_t, uint32_t> g_changed;   // copies with an effect, and the image each was made from

std::unordered_map<uint64_t, std::shared_ptr<HdImage>> g_texts;    // by content, also images the game shows only a part of

struct Part { std::vector<uint32_t> pixels; int width = 0, height = 0; };
struct Cut { uint64_t mark = 0; Part image; RECT rest{}; };
std::unordered_map<uint32_t, Cut> g_cuts;   // by address of the result

struct Job {
    std::weak_ptr<HdImage> image;
    std::vector<uint32_t> pixels;
    bool floor;
    ComPtr<ID3D11Device> device;
    std::vector<Layer> layers;      // of a figure, else empty
    bool text = false;
};
std::mutex g_lock;
std::condition_variable g_wake;
std::deque<Job> g_jobs;
std::atomic<uint64_t> g_bytes{0};
std::atomic<int> g_found{0}, g_missing{0};

// Windows hands out at least 64 KB per texture, and on a GPU without memory of its own it comes out of the addresses of the game.
uint32_t occupied(uint32_t bytes) { return (bytes + 0xffff) & ~0xffffu; }

struct OwnImage : HdImage {
    std::atomic<uint32_t> bytes{0};
    void count(uint32_t size) {
        bytes += occupied(size);
        g_bytes += occupied(size);
    }
    // The layers of a figure go as soon as they are stacked.
    std::atomic<uint32_t> layerBytes{0};
    void countLayer(uint32_t size) {
        layerBytes += occupied(size);
        count(size);
    }
    void dropLayers() {
        const uint32_t size = layerBytes.exchange(0);
        bytes -= size;
        g_bytes -= size;
    }
    ~OwnImage() { g_bytes -= bytes; }
};

// Some errors repeat for every image.
void logSome(const char *what, int width, int height) {
    static std::atomic<int> count{0};
    if (++count <= 10) logLine("%s, image %dx%d", what, width, height);
}

bool createTexture(ID3D11Device *device, const Place &p, ComPtr<ID3D11ShaderResourceView> *view) {
    std::vector<uint8_t> data(p.size);
    if (!readAt(p.file, p.offset, data.data(), p.size)) {
        logSome("reading from a pack failed", p.width, p.height);
        return false;
    }
    D3D11_SUBRESOURCE_DATA levels[kMips]{};
    uint32_t offset = 0;
    for (uint32_t level = 0; level < kMips; ++level) {
        levels[level].pSysMem = data.data() + offset;
        levels[level].SysMemPitch = ((p.hdWidth >> level) + 3) / 4 * 16;
        offset += levelSize(p.hdWidth, p.hdHeight, level);
    }
    D3D11_TEXTURE2D_DESC d{};
    d.Width = p.hdWidth;
    d.Height = p.hdHeight;
    d.MipLevels = kMips;
    d.ArraySize = 1;
    d.Format = DXGI_FORMAT_BC7_UNORM;
    d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_IMMUTABLE;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> texture;
    HRESULT hr = device->CreateTexture2D(&d, levels, &texture);
    if (SUCCEEDED(hr)) hr = device->CreateShaderResourceView(texture.Get(), nullptr, view->ReleaseAndGetAddressOf());
    if (FAILED(hr)) logSome("creating an HD texture failed", p.width, p.height);
    return SUCCEEDED(hr);
}

// All layers or none: next to the others a layer of the original would stand out.
void loadFigure(const Job &job, OwnImage &image) {
    // Whatever ends this early, the layers loaded so far are gone and must not stay in the count.
    struct Count {
        OwnImage &image;
        bool keep = false;
        ~Count() { if (!keep) image.dropLayers(); }
    } count{image};
    std::vector<HdLayer> layers;
    bool complete = true;
    for (const Layer &layer : job.layers) {
        const auto found = std::lower_bound(g_figures.begin(), g_figures.end(), layer.source,
                                            [](const FigureEntry &e, uint64_t source) { return e.source < source; });
        Entry e;
        if (found == g_figures.end() || found->source != layer.source) {
            ++g_missing;
            if (g_settings.testInput)
                logLine("no HD: layer %zu of a figure, %dx%d, %016llx", size_t(&layer - job.layers.data()), layer.width,
                        layer.height, layer.source);
            complete = false;
            continue;
        }
        const FigurePack &pack = g_figurePacks[found->pack];
        if (!readAt(pack.file, pack.table + found->number * uint64_t(sizeof e), &e, sizeof e) || e.source != layer.source ||
            e.width != layer.width || e.height != layer.height || (e.size && !fits(e, pack.end))) {
            logSome("an entry of a figure does not fit", layer.width, layer.height);
            return;
        }
        if (!e.size || !complete) continue;  // fully transparent, or only looking for what else is missing
        HdLayer hd;
        if (!createTexture(job.device.Get(), placeOf(pack.file, e), &hd.texture)) return;
        image.countLayer(e.size);
        hd.left = layer.x + e.left;
        hd.top = layer.y + e.top;
        layers.push_back(std::move(hd));
    }
    if (!complete) return;
    image.layers = std::move(layers);
    count.keep = true;
    image.layersReady.store(true, std::memory_order_release);
    ++g_found;
}

// Enlarges a text and makes a texture of it.
void loadText(ID3D11Device *device, const std::vector<uint32_t> &pixels, OwnImage &image) {
    const std::vector<uint32_t> large = smoothText(pixels, image.width, image.height);
    const int width = (image.width + 2 * kTextMargin) * kTextScale, height = (image.height + 2 * kTextMargin) * kTextScale;
    std::vector<uint32_t> smaller[kMips - 1];
    D3D11_SUBRESOURCE_DATA levels[kMips]{{large.data(), UINT(width) * 4, 0}};
    const uint32_t *from = large.data();
    uint32_t bytes = uint32_t(width) * height * 4;
    for (uint32_t level = 1; level < kMips; ++level) {
        const int w = width >> level, h = height >> level;
        std::vector<uint32_t> &to = smaller[level - 1];
        to.resize(size_t(w) * h);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const uint32_t *four = from + size_t(y) * 2 * w * 2 + x * 2;
                uint32_t mean = 0;
                for (int shift = 0; shift < 32; shift += 8)
                    mean |= ((four[0] >> shift & 255) + (four[1] >> shift & 255) + (four[w * 2] >> shift & 255) + (four[w * 2 + 1] >> shift & 255) + 2) / 4 << shift;
                to[size_t(y) * w + x] = mean;
            }
        from = to.data();
        levels[level] = {from, UINT(w) * 4, 0};
        bytes += uint32_t(w) * h * 4;
    }
    D3D11_TEXTURE2D_DESC d{};
    d.Width = width;
    d.Height = height;
    d.MipLevels = kMips;
    d.ArraySize = 1;
    d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_IMMUTABLE;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> texture;
    HRESULT hr = device->CreateTexture2D(&d, levels, &texture);
    if (SUCCEEDED(hr)) hr = device->CreateShaderResourceView(texture.Get(), nullptr, &image.hd);
    if (FAILED(hr)) {
        logSome("creating the texture of a text failed", image.width, image.height);
        return;
    }
    image.count(bytes);
    image.left = image.top = -kTextMargin;
    image.hdWidth = width;
    image.hdHeight = height;
    image.figure = true;    // colours multiplied by their opacity
    image.ready.store(true, std::memory_order_release);
}

void load(Job &job) {
    const auto image = std::static_pointer_cast<OwnImage>(job.image.lock());
    if (!image) return;
    if (job.text) {
        loadText(job.device.Get(), job.pixels, *image);
        return;
    }
    if (!job.layers.empty()) {
        loadFigure(job, *image);
        return;
    }
    const auto &places = job.floor ? g_floor : g_sprites;
    const auto found = places.find(digest(job.pixels, image->width, image->height, job.floor));
    if (found == places.end() || found->second.width != image->width || found->second.height != image->height) {
        ++g_missing;
        if (g_settings.testInput) logLine("no HD: %s %dx%d", job.floor ? "floor" : "sprite", image->width, image->height);
        return;
    }
    const Place &p = found->second;
    if (!createTexture(job.device.Get(), p, &image->hd)) return;
    image->count(p.size);
    image->left = p.left;
    image->top = p.top;
    image->hdWidth = p.hdWidth;
    image->hdHeight = p.hdHeight;
    image->ready.store(true, std::memory_order_release);
    ++g_found;
}

void loadingThread() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    for (;;) {
        Job job;
        {
            std::unique_lock<std::mutex> lock(g_lock);
            g_wake.wait(lock, [] { return !g_jobs.empty(); });
            job = std::move(g_jobs.front());
            g_jobs.pop_front();
        }
        try {
            load(job);
        } catch (const std::bad_alloc &) { // the addresses of the game are scarce; the original stays
            logSome("no memory for an HD texture", 0, 0);
        }
    }
}

// An image with the pixels of the original as its texture.
std::shared_ptr<OwnImage> originalImage(ID3D11Device *device, int width, int height, const std::vector<uint32_t> &pixels) {
    auto image = std::make_shared<OwnImage>();
    image->width = width;
    image->height = height;
    D3D11_TEXTURE2D_DESC d{};
    d.Width = width;
    d.Height = height;
    d.MipLevels = d.ArraySize = 1;
    d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_IMMUTABLE;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    const D3D11_SUBRESOURCE_DATA data{pixels.data(), UINT(width) * 4, 0};
    ComPtr<ID3D11Texture2D> texture;
    if (FAILED(device->CreateTexture2D(&d, &data, &texture)) ||
        FAILED(device->CreateShaderResourceView(texture.Get(), nullptr, &image->original))) {
        logSome("creating a texture failed", width, height);
        return nullptr;
    }
    image->lastUsed = g_picture;
    image->count(uint32_t(width) * height * 4);
    return image;
}

std::shared_ptr<HdImage> addImage(ID3D11Device *device, uint64_t key, uint64_t mark, int width, int height,
                                  std::vector<uint32_t> pixels, bool floor, std::vector<Layer> layers = {}) {
    const auto image = originalImage(device, width, height, pixels);
    if (!image) return nullptr;
    g_images[key] = {mark, image};
    {
        std::lock_guard<std::mutex> lock(g_lock);
        g_jobs.push_back({image, std::move(pixels), floor, device, std::move(layers)});
    }
    g_wake.notify_one();
    return image;
}

std::shared_ptr<HdImage> known(uint64_t key, uint64_t mark) {
    const auto found = g_images.find(key);
    if (found == g_images.end() || found->second.mark != mark) return nullptr;
    found->second.image->lastUsed = g_picture;
    return found->second.image;
}

} // namespace

bool openPacks() {
    if (g_opened) return packsAvailable();
    g_opened = true;
    WIN32_FIND_DATAA found;
    const HANDLE search = FindFirstFileA((g_settings.hdPath + "\\*.ddhd").c_str(), &found);
    if (search != INVALID_HANDLE_VALUE) {
        do openPack(g_settings.hdPath + "\\" + found.cFileName);
        while (FindNextFileA(search, &found));
        FindClose(search);
    }
    g_figures.shrink_to_fit();
    std::sort(g_figures.begin(), g_figures.end(), [](const FigureEntry &a, const FigureEntry &b) { return a.source < b.source; });
    logLine("HD packs in %s: %zu images, %zu floor pieces, %zu layers of figures", g_settings.hdPath.c_str(), g_sprites.size(),
            g_floor.size(), g_figures.size());
    std::thread(loadingThread).detach();    // without packs it still smooths the texts and empties the queue
    return packsAvailable();
}

bool packsAvailable() { return !g_sprites.empty() || !g_floor.empty() || !g_figures.empty(); }

bool hasPackImage(int bank, int index) { return g_byNumber.count(numberOf(bank, index)) != 0; }

std::shared_ptr<HdImage> packImage(ID3D11Device *device, int bank, int index) {
    const auto found = g_byNumber.find(numberOf(bank, index));
    if (found == g_byNumber.end()) return nullptr;
    const Place &p = found->second;
    auto image = std::make_shared<OwnImage>();
    if (!createTexture(device, p, &image->hd)) return nullptr;
    image->count(p.size);
    image->width = p.width;
    image->height = p.height;
    image->left = p.left;
    image->top = p.top;
    image->hdWidth = p.hdWidth;
    image->hdHeight = p.hdHeight;
    image->ready.store(true, std::memory_order_release);
    return image;
}

std::shared_ptr<HdImage> spriteImage(ID3D11Device *device, uint32_t address) {
    int width, height;
    uint64_t mark;
    // The packs know the image without the effect. What the effect does to its colours comes with the light.
    const auto changed = g_changed.find(address);
    if (changed != g_changed.end() && sameShape(address, changed->second)) address = changed->second;
    if (address < 0x10000 || !examineSprite(address, &width, &height, &mark)) return nullptr;
    if (auto image = known(address, mark)) return image;
    std::vector<uint32_t> pixels(size_t(width) * height);
    if (!decodeSprite(address, pixels.data(), width, width, height)) return nullptr;
    const auto figure = g_stacked.find(address);
    const bool layered = figure != g_stacked.end() && figure->second.mark == mark;
    return addImage(device, address, mark, width, height, std::move(pixels), false,
                    layered ? figure->second.layers : std::vector<Layer>());
}

// The layer as the packs know it. False if the memory holds something else.
static bool readLayer(uint32_t address, Layer *layer) {
    __try {
        layer->width = shortAt(reinterpret_cast<const uint8_t *>(address) + 8);
        layer->height = shortAt(reinterpret_cast<const uint8_t *>(address) + 10);
        return layer->width > 0 && layer->height > 0 && layer->width <= 1024 && layer->height <= 1024;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Reads a sprite. False if the memory holds something else.
static bool readPart(uint32_t address, bool distances, Part *part) {
    uint64_t mark;
    Layer size;
    if (address < 0x10000) return false;
    if (distances ? !readLayer(address, &size) : !examineSprite(address, &size.width, &size.height, &mark)) return false;
    part->width = size.width;
    part->height = size.height;
    part->pixels.assign(size_t(size.width) * size.height, 0);
    return decodeSprite(address, part->pixels.data(), size.width, size.width, size.height, distances);
}

static std::shared_ptr<HdImage> imageByContent(ID3D11Device *device, std::vector<uint32_t> pixels, int width, int height, bool text) {
    uint64_t key = 0xcbf29ce484222325 ^ (uint64_t(width) << 32 | uint32_t(height) << 1 | uint32_t(text));
    for (const uint32_t p : pixels) key = (key ^ p) * 0x100000001b3;
    if (const auto found = g_texts.find(key); found != g_texts.end() && found->second->width == width && found->second->height == height) {
        found->second->lastUsed = g_picture;
        return found->second;
    }
    const auto image = originalImage(device, width, height, pixels);
    if (!image) return nullptr;
    g_texts[key] = image;
    if (text && width * height > kLargestText) return image;
    // Lines at once, otherwise a changing number would flicker. Whole pages take too long for that.
    static int picture = 0, left = 0;
    if (picture != g_picture) left = kTextAtOnce;
    picture = g_picture;
    if (text && width * height <= left) {
        left -= width * height;
        try {
            loadText(device, pixels, *image);
        } catch (const std::bad_alloc &) { // the original stays
            logSome("no memory for a text", width, height);
        }
        return image;
    }
    {
        std::lock_guard<std::mutex> lock(g_lock);
        g_jobs.push_back({image, std::move(pixels), false, device, {}, text});
    }
    g_wake.notify_one();
    return image;
}

std::shared_ptr<HdImage> textImage(ID3D11Device *device, uint32_t address) {
    Part part;
    if (!readPart(address, false, &part)) return nullptr;
    // Pictures between the texts have no holes.
    if (std::all_of(part.pixels.begin(), part.pixels.end(), [](uint32_t p) { return p >> 24; })) return nullptr;
    return imageByContent(device, std::move(part.pixels), part.width, part.height, true);
}

void __cdecl cutImage(uint32_t image, uint32_t shape, uint32_t *result, int *size, int dx, int dy, uint32_t flags, uint32_t mode) {
    using CutFn = void(__cdecl *)(uint32_t, uint32_t, uint32_t *, int *, int, int, uint32_t, uint32_t);
    Cut cut;
    bool known = false;
    try {
        known = packsAvailable() && readPart(image, false, &cut.image);     // before the call, the result may take its place
    } catch (const std::bad_alloc &) { // the original stays
    }
    if (result) g_cuts.erase(*result);
    reinterpret_cast<CutFn>(0x559340)(image, shape, result, size, dx, dy, flags, mode);
    int width, height;
    if (!known || !result || !examineSprite(*result, &width, &height, &cut.mark)) return;
    if (width * height > kLargestCut) return;
    try {
        Part left;
        if (!readPart(*result, false, &left) || left.width != cut.image.width || left.height != cut.image.height) return;
        // Only what is the same image within a rectangle. The function can do more, but nothing else was seen.
        RECT &rest = cut.rest;
        rest = {width, height, 0, 0};
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
                if (left.pixels[size_t(y) * width + x] >> 24)
                    rest = {std::min<LONG>(rest.left, x), std::min<LONG>(rest.top, y), std::max<LONG>(rest.right, x + 1), std::max<LONG>(rest.bottom, y + 1)};
        for (LONG y = rest.top; y < rest.bottom; ++y)
            for (LONG x = rest.left; x < rest.right; ++x)
                if (left.pixels[size_t(y) * width + x] != cut.image.pixels[size_t(y) * width + x]) return;
        if (g_cuts.size() > 500) g_cuts.clear();   // most belong to images freed long ago; the others stay without HD
        g_cuts[*result] = std::move(cut);
    } catch (const std::bad_alloc &) {
    }
}

std::shared_ptr<HdImage> uncutImage(ID3D11Device *device, uint32_t address, RECT *rest) {
    const auto found = g_cuts.find(address);
    int width, height;
    uint64_t mark;
    if (found == g_cuts.end() || !examineSprite(address, &width, &height, &mark) || mark != found->second.mark) return nullptr;
    *rest = found->second.rest;
    const Part &image = found->second.image;
    return imageByContent(device, image.pixels, image.width, image.height, false);
}

uint32_t __fastcall applyEffects(void *self, void *, uint32_t image, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    using EffectsFn = uint32_t(__thiscall *)(void *, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
    const uint32_t result = reinterpret_cast<EffectsFn>(0x4903a0)(self, image, a, b, c, d);
    if (result && result != image && packsAvailable()) {
        try {
            g_changed[result] = image;
        } catch (const std::bad_alloc &) { // the original stays
        }
    }
    return result;
}

void finishFigure(HdImage &image, ID3D11ShaderResourceView *stacked) {
    image.layers.clear();
    image.layersReady = false;
    static_cast<OwnImage &>(image).dropLayers();
    if (!stacked) return;
    image.hd = stacked;
    image.hdWidth = image.width * 4;
    image.hdHeight = image.height * 4;
    image.figure = true;
    static_cast<OwnImage &>(image).count(uint32_t(image.width) * image.height * (16 + 4 + 1) * 4);
    image.ready.store(true, std::memory_order_release);
}

static void noteFigure(uint32_t address, const uint32_t *layers, const int *x, const int *y, int count, int left, int top) {
    int width, height;
    Figure figure;
    if (count < 1 || count > kFigureLayers || !examineSprite(address, &width, &height, &figure.mark)) return;
    for (int i = 0; i < count; ++i) {
        Layer layer{0, x[i] - left, y[i] - top, 0, 0};
        if (!readLayer(layers[i], &layer)) return;
        std::vector<uint32_t> pixels(size_t(layer.width) * layer.height);
        if (!decodeSprite(layers[i], pixels.data(), layer.width, layer.width, layer.height, true)) return;
        layer.source = digest(pixels, layer.width, layer.height, false);
        figure.layers.push_back(layer);
    }
    if (g_stacked.size() > 20000) g_stacked.clear();    // most belong to images freed long ago; the others stay without HD
    g_stacked[address] = std::move(figure);
}

void *__fastcall stackLayers(void *self, void *, const uint32_t *layers, const int *x, const int *y, int count, int *left, int *top) {
    using StackFn = void *(__thiscall *)(void *, const uint32_t *, const int *, const int *, int, int *, int *);
    void *image = reinterpret_cast<StackFn>(0x557dd0)(self, layers, x, y, count, left, top);
    if (!image || g_figures.empty()) return image;
    // Also while HD is off: the game stacks an image only once, and HD may be switched on later.
    const auto address = reinterpret_cast<uint32_t>(image);
    g_stacked.erase(address);
    try {
        noteFigure(address, layers, x, y, count, *left, *top);
    } catch (const std::bad_alloc &) { // the original stays
    }
    return image;
}

std::shared_ptr<HdImage> floorImage(ID3D11Device *device, uint32_t base, uint32_t overlay) {
    uint64_t mark, second = 0;
    int width, height;
    if (base < 0x10000 || !examineTile(base, &mark)) return nullptr;
    if (overlay && !examineSprite(overlay, &width, &height, &second)) overlay = 0;
    mark ^= second * 3;
    const uint64_t key = uint64_t(base) << 32 | (overlay ? overlay : 1); // sprites have nothing in the upper half
    if (auto image = known(key, mark)) return image;
    std::vector<uint32_t> pixels(kTile * kTile);
    if (!decodeTile(base, pixels.data())) return nullptr;
    if (overlay) decodeSprite(overlay, pixels.data(), kTile, kTile, kTile);
    return addImage(device, key, mark, kTile, kTile, std::move(pixels), true);
}

void trimImages(bool enabled) {
    ++g_picture;
    g_changed.clear();      // the game applies its effects again for every picture, and memory gets reused
    if (g_picture % 2000 == 0)
        logLine("HD: %zu images and %zu texts known, %d loaded, %d without HD, %llu MB", g_images.size(), g_texts.size(), g_found.load(), g_missing.load(),
                g_bytes.load() >> 20);
    if (g_picture % 20) return;
    if (!enabled) { // half a minute, so that switching back and forth to compare stays quick
        for (auto i = g_images.begin(); i != g_images.end();)
            i = g_picture - i->second.image->lastUsed > kIdle ? g_images.erase(i) : std::next(i);
    }
    for (auto i = g_texts.begin(); i != g_texts.end();) {
        const HdImage &image = *i->second;
        const bool fromPack = image.ready.load(std::memory_order_acquire) && !image.figure;
        i = g_picture - image.lastUsed > (fromPack ? kIdle : kPlainIdle) ? g_texts.erase(i) : std::next(i);
    }
    // The game builds some images of the interface anew all the time. They must not push out what has an HD version.
    for (auto i = g_images.begin(); i != g_images.end();) {
        const HdImage &image = *i->second.image;
        const bool plain = !image.ready.load(std::memory_order_acquire) && !image.layersReady.load(std::memory_order_acquire);
        i = plain && g_picture - image.lastUsed > kPlainIdle ? g_images.erase(i) : std::next(i);
    }
    MEMORYSTATUSEX memory{sizeof memory};
    GlobalMemoryStatusEx(&memory);
    uint64_t limit = uint64_t(g_settings.hdMemory) << 20;
    if (memory.ullTotalVirtual <= 0x80000000ull) limit = std::min(limit, kSmallLimit);  // div.exe without build.ps1 -Install
    // The game itself needs room to load the next area.
    if (memory.ullAvailVirtual < kReserve) limit = std::min(limit, g_bytes.load() / 2);
    if (g_bytes <= limit) return;
    for (auto i = g_texts.begin(); i != g_texts.end();) i = g_picture - i->second->lastUsed > 1 ? g_texts.erase(i) : std::next(i);
    const uint64_t before = g_bytes;
    std::vector<std::pair<int, uint64_t>> old;
    for (const auto &[key, entry] : g_images)
        if (g_picture - entry.image->lastUsed > 40) old.push_back({entry.image->lastUsed, key});
    std::sort(old.begin(), old.end());
    for (const auto &[used, key] : old) {
        if (g_bytes <= limit * 3 / 4) break;
        g_images.erase(key);
    }
    static int count = 0;
    const uint64_t after = g_bytes;     // the loading thread goes on meanwhile
    if (after + (1 << 20) <= before && ++count <= 20)
        logLine("HD: %llu of %llu MB released, %llu MB of addresses were free", (before - after) >> 20, before >> 20,
                memory.ullAvailVirtual >> 20);
}

void forgetImages() {
    std::lock_guard<std::mutex> lock(g_lock);
    g_jobs.clear();
    g_images.clear();
    g_texts.clear();
}
