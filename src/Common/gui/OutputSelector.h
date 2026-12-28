#pragma once

#include <QComboBox>
#include <QLabel>
#include <QListView>
#include <QStandardItemModel>
#include <QTimer>
#include <atomic>

namespace outputSelector {
inline QLabel* label(QComboBox* box, const QString& title)
{
    // Use the theme's QComboBox QAbstractItemView rules even on native menu styles.
    box->setView(new QListView(box));
    box->setStyleSheet("QComboBox { combobox-popup: 0; }");
    auto* caption = new QLabel(title, box->parentWidget());
    caption->setBuddy(box);
    return caption;
}

inline void showPairChoice(QComboBox* box, bool visible)
{
    box->setVisible(visible);
    if (auto* panel = box->parentWidget())
        for (auto* caption : panel->findChildren<QLabel*>(QString(), Qt::FindDirectChildrenOnly))
            if (caption->buddy() == box) caption->setVisible(visible);
}

// Host buses can be activated while the editor is open. Keep the selected
// pair for reconnection and leave the audio thread's master fallback intact.
inline void followHost(QComboBox* box, const std::atomic<unsigned>& available)
{
    auto* timer = new QTimer(box);
    auto refresh = [box, &available] {
        const unsigned mask = available.load(std::memory_order_relaxed);
        if (box->property("pairMask").toUInt() == mask) return;
        box->setProperty("pairMask", mask);
        showPairChoice(box, (mask & 14u) != 0);
        if (auto* model = qobject_cast<QStandardItemModel*>(box->model()))
            for (int i = 0; i < box->count(); ++i)
                if (auto* item = model->item(i)) item->setEnabled(mask & (1u << i));
    };
    refresh();
    QObject::connect(timer, &QTimer::timeout, box, refresh);
    timer->start(300);
}
}
