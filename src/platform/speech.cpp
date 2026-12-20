#include "platform/speech.h"

#ifdef Q_OS_WIN

#include <sapi.h>
#include <windows.h>

namespace snipaste::platform
{
namespace
{
class SpeechEngine final
{
  public:
    SpeechEngine() : m_initialized(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)) {}

    ~SpeechEngine()
    {
        if (m_voice)
            m_voice->Release();
        if (SUCCEEDED(m_initialized))
            CoUninitialize();
    }

    void speak(const QString &text)
    {
        if (!ensureVoice())
            return;
        m_voice->Speak(reinterpret_cast<LPCWSTR>(text.utf16()), SPF_ASYNC | SPF_PURGEBEFORESPEAK, nullptr);
    }

  private:
    bool ensureVoice()
    {
        if (m_voice)
            return true;
        if (FAILED(m_initialized) && m_initialized != RPC_E_CHANGED_MODE)
            return false;
        return SUCCEEDED(CoCreateInstance(CLSID_SpVoice, nullptr, CLSCTX_INPROC_SERVER, IID_ISpVoice,
                                          reinterpret_cast<void **>(&m_voice)));
    }

    HRESULT m_initialized = E_FAIL;
    ISpVoice *m_voice = nullptr;
};
} // namespace

void speakText(const QString &text)
{
    const QString value = text.trimmed();
    if (value.isEmpty())
        return;
    static SpeechEngine engine;
    engine.speak(value);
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
