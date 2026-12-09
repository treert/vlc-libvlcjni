/*****************************************************************************
 * libvlcjni-picture.c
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

#include "libvlcjni-vlcobject.h"

jobject
picture_to_jobject(JNIEnv *env, const libvlc_picture_t *p_pic)
{
    size_t size;
    const unsigned char *p_buf = libvlc_picture_get_buffer(p_pic, &size);

    jbyteArray jbuffer = (*env)->NewByteArray(env, size);
    if (!jbuffer)
        return NULL;
    (*env)->SetByteArrayRegion(env, jbuffer, 0, size, (const jbyte *) p_buf);

    libvlc_picture_type_t type = libvlc_picture_type(p_pic);
    unsigned stride = type == libvlc_picture_Argb || type == libvlc_picture_Rgba
                    ? libvlc_picture_get_stride(p_pic) : 0;

    jobject jpicture =
        (*env)->NewObject(env, fields.Picture_clazz, fields.Picture_ctor,
                          (jint) type,
                          (jint) libvlc_picture_get_width(p_pic),
                          (jint) libvlc_picture_get_height(p_pic),
                          (jint) stride,
                          (jlong) libvlc_picture_get_time(p_pic),
                          jbuffer);
    (*env)->DeleteLocalRef(env, jbuffer);
    return jpicture;
}

jobjectArray
picture_list_to_jobjectArray(JNIEnv *env, const libvlc_picture_list_t *p_list)
{
    size_t count = libvlc_picture_list_count(p_list);

    jobjectArray array = (*env)->NewObjectArray(env, count, fields.Picture_clazz,
                                                NULL);
    if (!array)
        return NULL;

    for (size_t i = 0; i < count; ++i)
    {
        jobject jpicture =
            picture_to_jobject(env, libvlc_picture_list_at(p_list, i));
        if (!jpicture)
        {
            (*env)->DeleteLocalRef(env, array);
            return NULL;
        }
        (*env)->SetObjectArrayElement(env, array, i, jpicture);
        (*env)->DeleteLocalRef(env, jpicture);
    }
    return array;
}
