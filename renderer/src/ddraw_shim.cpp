#include "ddraw_shim.h"
#include "layers.h"
#include "presenter.h"
#include "settings.h"

#include <cstring>
#include <vector>

namespace {

// Everything slash4.dll does not call answers with DDERR_UNSUPPORTED and leaves a note in the log.
HRESULT unsupported(const char *method) {
    logLine("unsupported DirectDraw call: %s", method);
    return DDERR_UNSUPPORTED;
}
#define UNSUPPORTED { return unsupported(__FUNCTION__); }

DDPIXELFORMAT rgb565() {
    DDPIXELFORMAT f{};
    f.dwSize = sizeof f;
    f.dwFlags = DDPF_RGB;
    f.dwRGBBitCount = 16;
    f.dwRBitMask = 0xf800;
    f.dwGBitMask = 0x07e0;
    f.dwBBitMask = 0x001f;
    return f;
}

void describe(DDSURFACEDESC *d, int width, int height) {
    const DWORD size = d->dwSize ? d->dwSize : sizeof *d;
    memset(d, 0, size);
    d->dwSize = size;
    d->dwFlags = DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT | DDSD_PITCH;
    d->dwWidth = width;
    d->dwHeight = height;
    d->lPitch = width * 2;
    d->ddpfPixelFormat = rgb565();
}

template <class Interface> class Counted : public Interface {
public:
    virtual ~Counted() = default;
    STDMETHOD(QueryInterface)(REFIID id, void **out) override {
        logLine("interface %08lx not available", id.Data1); // IDirectDraw4 is only asked for the capabilities
        *out = nullptr;
        return E_NOINTERFACE;
    }
    STDMETHOD_(ULONG, AddRef)() override { return ++references_; }
    STDMETHOD_(ULONG, Release)() override {
        const ULONG left = --references_;
        if (!left) delete this;
        return left;
    }
private:
    ULONG references_ = 1;
};

class Clipper final : public Counted<IDirectDrawClipper> {
public:
    STDMETHOD(GetClipList)(LPRECT, LPRGNDATA, LPDWORD) override UNSUPPORTED
    STDMETHOD(GetHWnd)(HWND *window) override { *window = window_; return DD_OK; }
    STDMETHOD(Initialize)(LPDIRECTDRAW, DWORD) override { return DD_OK; }
    STDMETHOD(IsClipListChanged)(BOOL *changed) override { *changed = FALSE; return DD_OK; }
    STDMETHOD(SetClipList)(LPRGNDATA, DWORD) override UNSUPPORTED
    STDMETHOD(SetHWnd)(DWORD, HWND window) override { window_ = window; return DD_OK; }
private:
    HWND window_ = nullptr;
};

// The brightness setting of the game.
class GammaControl final : public Counted<IDirectDrawGammaControl> {
public:
    STDMETHOD(GetGammaRamp)(DWORD, LPDDGAMMARAMP) override UNSUPPORTED
    STDMETHOD(SetGammaRamp)(DWORD, LPDDGAMMARAMP ramp) override {
        setGammaRamp(ramp->red, ramp->green, ramp->blue);
        return DD_OK;
    }
};

class Surface final : public Counted<IDirectDrawSurface> {
public:
    Surface(int width, int height) : width_(width), height_(height), pixels_(size_t(width) * height) {}
    ~Surface() override { if (back_) back_->Release(); }

    void attach(Surface *back) { back_ = back; }
    SurfaceView view() { return {pixels_.data(), width_, height_}; }
    void show() { presentPicture(pixels_.data(), width_, height_, width_ * 2); }

