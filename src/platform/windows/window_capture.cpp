#include "platform/windows/window_capture.h"

#include <QMutex>
#include <QMutexLocker>

#include <d3d11.h>
#include <dxgi.h>
#include <windows.h>
#include <Windows.Graphics.Capture.Interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <winrt/base.h>

#include <atomic>
#include <condition_variable>
#include <cstring>
#include <mutex>

namespace snipaste::platform {

struct WindowsGraphicsCapture::Impl final : std::enable_shared_from_this<Impl>
{
    using CaptureItem = winrt::Windows::Graphics::Capture::GraphicsCaptureItem;
    using FramePool = winrt::Windows::Graphics::Capture::Direct3D11CaptureFramePool;
    using Session = winrt::Windows::Graphics::Capture::GraphicsCaptureSession;
    using PixelFormat = winrt::Windows::Graphics::DirectX::DirectXPixelFormat;
    using Device = winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice;

    winrt::com_ptr<ID3D11Device> device;
    winrt::com_ptr<ID3D11DeviceContext> context;
    winrt::com_ptr<ID3D11Texture2D> staging;
    FramePool framePool{nullptr};
    Session session{nullptr};
    winrt::event_token frameToken{};
    bool frameHandlerInstalled = false;
    bool apartmentInitialized = false;
    std::atomic_bool active{false};
    std::mutex callbackMutex;
    std::condition_variable callbackFinished;
    int activeCallbacks = 0;
    // The D3D11 immediate context and staging texture are shared by all
    // frame-arrival callbacks. Serialize their use even when the free-
    // threaded frame pool dispatches callbacks concurrently.
    std::mutex frameProcessingMutex;
    mutable QMutex mutex;
    QImage latest;
    QVector<QImage> pendingFrames;

    void resetImage()
    {
        const QMutexLocker lock(&mutex);
        latest = {};
    }

    bool ensureStaging(const D3D11_TEXTURE2D_DESC &sourceDesc)
    {
        D3D11_TEXTURE2D_DESC current{};
        if (staging)
            staging->GetDesc(&current);
        if (staging && current.Width == sourceDesc.Width && current.Height == sourceDesc.Height
            && current.Format == sourceDesc.Format)
            return true;

        D3D11_TEXTURE2D_DESC desc = sourceDesc;
        desc.Usage = D3D11_USAGE_STAGING;
        desc.BindFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        desc.MiscFlags = 0;
        staging = nullptr;
        return SUCCEEDED(device->CreateTexture2D(&desc, nullptr, staging.put()));
    }

    void copyFrame(const auto &frame)
    {
        if (!active.load(std::memory_order_acquire))
            return;
        try {
            winrt::com_ptr<IDXGISurface> surface;
            const auto surfaceObject = frame.Surface();
            const auto access = surfaceObject.as<
                ::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
            winrt::check_hresult(access->GetInterface(IID_PPV_ARGS(surface.put())));

            winrt::com_ptr<ID3D11Texture2D> source;
            winrt::check_hresult(surface->QueryInterface(IID_PPV_ARGS(source.put())));
            D3D11_TEXTURE2D_DESC sourceDesc{};
            source->GetDesc(&sourceDesc);
            if (sourceDesc.Width == 0 || sourceDesc.Height == 0 || !ensureStaging(sourceDesc))
                return;

            context->CopyResource(staging.get(), source.get());
            D3D11_MAPPED_SUBRESOURCE mapped{};
            if (FAILED(context->Map(staging.get(), 0, D3D11_MAP_READ, 0, &mapped)))
                return;

            QImage image(int(sourceDesc.Width), int(sourceDesc.Height), QImage::Format_ARGB32);
            if (!image.isNull()) {
                const auto *sourceBytes = static_cast<const uchar *>(mapped.pData);
                const qsizetype rowBytes = qsizetype(sourceDesc.Width) * 4;
                for (int y = 0; y < image.height(); ++y)
                    std::memcpy(image.scanLine(y), sourceBytes + qsizetype(y) * mapped.RowPitch,
                                 size_t(rowBytes));
                image.setDevicePixelRatio(1.0);
            }
            context->Unmap(staging.get(), 0);
            if (image.isNull())
                return;

            const QMutexLocker lock(&mutex);
            latest = image;
            pendingFrames.append(std::move(image));
            constexpr qsizetype maximumPendingFrames = 8;
            if (pendingFrames.size() > maximumPendingFrames)
                pendingFrames.remove(0, pendingFrames.size() - maximumPendingFrames);
        } catch (const winrt::hresult_error &) {
            // The next frame can recover from a transient compositor/device
            // failure. The scroll session reports a missing frame only after
            // its normal bounded polling timeout.
        }
    }

