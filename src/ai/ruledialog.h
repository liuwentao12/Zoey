#pragma once

#include "common/chatmessage.h"

namespace zoey::ruletools {
// In-memory clarification only: keep complete user/question turns, never mix
// separate rules, and never silently discard the initial intent to fit a limit.
class Dialog {
public:
    bool begin(const QString &text) {
        const auto input=text.trimmed();
        if (!pending.isEmpty() || input.isEmpty() || bytes()+input.toUtf8().size()>MaxBytes)
            return false;
        pending=input;
        return true;
    }

    ChatMessages messages() const {
        auto result=history;
        if (!pending.isEmpty()) result.append({ChatMessage::Role::User,pending});
        return result;
    }

    bool question(const QString &text) {
        const auto query=text.trimmed();
        if (pending.isEmpty() || query.isEmpty() || history.size()>=MaxQuestions*2 ||
            bytes()+pending.toUtf8().size()+query.toUtf8().size()>MaxBytes)
            return false;
        history.append({ChatMessage::Role::User,pending});
        history.append({ChatMessage::Role::Assistant,query});
        pending.clear();
        return true;
    }

    bool hasContext() const { return !history.isEmpty(); }
    void retry() { pending.clear(); }
    void reset() { history.clear(); pending.clear(); }

private:
    int bytes() const {
        int count=0;
        for (const auto &message:history) count+=message.content.toUtf8().size();
        return count;
    }
    static constexpr int MaxQuestions=3;
    static constexpr int MaxBytes=4096;
    ChatMessages history;
    QString pending;
};
}
