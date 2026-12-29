#pragma once
#include "common/chatmessage.h"
#include <QSettings>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>

namespace zoey {
// Keep the on-disk transcript separate from the model's smaller context window.
class Archive : public QObject {
public:
    explicit Archive(QObject *parent) : QObject(parent)
    {
        sessions = QJsonDocument::fromJson(settings.value("sessions/v1").toByteArray()).array();
    }
    bool enabled() const { return settings.value("sessions/save",false).toBool(); }
    void setEnabled(bool on) {
        settings.setValue("sessions/save",on);
        if (!on) active.clear();
    }
    int count() const { return sessions.size(); }
    QString summary(int i) const {
        const auto s=sessions.at(i).toObject();
        const auto turns=s.value("turns").toArray();
        return turns.first().toString().simplified().left(34)+"\n"+
            s.value("updated").toString()+QStringLiteral("   ·   %1 轮").arg(turns.size()/2);
    }
    void reset() { active.clear(); }
    ChatMessages open(int i) {
        ChatMessages result;
        const auto s=sessions.at(i).toObject();
        const auto turns=s.value("turns").toArray();
        for (int j=0;j+1<turns.size();j+=2) {
            result.append({ChatMessage::Role::User,turns.at(j).toString()});
            result.append({ChatMessage::Role::Assistant,turns.at(j+1).toString()});
        }
        active=enabled() ? s.value("id").toString() : QString();
        return result;
    }
    bool append(const QString &question,const QString &answer) {
        if (!enabled()) return true;
        QJsonArray turns;
        auto next=sessions;
        if (!active.isEmpty()) {
            for (int i=0;i<count();++i) {
                if (sessions.at(i).toObject().value("id").toString()==active) {
                    turns=next.takeAt(i).toObject().value("turns").toArray();
                    break;
                }
            }
        }
        turns.append(question);
        turns.append(answer);
        while (turns.size()>100) { turns.removeAt(0); turns.removeAt(0); }
        const QString id=active.isEmpty()?QUuid::createUuid().toString():active;
        next.prepend(QJsonObject{{"id",id},{"turns",turns},
            {"updated",QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm")}});
        while (next.size()>30) next.removeAt(next.size()-1);
        if (!commit(next)) return false;
        active=id;
        return true;
    }
    bool remove(int i) {
        auto next=sessions;
        auto id=next.takeAt(i).toObject().value("id").toString();
        if (!commit(next)) return false;
        if (active==id) reset();
        return true;
    }
private:
    bool commit(const QJsonArray &next) {
        settings.setValue("sessions/v1",QJsonDocument(next).toJson(QJsonDocument::Compact));
        settings.sync();
        if (settings.status()!=QSettings::NoError) return false;
        sessions=next;
        return true;
    }
    QSettings settings;
    QJsonArray sessions;
    QString active;
};
}
