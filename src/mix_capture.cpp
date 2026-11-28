// mix_capture.cpp - see mix_capture.h. C++/WinRT (Windows SDK) for the capture API; the frames are copied on the GPU
// (CopySubresourceRegion) into a texture SDL made, so nothing comes back to the CPU.
#include "mix_capture.h"

#include <d3d11.h>
#include <dwmapi.h>
#include <dxgi.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <thread>

namespace wgc = winrt::Windows::Graphics::Capture;
namespace wdx = winrt::Windows::Graphics::DirectX;

namespace mixcap {
namespace {

SDL_Renderer* g_ren = nullptr;
ID3D11Device* g_device = nullptr;   // SDL's (not owned)
winrt::com_ptr<ID3D11DeviceContext> g_context;
wdx::Direct3D11::IDirect3DDevice g_winrt_device{nullptr};

template <typename T>
winrt::com_ptr<T> DxgiInterface(const wdx::Direct3D11::IDirect3DSurface& surface) {
  auto access = surface.as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
  winrt::com_ptr<T> out;
  winrt::check_hresult(access->GetInterface(winrt::guid_of<T>(), out.put_void()));
  return out;
}

}  // namespace

bool Init(SDL_Renderer* ren) {
  g_ren = ren;
  g_device = static_cast<ID3D11Device*>(
      SDL_GetPointerProperty(SDL_GetRendererProperties(ren), SDL_PROP_RENDERER_D3D11_DEVICE_POINTER, nullptr));
  if (!g_device) {
    std::fprintf(stderr, "mixcap: the renderer is not Direct3D 11\n");
    return false;
  }
  try {
    if (!wgc::GraphicsCaptureSession::IsSupported()) {
      std::fprintf(stderr, "mixcap: window capture is not supported on this Windows\n");
      return false;
    }
    g_device->GetImmediateContext(g_context.put());
    winrt::com_ptr<IDXGIDevice> dxgi;
    winrt::check_hresult(g_device->QueryInterface(IID_PPV_ARGS(dxgi.put())));
    // The mixer is what is seen: its GPU work goes first (a synth starting up - shaders, buffers - waits behind it).
    const HRESULT pri = dxgi->SetGPUThreadPriority(7);
    std::fprintf(stderr, "mixcap: GPU priority +7 %s (%08X)\n", SUCCEEDED(pri) ? "set" : "refused", unsigned(pri));
    winrt::com_ptr<::IInspectable> inspectable;
    winrt::check_hresult(CreateDirect3D11DeviceFromDXGIDevice(dxgi.get(), inspectable.put()));
    g_winrt_device = inspectable.as<wdx::Direct3D11::IDirect3DDevice>();
  } catch (const winrt::hresult_error& e) {
    std::fprintf(stderr, "mixcap: %ls\n", e.message().c_str());
    return false;
  }
  return true;
}

// Where the window's inside (client area) is in a capture of the whole window: the capture covers the window's
// visible frame (DWM's extended frame bounds), title bar and borders included.
RECT ClientInCapture(HWND hwnd, int cap_w, int cap_h) {
  RECT frame{}, client{};
  POINT origin{0, 0};
  if (FAILED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &frame, sizeof frame)) ||
      !GetClientRect(hwnd, &client) || !ClientToScreen(hwnd, &origin))
    return {0, 0, cap_w, cap_h};
  const int x = std::clamp(int(origin.x - frame.left), 0, cap_w), y = std::clamp(int(origin.y - frame.top), 0, cap_h);
  return {x, y, std::min(cap_w, x + int(client.right)), std::min(cap_h, y + int(client.bottom))};
}

struct Source::Impl {
  HWND window = nullptr;
  wgc::GraphicsCaptureItem item{nullptr};
  wgc::Direct3D11CaptureFramePool pool{nullptr};
  wgc::GraphicsCaptureSession session{nullptr};
  winrt::Windows::Graphics::SizeInt32 pool_size{};
  SDL_Texture* texture = nullptr;
  int w = 0, h = 0;
  uint64_t frames = 0;
  // StartAsync: the setting up on its own thread; state 0 idle, 1 starting, 2 capturing, 3 failed
  std::thread starter;
  std::atomic<int> state{0};
};

Source::Source() : impl_(std::make_unique<Impl>()) {}
Source::~Source() { Stop(); }

void Source::StartAsync(HWND window) {
  Stop();
  impl_->state = 1;
  impl_->starter = std::thread([this, window] {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);   // (the capture objects live in the process's MTA)
    const bool ok = StartNow(window);
    CoUninitialize();
    impl_->state = ok ? 2 : 3;
  });
}

bool Source::Failed() const { return impl_->state == 3; }

bool Source::Start(HWND window) {
  Stop();
  const bool ok = StartNow(window);
  impl_->state = ok ? 2 : 3;
  return ok;
}

