#pragma once
#include "devices/directory.h"
#include <QDir>
#include <QLineEdit>
#include <QPushButton>
#include <functional>
#include <memory>
#include <QHeaderView>
#include <QLabel>
#include <QStandardPaths>
#include <QTableWidget>
#include <QVBoxLayout>

namespace zoey::ui {
inline QWidget *directoryView(std::shared_ptr<QList<QByteArray>> ids,
                              std::function<QString(QByteArray)> addDevice,
                              std::function<void(int)> countChanged)
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    auto *title = new QLabel;
    title->setObjectName("heading");
    layout->addWidget(title);
    auto *row = new QHBoxLayout;
    auto *input = new QLineEdit;
    input->setObjectName("newDeviceId");
    input->setPlaceholderText("输入设备 ID，或从下方自动发现列表中选择");
    auto *add = new QPushButton("添加设备");
    add->setObjectName("addDevice");
    row->addWidget(input,1);
    row->addWidget(add);
    layout->addLayout(row);
    auto *error = new QLabel;
    error->setObjectName("error");
    error->hide();
    layout->addWidget(error);
    auto *notice = new QLabel;
    notice->setWordWrap(true);
    layout->addWidget(notice);
    auto *table = new QTableWidget(0, 4);
    table->setObjectName("discoveredNodes");
    table->setHorizontalHeaderLabels({"设备 ID", "上报能力", "能力广播", "配置"});
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->verticalHeader()->hide();
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    QObject::connect(table,&QTableWidget::cellClicked,page,[=](int row,int){
        input->setText(table->item(row,0)->text());
    });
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
        title->setText(ids->isEmpty() ? "尚未添加设备" : QString("已添加 %1 台设备").arg(ids->size()));
        QString hint = "自动发现 · 仅添加后才可管理。";
        if (simulated) hint += " 模拟目录仅在本次运行有效。";
        else if (path == ":memory:" || !directory->persistent()) hint += " 目录无法保存，当前仅使用内存。";
        if (directory->entries().isEmpty()) hint += " 等待节点广播能力。";
        notice->setText(hint);
        table->setRowCount(directory->entries().size());
        int fresh = 0;
        int row = 0;
        const auto &records = directory->entries();
        for (auto it = records.cbegin(); it != records.cend(); ++it, ++row) {
            const auto &entry = it.value();
            if (entry.fresh() && !ids->contains(it.key())) ++fresh;
            const QStringList fields{QString::fromLatin1(it.key()),
                entry.capabilities == "state,switch" ? "状态、开关" : "状态",
                entry.fresh() ? "近期收到" : "待确认",
                ids->contains(it.key()) ? "已配置" : "仅发现"};
            for (int col = 0; col < fields.size(); ++col)
                table->setItem(row, col, new QTableWidgetItem(fields.at(col)));
        }
        countChanged(fresh);
    };
    QObject::connect(add,&QPushButton::clicked,page,[=]{
        const auto message = addDevice(input->text().trimmed().toUtf8());
        error->setText(message);
        error->setVisible(!message.isEmpty());
        if (message.isEmpty()) { input->clear(); render(); }
    });
    QObject::connect(input,&QLineEdit::returnPressed,add,&QPushButton::click);
    QObject::connect(directory, &Directory::changed, page, render);
    render();
    directory->listen(host.toUtf8(), port);
    return page;
}
}
