#include "text_images.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

// A letter is a core with an outline, both with hard edges in 16-bit colours. How much of a pixel belongs to the core follows from its
// colour. Core and outline are enlarged as masks of their own, made steep again and then coloured. The core keeps the shading of
// the large golden letters, because its colour is taken from the surroundings of each pixel.
namespace {

struct Colour { float r, g, b; };
Colour operator-(Colour a, Colour b) { return {a.r - b.r, a.g - b.g, a.b - b.b}; }
float dot(Colour a, Colour b) { return a.r * b.r + a.g * b.g + a.b * b.b; }
float brightness(Colour c) { return dot(c, {0.299f, 0.587f, 0.114f}); }

float quantile(std::vector<float> values, float part) {
    if (values.empty()) return 0;
    const auto at = values.begin() + static_cast<ptrdiff_t>(part * (values.size() - 1) + 0.5f);
    std::nth_element(values.begin(), at, values.end());
    return *at;
}

Colour median(const std::vector<Colour> &colours) {
    std::vector<float> channel[3];
    for (const Colour &c : colours) {
        channel[0].push_back(c.r);
        channel[1].push_back(c.g);
        channel[2].push_back(c.b);
    }
    return {quantile(channel[0], 0.5f), quantile(channel[1], 0.5f), quantile(channel[2], 0.5f)};
}

struct Plane {
    int width, height;
    std::vector<float> at;
    Plane(int w, int h) : width(w), height(h), at(size_t(w) * h) {}
    float *row(int y) { return at.data() + size_t(std::clamp(y, 0, height - 1)) * width; }
};

// Large buffers that stay for the next text: fresh memory took longer than the calculation. One set per thread.
struct Buffers { std::vector<float> wide, core, alpha, colour; };
thread_local Buffers g_buffers;
constexpr size_t kKept = 1 << 20;   // numbers per buffer; what a whole page needs is given back

// Softens with the weights of the direct neighbours, then enlarges with a cubic curve into `result`.
void enlarge(Plane plane, float neighbour, std::vector<float> &result) {
    const int w = plane.width, h = plane.height;
    const float middle = 1 / (1 + 2 * neighbour), side = neighbour * middle;
    Plane soft(w, h);
    for (int y = 0; y < h; ++y) {
        const float *in = plane.row(y);
        for (int x = 0; x < w; ++x) soft.row(y)[x] = in[x] * middle + (in[std::max(x - 1, 0)] + in[std::min(x + 1, w - 1)]) * side;
    }
    for (int y = 0; y < h; ++y) {
        const float *above = soft.row(y - 1), *here = soft.row(y), *below = soft.row(y + 1);
        float *out = plane.row(y);
        for (int x = 0; x < w; ++x) out[x] = here[x] * middle + (above[x] + below[x]) * side;
    }
    float weights[kTextScale][4];
    int first[kTextScale];
    for (int i = 0; i < kTextScale; ++i) {
        const float position = (i + 0.5f) / kTextScale - 0.5f, base = std::floor(position), t = position - base, t2 = t * t, t3 = t2 * t;
        first[i] = static_cast<int>(base) - 1;
        const float curve[] = {-0.5f * t3 + t2 - 0.5f * t, 1.5f * t3 - 2.5f * t2 + 1, -1.5f * t3 + 2 * t2 + 0.5f * t, 0.5f * t3 - 0.5f * t2};
        std::copy(curve, curve + 4, weights[i]);
    }
    const int width = w * kTextScale;
    std::vector<float> &wide = g_buffers.wide;
    wide.resize(size_t(width) * h);
    const auto wideRow = [&](int y) { return wide.data() + size_t(std::clamp(y, 0, h - 1)) * width; };
    std::vector<float> line(size_t(w) + 4);     // with two more pixels on each side
    for (int y = 0; y < h; ++y) {
        const float *row = plane.row(y);
        std::copy(row, row + w, line.begin() + 2);
        line[0] = line[1] = row[0];
        line[size_t(w) + 2] = line[size_t(w) + 3] = row[w - 1];
        for (int i = 0; i < kTextScale; ++i) {
            const float *in = line.data() + 2 + first[i], a = weights[i][0], b = weights[i][1], c = weights[i][2], d = weights[i][3];
            float *out = wideRow(y) + i;
            for (int x = 0; x < w; ++x) out[x * kTextScale] = in[x] * a + in[x + 1] * b + in[x + 2] * c + in[x + 3] * d;
        }
    }
    result.resize(size_t(width) * h * kTextScale);
    for (int y = 0; y < h; ++y)
        for (int i = 0; i < kTextScale; ++i) {
            const float *in0 = wideRow(y + first[i]), *in1 = wideRow(y + first[i] + 1), *in2 = wideRow(y + first[i] + 2),
                        *in3 = wideRow(y + first[i] + 3);
            const float a = weights[i][0], b = weights[i][1], c = weights[i][2], d = weights[i][3];
            float *__restrict out = result.data() + size_t(y * kTextScale + i) * width;
            for (int x = 0; x < width; ++x) out[x] = in0[x] * a + in1[x] * b + in2[x] * c + in3[x] * d;
        }
}

float steep(float value) { return std::clamp((value - 0.5f) * 2.6f + 0.5f, 0.0f, 1.0f); }

// Light letters have a black outline, those on paper one in the colour of the paper. Measured on all 61 fonts of the game: the
// dark part of the border has at most 0.24 of the brightness of the core for the first kind, and at least 0.99 for the second.
Colour outlineOf(const std::vector<Colour> &border, const std::vector<Colour> &inside) {
    if (border.empty()) return {};
    std::vector<float> bright, core;
    for (const Colour &c : border) bright.push_back(brightness(c));
    for (const Colour &c : inside) core.push_back(brightness(c));
    const float middle = core.empty() ? quantile(bright, 0.8f) : quantile(core, 0.5f), high = quantile(bright, 0.8f);
    if (quantile(bright, 0.1f) < 0.6f * middle || high < 1.1f * middle) return {};
    std::vector<Colour> paper;
    for (const Colour &c : border)
        if (brightness(c) >= high) paper.push_back(c);
    return median(paper);
}

} // namespace

