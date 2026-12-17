// Copyright (C) 2020 ~ 2021 Uniontech Software Technology Co.,Ltd.
// SPDX-FileCopyrightText: 2022-2026 UnionTech Software Technology Co., Ltd.
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "configsettings.h"
#include "saveutils.h"
#include "../utils.h"
#include "../utils/log.h"

#include <QDir>
#include <QFileInfo>
#include <QApplication>
#include <QTemporaryFile>
#include <QDebug>
#include <QCoreApplication>
#include <QMetaObject>
#include <QMap>
#include <QThread>
#include <QTimer>

namespace {

bool sameSettingValue(const QVariant &current, const QVariant &candidate,
                      const QVariant &defaultValue)
{
    if (current == candidate)
        return true;

    if (defaultValue.typeId() == QMetaType::Int)
        return current.toInt() == candidate.toInt();
    if (defaultValue.typeId() == QMetaType::Bool)
        return current.toBool() == candidate.toBool();
    return current.toString() == candidate.toString();
}

} // namespace

class ConfigSettingsWriter final : public QObject
{
public:
    explicit ConfigSettingsWriter(QObject *parent = nullptr)
        : QObject(parent)
    {
    }

    void enqueue(const QString &group, const QString &key, const QVariant &value)
    {
        m_pending[group].insert(key, value);
        if (!m_flushTimer) {
            m_flushTimer = new QTimer(this);
            m_flushTimer->setSingleShot(true);
            m_flushTimer->setInterval(0);
            connect(m_flushTimer, &QTimer::timeout,
                    this, &ConfigSettingsWriter::flushPending);
        }
        if (!m_flushTimer->isActive())
            m_flushTimer->start();
    }

    void flushNow()
    {
        if (m_flushTimer)
            m_flushTimer->stop();
        flushPending();
    }

private:
    void flushPending()
    {
        if (m_pending.isEmpty())
            return;

        const QMap<QString, QMap<QString, QVariant>> pending = m_pending;
        m_pending.clear();

        if (!m_settings) {
            m_settings = new QSettings(QStringLiteral("deepin/deepin-screen-recorder"),
                                       QStringLiteral("deepin-screen-recorder"));
        }

        for (auto group = pending.cbegin(); group != pending.cend(); ++group) {
            m_settings->beginGroup(group.key());
            for (auto key = group.value().cbegin(); key != group.value().cend(); ++key)
                m_settings->setValue(key.key(), key.value());
            m_settings->endGroup();
        }
        // QSettings::sync() can block for hundreds of milliseconds on some
        // filesystems. It runs here on the writer thread, never on the UI thread.
        m_settings->sync();
    }

    QMap<QString, QMap<QString, QVariant>> m_pending;
    QSettings *m_settings = nullptr;
    QTimer *m_flushTimer = nullptr;
};

ConfigSettings::ConfigSettings(QObject *parent)
    : QObject(parent)
{
    qCDebug(dsrApp) << "ConfigSettings constructor called.";
    m_settings = new QSettings("deepin/deepin-screen-recorder", "deepin-screen-recorder");
    loadSettingsCache();
    m_writerThread = new QThread(this);
    m_writer = new ConfigSettingsWriter;
    m_writer->moveToThread(m_writerThread);
    m_writerThread->start();
    if (QCoreApplication *app = QCoreApplication::instance()) {
        connect(app, &QCoreApplication::aboutToQuit, this,
                &ConfigSettings::flush, Qt::DirectConnection);
    }
    setValue("effect", "is_blur", false);
    setValue("effect", "is_mosaic", false);
    qCDebug(dsrApp) << "Config file path: " << m_settings->fileName();
}

