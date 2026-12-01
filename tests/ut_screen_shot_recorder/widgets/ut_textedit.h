// SPDX-FileCopyrightText: 2022-2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <gtest/gtest.h>
#include <QTest>
#include <QDebug>
#include <QTimer>
#include <QTextCharFormat>
#include <QTextCursor>
#include <DPalette>

#include "stub.h"
#include "addr_pri.h"
#include "../../src/widgets/textedit.h"

using namespace testing;
DGUI_USE_NAMESPACE

ACCESS_PRIVATE_FUN(TextEdit, void(QMouseEvent *e), mousePressEvent);
ACCESS_PRIVATE_FUN(TextEdit, void(QMouseEvent *e), mouseMoveEvent);
ACCESS_PRIVATE_FUN(TextEdit, void(QMouseEvent *e), mouseReleaseEvent);
ACCESS_PRIVATE_FUN(TextEdit, void(QMouseEvent *e), mouseDoubleClickEvent);
ACCESS_PRIVATE_FUN(TextEdit, void(QInputMethodEvent *e),inputMethodEvent);
ACCESS_PRIVATE_FUN(TextEdit, void(QKeyEvent *e),keyPressEvent);
ACCESS_PRIVATE_FUN(TextEdit, void(QFocusEvent *e), focusInEvent);
ACCESS_PRIVATE_FIELD(TextEdit, bool, m_isPressed);
ACCESS_PRIVATE_FIELD(TextEdit, QPointF, m_pressPoint);


class TextEditTest:public testing::Test{

public:
    Stub stub;
    TextEdit *m_textEdit;
    QString m_tips = QString("tips");
    virtual void SetUp() override{
        m_textEdit = new TextEdit(1,nullptr);
    }

    virtual void TearDown() override{
        if(nullptr != m_textEdit)
            delete m_textEdit;
    }
};