std::vector<uint32_t> smoothText(const std::vector<uint32_t> &pixels, int width, int height) {
    constexpr int kBorder = 3;      // around the image while working, more than the reach of the filters
    const int w = width + 2 * kBorder, h = height + 2 * kBorder;
    const size_t count = size_t(w) * h;
    std::vector<Colour> colours(count);
    std::vector<uint8_t> visible(count);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            const uint32_t p = pixels[size_t(y) * width + x];
            const size_t i = size_t(y + kBorder) * w + x + kBorder;
            visible[i] = p >> 24 != 0;
            if (visible[i]) colours[i] = {float(p & 255), float(p >> 8 & 255), float(p >> 16 & 255)};
        }
    std::vector<Colour> border, inside;
    for (size_t i = 0; i < count; ++i) {
        if (!visible[i]) continue;
        const bool inner = visible[i - 1] && visible[i + 1] && visible[i - w] && visible[i + w];
        (inner ? inside : border).push_back(colours[i]);
    }
    const Colour outline = outlineOf(border, inside);
    // The further a colour is from the outline, the more of the pixel belongs to the core. How far a full one is follows from the
    // surroundings, because a text may have several colours.
    std::vector<float> distance(count);
    float furthest = 0;
    for (size_t i = 0; i < count; ++i)
        if (visible[i]) furthest = std::max(furthest, distance[i] = std::sqrt(dot(colours[i] - outline, colours[i] - outline)));
    const bool flat = furthest < 30;    // black without an outline: only the shape counts
    if (flat)
        for (size_t i = 0; i < count; ++i) distance[i] = visible[i];
    auto furthestAround = [&](int x, int y, int reach) {
        size_t best = 0;                // the first pixel is never visible
        for (int fromY = y - reach; fromY <= y + reach; ++fromY)
            for (int fromX = x - reach; fromX <= x + reach; ++fromX) {
                const size_t from = size_t(fromY) * w + fromX;
                if (visible[from] && (!best || distance[from] > distance[best])) best = from;
            }
        return best;
    };
    Plane core(w, h), shape(w, h), red(w, h), green(w, h), blue(w, h);
    std::vector<uint8_t> known(count);
    for (int y = 2; y < h - 2; ++y)
        for (int x = 2; x < w - 2; ++x) {
            const size_t i = size_t(y) * w + x, near = furthestAround(x, y, 1);
            if (!near) continue;
            const float enough = 0.6f * distance[furthestAround(x, y, 2)];
            if (visible[i]) {
                shape.at[i] = 1;
                core.at[i] = std::min(distance[i] / std::max({distance[near], enough, 0.001f}), 1.0f);
            }
            if (distance[near] < enough) continue;
            known[i] = 1;
            red.at[i] = colours[near].r;
            green.at[i] = colours[near].g;
            blue.at[i] = colours[near].b;
        }
    // The colour of the core also around it, for the filters. A few steps are enough, further away nothing is visible.
    for (int step = 0; step < 4; ++step) {
        std::vector<uint8_t> next = known;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const size_t i = size_t(y) * w + x;
                if (known[i]) continue;
                const size_t around[] = {x ? i - 1 : i, x < w - 1 ? i + 1 : i, y ? i - w : i, y < h - 1 ? i + w : i};
                float sum[3]{};
                int number = 0;
                for (const size_t from : around)
                    if (known[from]) {
                        sum[0] += red.at[from];
                        sum[1] += green.at[from];
                        sum[2] += blue.at[from];
                        ++number;
                    }
                if (!number) continue;
                red.at[i] = sum[0] / number;
                green.at[i] = sum[1] / number;
                blue.at[i] = sum[2] / number;
                next[i] = 1;
            }
        known.swap(next);
    }

    // Weights of the neighbours: bells with a width of 0.35 and 0.6 pixels. One colour after the other, to need less memory.
    std::vector<float> &inner = g_buffers.core, &alpha = g_buffers.alpha;
    enlarge(std::move(core), 0.017f, inner);
    enlarge(std::move(shape), 0.25f, alpha);
    for (size_t i = 0; i < inner.size(); ++i) {
        inner[i] = steep(inner[i]);
        alpha[i] = std::max(steep(alpha[i]), inner[i]);
    }
    const int outWidth = (width + 2 * kTextMargin) * kTextScale, outHeight = (height + 2 * kTextMargin) * kTextScale;
    constexpr int kCut = (kBorder - kTextMargin) * kTextScale;
    std::vector<uint32_t> result(size_t(outWidth) * outHeight);
    auto add = [&](const std::vector<float> *channel, float base, int shift) {
        for (int y = 0; y < outHeight; ++y)
            for (int x = 0; x < outWidth; ++x) {
                const size_t from = size_t(y + kCut) * w * kTextScale + x + kCut;
                if (alpha[from] <= 0) continue;
                const float value = channel ? std::clamp(base + ((*channel)[from] - base) * inner[from], 0.0f, 255.0f) : 255.0f;
                result[size_t(y) * outWidth + x] |= static_cast<uint32_t>(static_cast<int>(value * alpha[from] + 0.5f)) << shift;
            }
    };
    const float base[] = {outline.r, outline.g, outline.b};
    Plane *const channels[] = {&red, &green, &blue};
    for (int c = 0; c < 3; ++c) {
        enlarge(std::move(*channels[c]), 0.25f, g_buffers.colour);
        add(&g_buffers.colour, base[c], 8 * c);
    }
    add(nullptr, 0, 24);
    if (g_buffers.colour.size() > kKept) g_buffers = {};
    return result;
}
