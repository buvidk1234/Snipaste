#pragma once

#include <QImage>
#include <QJsonArray>

namespace snipaste::core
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
} // namespace snipaste::core