ConfigSettings *ConfigSettings::m_configSettings = nullptr;
const QMap<QString, QMap<QString, QVariant>> ConfigSettings::m_defaultConfig = {
    {"rectangle", {{"color_index", 3}, {"line_width", 0}}},
    {"oval", {{"color_index", 3}, {"line_width", 0}}},
    {"line", {{"color_index", 3}, {"line_width", 0}}},
    {"arrow", {{"color_index", 3}, {"line_width", 0}}},
    {"pen", {{"color_index", 3}, {"line_width", 0}}},
    // 模糊类型， 模糊、马赛克；模糊形状，矩形，圆形；模糊强度
    {"effect", {{"isBlur", false}, {"isOval", 0}, {"radius", 0}, {"line_width", 1}}},
    {"text", {{"color_index", 3}, {"fontsize", 0}}},
    // 序号标注工具，颜色与线宽（线宽对应序号圆圈大小档位）
    {"sequence", {{"color_index", 3}, {"line_width", 1}}},
    // 圆角截图：开启状态由 radius>0 表示；ratio_type 表示尺寸/比例下拉模式，
    // remember 表示下次启动是否应用 fixed_width/fixed_height。
    {"rounded", {{"radius", 0}, {"ratio_type", 0}, {"remember", false}, {"remember_ratio", false}, {"fixed_width", 0}, {"fixed_height", 0}}},
    // 几何图形类型，矩形或椭圆
    {"shape", {{"current", "rectangle"}}},
    // 截图保存选项，格式，保存位置选项
    //save_dir: 普通路径
    //save_dir_change: 指定路径是否需要改变
    {"shot", {{"format", 0}, {"save_op", 0}, {"save_cursor", 0}, {"save_dir", ""},  {"save_dir_change", false}, {"border_index", 0}, {"save_ways", 0}, {"save_ask_dir", ""}, {"ai_assistant_used", false}, {"location_state", 0}}},
    // 录屏保存选项
    // curor 0 不录制鼠标，及不录制鼠标点击,1 录制鼠标,2 录制鼠标点击,3 录制鼠标，及录制鼠标点击,
    // audio 0 不录制任何音频,1 麦克风音频, 2 录制系统音频,3 录制混音,
    // save_op 保存位置视频目录 0, 桌面 1
    {"recorder", {{"format", 1}, {"frame_rate", 24}, {"save_op", 0}, {"save_dir", ""}, {"cursor", 0}, {"audio", 3}}},
};

ConfigSettings *ConfigSettings::instance()
{
    qCDebug(dsrApp) << "Getting ConfigSettings instance.";
    if (!m_configSettings) {
        qCDebug(dsrApp) << "Creating new ConfigSettings instance.";
        m_configSettings = new ConfigSettings();
    }

    qCDebug(dsrApp) << "Returning ConfigSettings instance.";
    return m_configSettings;
}

void ConfigSettings::loadSettingsCache()
{
    const QStringList groups = m_settings->childGroups();
    for (const QString &group : groups) {
        m_settings->beginGroup(group);
        const QStringList keys = m_settings->childKeys();
        for (const QString &key : keys) {
            m_valueCache.insert(group + QLatin1Char('\x1f') + key,
                                m_settings->value(key));
            m_knownKeys[group].insert(key);
        }
        m_settings->endGroup();
    }

    // 默认值也放进内存缓存，后续 getValue/setValue 不再在主线程触碰
    // QSettings 文件，避免后台落盘持有文件锁时阻塞 UI 线程。
    for (auto group = m_defaultConfig.cbegin(); group != m_defaultConfig.cend(); ++group) {
        for (auto key = group.value().cbegin(); key != group.value().cend(); ++key) {
            const QString cacheKey = group.key() + QLatin1Char('\x1f') + key.key();
            if (!m_valueCache.contains(cacheKey))
                m_valueCache.insert(cacheKey, key.value());
        }
    }
}

