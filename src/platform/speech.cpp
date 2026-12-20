#include "platform/speech.h"

#ifdef Q_OS_WIN

#include <QMutex>
#include <QtConcurrent/QtConcurrentRun>

#include <atomic>
#include <sapi.h>
#include <windows.h>

namespace snipaste::platform
{
namespace
{
QMutex speechMutex;
std::atomic_uint64_t speechGeneration = 0;

void selectDialect(ISpVoice *voice, const QString &dialect)
{
    if (!voice || dialect.trimmed().isEmpty())
        return;

    const wchar_t *language = dialect.contains(QStringLiteral("英")) ? L"Language=809" : L"Language=409";
    ISpObjectTokenCategory *category = nullptr;
    IEnumSpObjectTokens *tokens = nullptr;
    ISpObjectToken *token = nullptr;

    if (SUCCEEDED(CoCreateInstance(CLSID_SpObjectTokenCategory, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_ISpObjectTokenCategory, reinterpret_cast<void **>(&category))) &&
        SUCCEEDED(category->SetId(SPCAT_VOICES, FALSE)) &&
        SUCCEEDED(category->EnumTokens(language, nullptr, &tokens)))
    {
        ULONG fetched = 0;
        if (SUCCEEDED(tokens->Next(1, &token, &fetched)) && fetched == 1)
            voice->SetVoice(token);
    }

    if (token)
        token->Release();
    if (tokens)
        tokens->Release();
    if (category)
        category->Release();
}
} // namespace

void speakText(const QString &text, const QString &dialect)
{
    const QString value = text.trimmed();
    if (value.isEmpty())
        return;
    const uint64_t generation = speechGeneration.fetch_add(1, std::memory_order_relaxed) + 1;
    const auto future = QtConcurrent::run([value, dialect, generation] {
        QMutexLocker locker(&speechMutex);
        if (speechGeneration.load(std::memory_order_relaxed) != generation)
            return;
        const HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        if (FAILED(initialized))
            return;

        ISpVoice *voice = nullptr;
        const HRESULT created = CoCreateInstance(CLSID_SpVoice, nullptr, CLSCTX_INPROC_SERVER, IID_ISpVoice,
                                                 reinterpret_cast<void **>(&voice));
        if (SUCCEEDED(created))
        {
            const QString normalizedDialect = dialect.trimmed();
            if (!normalizedDialect.isEmpty())
                selectDialect(voice, normalizedDialect);
            voice->Speak(reinterpret_cast<LPCWSTR>(value.utf16()), SPF_ASYNC, nullptr);
            while (speechGeneration.load(std::memory_order_relaxed) == generation &&
                   voice->WaitUntilDone(50) == S_FALSE)
            {
            }
            if (speechGeneration.load(std::memory_order_relaxed) != generation)
                voice->Speak(nullptr, SPF_PURGEBEFORESPEAK, nullptr);
            voice->Release();
        }
        CoUninitialize();
    });
    Q_UNUSED(future);
}

void stopSpeech()
{
    speechGeneration.fetch_add(1, std::memory_order_relaxed);
}

} // namespace snipaste::platform

#else

namespace snipaste::platform
{

void speakText(const QString &, const QString &)
{
}

void stopSpeech()
{
}

} // namespace snipaste::platform

#endif
