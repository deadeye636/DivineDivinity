#include "motion.h"
#include "hd_world.h"
#include "patch.h"
#include "presenter.h"
#include "settings.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <new>
#include <mmsystem.h>
#include <unordered_map>

namespace {

constexpr uintptr_t kAgents = 0x658d50;     // in div.exe 1.0.0.62: object with the figures, array at +0xc, count at +0x10
constexpr uintptr_t kWait = 0x505a20, kWaitCalls[] = {0x4ab513, 0x50a80b};    // the main loop, before the next tick
constexpr int kLongestStep = 24;            // in pixels; anything further is a jump

template <class T> T at(uintptr_t address) { return *reinterpret_cast<const T *>(address); }

unsigned g_tick = 0;
double g_tickTime = 0, g_tickLength = 33;   // ms
double g_picturesPerTick = 1;
int g_pictures = 0;             // since the last tick
POINT g_camera{}, g_cameraBack{};
std::unordered_map<uint32_t, POINT> g_places;
std::vector<Mover> g_movers;
bool g_moving = false;          // smooth motion is wanted
bool g_steps = false;           // something has moved with the last tick

double now() {
    static LARGE_INTEGER frequency{};
    if (!frequency.QuadPart) QueryPerformanceFrequency(&frequency);
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart * 1000.0 / frequency.QuadPart;
}

bool readable(uintptr_t agents) { return agents && at<int>(agents + 0x10) > 0 && at<int>(agents + 0x10) < 100000 && at<uint32_t>(agents + 0xc); }

int countFigures() {
    __try {
        const uintptr_t agents = at<uint32_t>(kAgents);
        return readable(agents) ? at<int>(agents + 0x10) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

uint32_t figure(int i, POINT *place) {
    __try {
        const uint32_t agent = at<uint32_t>(at<uint32_t>(at<uint32_t>(kAgents) + 0xc) + 4 * i);
        if (!agent) return 0;
        *place = {at<int>(agent + 4) + at<int>(agent + 0x1c), at<int>(agent + 8) + at<int>(agent + 0x20)};
        return agent;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// While something moves, the game waits here until its tick of 25 ms is over. That is time for pictures in between.
void __fastcall onWait(uintptr_t timer) {
    if (g_moving && g_steps) {
        static double cost = 8;     // of one picture with the time until the monitor takes it, in ms
        for (int i = 0; i < 8; ++i) {
            const double start = now();
            const int left = at<int>(timer + 8) - static_cast<int>(timeGetTime() - at<uint32_t>(timer + 0x20));
            if (left > 100 || left - cost < 2) break;
            if (!presentAgain(static_cast<int>(left - cost))) break;
            cost += (std::min(now() - start, 60.0) - cost) * 0.1;
        }
        cost *= 0.98;   // try again some time
    }
    reinterpret_cast<void(__thiscall *)(uintptr_t)>(kWait)(timer);
}

bool isStep(int x, int y) { return std::abs(x) <= kLongestStep && std::abs(y) <= kLongestStep; }

} // namespace

void startMotion() {
    static bool started = false;
    if (started) return;
    started = true;
    for (const uintptr_t call : kWaitCalls)
        if (!redirectCall(call, kWait, reinterpret_cast<void *>(&onWait))) logLine("no pictures between the ticks, unknown game version");
}

static void followSteps(unsigned ticks, POINT camera) {
    g_moving = g_settings.smoothMotion && effectsEnabled() && hdEnabled();
    if (!g_moving) return;
    const bool ticked = ticks != g_tick;
    if (!ticked) return;
    g_picturesPerTick += (g_pictures - g_picturesPerTick) * 0.1;
    g_pictures = 0;
    g_tick = ticks;
    const double time = now(), length = time - g_tickTime;
    if (length < 100) g_tickLength += (std::clamp(length, 15.0, 60.0) - g_tickLength) * 0.1;
    g_tickTime = time;
    g_cameraBack = {g_camera.x - camera.x, g_camera.y - camera.y};
    if (length > 200 || !isStep(g_cameraBack.x, g_cameraBack.y)) g_cameraBack = {};
    g_camera = camera;

    static std::unordered_map<uint32_t, POINT> before;
    before.swap(g_places);
    g_places.clear();
    g_movers.clear();
    g_steps = g_cameraBack.x || g_cameraBack.y;
    for (int i = 0, count = countFigures(); i < count; ++i) {
        POINT place;
        const uint32_t agent = figure(i, &place);
        if (!agent || std::abs(place.x - camera.x) > 6000 || std::abs(place.y - camera.y) > 6000) continue;
        g_places[agent] = place;
        const auto old = before.find(agent);
        int x = 0, y = 0;
        if (length < 200 && old != before.end() && isStep(old->second.x - place.x, old->second.y - place.y)) {
            x = old->second.x - place.x;
            y = old->second.y - place.y;
        }
        g_steps |= x || y;
        // Those that stand are listed as well, or their image would be taken for that of a neighbour.
        g_movers.push_back({place.x, place.y, float(x), float(y)});
    }
}

void followMotion(unsigned ticks, POINT camera) {
    try {
        followSteps(ticks, camera);
    } catch (const std::bad_alloc &) {  // this step stays as abrupt as in the original
        g_movers.clear();
        g_cameraBack = {};
        g_steps = false;
    }
}

float motionLeft() {
    ++g_pictures;
    if (!g_moving || g_picturesPerTick < 1.25) return 0;
    return static_cast<float>(1 - std::clamp((now() - g_tickTime) / g_tickLength, 0.0, 1.0));
}

POINT cameraBack() { return g_cameraBack; }
const std::vector<Mover> &movers() { return g_movers; }
