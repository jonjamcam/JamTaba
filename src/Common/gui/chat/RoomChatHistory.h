#pragma once
#include <QTextBrowser>

// The embedded client uses rich text instead of individual ChatMessagePanels.
class RoomChatHistory : public QTextBrowser
{
    Q_OBJECT
    Q_PROPERTY(QColor bubbleColor MEMBER bubbleColor)
    Q_PROPERTY(QColor systemColor MEMBER systemColor)
    Q_PROPERTY(QColor authorColor MEMBER authorColor)
    Q_PROPERTY(QColor messageColor MEMBER messageColor)
    Q_PROPERTY(QColor timestampColor MEMBER timestampColor)
public:
    using QTextBrowser::QTextBrowser;
    QColor bubbleColor, systemColor, authorColor, messageColor, timestampColor;
};
