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
import android.content.Context;
import android.os.Build;
import android.os.Bundle;
import android.util.Log;
import android.view.KeyEvent;

import org.qtproject.qt.android.bindings.QtActivity;

@SuppressLint("LongLogTag")
public class KastsActivity extends QtActivity
{
    private static final String TAG = "org.kde.kasts.KastsActivity";
    private static Context appContext = null;

    @Override
    public void onCreate(Bundle savedInstanceState)
    {
        super.onCreate(savedInstanceState);

        appContext = getApplicationContext();
        KastsService.createNotificationChannel(this);

        Log.d(TAG, "Activity created");
    }

    @Override
    protected void onStart()
    {
        super.onStart();

        startService(new Intent(this, KastsService.class));

        Log.d(TAG, "Activity started");
    }

    @Override
    protected void onPause()
    {
        super.onPause();
        Log.d(TAG, "Activity paused");
    }

    @Override
    protected void onResume()
    {
        super.onResume();
        Log.d(TAG, "Activity resumed");
    }

    @Override
    protected void onStop()
    {
        super.onStop();
        Log.d(TAG, "Activity stopped");
    }

    @Override
    protected void onDestroy()
    {
        stopService(new Intent(this, KastsService.class));

        super.onDestroy();

        Log.d(TAG, "Activity destroyed");
    }

    // Make sure to not eat media key events when the activity is in the
    // foreground
    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        int keyCode = event.getKeyCode();
            if (keyCode == KeyEvent.KEYCODE_MEDIA_PLAY_PAUSE
                    || keyCode == KeyEvent.KEYCODE_MEDIA_PLAY
                    || keyCode == KeyEvent.KEYCODE_MEDIA_PAUSE
                    || keyCode == KeyEvent.KEYCODE_MEDIA_PLAY_PAUSE
                    || keyCode == KeyEvent.KEYCODE_MEDIA_REWIND
                    || keyCode == KeyEvent.KEYCODE_MEDIA_FAST_FORWARD
                    || keyCode == KeyEvent.KEYCODE_HEADSETHOOK
                    || keyCode == KeyEvent.KEYCODE_MEDIA_NEXT
                    || keyCode == KeyEvent.KEYCODE_MEDIA_PREVIOUS
                    || keyCode == KeyEvent.KEYCODE_MEDIA_STOP) {
            return false;
        }
        return super.dispatchKeyEvent(event);
    }

    public static Context getAppContext()
    {
        return appContext;
    }
}
