/*****************************************************************************
 * Parser.java
 *****************************************************************************
 * Copyright © 2026 VLC authors, VideoLAN and VideoLabs
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU Lesser General Public License as published by
 * the Free Software Foundation; either version 2.1 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this program; if not, write to the Free Software Foundation,
 * Inc., 51 Franklin Street, Fifth Floor, Boston MA 02110-1301, USA.
 *****************************************************************************/

package org.videolan.libvlc;

import androidx.annotation.NonNull;
import androidx.annotation.Nullable;

import org.videolan.libvlc.interfaces.AbstractVLCEvent;
import org.videolan.libvlc.interfaces.ILibVLC;
import org.videolan.libvlc.interfaces.IMedia;

import java.util.ArrayList;

@SuppressWarnings("JniMissingFunction")
public class Parser extends VLCObject<AbstractVLCEvent> {
    /**
     * see libvlc_media_parse_flag_t
     */
    public static class Flags {
        public static final int Parse = 0x01;
        public static final int FetchLocal = 0x02;
        public static final int FetchNetwork = 0x04;
        public static final int DoInteract = 0x08;
    }

    /**
     * see libvlc_parser_status_t
     */
    public static class Status {
        public static final int Failed = 0;
        public static final int Timeout = 1;
        public static final int Cancelled = 2;
        public static final int Done = 3;
    }

    /**
     * see libvlc_parser_cfg
     */
    public static class Config {
        /**
         * maximum number of parser threads, 0 for default (1 thread)
         */
        public int maxParserThreads = 0;
        /**
         * maximum number of thumbnailer threads, 0 for default (1 thread)
         */
        public int maxThumbnailerThreads = 0;
        /**
         * timeout in microseconds, 0 for no limits, -1 (default) to inherit
         * the "preparse-timeout" option
         */
        public long timeout = -1;
    }

    /**
     * see libvlc_parser_request_t
     */
    public static class ParseRequest {
        private final IMedia mMedia;
        private int mFlags = 0;

        public ParseRequest(@NonNull IMedia media) {
            if (media == null)
                throw new IllegalArgumentException("media is null");
            mMedia = media;
        }

        /**
         * @param flags combination of {@link Flags}, {@link Flags#Parse} if 0
         */
        public ParseRequest setFlags(int flags) {
            mFlags = flags;
            return this;
        }
    }

    /**
     * see libvlc_thumbnailer_request_t
     */
    public static class ThumbnailRequest {
        public static class SeekSpeed {
            public static final int Precise = 0;
            public static final int Fast = 1;
        }

        private static final int SEEK_NONE = 0;
        private static final int SEEK_TIME = 1;
        private static final int SEEK_POS = 2;

        private final IMedia mMedia;
        private int mWidth = 0;
        private int mHeight = 0;
        private boolean mCrop = false;
        private int mPictureType = Picture.Type.Argb;
        private int mSeekType = SEEK_NONE;
        private long mSeekTime = 0;
        private double mSeekPosition = 0;
        private int mSeekSpeed = SeekSpeed.Precise;
        private boolean mHwDecoding = false;

        public ThumbnailRequest(@NonNull IMedia media) {
            if (media == null)
                throw new IllegalArgumentException("media is null");
            mMedia = media;
        }

        /**
         * Set the size of the thumbnail to generate.
         *
         * The resulting thumbnail size depends on the dimensions provided:
         * - If both \p width and \p height are non-zero, then if \p crop is false,
         *   the image is stretched to match the requested aspect ratio, or
         *   cropped instead if \p crop is true.
         * - If only one of \p width or \p height is non-zero (the other left
         *   to 0), the missing dimension is derived from the media aspect
         *   ratio. \p crop is ignored in this case.
         * - If both are 0 (the default), the thumbnail keeps the media size.
         *   \p crop is ignored in this case.
         *
         * @param width thumbnail width, 0 to use the height and the source
         * aspect ratio
         * @param height thumbnail height, 0 to use the width and the source
         * aspect ratio
         * @param crop crop the source to fill both dimensions
         */
        public ThumbnailRequest setSize(int width, int height, boolean crop) {
            mWidth = width;
            mHeight = height;
            mCrop = crop;
            return this;
        }