    void handleFrame()
    {
        {
            std::lock_guard lock(callbackMutex);
            if (!active.load(std::memory_order_acquire))
                return;
            ++activeCallbacks;
        }
        const auto finishCallback = [this] {
            std::lock_guard lock(callbackMutex);
            --activeCallbacks;
            if (activeCallbacks == 0)
                callbackFinished.notify_all();
        };
        struct CallbackScope final {
            decltype(finishCallback) finish;
            ~CallbackScope() { finish(); }
        } callbackScope{finishCallback};
        std::unique_lock processingLock(frameProcessingMutex);
        if (!active.load(std::memory_order_acquire))
            return;
        try {
            while (const auto frame = framePool.TryGetNextFrame())
                copyFrame(frame);
        } catch (const winrt::hresult_error &) {
        }
    }

    bool initializeApartment()
    {
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            apartmentInitialized = true;
        } catch (const winrt::hresult_error &error) {
            if (error.code() != RPC_E_CHANGED_MODE)
                return false;
        }
        return true;
    }

    bool createCapture(quintptr window)
    {
        if (!Session::IsSupported())
            return false;

        D3D_FEATURE_LEVEL featureLevel{};
        const HRESULT deviceResult = D3D11CreateDevice(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            nullptr, 0, D3D11_SDK_VERSION, device.put(), &featureLevel, context.put());
        if (FAILED(deviceResult))
            return false;

        auto dxgiDevice = device.as<IDXGIDevice>();
        winrt::com_ptr<IInspectable> inspectableDevice;
        winrt::check_hresult(CreateDirect3D11DeviceFromDXGIDevice(
            dxgiDevice.get(), inspectableDevice.put()));
        const Device graphicsDevice = inspectableDevice.as<Device>();

        auto factory = winrt::get_activation_factory<CaptureItem, IGraphicsCaptureItemInterop>();
        CaptureItem item{nullptr};
        winrt::check_hresult(factory->CreateForWindow(
            reinterpret_cast<HWND>(window), winrt::guid_of<CaptureItem>(), winrt::put_abi(item)));
        if (!item)
            return false;

        const auto size = item.Size();
        if (size.Width <= 0 || size.Height <= 0)
            return false;
        framePool = FramePool::CreateFreeThreaded(
            graphicsDevice, PixelFormat::B8G8R8A8UIntNormalized, 3, size);
        session = framePool.CreateCaptureSession(item);
        session.IsCursorCaptureEnabled(false);
        const std::weak_ptr<Impl> weak = weak_from_this();
        frameToken = framePool.FrameArrived([weak](const FramePool &, const auto &) {
            if (const auto self = weak.lock())
                self->handleFrame();
        });
        frameHandlerInstalled = true;
        active.store(true, std::memory_order_release);
        session.StartCapture();
        return true;
    }
};

WindowsGraphicsCapture::WindowsGraphicsCapture()
    : m_impl(std::make_shared<Impl>())
{
}

WindowsGraphicsCapture::~WindowsGraphicsCapture()
{
    stop();
}

bool WindowsGraphicsCapture::start(quintptr window)
{
    stop();
    if (!window || !IsWindow(reinterpret_cast<HWND>(window)))
        return false;
    if (!m_impl->initializeApartment())
        return false;
    try {
        if (!m_impl->createCapture(window)) {
            stop();
            return false;
        }
        return true;
    } catch (const winrt::hresult_error &) {
        stop();
        return false;
    }
}

void WindowsGraphicsCapture::stop()
{
    if (!m_impl)
        return;
    m_impl->active.store(false, std::memory_order_release);
    try {
        if (m_impl->framePool && m_impl->frameHandlerInstalled) {
            m_impl->framePool.FrameArrived(m_impl->frameToken);
            m_impl->frameHandlerInstalled = false;
        }
        if (m_impl->session)
            m_impl->session.Close();
        if (m_impl->framePool)
            m_impl->framePool.Close();
    } catch (const winrt::hresult_error &) {
    }
    {
        std::unique_lock lock(m_impl->callbackMutex);
        m_impl->callbackFinished.wait(lock, [this] {
            return m_impl->activeCallbacks == 0;
        });
    }
    m_impl->session = nullptr;
    m_impl->framePool = nullptr;
    m_impl->staging = nullptr;
    m_impl->context = nullptr;
    m_impl->device = nullptr;
    m_impl->resetImage();
    {
        const QMutexLocker lock(&m_impl->mutex);
        m_impl->pendingFrames.clear();
    }
    if (m_impl->apartmentInitialized) {
        winrt::uninit_apartment();
        m_impl->apartmentInitialized = false;
    }
}

bool WindowsGraphicsCapture::isActive() const
{
    return m_impl && m_impl->active.load(std::memory_order_acquire);
}

QImage WindowsGraphicsCapture::latestFrame() const
{
    if (!m_impl)
        return {};
    const QMutexLocker lock(&m_impl->mutex);
    return m_impl->latest;
}

QVector<QImage> WindowsGraphicsCapture::takeFrames()
{
    if (!m_impl)
        return {};
    const QMutexLocker lock(&m_impl->mutex);
    QVector<QImage> result = std::move(m_impl->pendingFrames);
    m_impl->pendingFrames.clear();
    return result;
}

void WindowsGraphicsCapture::discardFrames()
{
    if (!m_impl)
        return;
    const QMutexLocker lock(&m_impl->mutex);
    m_impl->pendingFrames.clear();
}

} // namespace snipaste::platform
