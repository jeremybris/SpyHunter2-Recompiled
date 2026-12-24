// How bright the port's window is asked to be, in nits, read from the window alone as Windows composes it in HDR.
// Prints numbers only. usage: hdrmeter <seconds,seconds,...>   times after its own start
// build: clang++ -std=c++20 -O2 tools/hdrmeter.cpp -o analysis/hdrmeter.exe -ld3d11 -ldxgi -luser32 -lwindowsapp
#define NOMINMAX
#include <d3d11.h>
#include <dxgi1_6.h>
#include <windows.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>
namespace cap = winrt::Windows::Graphics::Capture;
namespace wdx = winrt::Windows::Graphics::DirectX;

static float Half(uint16_t h) {
    int e = h >> 10 & 31, m = h & 1023;
    float f = e ? std::ldexp(1.0f + m / 1024.0f, e - 15) : std::ldexp(m / 1024.0f, -14);
    return h & 0x8000 ? -f : f;
}

static BOOL CALLBACK FindGame(HWND w, LPARAM to) {
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    char path[MAX_PATH] = "";
    DWORD n = MAX_PATH;
    if (p) QueryFullProcessImageNameA(p, 0, path, &n), CloseHandle(p);
    if (!IsWindowVisible(w) || std::string(path).find("SpyHunter2.exe") == std::string::npos) return TRUE;
    *reinterpret_cast<HWND*>(to) = w;
    return FALSE;
}

static void Measure(double t, ID3D11Device* dev, ID3D11DeviceContext* ctx) {
    HWND game = nullptr;
    EnumWindows(FindGame, reinterpret_cast<LPARAM>(&game));
    if (!game) { std::printf("%.1f s: no game window\n", t); return; }
    winrt::com_ptr<IDXGIDevice> dx;
    dev->QueryInterface(dx.put());
    winrt::com_ptr<::IInspectable> insp;
    winrt::check_hresult(CreateDirect3D11DeviceFromDXGIDevice(dx.get(), insp.put()));
    auto device = insp.as<wdx::Direct3D11::IDirect3DDevice>();
    auto interop = winrt::get_activation_factory<cap::GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
    cap::GraphicsCaptureItem item{nullptr};
    winrt::check_hresult(interop->CreateForWindow(game, winrt::guid_of<cap::GraphicsCaptureItem>(), winrt::put_abi(item)));
    auto pool = cap::Direct3D11CaptureFramePool::CreateFreeThreaded(
        device, wdx::DirectXPixelFormat::R16G16B16A16Float, 1, item.Size());
    auto session = pool.CreateCaptureSession(item);
    session.StartCapture();
    cap::Direct3D11CaptureFrame frame{nullptr};
    for (int i = 0; i < 100 && !(frame = pool.TryGetNextFrame()); i++) Sleep(20);
    if (!frame) { std::printf("%.1f s: no frame\n", t); return; }
    auto access = frame.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
    winrt::com_ptr<ID3D11Texture2D> tex, cpu;
    winrt::check_hresult(access->GetInterface(IID_PPV_ARGS(tex.put())));
    D3D11_TEXTURE2D_DESC d{};
    tex->GetDesc(&d);
    d.Usage = D3D11_USAGE_STAGING;
    d.BindFlags = d.MiscFlags = 0;
    d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    winrt::check_hresult(dev->CreateTexture2D(&d, nullptr, cpu.put()));
    ctx->CopyResource(cpu.get(), tex.get());
    D3D11_MAPPED_SUBRESOURCE m{};
    winrt::check_hresult(ctx->Map(cpu.get(), 0, D3D11_MAP_READ, 0, &m));
    std::vector<float> lum;
    for (UINT y = 0; y < d.Height; y++) {
        auto* p = reinterpret_cast<const uint16_t*>(static_cast<const uint8_t*>(m.pData) + y * m.RowPitch);
        for (UINT x = 0; x < d.Width; x++, p += 4)
            lum.push_back(80 * (0.2126f * Half(p[0]) + 0.7152f * Half(p[1]) + 0.0722f * Half(p[2])));
    }
    ctx->Unmap(cpu.get(), 0);
    session.Close();
    pool.Close();
    std::sort(lum.begin(), lum.end());
    auto pct = [&](double f) { return lum[size_t(f * double(lum.size() - 1))]; };
    std::printf("%.1f s: brightest %.0f nits, 99%% %.1f, 90%% %.2f, 75%% %.2f\n", t, lum.back(), pct(0.99), pct(0.9),
                pct(0.75));
}

int main(int argc, char** argv) {
    auto start = std::chrono::steady_clock::now();
    winrt::init_apartment();
    winrt::com_ptr<ID3D11Device> dev;
    winrt::com_ptr<ID3D11DeviceContext> ctx;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr,
                                 0, D3D11_SDK_VERSION, dev.put(), nullptr, ctx.put()))) return 1;
    std::string times = argc > 1 ? argv[1] : "0";
    for (size_t at = 0; at < times.size();) {
        size_t end = std::min(times.find(',', at), times.size());
        double t = std::atof(times.substr(at, end - at).c_str());
        at = end + 1;
        std::this_thread::sleep_until(start + std::chrono::milliseconds(int(t * 1000)));
        try {
            Measure(t, dev.get(), ctx.get());
        } catch (const winrt::hresult_error& e) {
            std::printf("%.1f s: failed %08x\n", t, unsigned(e.code()));
        }
    }
}