bool Source::StartNow(HWND window) {
  if (!g_winrt_device) return false;
  const char* step = "the capture item";
  try {
    auto interop = winrt::get_activation_factory<wgc::GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
    step = "CreateForWindow";
    winrt::check_hresult(interop->CreateForWindow(window, winrt::guid_of<wgc::GraphicsCaptureItem>(),
                                                  winrt::put_abi(impl_->item)));
    impl_->pool_size = impl_->item.Size();
    impl_->window = window;
    // free-threaded: frames are taken by polling (Update) on our thread, no dispatcher needed
    step = "the frame pool";
    impl_->pool = wgc::Direct3D11CaptureFramePool::CreateFreeThreaded(
        g_winrt_device, wdx::DirectXPixelFormat::B8G8R8A8UIntNormalized, 2, impl_->pool_size);
    step = "the session";
    impl_->session = impl_->pool.CreateCaptureSession(impl_->item);
    try { impl_->session.IsCursorCaptureEnabled(false); } catch (...) {}
    try { impl_->session.IsBorderRequired(false); } catch (...) {}   // (Windows 11; behind our window anyway)
    step = "StartCapture";
    impl_->session.StartCapture();
  } catch (const winrt::hresult_error& e) {
    std::fprintf(stderr, "mixcap: can't capture that window (%s): %ls (%08X)\n", step, e.message().c_str(),
                 unsigned(e.code()));
    impl_->session = nullptr, impl_->pool = nullptr, impl_->item = nullptr;
    return false;
  }
  return true;
}

void Source::Stop() {
  if (impl_->starter.joinable()) impl_->starter.join();   // (a start still setting up finishes first)
  impl_->state = 0;
  try {
    if (impl_->session) impl_->session.Close();
    if (impl_->pool) impl_->pool.Close();
  } catch (...) {
  }
  impl_->session = nullptr;
  impl_->pool = nullptr;
  impl_->item = nullptr;
  if (impl_->texture) SDL_DestroyTexture(impl_->texture);
  impl_->texture = nullptr;
  impl_->w = impl_->h = 0;
}

bool Source::Update() {
  if (impl_->state != 2 || !impl_->pool) return false;   // (StartAsync: not capturing yet)
  wgc::Direct3D11CaptureFrame frame{nullptr};
  try {
    for (auto f = impl_->pool.TryGetNextFrame(); f; f = impl_->pool.TryGetNextFrame()) frame = f;   // the newest
  } catch (...) {
    return false;
  }
  if (!frame) return false;
  const auto size = frame.ContentSize();
  // the window changed size: the pool follows (the frame after next has the new size)
  if (size.Width != impl_->pool_size.Width || size.Height != impl_->pool_size.Height) {
    impl_->pool_size = size;
    impl_->pool.Recreate(g_winrt_device, wdx::DirectXPixelFormat::B8G8R8A8UIntNormalized, 2, size);
  }
  // only the window's inside: no title bar or borders
  const RECT in = ClientInCapture(impl_->window, size.Width, size.Height);
  const int w = std::max(1, int(in.right - in.left)), h = std::max(1, int(in.bottom - in.top));
  if (!impl_->texture || w != impl_->w || h != impl_->h) {
    if (impl_->texture) SDL_DestroyTexture(impl_->texture);
    // ARGB8888 = DXGI B8G8R8A8: the captured frames' own format, so a plain GPU copy fills it
    impl_->texture = SDL_CreateTexture(g_ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
    if (!impl_->texture) return false;
    SDL_SetTextureScaleMode(impl_->texture, SDL_SCALEMODE_LINEAR);
    impl_->w = w, impl_->h = h;
  }
  auto* dst = static_cast<ID3D11Texture2D*>(
      SDL_GetPointerProperty(SDL_GetTextureProperties(impl_->texture), SDL_PROP_TEXTURE_D3D11_TEXTURE_POINTER, nullptr));
  if (!dst) return false;
  try {
    auto src = DxgiInterface<ID3D11Texture2D>(frame.Surface());
    D3D11_TEXTURE2D_DESC sd{};
    src->GetDesc(&sd);
    const D3D11_BOX box{UINT(in.left), UINT(in.top), 0, UINT(std::min<int>(in.left + w, int(sd.Width))),
                        UINT(std::min<int>(in.top + h, int(sd.Height))), 1};
    SDL_FlushRenderer(g_ren);   // (SDL's queued drawing first, so the order on the context holds)
    g_context->CopySubresourceRegion(dst, 0, 0, 0, 0, src.get(), 0, &box);
  } catch (...) {
    return false;
  }
  ++impl_->frames;
  return true;
}

SDL_Texture* Source::Texture() const { return impl_->texture; }
int Source::Width() const { return impl_->w; }
int Source::Height() const { return impl_->h; }
uint64_t Source::Frames() const { return impl_->frames; }

}  // namespace mixcap