        /**
         * @param type see {@link Picture.Type}
         */
        public ThumbnailRequest setPictureType(int type) {
            if (type < Picture.Type.Argb || type > Picture.Type.Rgba)
                throw new IllegalArgumentException("Invalid picture type");
            mPictureType = type;
            return this;
        }

        /**
         * @param time time in microseconds
         * @param speed see {@link SeekSpeed}
         */
        public ThumbnailRequest seekToTime(long time, int speed) {
            mSeekType = SEEK_TIME;
            mSeekTime = time;
            mSeekSpeed = speed;
            return this;
        }

        /**
         * @param position position in the range [0;1]
         * @param speed see {@link SeekSpeed}
         */
        public ThumbnailRequest seekToPosition(double position, int speed) {
            mSeekType = SEEK_POS;
            mSeekPosition = position;
            mSeekSpeed = speed;
            return this;
        }

        public ThumbnailRequest setHwDecoding(boolean enabled) {
            mHwDecoding = enabled;
            return this;
        }
    }

    /**
     * Parse listener. All callbacks are called from the main thread.
     *
     * Avoid blocking operations in callbacks as {@link Parser#release()} waits
     * for the running callback to return.
     *
     * Don't call {@link Parser#release()} from a callback.
     */
    public interface ParseListener {
        /**
         * Called when a parse task finishes
         *
         * @param status see {@link Status}
         */
        void onParsed(@NonNull Task task, int status);

        /**
         * Called before {@link #onParsed} when attachments are found
         */
        default void onAttachmentsAdded(@NonNull Task task, @NonNull Picture[] pictures) {}
    }

    /**
     * Thumbnail listener. All callbacks are called from the main thread.
     *
     * Avoid blocking operations in callbacks: {@link Parser#release()} waits
     * for the running callback to return.
     *
     * Don't call {@link Parser#release()} from a callback.
     */
    public interface ThumbnailListener {
        /**
         * Called when a thumbnail task finishes
         *
         * @param picture generated thumbnail, or null in case of error,
         * timeout or cancellation
         */
        void onThumbnailEnded(@NonNull Task task, @Nullable Picture picture);
    }

    /**
     * A parse or thumbnail task. The media is retained until the task finishes.
     */
    public final class Task {
        private final IMedia mMedia;
        private final ParseListener mParseListener;
        private final ThumbnailListener mThumbnailListener;
        /* Native task, guarded by mLock */
        private long mInstance = 0;

        private Task(IMedia media, ParseListener parseListener,
                     ThumbnailListener thumbnailListener) {
            if (media == null || !media.retain())
                throw new IllegalArgumentException("Media is null or released");
            mMedia = media;
            mParseListener = parseListener;
            mThumbnailListener = thumbnailListener;
        }

        @NonNull
        public IMedia getMedia() {
            return mMedia;
        }

        /**
         * Cancel the task. The listener will be called with a cancelled status
         * (or a null picture) if the task was not already finished.
         *
         * @return true if the task was cancelled
         */
        public boolean cancel() {
            synchronized (mLock) {
                return mInstance != 0 && !mClosed && nativeCancel(mInstance);
            }
        }

        private boolean submit(NativeTaskFactory factory) {
            synchronized (mLock) {
                try {
                    if (!mClosed)
                        mInstance = factory.create();
                } finally {
                    if (mInstance == 0)
                        mMedia.release();
                }
                if (mInstance == 0)
                    return false;
                mTasks.add(this);
                if (!nativeSubmit(mInstance)) {
                    releaseLocked();
                    return false;
                }
                return true;
            }
        }

        private void releaseLocked() {
            if (mInstance == 0)
                return;
            nativeReleaseTask(mInstance);
            mInstance = 0;
            mTasks.remove(this);
            mMedia.release();
        }

        private void release() {
            synchronized (mLock) {
                releaseLocked();
            }
        }

        /* Called from native callbacks */
        @SuppressWarnings("unused") /* Used from JNI */
        private void onParsedFromNative(int status) {
            postToMainThread(() -> {
                try {
                    mParseListener.onParsed(this, status);
                } finally {
                    release();
                }
            });
        }

