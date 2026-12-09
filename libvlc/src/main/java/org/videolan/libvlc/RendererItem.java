package org.videolan.libvlc;

@SuppressWarnings("unused, JniMissingFunction")
public class RendererItem extends VLCObject {

    /** The renderer can render audio */
    public static final int LIBVLC_RENDERER_CAN_AUDIO = 0x0001;
    /** The renderer can render video */
    public static final int LIBVLC_RENDERER_CAN_VIDEO = 0x0002;

    final public String name;
    final public String displayName;
    final public String type;
    final String iconUrl;
    final int flags;
    final long ref;

    RendererItem(String name, String type, String iconUrl, int flags, long ref) {
        final int index = name.lastIndexOf('-');
        this.name = name;
        this.displayName = index == -1 ? name : name.replace('-', ' ');
        this.type = type;
        this.iconUrl = iconUrl;
        this.flags = flags;
        this.ref = ref;
    }

    @Override
    public boolean equals(Object obj) {
        return obj instanceof RendererItem && ref == ((RendererItem)obj).ref;
    }

    @Override
    protected void onReleaseNative() {
        nativeReleaseItem();
    }

    private native void nativeReleaseItem();
}
