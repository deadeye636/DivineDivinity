#include "gpu_times.h"
#include "settings.h"

#include <wrl/client.h>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace {

constexpr int kFrames = 6, kSteps = 24, kAverage = 200;

struct Frame {
    ComPtr<ID3D11Query> whole, stamps[kSteps];
    const char *names[kSteps]{};
    int count = 0;
    bool waiting = false;
};
Frame g_frames[kFrames];
int g_next = 0, g_measured = 0;
Frame *g_current = nullptr;
bool g_ready = false;
ULONGLONG g_since = 0;
int g_pictures = 0;
std::vector<std::pair<std::string, double>> g_sums;     // in the order of the steps

void collect(ID3D11DeviceContext *context, Frame &frame) {
    D3D11_QUERY_DATA_TIMESTAMP_DISJOINT whole;
    UINT64 before, now;
    if (context->GetData(frame.whole.Get(), &whole, sizeof whole, 0) != S_OK) return;
    frame.waiting = false;
    if (whole.Disjoint || context->GetData(frame.stamps[0].Get(), &before, sizeof before, 0) != S_OK) return;
    for (int i = 1; i < frame.count; ++i) {
        if (context->GetData(frame.stamps[i].Get(), &now, sizeof now, 0) != S_OK) return;
        auto at = g_sums.begin();
        while (at != g_sums.end() && at->first != frame.names[i]) ++at;
        if (at == g_sums.end()) at = g_sums.insert(at, {frame.names[i], 0.0});
        at->second += 1000.0 * (now - before) / whole.Frequency;
        before = now;
    }
    if (++g_measured < kAverage) return;
    std::string line;
    char part[64];
    double sum = 0;
    for (const auto &[name, time] : g_sums) {
        snprintf(part, sizeof part, ", %s %.2f", name.c_str(), time / g_measured);
        line += part;
        sum += time / g_measured;
    }
    const ULONGLONG clock = GetTickCount64();
    logLine("graphics card %.1f ms%s; %.1f pictures per second", sum, line.c_str(), g_since ? 1000.0 * g_pictures / (clock - g_since) : 0.0);
    g_since = clock;
    g_sums.clear();
    g_measured = g_pictures = 0;
}

} // namespace

void startGpuTimes(ID3D11Device *device) {
    if (!g_settings.testInput) return;
    g_ready = true;
    for (Frame &frame : g_frames) {
        const D3D11_QUERY_DESC whole{D3D11_QUERY_TIMESTAMP_DISJOINT, 0}, stamp{D3D11_QUERY_TIMESTAMP, 0};
        g_ready &= SUCCEEDED(device->CreateQuery(&whole, &frame.whole));
        for (auto &query : frame.stamps) g_ready &= SUCCEEDED(device->CreateQuery(&stamp, &query));
    }
}

void stopGpuTimes() {
    g_ready = false;
    g_current = nullptr;
    g_sums.clear();
    g_measured = g_pictures = 0;
    g_since = 0;
    for (Frame &frame : g_frames) frame = {};
}

void beginGpuTimes(ID3D11DeviceContext *context) {
    if (!g_ready) return;
    ++g_pictures;
    Frame &frame = g_frames[g_next];
    if (frame.waiting) collect(context, frame);
    if (frame.waiting) return;      // the card is far behind, this picture is not measured
    g_next = (g_next + 1) % kFrames;
    g_current = &frame;
    frame.count = 0;
    context->Begin(frame.whole.Get());
    gpuStep(context, "start");
}

void gpuStep(ID3D11DeviceContext *context, const char *step) {
    if (!g_current || g_current->count == kSteps) return;
    context->End(g_current->stamps[g_current->count].Get());
    g_current->names[g_current->count++] = step;
}

void endGpuTimes(ID3D11DeviceContext *context) {
    if (!g_current) return;
    context->End(g_current->whole.Get());
    g_current->waiting = true;
    g_current = nullptr;
}