    STDMETHOD(Lock)(LPRECT area, LPDDSURFACEDESC d, DWORD, HANDLE) override {
        describe(d, width_, height_);
        d->dwFlags |= DDSD_LPSURFACE;
        d->lpSurface = pixels_.data() + (area ? size_t(area->top) * width_ + area->left : 0);
        return DD_OK;
    }
    STDMETHOD(Unlock)(LPVOID) override { return DD_OK; }
    // Only called to show a finished picture: the back buffer goes to the screen and keeps its content.
    STDMETHOD(Flip)(LPDIRECTDRAWSURFACE, DWORD) override {
        (back_ ? back_ : this)->show();
        return DD_OK;
    }
    STDMETHOD(Blt)(LPRECT, LPDIRECTDRAWSURFACE source, LPRECT, DWORD flags, LPDDBLTFX fx) override {
        if (source) static_cast<Surface *>(source)->show();
        else if ((flags & DDBLT_COLORFILL) && fx)
            std::fill(pixels_.begin(), pixels_.end(), static_cast<WORD>(fx->dwFillColor));
        return DD_OK;
    }
    STDMETHOD(BltFast)(DWORD, DWORD, LPDIRECTDRAWSURFACE source, LPRECT, DWORD) override {
        if (source) static_cast<Surface *>(source)->show();
        return DD_OK;
    }
    STDMETHOD(QueryInterface)(REFIID id, void **out) override {
        if (id != IID_IDirectDrawGammaControl) return Counted::QueryInterface(id, out);
        *out = new GammaControl;
        return DD_OK;
    }
    // slash4.dll never releases the back buffer, it leaves that to the surface it belongs to. So no AddRef here.
    STDMETHOD(GetAttachedSurface)(LPDDSCAPS, LPDIRECTDRAWSURFACE *out) override {
        if (!back_) return DDERR_NOTFOUND;
        *out = back_;
        return DD_OK;
    }
    STDMETHOD(GetSurfaceDesc)(LPDDSURFACEDESC d) override { describe(d, width_, height_); return DD_OK; }
    STDMETHOD(GetPixelFormat)(LPDDPIXELFORMAT f) override { *f = rgb565(); return DD_OK; }
    STDMETHOD(IsLost)() override { return DD_OK; }
    STDMETHOD(Restore)() override { return DD_OK; }
    STDMETHOD(SetClipper)(LPDIRECTDRAWCLIPPER) override { return DD_OK; }
    STDMETHOD(GetBltStatus)(DWORD) override { return DD_OK; }
    STDMETHOD(GetFlipStatus)(DWORD) override { return DD_OK; }

    STDMETHOD(AddAttachedSurface)(LPDIRECTDRAWSURFACE) override UNSUPPORTED
    STDMETHOD(AddOverlayDirtyRect)(LPRECT) override UNSUPPORTED
    STDMETHOD(BltBatch)(LPDDBLTBATCH, DWORD, DWORD) override UNSUPPORTED
    STDMETHOD(DeleteAttachedSurface)(DWORD, LPDIRECTDRAWSURFACE) override UNSUPPORTED
    STDMETHOD(EnumAttachedSurfaces)(LPVOID, LPDDENUMSURFACESCALLBACK) override UNSUPPORTED
    STDMETHOD(EnumOverlayZOrders)(DWORD, LPVOID, LPDDENUMSURFACESCALLBACK) override UNSUPPORTED
    STDMETHOD(GetCaps)(LPDDSCAPS) override UNSUPPORTED
    STDMETHOD(GetClipper)(LPDIRECTDRAWCLIPPER *) override UNSUPPORTED
    STDMETHOD(GetColorKey)(DWORD, LPDDCOLORKEY) override UNSUPPORTED
    STDMETHOD(GetDC)(HDC *) override UNSUPPORTED
    STDMETHOD(GetOverlayPosition)(LPLONG, LPLONG) override UNSUPPORTED
    STDMETHOD(GetPalette)(LPDIRECTDRAWPALETTE *) override UNSUPPORTED
    STDMETHOD(Initialize)(LPDIRECTDRAW, LPDDSURFACEDESC) override UNSUPPORTED
    STDMETHOD(ReleaseDC)(HDC) override UNSUPPORTED
    STDMETHOD(SetColorKey)(DWORD, LPDDCOLORKEY) override UNSUPPORTED
    STDMETHOD(SetOverlayPosition)(LONG, LONG) override UNSUPPORTED
    STDMETHOD(SetPalette)(LPDIRECTDRAWPALETTE) override UNSUPPORTED
    STDMETHOD(UpdateOverlay)(LPRECT, LPDIRECTDRAWSURFACE, LPRECT, DWORD, LPDDOVERLAYFX) override UNSUPPORTED
    STDMETHOD(UpdateOverlayDisplay)(DWORD) override UNSUPPORTED
    STDMETHOD(UpdateOverlayZOrder)(DWORD, LPDIRECTDRAWSURFACE) override UNSUPPORTED

private:
    int width_, height_;
    std::vector<WORD> pixels_;
    Surface *back_ = nullptr;
};

class DirectDraw final : public Counted<IDirectDraw> {
public:
    explicit DirectDraw(int instance) : instance_(instance) {}

