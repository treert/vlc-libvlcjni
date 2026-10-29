package org.videolan.libvlc.stubs;

import android.net.Uri;

import org.videolan.libvlc.interfaces.IMedia;

import java.io.FileDescriptor;

public class StubMedia extends StubVLCObject<IMedia.Event> implements IMedia {
    private Uri mUri;

    private int mType = Type.Unknown;

    public StubMedia(String path) {
        this(Uri.parse(path));
    }

    public StubMedia(Uri uri) {
        mUri = uri;
    }

    public StubMedia(FileDescriptor fd) {
    }

    @Override
    public long getDuration() {
        return 0;
    }

    @Override
    public IMedia[] subItems() {
        return new IMedia[0];
    }

    @Override
    public int getType() {
        return mType;
    }

    public Track[] getTracks(int type) {
        return null;
    }

    @Override
    public Track[] getTracks() {
        return null;
    }

    @Override
    public String getMeta(int id) {
        if (mUri == null)
            return null;
        switch (id) {
            case Meta.Title:
                return getTitle();
            case Meta.URL:
                return mUri.getPath();
        }
        return null;
    }

    @Override
    public String getMeta(int id, boolean force) {
        return getMeta(id);
    }

    private String getTitle() {
        if ("file".equals(mUri.getScheme())) {
            return mUri.getLastPathSegment();
        }
        return mUri.getPath();
    }

    @Override
    public void setHWDecoderEnabled(boolean enabled, boolean force) {

    }

    @Override
    public void setEventListener(EventListener listener) {

    }

    @Override
    public void addOption(String option) {

    }

    @Override
    public void addSlave(Slave slave) {

    }

    @Override
    public void clearSlaves() {

    }

    @Override
    public Slave[] getSlaves() {
        return new Slave[0];
    }

    @Override
    public Uri getUri() {
        return mUri;
    }

    @Override
    public boolean isParsed() {
        return false;
    }

    @Override
    public Stats getStats() {
        return null;
    }

    @Override
    public void setDefaultMediaPlayerOptions() {

    }

    @Override
    public boolean retain() {
        return false;
    }

    @Override
    public void release() {

    }

    @Override
    public boolean isReleased() {
        return false;
    }

    public void setType(int type) {
        this.mType = type;
    }
}
