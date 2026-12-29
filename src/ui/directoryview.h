#pragma once
#include "devices/directory.h"
#include <QDir>
#include <QHeaderView>
#include <QLabel>
#include <QStandardPaths>
#include <QTableWidget>
#include <QVBoxLayout>

namespace zoey::ui {
inline QWidget *directoryView(const QList<QByteArray> &ids)
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    auto *notice = new QLabel;
    notice->setWordWrap(true);
    layout->addWidget(notice);
    auto *table = new QTableWidget(0, 4);
    table->setObjectName("discoveredNodes");
    table->setHorizontalHeaderLabels({"设备 ID", "上报能力", "能力广播", "配置"});
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->verticalHeader()->hide();
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    layout->addWidget(table);

    const auto host = qEnvironmentVariable("ZOEY_MQTT_HOST", "127.0.0.1");
    const int port = qEnvironmentVariable("ZOEY_MQTT_PORT", "1883").toInt();
    const auto folder = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const bool simulated = qEnvironmentVariableIsSet("ZOEY_SIMULATED");
    QString path = ":memory:";
    if (!simulated && !folder.isEmpty() && QDir().mkpath(folder))
        path = QDir(folder).filePath("devices.sqlite3");
    auto *directory = new Directory(path, host + ":" + QString::number(port), page);
    const auto render = [=] {
        QString hint = "自动发现仅供查看。将 ID 加入 ZOEY_DEVICE_IDS 并重启后，才可管理支持开关的节点。";
        if (simulated) hint += " 模拟目录仅在本次运行有效。";
        else if (path == ":memory:" || !directory->persistent()) hint += " 目录无法保存，当前仅使用内存。";
        if (directory->entries().isEmpty()) hint += " 等待节点广播能力。";
        notice->setText(hint);
        table->setRowCount(directory->entries().size());
        int row = 0;
        const auto &records = directory->entries();
        for (auto it = records.cbegin(); it != records.cend(); ++it, ++row) {
            const auto &entry = it.value();
            const QStringList fields{QString::fromLatin1(it.key()),
                entry.capabilities == "state,switch" ? "状态、开关" : "状态",
                entry.fresh() ? "近期收到" : "待确认",
                ids.contains(it.key()) ? "已配置" : "仅发现"};
            for (int col = 0; col < fields.size(); ++col)
                table->setItem(row, col, new QTableWidgetItem(fields.at(col)));
        }
    };
    QObject::connect(directory, &Directory::changed, page, render);
    render();
    directory->listen(host.toUtf8(), port);
    return page;
}
}
