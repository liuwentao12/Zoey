#pragma once
#include <QTextDocument>
#include <QTextCursor>
#include <QTextBlock>
#include <QTextFragment>
#include <QVariant>

namespace zoey::ui {
// Model output is untrusted. Never load resources referenced by a reply.
class ReplyDocument final : public QTextDocument {
    QVariant loadResource(int,const QUrl &) override { return {}; }
public:
    QString render(const QString &text) {
        setMarkdown(text,QTextDocument::MarkdownDialectGitHub | QTextDocument::MarkdownNoHTML);
        QTextCursor cursor(this);
        for (auto block=begin();block.isValid();block=block.next()) {
            for (auto it=block.begin();!it.atEnd();++it) {
                const auto f=it.fragment();
                if (f.charFormat().isImageFormat()) {
                    cursor.setPosition(f.position());
                    cursor.setPosition(f.position()+f.length(),QTextCursor::KeepAnchor);
                    cursor.setCharFormat(QTextCharFormat());
                }
            }
        }
        return toHtml();
    }
};
}
