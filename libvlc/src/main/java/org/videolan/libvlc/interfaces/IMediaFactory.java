package org.videolan.libvlc.interfaces;

import android.net.Uri;

import java.io.FileDescriptor;

public interface IMediaFactory extends IComponentFactory {
    String factoryId = IMediaFactory.class.getName();

    IMedia getFromLocalPath(String path);
    IMedia getFromUri(Uri uri);
    IMedia getFromFileDescriptor(FileDescriptor fd);
}