TEST_F(TextEditTest, mousePressEvent)
{
    QMouseEvent *e = new QMouseEvent(QEvent::MouseButtonPress, QPoint(10,10), QPoint(10,10), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);

    m_textEdit->setEditing(true);
    call_private_fun::TextEditmousePressEvent(*m_textEdit,e);

    m_textEdit->setReadOnly(true);
    m_textEdit->setEditing(false);
    call_private_fun::TextEditmousePressEvent(*m_textEdit,e);

    m_textEdit->setEditing(false);
    QMouseEvent *leftButtonEvent = new QMouseEvent(QEvent::MouseButtonPress, QPoint(10,10), QPoint(10,10), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    call_private_fun::TextEditmousePressEvent(*m_textEdit,leftButtonEvent);

    delete e;
    delete leftButtonEvent;
}

TEST_F(TextEditTest, mouseMoveEvent)
{
    m_textEdit->setEditing(true);
    QMouseEvent *e = new QMouseEvent(QEvent::MouseButtonPress, QPoint(10,10), QPoint(10,10), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    call_private_fun::TextEditmouseMoveEvent(*m_textEdit,e);

    m_textEdit->setEditing(false);
    access_private_field::TextEditm_isPressed(*m_textEdit) = true;
    access_private_field::TextEditm_pressPoint(*m_textEdit) = QPointF(0,10);
    call_private_fun::TextEditmouseMoveEvent(*m_textEdit,e);

    delete e;
}

TEST_F(TextEditTest, mouseReleaseEvent)
{
    QMouseEvent *e = new QMouseEvent(QEvent::MouseButtonPress, QPoint(10,10), QPoint(10,10), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    m_textEdit->setEditing(true);
    call_private_fun::TextEditmouseReleaseEvent(*m_textEdit,e);
    m_textEdit->setEditing(false);
    m_textEdit->setReadOnly(true);
    call_private_fun::TextEditmouseReleaseEvent(*m_textEdit,e);

    delete e;
}

TEST_F(TextEditTest, mouseDoubleClickEvent)
{
    QMouseEvent *e = new QMouseEvent(QEvent::MouseButtonPress, QPoint(10,10), QPoint(10,10), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    call_private_fun::TextEditmouseDoubleClickEvent(*m_textEdit,e);
    delete e;
}

TEST_F(TextEditTest, inputMethodEvent)
{
    QInputMethodEvent *e = new QInputMethodEvent();
    call_private_fun::TextEditinputMethodEvent(*m_textEdit,e);
    delete e;
}

TEST_F(TextEditTest, keyPressEvent)
{
    m_textEdit->setReadOnly(false);
    QKeyEvent *escEvent = new QKeyEvent(static_cast<QKeyEvent::Type>(6), Qt::Key_Escape, Qt::NoModifier);
    call_private_fun::TextEditkeyPressEvent(*m_textEdit,escEvent);

    QEventLoop eventloop;
    QTimer::singleShot(200, &eventloop, [&](){ eventloop.quit(); });
    eventloop.exec();

    delete escEvent;
}

TEST_F(TextEditTest, focusInEvent)
{
    QFocusEvent *e = new QFocusEvent(static_cast<QKeyEvent::Type>(8));
    call_private_fun::TextEditfocusInEvent(*m_textEdit,e);

    QEventLoop eventloop;
    QTimer::singleShot(200, &eventloop, [&](){ eventloop.quit(); });
    eventloop.exec();

    delete e;
}

TEST_F(TextEditTest, setColor)
{
    m_textEdit->setColor(QColor());
}

TEST_F(TextEditTest, getIndex)
{
    EXPECT_EQ(1,m_textEdit->getIndex());
}

TEST_F(TextEditTest, updateCursor)
{
    m_textEdit->updateCursor();
}

TEST_F(TextEditTest, setCursorVisible)
{
    m_textEdit->setCursorVisible(true);
    m_textEdit->setCursorVisible(false);
}

TEST_F(TextEditTest, setFontSize)
{
    m_textEdit->setFontSize(10);
}

TEST_F(TextEditTest, selectedRangeFontSizeUpdatesCharacterFormat)
{
    m_textEdit->setPlainText(QStringLiteral("alpha beta gamma"));

    QTextCharFormat initialFormat;
    QFont initialFont;
    initialFont.setPixelSize(12);
    initialFormat.setFont(initialFont);
    QTextCursor allText(m_textEdit->document());
    allText.select(QTextCursor::Document);
    allText.mergeCharFormat(initialFormat);

    QTextCursor selection = m_textEdit->textCursor();
    selection.setPosition(6);
    selection.setPosition(10, QTextCursor::KeepAnchor);
    m_textEdit->setTextCursor(selection);

    m_textEdit->setFontSize(36);

    QTextCursor selectedText(m_textEdit->document());
    selectedText.setPosition(6);
    selectedText.setPosition(10, QTextCursor::KeepAnchor);
    EXPECT_EQ(selectedText.charFormat().font().pixelSize(), 36);

    QTextCursor unselectedText(m_textEdit->document());
    unselectedText.setPosition(0);
    unselectedText.setPosition(5, QTextCursor::KeepAnchor);
    EXPECT_EQ(unselectedText.charFormat().font().pixelSize(), 12);
}

TEST_F(TextEditTest, setEditing)
{
    m_textEdit->setEditing(true);
}

TEST_F(TextEditTest, setSelecting)
{
    m_textEdit->setSelecting(true);
}

TEST_F(TextEditTest, updateContentSize)
{
    m_textEdit->updateContentSize(QString("在此处添加文本"));
}

// 触发构造函数中 contentsChanged 信号连接的 lambda（L62）。
// setReadOnly(false) + setPlainText 后 document 会发出 contentsChanged。
TEST_F(TextEditTest, insertTextTriggersContentsChangedLambda)
{
    m_textEdit->setReadOnly(false);
    EXPECT_NO_FATAL_FAILURE(m_textEdit->setPlainText(QStringLiteral("hello")));
    EXPECT_FALSE(m_textEdit->toPlainText().isEmpty());
}
