#pragma once
#include <QTextDocument>
#include <QRegularExpression>
#include <QVariant>

namespace zoey::ui {
// Model output is untrusted. Do not resolve resources or pass images to QLabel.
class ReplyDocument final : public QTextDocument {
    QVariant loadResource(int,const QUrl &) override { return {}; }
public:
    QString render(const QString &text) {
        QTextDocument::MarkdownFeatures flags(QTextDocument::MarkdownDialectGitHub);
        flags |= QTextDocument::MarkdownNoHTML;
        setMarkdown(text,flags);
        QString html=toHtml();
        static const QRegularExpression image(QStringLiteral("<img\\b[^>]*>"),
                                              QRegularExpression::CaseInsensitiveOption);
        html.remove(image);
        return html;
    }
};
}
