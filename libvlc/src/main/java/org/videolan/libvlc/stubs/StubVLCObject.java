package org.videolan.libvlc.stubs;

import org.videolan.libvlc.interfaces.IVLCObject;

public class StubVLCObject implements IVLCObject {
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
}
