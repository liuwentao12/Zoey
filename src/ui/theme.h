#include <QString>
#pragma once
namespace zoey {
namespace ui {
constexpr auto theme = R"qss(
QWidget { color:#192f30; font-size:15px; }
QWidget#root { background:#fcfdfc; }
#rail { background:#eff4f2; border-right:1px solid #e4ebe8; }
#brand { font-size:25px; font-weight:700; }
#hero { font-size:30px; font-weight:600; }
#heading { font-size:19px; font-weight:600; }
#small { color:#617573; font-size:13px; }
#reading { font-weight:600; font-size:14px; }
#value { font-weight:600; font-size:26px; }
#card, #composer { background:white; border:1px solid #dbe5e1; border-radius:16px; }
#composer { border:1px solid #afc8c1; border-radius:21px; }
#user { background:#e2f2ec; border-radius:15px; padding:12px 16px; }
#answer { padding:6px 0; }
#error { color:#a33725; background:#fff0eb; padding:10px; border-radius:10px; }
QPushButton { border:none; background:transparent; padding:9px 12px; border-radius:10px; }
QPushButton#showcaseButton, QPushButton#modelButton, QPushButton#nav, QPushButton#deviceButton, QPushButton#historyButton, QPushButton#gatewayButton { text-align:left; padding:9px; }
QPushButton:hover { background:#e1ebe7; }
QPushButton:checked { background:#d5e9e2; color:#0c5b4d; font-weight:600; }
QPushButton#newConversationButton, QPushButton#analysisButton, QPushButton#sendButton {
    background:#116f60; color:white; font-weight:600; padding:11px; }
QPushButton#newConversationButton:hover, QPushButton#analysisButton:hover, QPushButton#sendButton:hover { background:#09574b; }
QPushButton#sendButton { border-radius:19px; padding:0; }
QPushButton#sendButton:disabled, QPushButton#analysisButton:disabled, QPushButton#newConversationButton:disabled { background:#a6bbb5; }
QPushButton#deviceOn, QPushButton#deviceOff, QPushButton#chip { border:1px solid #dce6e2; border-radius:17px; font-size:13px; padding:8px 13px; }
QPushButton:disabled { color:#81918e; }
QPushButton:focus { border:1px solid #54aa94; }
QLineEdit { background:white; border:none; font-size:16px; padding:6px; selection-background-color:#167462; }
QScrollArea, #thread { border:none; background:transparent; }
QScrollBar:vertical { width:7px; background:transparent; }
QScrollBar::handle:vertical { background:#c9d9d3; border-radius:3px; min-height:25px; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height:0; }
QListWidget { background:transparent; border:none; outline:0; }
QListWidget::item { padding:12px; border-radius:10px; }
QListWidget::item:selected { background:#d5e9e2; color:#16574b; }
#demoAction { color:white; background:#116f60; font-weight:600; border-radius:12px; padding:12px 22px; }
#demoAction:hover { background:#128373; }
#demoAction:disabled { background:#a6bbb5; }
QCheckBox { spacing:9px; }
)qss";
inline QString style(bool dark)
{
    QString css=QString::fromUtf8(theme);
    if (!dark) return css;
    const char *palette[][2]={
        {"#192f30","#e2efec"},{"#fcfdfc","#142020"},{"#eff4f2","#0f191a"},
        {"#e4ebe8","#243938"},{"#617573","#a4bdb7"},{"background:white","background:#1d2d2d"},
        {"#dbe5e1","#405a55"},{"#afc8c1","#50736b"},{"#e2f2ec","#24493f"},
        {"#a33725","#ffc4b5"},{"#fff0eb","#482a29"},{"#e1ebe7","#263e39"},
        {"#d5e9e2","#22483e"},{"#0c5b4d","#a7f1d9"},{"#dce6e2","#3f5954"},
        {"#16574b","#a7f1d9"},{"#c9d9d3","#46645e"},{"#a6bbb5","#38534c"}
    };
    for (const auto &pair : palette) css.replace(pair[0],pair[1]);
    return css;
}
} // namespace ui
} // namespace zoey