    STDMETHOD(EnumDisplayModes)(DWORD, LPDDSURFACEDESC, LPVOID context, LPDDENUMMODESCALLBACK callback) override {
        const SIZE view = viewSize();
        // The game switches to 640x480 for some videos and as a fallback.
        SIZE modes[] = {{640, 480}, {800, 600}, {1024, 768}, view};
        for (const SIZE &mode : modes) {
            if (&mode != &modes[3] && mode.cx == view.cx && mode.cy == view.cy) continue;
            DDSURFACEDESC d{sizeof d};
            describe(&d, mode.cx, mode.cy);
            if (callback(&d, context) != DDENUMRET_OK) break;
        }
        return DD_OK;
    }
    STDMETHOD(SetCooperativeLevel)(HWND window, DWORD) override {
        return startPresenter(window) ? DD_OK : DDERR_GENERIC;
    }
    STDMETHOD(SetDisplayMode)(DWORD width, DWORD height, DWORD bits) override {
        logLine("game picture %lux%lu, %lu bit", width, height, bits);
        width_ = width;
        height_ = height;
        return bits == 16 ? DD_OK : DDERR_INVALIDMODE;
    }
    STDMETHOD(GetDisplayMode)(LPDDSURFACEDESC d) override { describe(d, width_, height_); return DD_OK; }
    STDMETHOD(RestoreDisplayMode)() override { return DD_OK; }
    STDMETHOD(CreateSurface)(LPDDSURFACEDESC d, LPDIRECTDRAWSURFACE *out, IUnknown *) override {
        const bool sized = (d->dwFlags & DDSD_WIDTH) && (d->dwFlags & DDSD_HEIGHT);
        const int width = sized ? d->dwWidth : width_, height = sized ? d->dwHeight : height_;
        auto *surface = new Surface(width, height);
        // The picture is drawn to the back buffer in fullscreen and to a plain surface otherwise.
        if ((d->dwFlags & DDSD_BACKBUFFERCOUNT) && d->dwBackBufferCount) {
            auto *back = new Surface(width, height);
            surface->attach(back);
            setSurfaceOf(instance_, back->view());
        } else if (sized) {
            setSurfaceOf(instance_, surface->view());
        }
        logLine("surface %dx%d, flags %lx, caps %lx", width, height, d->dwFlags, d->ddsCaps.dwCaps);
        *out = surface;
        return DD_OK;
    }
    STDMETHOD(CreateClipper)(DWORD, LPDIRECTDRAWCLIPPER *out, IUnknown *) override { *out = new Clipper; return DD_OK; }
    STDMETHOD(FlipToGDISurface)() override { return DD_OK; }
    STDMETHOD(WaitForVerticalBlank)(DWORD, HANDLE) override { return DD_OK; }

    STDMETHOD(Compact)() override UNSUPPORTED
    STDMETHOD(CreatePalette)(DWORD, LPPALETTEENTRY, LPDIRECTDRAWPALETTE *, IUnknown *) override UNSUPPORTED
    STDMETHOD(DuplicateSurface)(LPDIRECTDRAWSURFACE, LPDIRECTDRAWSURFACE *) override UNSUPPORTED
    STDMETHOD(EnumSurfaces)(DWORD, LPDDSURFACEDESC, LPVOID, LPDDENUMSURFACESCALLBACK) override UNSUPPORTED
    STDMETHOD(GetCaps)(LPDDCAPS, LPDDCAPS) override UNSUPPORTED
    STDMETHOD(GetFourCCCodes)(LPDWORD, LPDWORD) override UNSUPPORTED
    STDMETHOD(GetGDISurface)(LPDIRECTDRAWSURFACE *) override UNSUPPORTED
    STDMETHOD(GetMonitorFrequency)(LPDWORD) override UNSUPPORTED
    STDMETHOD(GetScanLine)(LPDWORD) override UNSUPPORTED
    STDMETHOD(GetVerticalBlankStatus)(LPBOOL) override UNSUPPORTED
    STDMETHOD(Initialize)(GUID *) override UNSUPPORTED

private:
    int instance_, width_ = 640, height_ = 480;
};

template <int Instance> HRESULT WINAPI create(GUID *, IDirectDraw **out, IUnknown *) {
    *out = new DirectDraw(Instance);
    return DD_OK;
}

} // namespace

CreateFn shimDirectDrawCreate(int instance) {
    static const CreateFn functions[kInstances] = {&create<kMain>, &create<kWhite>, &create<kWorld>};
    return functions[instance];
}

HRESULT WINAPI shimDirectDrawEnumerateA(LPDDENUMCALLBACKA callback, void *context) {
    char description[] = "Divine Divinity renderer", name[] = "display";
    callback(nullptr, description, name, context);
    return DD_OK;
}
