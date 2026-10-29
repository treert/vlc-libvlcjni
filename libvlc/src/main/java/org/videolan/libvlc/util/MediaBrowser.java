/*****************************************************************************
 * MediaBrowser.java
 *****************************************************************************
 * Copyright © 2015 VLC authors, VideoLAN and VideoLabs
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

package org.videolan.libvlc.util;

import android.net.Uri;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;

import org.videolan.libvlc.FactoryManager;
import org.videolan.libvlc.MediaDiscoverer;
import org.videolan.libvlc.Parser;
import org.videolan.libvlc.interfaces.ILibVLC;
import org.videolan.libvlc.interfaces.IMedia;
import org.videolan.libvlc.interfaces.IMediaFactory;

import java.util.ArrayList;
import java.util.Collections;
import java.util.List;

public class MediaBrowser {
    private static final String TAG = "MediaBrowser";

    private final Object mLock = new Object();
    private final ILibVLC mILibVlc;
    private final ArrayList<MediaDiscoverer> mMediaDiscoverers = new ArrayList<MediaDiscoverer>();
    private final ArrayList<IMedia> mDiscovererMediaArray = new ArrayList<IMedia>();
    private IMedia[] mBrowserMedias;
    private IMedia mMedia;
    private Parser mParser;
    private Parser.Task mParseTask;
    private EventListener mEventListener;
    private final Handler mHandler;
    /* Incremented by reset() to discard callbacks dispatched before */
    private int mGeneration = 0;
    /* guarded by mLock */
    private boolean mReleased = false;
    private IMediaFactory mFactory;

    private static final String IGNORE_LIST_OPTION =  ":ignore-filetypes=";
    private String mIgnoreList = "db,nfo,ini,jpg,jpeg,ljpg,gif,png,pgm,pgmyuv,pbm,pam,tga,bmp,pnm,xpm,xcf,pcx,tif,tiff,lbm,sfv,txt,sub,idx,srt,ssa,ass,smi,utf,utf-8,rt,aqt,txt,usf,jss,cdg,psb,mpsub,mpl2,pjs,dks,stl,vtt,ttml";

    public static class Flag {
        /** If this flag is set, browse() could fire up dialogs */
        public final static int Interact = 1;
        /** If this flag is set, slaves won't be attached to medias but will be added as a media. */
        public final static int NoSlavesAutodetect = 1 << 1;
        /** If this flag is set, hidden fils won't be ignored */
        public final static int ShowHiddenFiles = 1 << 2;
    }

    /**
     * Listener called when medias are added or removed.
     */
    public interface EventListener {
        /**
         * Received when a new media is added.
         * @param index
         * @param media
         */
        void onMediaAdded(int index, IMedia media);
        /**
         * Received when a media is removed (Happens only when you discover networks)
         * @param index
         * @param media Removed media, valid until this callback returns. Call
         * {@link IMedia#retain()} to keep it after.
         */
        void onMediaRemoved(int index, IMedia media);
        /**
         * Called when browse ended.
         * It won't be called when you discover networks
         */
        void onBrowseEnd();
    }

     /**
     *
     * @param libvlc The LibVLC instance to use
     * @param listener The Listener which will receive callbacks
     *
     * With this constructor, callbacks will be executed in the main thread
     */
    public MediaBrowser(ILibVLC libvlc, EventListener listener) {
        this(libvlc, listener, null);
    }

    /**
     *
     * @param libvlc The LibVLC instance to use
     * @param listener The Listener which will receive callbacks
     * @param handler Optional Handler in which callbacks will be posted. If set to null, a Handler will be created running on the main thread
     */
    public MediaBrowser(ILibVLC libvlc, EventListener listener, Handler handler) {
        mFactory = ((IMediaFactory) FactoryManager.getFactory(IMediaFactory.factoryId));
        mHandler = handler != null ? handler : new Handler(Looper.getMainLooper());
        mILibVlc = libvlc;
        mILibVlc.retain();
        mEventListener = listener;
    }

    /* Must be called with mLock held */
    private ArrayList<MediaDiscoverer> reset() {
        final ArrayList<MediaDiscoverer> discoverers = new ArrayList<>(mMediaDiscoverers);
        mMediaDiscoverers.clear();
        mDiscovererMediaArray.clear();
        if (mParseTask != null) {
            final Parser.Task task = mParseTask;
            mParseTask = null;
            task.cancel();
        }
        if (mMedia != null) {
            mMedia.release();
            mMedia = null;
        }

        if (mBrowserMedias != null) {
            for (IMedia media : mBrowserMedias)
                media.release();
            mBrowserMedias = null;
        }
        mGeneration++;
        return discoverers;
    }

    /* Must be called without mLock held. MediaDiscoverer.release() waits for
       the running DiscovererListener callback, which takes mLock */
    private static void releaseDiscoverers(ArrayList<MediaDiscoverer> discoverers) {
        for (MediaDiscoverer md : discoverers)
            md.release();
    }

    /**
     * Release the MediaBrowser.
     *
     * The browse() and discoverNetworkShares() calls that run after, or
     * concurrently and lose the race, do nothing.
     */
    public void release() {
        final ArrayList<MediaDiscoverer> discoverers;
        final Parser parser;
        synchronized (mLock) {
            if (mReleased)
                throw new IllegalStateException("MediaBrowser released more than one time");
            discoverers = reset();
            parser = mParser;
            mParser = null;
            mReleased = true;
        }
        releaseDiscoverers(discoverers);
        /* Parser.release() waits for the running onParsed(), which takes
           mLock. Release it without mLock held */
        if (parser != null)
            parser.release();
        mILibVlc.release();
    }

    /**
     * Reset this media browser and register a new EventListener
     * @param eventListener new EventListener for this browser
     */
    public void changeEventListener(EventListener eventListener){
        final ArrayList<MediaDiscoverer> discoverers;
        synchronized (mLock) {
            discoverers = reset();
            mEventListener = eventListener;
        }
        releaseDiscoverers(discoverers);
    }

    /* Must be called with mLock held */
    private void startMediaDiscoverer(String discovererName) {
        MediaDiscoverer md = new MediaDiscoverer(mILibVlc, discovererName,
                                                 new DiscovererListener(mGeneration));
        mMediaDiscoverers.add(md);
        md.start();
    }

    /**
     * Discover all networks shares
     */
    public void discoverNetworkShares() {
        ArrayList<MediaDiscoverer> discoverers = null;
        try {
            synchronized (mLock) {
                if (mReleased)
                    return;
                discoverers = reset();

                final MediaDiscoverer.Description descriptions[] =
                        MediaDiscoverer.list(mILibVlc, MediaDiscoverer.Description.Category.Lan);
                if (descriptions != null) {
                    for (MediaDiscoverer.Description description : descriptions) {
                        Log.i(TAG, "starting " + description.name + " discover (" + description.longName + ")");
                        startMediaDiscoverer(description.name);
                    }
                }
            }
        } finally {
            /* Also when a discoverer can't be created */
            if (discoverers != null)
                releaseDiscoverers(discoverers);
        }
    }

    /**
     * Discover networks shares using a specified Discoverer
     * @param serviceName see {@link MediaDiscoverer.Description.Category#name}
     */
    public void discoverNetworkShares(String serviceName) {
        ArrayList<MediaDiscoverer> discoverers = null;
        try {
            synchronized (mLock) {
                if (mReleased)
                    return;
                discoverers = reset();
                startMediaDiscoverer(serviceName);
            }
        } finally {
            /* Also when the discoverer can't be created */
            if (discoverers != null)
                releaseDiscoverers(discoverers);
        }
    }

    /**
     * Browse to the specified local path starting with '/'.
     *
     * @param path
     * @param flags see {@link MediaBrowser.Flag}
     */
    public void browse(String path, int flags) {
        final IMedia media = mFactory.getFromLocalPath(mILibVlc, path);
        try {
            browse(media, flags);
        } finally {
            media.release();
        }
    }

    /**
     * Browse to the specified uri.
     *
     * @param uri
     * @param flags see {@link MediaBrowser.Flag}
     */
    public void browse(Uri uri, int flags) {
        final IMedia media = mFactory.getFromUri(mILibVlc, uri);
        try {
            browse(media, flags);
        } finally {
            media.release();
        }
    }

    /**
     * Browse to the specified media.
     *
     * @param media Can be a media returned by MediaBrowser.
     * @param flags see {@link MediaBrowser.Flag}
     */
    public void browse(IMedia media, int flags) {
        /* media can be associated with a medialist,
         * so increment ref count in order to don't clean it with the medialist
         */
        media.retain();
        ArrayList<MediaDiscoverer> discoverers = null;
        /* Set once mMedia holds the media reference retained above */
        boolean mediaHeld = false;
        Runnable event = null;
        try {
            if ((flags & Flag.NoSlavesAutodetect) != 0)
                media.addOption(":no-sub-autodetect-file");
            if ((flags & Flag.ShowHiddenFiles) != 0)
                media.addOption(":show-hiddenfiles");
            int parseFlags = Parser.Flags.Parse;
            if ((flags & Flag.Interact) != 0)
                parseFlags |= Parser.Flags.DoInteract;
            synchronized (mLock) {
                /* The finally block releases the media retained above */
                if (mReleased)
                    return;
                media.addOption(IGNORE_LIST_OPTION + mIgnoreList);
                discoverers = reset();
                if (mParser == null) {
                    final Parser.Config config = new Parser.Config();
                    config.timeout = 0;
                    mParser = new Parser(mILibVlc, config);
                }
                mMedia = media;
                mediaHeld = true;
                mParseTask = mParser.parse(new Parser.ParseRequest(media).setFlags(parseFlags),
                                           mParseListener);
                if (mParseTask == null)
                    event = newEvent(mGeneration, EventListener::onBrowseEnd, null);
            }
        } finally {
            /* Also when the parser or the parse task can't be created */
            if (!mediaHeld)
                media.release();
            if (discoverers != null)
                releaseDiscoverers(discoverers);
        }
        if (event != null)
            dispatch(event);
    }

    /**
     * Get the number or media.
     */
    public int getMediaCount() {
        synchronized (mLock) {
            if (mBrowserMedias != null)
                return mBrowserMedias.length;
            return mDiscovererMediaArray.size();
        }
    }

    /**
     * Get a media at a specified index. Should be released with {@link #release()}.
     */
    public IMedia getMediaAt(int index) {
        synchronized (mLock) {
            if (index < 0 || index >= getMediaCount())
                throw new IndexOutOfBoundsException();
            final IMedia media = mBrowserMedias != null ? mBrowserMedias[index]
                                                        : mDiscovererMediaArray.get(index);
            media.retain();
            return media;
        }
    }

    /**
     * Override the extensions list to be ignored in browsing
     * default is "db,nfo,ini,jpg,jpeg,ljpg,gif,png,pgm,pgmyuv,pbm,pam,tga,bmp,pnm,xpm,xcf,pcx,tif,tiff,lbm,sfv,txt,sub,idx,srt,cue,ssa"
     *
     * @param list files extensions to be ignored by browser
     */
    public void setIgnoreFileTypes(String list) {
        synchronized (mLock) {
            mIgnoreList = list;
        }
    }

    private interface ListenerCallback {
        void run(EventListener listener);
    }

    /* Create a listener event, skipped if the browser is reset before it runs.
       The media, if any, is released after the event */
    private Runnable newEvent(int generation, ListenerCallback callback, IMedia media) {
        return () -> {
            try {
                final EventListener listener;
                synchronized (mLock) {
                    listener = generation == mGeneration ? mEventListener : null;
                }
                if (listener != null)
                    callback.run(listener);
            } finally {
                if (media != null)
                    media.release();
            }
        };
    }

    /* Post the events, so that the listener is never called from the browser
       methods, nor from the Parser and MediaDiscoverer callbacks, that
       release() waits for */
    private void dispatch(List<Runnable> events) {
        for (Runnable event : events)
            mHandler.post(event);
    }

    private void dispatch(Runnable event) {
        dispatch(Collections.singletonList(event));
    }

    /* Must be called with mLock held. Returns the events to dispatch() once
       mLock is released */
    private List<Runnable> publishSubItems(int generation, IMedia[] medias) {
        mBrowserMedias = medias;
        final ArrayList<Runnable> events = new ArrayList<>(medias.length + 1);
        for (int i = 0; i < medias.length; ++i) {
            final IMedia media = medias[i];
            final int index = i;
            media.retain();
            events.add(newEvent(generation, listener -> listener.onMediaAdded(index, media), media));
        }
        events.add(newEvent(generation, EventListener::onBrowseEnd, null));
        return events;
    }

    private final Parser.ParseListener mParseListener = new Parser.ParseListener() {
        @Override
        public void onParsed(Parser.Task task, int status) {
            final int generation;
            final List<Runnable> events;
            synchronized (mLock) {
                if (task != mParseTask)
                    return;
                mParseTask = null;
                generation = mGeneration;
                events = status != Parser.Status.Done
                       ? publishSubItems(generation, new IMedia[0]) : null;
            }
            if (events != null) {
                dispatch(events);
                return;
            }

            /* The Parser calls this listener on the main thread. Create the
               sub items Medias on the Handler thread, without mLock held so
               that the other threads calling the browser don't wait for it */
            mHandler.post(() -> {
                final IMedia parent;
                final boolean retained;
                synchronized (mLock) {
                    if (generation != mGeneration)
                        return;
                    parent = mMedia;
                    retained = parent.retain();
                }
                try {
                    final IMedia[] medias = parent.subItems();
                    List<Runnable> subItemEvents = null;
                    synchronized (mLock) {
                        if (generation == mGeneration)
                            subItemEvents = publishSubItems(generation, medias);
                    }
                    if (subItemEvents != null) {
                        dispatch(subItemEvents);
                        return;
                    }
                    /* Reset during the conversion */
                    for (IMedia media : medias)
                        media.release();
                } finally {
                    if (retained)
                        parent.release();
                }
            });
        }
    };

    private class DiscovererListener implements MediaDiscoverer.Listener {
        private final int mDiscovererGeneration;

        DiscovererListener(int generation) {
            mDiscovererGeneration = generation;
        }

        @Override
        public void onMediaAdded(IMedia parent, IMedia media) {
            final Runnable event;
            synchronized (mLock) {
                if (mDiscovererGeneration != mGeneration)
                    return;

                /* The discoverer keeps the media until onMediaRemoved() returns
                   or it is released, after reset() */
                mDiscovererMediaArray.add(media);
                /* The event runs later, after the discoverer may release it */
                media.retain();
                event = newEvent(mGeneration, listener -> listener.onMediaAdded(-1, media), media);
            }
            dispatch(event);
        }

        @Override
        public void onMediaRemoved(IMedia media) {
            final Runnable event;
            synchronized (mLock) {
                if (mDiscovererGeneration != mGeneration)
                    return;
                final int index = mDiscovererMediaArray.indexOf(media);
                if (index == -1)
                    return;
                mDiscovererMediaArray.remove(index);
                /* The discoverer releases the media once this returns */
                media.retain();
                event = newEvent(mGeneration, listener -> listener.onMediaRemoved(index, media), media);
            }
            dispatch(event);
        }
    }
}