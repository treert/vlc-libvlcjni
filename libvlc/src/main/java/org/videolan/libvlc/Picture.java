/*****************************************************************************
 * Picture.java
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

public class Picture {
    /**
     * see libvlc_picture_type_t
     */
    public static class Type {
        public static final int Argb = 0;
        public static final int Png = 1;
        public static final int Jpg = 2;
        public static final int WebP = 3;
        public static final int Rgba = 4;
    }

    /**
     * see {@link Type}
     */
    public final int type;
    /**
     * width in pixels
     */
    public final int width;
    /**
     * height in pixels
     */
    public final int height;
    /**
     * number of bytes per line, only valid for {@link Type#Argb} and {@link Type#Rgba}
     */
    public final int stride;
    /**
     * time at which this picture was generated, in microseconds
     */
    public final long time;
    /**
     * image buffer, encoded for {@link Type#Png}, {@link Type#Jpg} and
     * {@link Type#WebP}, raw pixels (including padding) otherwise
     */
    public final byte[] buffer;

    @SuppressWarnings("unused") /* Used from JNI */
    private Picture(int type, int width, int height, int stride, long time, byte[] buffer) {
        this.type = type;
        this.width = width;
        this.height = height;
        this.stride = stride;
        this.time = time;
        this.buffer = buffer;
    }
}
