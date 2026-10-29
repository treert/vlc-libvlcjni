package org.videolan.libvlc;

import android.net.Uri;

import org.videolan.libvlc.interfaces.IMedia;
import org.videolan.libvlc.interfaces.IMediaFactory;

import java.io.FileDescriptor;

public class MediaFactory implements IMediaFactory {

    @Override
    public IMedia getFromLocalPath(String path) {
        return new Media(path);
    }

    @Override
    public IMedia getFromUri(Uri uri) {
        return new Media(uri);
    }

    @Override
    public IMedia getFromFileDescriptor(FileDescriptor fd) {
        return new Media(fd);
    }
}