        @SuppressWarnings("unused") /* Used from JNI */
        private void onAttachmentsAddedFromNative(Picture[] pictures) {
            postToMainThread(() -> mParseListener.onAttachmentsAdded(this, pictures));
        }

        @SuppressWarnings("unused") /* Used from JNI */
        private void onThumbnailEndedFromNative(Picture picture) {
            postToMainThread(() -> {
                try {
                    mThumbnailListener.onThumbnailEnded(this, picture);
                } finally {
                    release();
                }
            });
        }
    }

    private interface NativeTaskFactory { long create(); }

    private final Object mLock = new Object();
    /* Tasks not released yet, guarded by mLock */
    private final ArrayList<Task> mTasks = new ArrayList<>();
    /* Guarded by mLock */
    private boolean mClosed = false;

    /**
     * Create a Parser with a default {@link Config}
     */
    public Parser(@NonNull ILibVLC libvlc) {
        this(libvlc, new Config());
    }

    public Parser(@NonNull ILibVLC libvlc, @NonNull Config config) {
        super(libvlc);
        if (libvlc == null || config == null)
            throw new IllegalArgumentException("libvlc or config is null");
        if (config.timeout < -1)
            throw new IllegalArgumentException("Invalid timeout");
        if (config.maxParserThreads < 0 || config.maxThumbnailerThreads < 0)
            throw new IllegalArgumentException("Invalid thread count");
        nativeNew(libvlc, config.maxParserThreads, config.maxThumbnailerThreads,
                  config.timeout);
    }

    /**
     * Parse a media asynchronously, fetch (local or network) art, meta data
     * and/or tracks information.
     *
     * The listener may be called before this method returns.
     *
     * @return a Task, or null in case of error
     */
    @Nullable
    public Task parse(@NonNull ParseRequest request, @NonNull ParseListener listener) {
        if (request == null || listener == null)
            throw new IllegalArgumentException("request or listener is null");
        final Task task = new Task(request.mMedia, listener, null);
        return task.submit(() -> nativeNewParseTask(task, request.mMedia,
                request.mFlags)) ? task : null;
    }

    /**
     * Generate a thumbnail asynchronously
     *
     * The listener may be called before this method returns.
     *
     * @return a Task, or null in case of error
     */
    @Nullable
    public Task thumbnail(@NonNull ThumbnailRequest request, @NonNull ThumbnailListener listener) {
        if (request == null || listener == null)
            throw new IllegalArgumentException("request or listener is null");
        final Task task = new Task(request.mMedia, null, listener);
        return task.submit(() -> nativeNewThumbnailTask(task, request.mMedia,
                request.mWidth, request.mHeight, request.mCrop,
                request.mPictureType, request.mSeekType, request.mSeekTime,
                request.mSeekPosition, request.mSeekSpeed,
                request.mHwDecoding)) ? task : null;
    }

    /**
     * Cancel all tasks
     *
     * @return the number of tasks cancelled
     */
    public int cancelAll() {
        synchronized (mLock) {
            return mClosed ? 0 : nativeCancelAll();
        }
    }

    @Override
    protected AbstractVLCEvent onEventNative(int eventType, long arg1, long arg2, float argf1, @Nullable String args1) {
        return null;
    }

    @Override
    protected void onReleaseNative() {
        synchronized (mLock) {
            mClosed = true;
        }
        /* Cancel all tasks and wait for their callbacks */
        nativeRelease();
        synchronized (mLock) {
            while (!mTasks.isEmpty())
                mTasks.get(0).releaseLocked();
        }
    }

    /* JNI */
    private native void nativeNew(ILibVLC libvlc, int maxParserThreads,
                                  int maxThumbnailerThreads, long timeout);
    private native void nativeRelease();
    private native long nativeNewParseTask(Task task, IMedia media, int flags);
    private native long nativeNewThumbnailTask(Task task, IMedia media,
                                               int width, int height, boolean crop,
                                               int pictureType, int seekType,
                                               long seekTime, double seekPosition,
                                               int seekSpeed, boolean hwDecoding);
    private native boolean nativeSubmit(long task);
    private native boolean nativeCancel(long task);
    private native int nativeCancelAll();
    private static native void nativeReleaseTask(long task);
}
