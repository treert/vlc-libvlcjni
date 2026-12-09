/*****************************************************************************
 * libvlcjni-mediadiscoverer.c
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

#include "libvlcjni-vlcobject.h"

#define THREAD_NAME "jni-mediadiscoverer"
JNIEnv *jni_get_env(const char *name);

static void
MediaDiscoverer_call(vlcjni_object *p_obj, jmethodID method,
                     libvlc_media_t *parent, libvlc_media_t *media,
                     bool b_two_args)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (!env)
        return;

    jobject thiz = (*env)->NewLocalRef(env, p_obj->weak_thiz);
    if (!thiz)
        return;

    jobject jmedia = media_to_jobject(env, media);
    if (jmedia)
    {
        if (b_two_args)
        {
            jobject jparent = parent ? media_to_jobject(env, parent) : NULL;
            if ((*env)->ExceptionCheck(env))
                (*env)->ExceptionClear(env);
            (*env)->CallVoidMethod(env, thiz, method, jparent, jmedia);
            if (jparent)
                (*env)->DeleteLocalRef(env, jparent);
        }
        else
            (*env)->CallVoidMethod(env, thiz, method, jmedia);
        (*env)->DeleteLocalRef(env, jmedia);
    }

    if ((*env)->ExceptionCheck(env))
        (*env)->ExceptionClear(env);
    (*env)->DeleteLocalRef(env, thiz);
}

static void
on_media_added(void *opaque, libvlc_media_t *parent, libvlc_media_t *media)
{
    MediaDiscoverer_call(opaque, fields.MediaDiscoverer_onMediaAddedFromNative,
                         parent, media, true);
}

static void
on_media_removed(void *opaque, libvlc_media_t *media)
{
    MediaDiscoverer_call(opaque, fields.MediaDiscoverer_onMediaRemovedFromNative,
                         NULL, media, false);
}

void
Java_org_videolan_libvlc_MediaDiscoverer_nativeNew(JNIEnv *env,
                                                   jobject thiz, jobject libVlc,
                                                   jstring jname)
{
    vlcjni_object *p_obj;
    const char* p_name;

    if (!jname || !(p_name = (*env)->GetStringUTFChars(env, jname, 0)))
    {
        throw_Exception(env, VLCJNI_EX_ILLEGAL_STATE, "jname invalid");
        return;
    }

    p_obj = VLCJniObject_newFromJavaLibVlc(env, thiz, libVlc);
    if (!p_obj)
    {
        (*env)->ReleaseStringUTFChars(env, jname, p_name);
        return;
    }

    static const struct libvlc_media_discoverer_cbs cbs = {
        .version = 0,
        .on_media_added = on_media_added,
        .on_media_removed = on_media_removed,
    };

    p_obj->u.p_md = libvlc_media_discoverer_new(p_obj->p_libvlc, p_name, &cbs,
                                                p_obj);

    (*env)->ReleaseStringUTFChars(env, jname, p_name);

    if (!p_obj->u.p_md)
    {
        VLCJniObject_release(env, thiz, p_obj);
        throw_Exception(env, VLCJNI_EX_ILLEGAL_STATE,
                        "can't create MediaDiscoverer instance");
        return;
    }
}

void
Java_org_videolan_libvlc_MediaDiscoverer_nativeRelease(JNIEnv *env,
                                                       jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    libvlc_media_discoverer_destroy(p_obj->u.p_md);

    VLCJniObject_release(env, thiz, p_obj);
}

jboolean
Java_org_videolan_libvlc_MediaDiscoverer_nativeStart(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return false;

    return libvlc_media_discoverer_start(p_obj->u.p_md) == 0 ? true : false;
}

void
Java_org_videolan_libvlc_MediaDiscoverer_nativeStop(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    libvlc_media_discoverer_stop(p_obj->u.p_md);
}


static jobject
service_to_object(JNIEnv *env, libvlc_media_discoverer_description_t *p_service)
{
    jstring jname = NULL;
    jstring jlongName = NULL;

    jname = vlcNewStringUTF(env, p_service->psz_name);
    jlongName = vlcNewStringUTF(env, p_service->psz_longname);

    jobject jobj = (*env)->CallStaticObjectMethod(env, fields.MediaDiscoverer_clazz,
                        fields.MediaDiscoverer_createDescriptionFromNative,
                        jname, jlongName, p_service->i_cat);

    (*env)->DeleteLocalRef(env, jname);
    (*env)->DeleteLocalRef(env, jlongName);
    return jobj;
}

jobject
Java_org_videolan_libvlc_MediaDiscoverer_nativeList(JNIEnv *env, jobject thiz,
                                                    jobject libVlc,
                                                    jint i_category)
{
    vlcjni_object *p_lib_obj = VLCJniObject_getInstance(env, libVlc);
    libvlc_media_discoverer_description_t **pp_services = NULL;
    size_t i_nb_services = 0;
    jobjectArray array;

    if (!p_lib_obj)
        return NULL;

    libvlc_instance_t *p_libvlc = p_lib_obj->u.p_libvlc;

    i_nb_services =
        libvlc_media_discoverer_list_get( p_libvlc, i_category, &pp_services);
    if (i_nb_services == 0)
        return NULL;

    array = (*env)->NewObjectArray(env, i_nb_services,
                                   fields.MediaDiscoverer_Description_clazz,
                                   NULL);
    if (!array)
        goto error;

    for (size_t i = 0; i < i_nb_services; ++i)
    {
        jobject jservice = service_to_object(env, pp_services[i]);

        (*env)->SetObjectArrayElement(env, array, i, jservice);
        (*env)->DeleteLocalRef(env, jservice);
    }

error:
    if (pp_services)
        libvlc_media_discoverer_list_release(pp_services, i_nb_services);
    return array;
}
