/**
 * SPDX-FileCopyrightText: 2018 Matthieu Gallien <matthieu_gallien@yahoo.fr>
 * SPDX-FileCopyrightText: 2026 Ian Monroe <imonroe@kde.org>
 * SPDX-FileCopyrightText: 2026 Bart De Vries <bart@mogwai.be>
 *
 * SPDX-License-Identifier: LGPL-3.0-or-later
 */

package org.kde.kasts;

import android.annotation.SuppressLint;
import android.content.Intent;
import android.os.Build;
import android.os.Bundle;
import android.util.Log;

import org.qtproject.qt.android.bindings.QtActivity;

@SuppressLint("LongLogTag")
public class KastsActivity extends QtActivity
{
    private static final String TAG = "org.kde.kasts.KastsActivity";

    @Override
    public void onCreate(Bundle savedInstanceState)
    {
        super.onCreate(savedInstanceState);

        KastsService.createNotificationChannel(this);
        startService(new Intent(this, KastsService.class));

        Log.d(TAG, "Activity started");
    }

    @Override
    protected void onDestroy()
    {
        stopService(new Intent(this, KastsService.class));

        super.onDestroy();

        Log.d(TAG, "Activity stopped");
    }
}
