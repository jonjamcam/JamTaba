#include "TestServerInfo.h"
#include "ninjam/client/ServerInfo.h"
#include "ninjam/client/User.h"
#include <QTest>

using namespace ninjam::client;

void TestServerInfo::addUser()
{
    ServerInfo server("localhost", 2040, 2);
    QString userFullName("anon@localhost");
    User user(userFullName);
    server.addUser(user);

    //test overloaded versions
    QVERIFY(server.containsUser(userFullName));
    QVERIFY(server.containsUser(user));
}


void TestServerInfo::addUserChannel_data()
{
    QTest::addColumn<quint8>("serverMaxChannels");
    QTest::addColumn<quint8>("channelsToAdd");

    QTest::newRow("ServerInfo with 2 max channels, adding 1 channels") << (quint8)2 << (quint8)1;
    QTest::newRow("ServerInfo with 2 max channels, adding 2 channels") << (quint8)2 << (quint8)2;
    QTest::newRow("ServerInfo with 2 max channels, adding 3 channels") << (quint8)2 << (quint8)3;
}

void TestServerInfo::addUserChannel()
{
    QFETCH(quint8, serverMaxChannels);
    QFETCH(quint8, channelsToAdd);

    ServerInfo server("localhost", 2040, serverMaxChannels);
    QString userFullName("anon@localhost");
    server.addUser(User(userFullName));

    //adding some channels
    for (quint8 channelIndex = 0; channelIndex < channelsToAdd; ++channelIndex) {
        QString channelName = "channel " + QString::number(channelIndex);
        server.addUserChannel(userFullName, UserChannel(channelName, channelIndex, 0, true));
    }

    //checking
    for (quint8 channelIndex = 0; channelIndex < channelsToAdd; ++channelIndex) {
        User user = server.getUser(userFullName);
        bool channelIsExpected = channelsToAdd > 0 && channelIndex < server.getMaxChannels();
        QString expectedChannelName = channelIsExpected ? ("channel " + QString::number(channelIndex)) : "invalid";
        QCOMPARE(user.hasChannel(channelIndex), channelIsExpected);
        QString channelName = user.getChannel(channelIndex).getName();
        QCOMPARE(channelName, expectedChannelName);
    }
}

void TestServerInfo::removeUserChannel_data()
{
    QTest::addColumn<quint8>("channelsToAdd");
    QTest::addColumn<quint8>("channelsToRemove");

    QTest::newRow("Addind 2 and Removing 2 channels") << (quint8)2 << (quint8)2;
    QTest::newRow("Addind 1 and Removing 2 channels") << (quint8)1 << (quint8)2;
}


void TestServerInfo::removeUserChannel()
{
    ServerInfo server("localhost", 2040, 2);
    QString userFullName("anon@localhost");
    server.addUser(User(userFullName));

    QFETCH(quint8, channelsToAdd);
    QFETCH(quint8, channelsToRemove);

    //adding some channels
    for (quint8 channelIndex = 0; channelIndex < channelsToAdd; ++channelIndex) {
        QString channelName = "channel " + QString::number(channelIndex);
        server.addUserChannel(userFullName, UserChannel(channelName, channelIndex, 0, true));
    }

    //removing channels and check
    for (quint8 channelIndex = 0; channelIndex < channelsToRemove; ++channelIndex) {
        UserChannel channel = server.getUser(userFullName).getChannel(channelIndex);
        if(channelsToRemove >= channelsToAdd){
            server.removeUserChannel(userFullName, channel);
            QVERIFY(!server.getUser(userFullName).hasChannel(channel.getIndex()));
        }
        else{
            QCOMPARE(channel.getName(), QString("invalid"));
        }
    }
}

void TestServerInfo::updateUserChannel_data()
{
    QTest::addColumn<quint8>("channelsToAdd");
    QTest::addColumn<quint8>("channelsToUpdate");

    QTest::newRow("Addind 2 and Updating 2 channels") << (quint8)2 << (quint8)2;
    QTest::newRow("Addind 1 and Updating 2 channels") << (quint8)1 << (quint8)2;
}

void TestServerInfo::updateUserChannel()
{
    ServerInfo server("localhost", 2040, 2);
    QString userFullName("anon@localhost");
    server.addUser(User(userFullName));

    QFETCH(quint8, channelsToAdd);
    QFETCH(quint8, channelsToUpdate);

    //adding channels
    for (quint8 index = 0; index < channelsToAdd; ++index) {
        server.addUserChannel(userFullName, UserChannel("channel name " + QString::number(index), index, 0, true));
    }

    //updating channels names
    for (quint8 index = 0; index < channelsToUpdate; ++index) {
        bool channelIsExpected = index < channelsToAdd;
        QString newName = "newChannelName" + QString::number(index);
        server.updateUserChannel(userFullName, UserChannel(newName, index, 0, true));
        QString channelName = server.getUser(userFullName).getChannel(index).getName();
        QCOMPARE(channelName, channelIsExpected ? newName : QString("invalid"));
    }
}


void TestServerInfo::renameKeepsReceiveState()
{
    ServerInfo server("localhost", 2049, 2);
    const QString user("anon@localhost");
    server.addUser(User(user));
    server.addUserChannel(user, UserChannel("Guitar", 0, 0, true));
    server.addUserChannel(user, UserChannel("Mic", 1, 2, true));
    server.updateUserChannelReceiveStatus(user, 1, false);

    server.updateUserChannel(user, UserChannel("Electric Guitar", 0, 0, true));
    server.updateUserChannel(user, UserChannel("Voice", 1, 2, true));
    const auto updated = server.getUser(user);
    QCOMPARE(updated.getChannel(0).getName(), QString("Electric Guitar"));
    QVERIFY(updated.getChannel(0).isActive());
    QVERIFY(!updated.getChannel(1).isActive());
    QVERIFY(updated.getChannel(1).isVoiceChatChannel());
}

void TestServerInfo::departureKeepsRemainingChannels()
{
    ServerInfo server("localhost", 2049, 2);
    const QString name("player@one");
    const QString other("player@two");
    server.addUser(User(other));
    server.addUserChannel(other, UserChannel("Bass", 0, 0, true));

    for (int removed = 0; removed <= 2; ++removed) {
        server.addUser(User(name));
        for (int i = 0; i < 2; ++i) {
            const UserChannel channel("Audio", i, 0, true);
            server.addUserChannel(name, channel);
            if (i < removed)
                server.removeUserChannel(name, channel);
        }
        const User departing = server.removeUser(name);
        QCOMPARE(departing.getFullName(), name);
        QCOMPARE(departing.getChannelsCount(), 2 - removed);
        for (int i = 0; i < 2; ++i)
            QCOMPARE(departing.hasChannel(i), i >= removed);
        QVERIFY(!server.containsUser(name));
        QVERIFY(server.getUser(other).hasChannel(0));
        const User duplicate = server.removeUser(name);
        QCOMPARE(duplicate.getFullName(), name);
        QCOMPARE(duplicate.getChannelsCount(), 0);
    }
}
