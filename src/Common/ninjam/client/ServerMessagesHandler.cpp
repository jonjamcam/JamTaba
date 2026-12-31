#include "ServerMessagesHandler.h"
#include "ServerMessages.h"

using namespace ninjam;
using namespace ninjam::client;

ServerMessagesHandler::ServerMessagesHandler(Service *service) :
    service(service),
    device(nullptr)
{
    //
}

ServerMessagesHandler::~ServerMessagesHandler()
{
    //
}

void ServerMessagesHandler::initialize(QIODevice *device)
{
    if (!device) return;
    reset();
    this->device = device;
}

void ServerMessagesHandler::reset()
{
    ++generation;
    device = nullptr;
    currentHeader = MessageHeader();
}

void ServerMessagesHandler::handleAllMessages()
{
    if (!device) return;
    const auto session = generation;
    // Only a new header needs five bytes. A pending payload may need just one.
    while (currentHeader.isValid() || device->bytesAvailable() >= 5) {
        if (!currentHeader.isValid())
            currentHeader = MessageHeader::from(device);

        if (!executeMessageHandler(currentHeader) || session != generation)
            return;
        currentHeader = MessageHeader();
    }
}

bool ServerMessagesHandler::executeMessageHandler(const MessageHeader &header)
{
    Q_ASSERT(header.isValid());

    switch (header.getMessageType()) {
    case MessageType::AuthChallenge:
        return handleMessage<AuthChallengeMessage>(header.getPayload());
    case MessageType::AuthReply:
        return handleMessage<AuthReplyMessage>(header.getPayload());
    case MessageType::ServerConfigChangeNotify:
        return handleMessage<ConfigChangeNotifyMessage>(header.getPayload());
    case MessageType::UserInfoChangeNorify:
        return handleMessage<UserInfoChangeNotifyMessage>(header.getPayload());
    case MessageType::KeepAlive:
        return handleMessage<ServerKeepAliveMessage>(header.getPayload());
    case MessageType::ChatMessage:
        return handleMessage<ServerToClientChatMessage>(header.getPayload());
    case MessageType::DownloadIntervalBegin:
        return handleMessage<DownloadIntervalBegin>(header.getPayload());
    case MessageType::DownloadIntervalWrite:
        return handleMessage<DownloadIntervalWrite>(header.getPayload());
    default:
        qCritical() << "Can't handle the message code " << static_cast<quint8>(header.getMessageType());
    }
    return false;
}