void ConfigSettings::setValue(const QString &group, const QString &key, const QVariant &val)
{
    qCDebug(dsrApp) << "Setting value for group: " << group << ", key: " << key << ", value: " << val;
    if (!m_defaultConfig.contains(group) || !m_defaultConfig[group].contains(key)) {
        qCDebug(dsrApp) << "Default config does not contain group or key. Group: " << group << ", Key: " << key;
        return;
    }

    if (val.type() == QVariant::Int) {
        qCDebug(dsrApp) << "Value type is Int. Emitting shapeConfigChanged.";
        emit shapeConfigChanged(group, key, val.toInt());
    }

    bool persist = false;
    {
        QMutexLocker locker(&m_mutex);
        const QVariant fallback = m_defaultConfig.value(group).value(key);
        const QString cacheKey = group + QLatin1Char('\x1f') + key;
        const auto cached = m_valueCache.constFind(cacheKey);
        const QVariant current = cached != m_valueCache.cend() ? cached.value() : fallback;
        const bool stored = m_knownKeys.value(group).contains(key);

        // 初始化界面和切换工具时会重复写回当前配置值。没有变化时不触发
        // QSettings 落盘，避免当前文件系统上数百毫秒的同步写阻塞 UI。
        persist = !stored || !sameSettingValue(current, val, fallback);
        m_valueCache.insert(cacheKey, val);
        m_knownKeys[group].insert(key);
    }
    if (persist && m_writer) {
        ConfigSettingsWriter *writer = m_writer;
        QMetaObject::invokeMethod(writer,
                                  [writer, group, key, val]() {
                                      writer->enqueue(group, key, val);
                                  },
                                  Qt::QueuedConnection);
    }

    if (val.type() == QVariant::Int) {
        qCDebug(dsrApp) << "Config changed. Emitting shapeConfigChanged again.";
        emit shapeConfigChanged(group, key, val.toInt());
    }
    qCDebug(dsrApp) << "Value set successfully.";
}

QVariant ConfigSettings::getValue(const QString &group, const QString &key)
{
    qCDebug(dsrApp) << "Getting value for group: " << group << ", key: " << key;
    QMutexLocker locker(&m_mutex);
    const QString cacheKey = group + QLatin1Char('\x1f') + key;
    const auto cached = m_valueCache.constFind(cacheKey);
    if (cached != m_valueCache.cend()) {
        qCDebug(dsrApp) << "Settings cache contains key.";
        return cached.value();
    }

    const QVariant value = getDefaultValue(group, key);
    qCDebug(dsrApp) << "Returning value: " << value;
    return value;
}

QVariant ConfigSettings::getDefaultValue(const QString &group, const QString &key)
{
    qCDebug(dsrApp) << "Getting default value for group: " << group << ", key: " << key;
    QVariant value;
    if (m_defaultConfig.contains(group) && m_defaultConfig[group].contains(key)) {
        qCDebug(dsrApp) << "Default config contains group and key. Setting value.";
        value.setValue(m_defaultConfig[group][key]);
    } else {
        qCDebug(dsrApp) << "ERROR! Default config does not contain group or key. Group: " << group << ", Key: " << key;
    }
    qCDebug(dsrApp) << "Returning default value: " << value;
    return  value;
}

QStringList ConfigSettings::keys(const QString &group)
{
    qCDebug(dsrApp) << "Getting keys for group: " << group;
    QStringList v;
    {
        QMutexLocker locker(&m_mutex);
        v = m_knownKeys.value(group).values();
        v.sort();
    }
    qCDebug(dsrApp) << "Returning keys: " << v;
    return v;
}

void ConfigSettings::flush()
{
    flushPendingWrites();
}

void ConfigSettings::flushPendingWrites()
{
    if (!m_writer || !m_writerThread || !m_writerThread->isRunning())
        return;
    if (QThread::currentThread() == m_writerThread) {
        m_writer->flushNow();
        return;
    }
    QMetaObject::invokeMethod(m_writer,
                              [writer = m_writer]() { writer->flushNow(); },
                              Qt::BlockingQueuedConnection);
}

ConfigSettings::~ConfigSettings()
{
    qCDebug(dsrApp) << "ConfigSettings destructor called.";
    flush();
    if (m_writerThread) {
        m_writerThread->quit();
        m_writerThread->wait();
    }
    delete m_writer;
    m_writer = nullptr;
    delete m_settings;
    m_settings = nullptr;
}
