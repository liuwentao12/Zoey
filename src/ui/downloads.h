#pragma once
#include "ai/modelstore.h"
#include "ai/modelservice.h"
#include <QComboBox>
#include <QLineEdit>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>
#include <QLabel>
#include <functional>

namespace zoey::ui {
inline void downloads(QVBoxLayout *box, ModelService *service, QComboBox *files,
                      std::function<void()> refresh)
{
    auto *page = box->parentWidget();
    const auto folder = service->config().folder;
    auto *url = new QLineEdit;
    url->setPlaceholderText("粘贴可信来源的 HTTPS 单文件 .gguf 直链");
    auto *get = new QPushButton("下载");
    auto *cancel = new QPushButton("取消");
    auto *remove = new QPushButton("移至回收站");
    auto *row = new QHBoxLayout;
    row->addWidget(url,1);
    for (auto *b : {get,cancel,remove}) row->addWidget(b);
    cancel->setEnabled(false);
    box->addLayout(row);
    auto *bar = new QProgressBar;
    bar->hide();
    box->addWidget(bar);
    auto *message = new QLabel;
    message->setTextFormat(Qt::PlainText);
    message->setWordWrap(true);
    box->addWidget(message);
    auto *network = new QNetworkAccessManager(page);
    QObject::connect(get,&QPushButton::clicked,page,[=] {
        const QUrl source(url->text().trimmed(),QUrl::StrictMode);
        const QString name = store::fileName(source);
        const auto dest = QDir(folder).filePath(name);
        if (name.isEmpty() || QFile::exists(dest)) {
            message->setText("请检查链接和文件名。已有文件不会被覆盖。");
            return;
        }
        auto *tmp = new QTemporaryFile(QDir(folder).filePath(".download-XXXXXX"),page);
        if (!tmp->open()) {
            message->setText(tmp->errorString());
            delete tmp;
            return;
        }
        get->setEnabled(false);
        url->setEnabled(false);
        cancel->setEnabled(true);
        message->setText("正在下载 " + name);
        bar->setRange(0,0);
        bar->show();
        QNetworkRequest req(source);
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setRawHeader("Accept-Encoding","identity");
        req.setTransferTimeout(90000);
        auto *reply = network->get(req);
        reply->setReadBufferSize(1024*1024);
        QObject::connect(cancel,&QPushButton::clicked,reply,&QNetworkReply::abort);
        QObject::connect(reply,&QNetworkReply::downloadProgress,page,[=](qint64 n,qint64 total) {
            if (total>0) {
                bar->setRange(0,100);
                bar->setValue(int(100.0*n/total));
            }
            message->setText(QString("%1 · 已下载 %2 MiB").arg(name).arg(n/1048576));
        });
        const auto drain = [=] {
            while (reply->bytesAvailable()>0) {
                const auto chunk = reply->read(256*1024);
                if (chunk.isEmpty() || tmp->write(chunk)!=chunk.size()) return false;
            }
            return true;
        };
        QObject::connect(reply,&QNetworkReply::readyRead,page,[=] {
            if (!drain()) reply->abort();
        });
        QObject::connect(reply,&QNetworkReply::finished,page,[=] {
            const auto length = reply->header(QNetworkRequest::ContentLengthHeader);
            const bool ok = !reply->error() && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()==200 &&
                drain() && store::publish(*tmp,dest,length.isValid()?length.toLongLong():-1);
            message->setText(ok ? "下载完成 · "+name :
                reply->error()==QNetworkReply::OperationCanceledError ? "下载已取消或磁盘写入失败" :
                reply->error() ? reply->errorString() : "文件不完整、格式错误或目标已存在");
            tmp->deleteLater();
            reply->deleteLater();
            bar->hide();
            url->setEnabled(true);
            get->setEnabled(true);
            cancel->setEnabled(false);
            if (ok) {
                url->clear();
                refresh();
                files->setCurrentIndex(files->findData(name));
            }
        });
    });
    QObject::connect(remove,&QPushButton::clicked,page,[=] {
        const auto name = files->currentData().toString();
        const auto allowed = [=] {
            return !name.isEmpty() && !service->isSwitching() &&
                (!service->pid() || service->selected()!=name) && service->config().files().contains(name);
        };
        if (!allowed()) { message->setText("请先卸载模型，默认模型不能删除。"); return; }
        if (QMessageBox::question(page,"移至回收站","移除本地模型 "+name+"？",
                QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
        if (!allowed() || !QFile::moveToTrash(QDir(folder).filePath(name))) {
            message->setText("无法移至回收站，文件已保留。");
            return;
        }
        refresh();
        message->setText("已移至回收站 · "+name);
    });
}
}
