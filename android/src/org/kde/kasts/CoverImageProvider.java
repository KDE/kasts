/**
 * SPDX-FileCopyrightText: 2025 (c) Pedro Nishiyama <nishiyama.v3@gmail.com>
 * SPDX-FileCopyrightText: 2026 Bart De Vries <bart@mogwai.be>
 *
 *  SPDX-License-Identifier: LGPL-3.0-or-later
 */

package org.kde.kasts;

import android.annotation.SuppressLint;
import android.content.Context;
import android.graphics.Bitmap;
import android.os.Build;
import android.util.Log;

import com.bumptech.glide.Glide;
import com.bumptech.glide.request.RequestOptions;

@SuppressLint("LongLogTag")
public final class CoverImageProvider
{
    private static final String TAG = "org.kde.kasts.CoverImageProvider";

    public static Bitmap contentThumbnail(Context context, String contentUri, int width, int height)
    {
        Log.d(TAG, "contentThumbnail for " + contentUri);
        try {
            return Glide.with(context)
                    .asBitmap()
                    .load(contentUri)
                    .apply(new RequestOptions().centerCrop())
                    .submit(width > 0 ? width : 50 , height > 0 ? height : 50)
                    .get();
        } catch (IllegalArgumentException e) {
            // we seem to be running on the main thread; return null to avoid
            // caching the pixel in KastsService
            Log.w(TAG, "contentThumbnail called on main thread for " + contentUri);
            return null;
        } catch (Throwable tr) {
            // we can't seem to get or load the image; setting an empty pixel
            // to avoid retrying to fetch the image over and over again
            return Bitmap.createBitmap(1, 1, Bitmap.Config.ARGB_8888);
        }
    }
}
