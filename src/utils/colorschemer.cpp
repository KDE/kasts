// SPDX-FileCopyrightText: 2021 Carl Schwan <carlschwan@kde.org>
// SPDX-License-Identifier: LGPL-2.1-or-later

#include <KColorSchemeManager>
#include <QAbstractItemModel>

#include "colorschemer.h"

ColorSchemer::ColorSchemer(QObject *parent)
    : QObject(parent)
    , m_kColorSchemeManager(KColorSchemeManager::instance())
{
}

ColorSchemer::~ColorSchemer()
{
}

QAbstractItemModel *ColorSchemer::model() const
{
    return m_kColorSchemeManager->model();
}

void ColorSchemer::apply(int idx)
{
    m_kColorSchemeManager->activateScheme(m_kColorSchemeManager->model()->index(idx, 0));
}

int ColorSchemer::indexForCurrentScheme()
{
    return m_kColorSchemeManager->indexForSchemeId(m_kColorSchemeManager->activeSchemeId()).row();
}
