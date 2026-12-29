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
QPushButton#nav, QPushButton#historyButton, QPushButton#gatewayButton { text-align:left; padding:12px; }
QPushButton:hover { background:#e1ebe7; }
QPushButton:checked { background:#d5e9e2; color:#0c5b4d; font-weight:600; }
QPushButton#newConversationButton, QPushButton#analysisButton, QPushButton#sendButton {
    background:#116f60; color:white; font-weight:600; padding:11px; }
QPushButton#newConversationButton:hover, QPushButton#analysisButton:hover, QPushButton#sendButton:hover { background:#09574b; }
QPushButton#sendButton { border-radius:19px; padding:0; }
QPushButton#sendButton:disabled, QPushButton#analysisButton:disabled, QPushButton#newConversationButton:disabled { background:#a6bbb5; }
QPushButton#chip { border:1px solid #dce6e2; border-radius:17px; font-size:13px; padding:8px 13px; }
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
QCheckBox { spacing:9px; }
)qss";
constexpr auto dark = R"qss(
QWidget { color:#e2efec; }
QWidget#root { background:#142020; }
#rail { background:#0f191a; border-right:1px solid #243938; }
#small { color:#a4bdb7; }
#card, #composer { background:#1d2d2d; border:1px solid #405a55; }
QLineEdit { background:#1d2d2d; color:#edf6f4; }
#user { background:#24493f; }
#error { background:#482a29; color:#ffc4b5; }
QPushButton:hover { background:#263e39; }
QPushButton:checked, QListWidget::item:selected { background:#22483e; color:#a7f1d9; }
QPushButton#chip { border:1px solid #3f5954; }
QPushButton:disabled { color:#849994; }
QScrollBar::handle:vertical { background:#46645e; }
)qss";
} // namespace ui
} // namespace zoey
