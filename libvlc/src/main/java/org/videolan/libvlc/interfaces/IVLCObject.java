package org.videolan.libvlc.interfaces;

public interface IVLCObject {
    boolean retain();

    void release();

    boolean isReleased();
}
