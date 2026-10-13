/*****************************************************************************
 * RendererDiscoverer.java
 *****************************************************************************
 * Copyright © 2017 VLC authors and VideoLAN
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston MA 02110-1301, USA.
 *****************************************************************************/

package org.videolan.libvlc;

import java.util.ArrayList;
import java.util.List;

import androidx.annotation.NonNull;
import androidx.annotation.Nullable;

import org.videolan.libvlc.interfaces.AbstractVLCEvent;
import org.videolan.libvlc.interfaces.ILibVLC;

public class RendererDiscoverer extends VLCObject<RendererDiscoverer.Event> {
    private final static String TAG = "LibVLC/RendererDiscoverer";

    public static class Event extends AbstractVLCEvent {

        public static final int ItemAdded   = 0x502;
        public static final int ItemDeleted = 0x503;

        private final RendererItem item;

        protected Event(int type, long nativeHolder, RendererItem item) {
            super(type, nativeHolder);
            this.item = item;
            item.retain();
        }

        public RendererItem getItem() {
            return item;
        }

        @Override
        public void release() {
            item.release();
            super.release();
        }
    }

    /**
     * RendererDiscoverer listener. All callbacks are called from the main
     * thread.
     *
     * Avoid blocking operations in callbacks as {@link RendererDiscoverer#release()} waits
     * for the running callback to return.
     *
     * Don't call {@link RendererDiscoverer#release()} (or {@link RendererDiscoverer#stop()}) from a callback.
     */
    public interface Listener {
        /**
         * Called when the discoverer added an item
         *
         * @param item the added renderer item
         *
         * The RendererItem passed to callbacks are owned by the RendererDiscoverer,
         * call {@link RendererItem#retain()} to keep them after
         * {@link #onItemRemoved} or after the RendererDiscoverer is released.
         */
        void onItemAdded(@NonNull RendererItem item);

        /**
         * Called when the discoverer removed an item
         *
         * @param item the removed renderer item
         *
         * The RendererItem passed to callbacks are owned by the RendererDiscoverer,
         * call {@link RendererItem#retain()} to keep them after
         * {@link #onItemRemoved} or after the RendererDiscoverer is released.
         */
        default void onItemRemoved(@NonNull RendererItem item) {}
    }

    private final Listener mListener;

    /* Discovered items, guarded by itself */
    final List<RendererItem> mRenderers = new ArrayList<>();

    @SuppressWarnings("unused") /* Used from JNI */
    private static RendererItem createItemFromNative(String name, String type, String iconUrl, int flags, long ref) {
        return new RendererItem(name, type, iconUrl, flags, ref);
    }

    public interface EventListener extends AbstractVLCEvent.Listener<RendererDiscoverer.Event> {}

    /**
     * Create a RendererDiscoverer.
     *
     * @param ILibVLC a valid LibVLC
     * @param name Name of the vlc service discovery.
     * @param listener see {@link Listener}
     */
    public RendererDiscoverer(ILibVLC ILibVLC, String name, @NonNull Listener listener) {
        super(ILibVLC);
        if (listener == null)
            throw new IllegalArgumentException("listener is null");
        mListener = listener;
        nativeNew(ILibVLC, name);
    }

    /**
     * Starts the discovery. This RendererDiscoverer should be alive (not released).
     *
     * @return true the service is started
     */
    public boolean start() {
        if (isReleased()) throw new IllegalStateException("RendererDiscoverer is released");
        return nativeStart();
    }

    /**
     * Stops the discovery. This RendererDiscoverer should be alive (not released).
     * (You can also call {@link #release() to stop the discovery directly}.
     */
    public void stop() {
        if (isReleased()) throw new IllegalStateException("MediaDiscoverer is released");
        nativeStop();
        release();
    }

    public void setEventListener(EventListener listener) {
        super.setEventListener(listener);
    }

    public static Description[] list(ILibVLC ILibVlc) {
        return nativeList(ILibVlc);
    }

    public static class Description {
        public final String name;
        final String longName;
        private Description(String name, String longName) {
            this.name = name;
            this.longName = longName;
        }
    }

    @Override
    protected Event onEventNative(int eventType, long arg1, long arg2, float argf1, @Nullable String args1) {
        return null;
    }

    @Override
    protected void onReleaseNative() {
        /* Stop the discovery and wait for its callbacks */
        nativeRelease();
        synchronized (mRenderers) {
            for (RendererItem item : mRenderers)
                item.release();
            mRenderers.clear();
        }
    }

    @SuppressWarnings("unused") /* Used from JNI */
    private void onItemAddedFromNative(RendererItem item) {
        synchronized (mRenderers) {
            mRenderers.add(item);
        }
        postToMainThread(() -> mListener.onItemAdded(item));
    }

    @SuppressWarnings("unused") /* Used from JNI */
    private void onItemRemovedFromNative(long ref) {
        RendererItem item = null;
        synchronized (mRenderers) {
            for (RendererItem it : mRenderers) {
                if (it.ref == ref) {
                    item = it;
                    break;
                }
            }
            if (item == null)
                return;
        }
        final RendererItem removedItem = item;
        postToMainThread(() -> {
            try {
                mListener.onItemRemoved(removedItem);
            } finally {
                synchronized (mRenderers) {
                    if (mRenderers.remove(removedItem))
                        removedItem.release();
                }
            }
        });
    }

    @SuppressWarnings("unused") /* Used from JNI */
    private static Description createDescriptionFromNative(String name, String longName) {
        return new Description(name, longName);
    }

    /* JNI */
    private native void nativeNew(ILibVLC ILibVLC, String name);
    private native void nativeRelease();
    private native boolean nativeStart();
    private native void nativeStop();
    private static native Description[] nativeList(ILibVLC ILibVLC);
}
