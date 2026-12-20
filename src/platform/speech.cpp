#include "platform/speech.h"

#ifdef Q_OS_WIN

#include <QMutex>
#include <QtConcurrent/QtConcurrentRun>

#include <sapi.h>
#include <windows.h>

namespace snipaste::platform
{
namespace
{
QMutex speechMutex;
} // namespace

void speakText(const QString &text)
{
    const QString value = text.trimmed();
    if (value.isEmpty())
        return;
    const auto future = QtConcurrent::run([value] {
        QMutexLocker locker(&speechMutex);
        const HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        if (FAILED(initialized))
            return;

        ISpVoice *voice = nullptr;
        const HRESULT created = CoCreateInstance(CLSID_SpVoice, nullptr, CLSCTX_INPROC_SERVER, IID_ISpVoice,
                                                 reinterpret_cast<void **>(&voice));
        if (SUCCEEDED(created))
        {
            voice->Speak(reinterpret_cast<LPCWSTR>(value.utf16()), SPF_DEFAULT, nullptr);
            voice->Release();
        }
        CoUninitialize();
    });
    Q_UNUSED(future);
}

} // namespace snipaste::platform

#else

namespace snipaste::platform
{

void speakText(const QString &)
{
}

} // namespace snipaste::platform

#endif
