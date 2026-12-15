package org.videolan.libvlc.stubs;

import android.net.Uri;

import org.videolan.libvlc.interfaces.IMediaFactory;
import org.videolan.libvlc.interfaces.IMedia;

import java.io.FileDescriptor;

public class StubMediaFactory implements IMediaFactory {
    @Override
    public IMedia getFromLocalPath(String path) {
        return new StubMedia(path);
    }

    @Override
    public IMedia getFromUri(Uri uri) {
        return new StubMedia(uri);
    }

    @Override
    public IMedia getFromFileDescriptor(FileDescriptor fd) {
        return new StubMedia(fd);
    }
}
