#pragma once

#include <QImage>
#include <QJsonArray>

namespace snipin::core
{
class AiConversationStore final
{
  public:
    static QJsonArray load(const QImage &image);
    static bool save(const QImage &image, const QJsonArray &conversation);
    static void remove(const QImage &image);

  private:
    static QString key(const QImage &image);
    static QString path(const QImage &image);
};
} // namespace snipin::core
