/*****************************************************************************
 * libvlcjni-media.c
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

#include <stdlib.h>
#include <pthread.h>

#include "libvlcjni-vlcobject.h"
#include "utils.h"

#define META_MAX 25

/* Protects the media user_data */
static pthread_mutex_t media_lock = PTHREAD_MUTEX_INITIALIZER;

/* Must be called with media_lock held */
static jobject
media_get_registered(JNIEnv *env, libvlc_media_t *p_m)
{
    jweak weak = libvlc_media_get_user_data(p_m);
    return weak ? (*env)->NewLocalRef(env, weak) : NULL;
}

static void
media_register(vlcjni_object *p_obj)
{
    pthread_mutex_lock(&media_lock);
    libvlc_media_set_user_data(p_obj->u.p_m, p_obj->weak_thiz);
    pthread_mutex_unlock(&media_lock);
}

jobject
media_to_jobject(JNIEnv *env, libvlc_media_t *p_m)
{
    /* Registered Media being released, that can't be retained anymore */
    jobject jdead = NULL;

    for (;;)
    {
        pthread_mutex_lock(&media_lock);
        jobject jmedia = media_get_registered(env, p_m);
        pthread_mutex_unlock(&media_lock);

        if (jmedia && !(*env)->IsSameObject(env, jmedia, jdead))
        {
            jboolean retained = (*env)->CallBooleanMethod(env, jmedia,
                                                          fields.VLCObject_retain);
            if ((*env)->ExceptionCheck(env))
                retained = false;
            if (retained)
            {
                if (jdead)
                    (*env)->DeleteLocalRef(env, jdead);
                return jmedia;
            }
            if (jdead)
                (*env)->DeleteLocalRef(env, jdead);
            jdead = jmedia;
            if ((*env)->ExceptionCheck(env))
                break;
        }
        else if (jmedia)
            (*env)->DeleteLocalRef(env, jmedia);

        /* Created outside the lock as the constructor calls Java code */
        jobject jnew = (*env)->NewObject(env, fields.Media_clazz,
                                         fields.Media_ctorFromInstance,
                                         (jlong)(intptr_t) p_m);
        if (!jnew)
            break;
        vlcjni_object *p_new = VLCJniObject_getInstance(env, jnew);
        if (!p_new)
        {
            (*env)->DeleteLocalRef(env, jnew);
            break;
        }

        pthread_mutex_lock(&media_lock);
        jobject jcur = media_get_registered(env, p_m);
        bool publish = !jcur || (*env)->IsSameObject(env, jcur, jdead);
        if (publish)
            libvlc_media_set_user_data(p_m, p_new->weak_thiz);
        pthread_mutex_unlock(&media_lock);
        if (jcur)
            (*env)->DeleteLocalRef(env, jcur);

        if (publish)
        {
            if (jdead)
                (*env)->DeleteLocalRef(env, jdead);
            return jnew;
        }

        /* Another Media was registered from another thread before this
           could be published so use that and release this */
        (*env)->CallVoidMethod(env, jnew, fields.VLCObject_release);
        (*env)->DeleteLocalRef(env, jnew);
        if ((*env)->ExceptionCheck(env))
            break;
    }

    if (jdead)
        (*env)->DeleteLocalRef(env, jdead);
    return NULL;
}

static int
Media_nativeNewCommon(JNIEnv *env, jobject thiz, vlcjni_object *p_obj)
{
    if (!p_obj->u.p_m)
    {
        VLCJniObject_release(env, thiz, p_obj);
        throw_Exception(env, VLCJNI_EX_ILLEGAL_STATE,
                        "can't create Media instance");
        return -1;
    }

    return 0;
}

static void
Media_nativeNewFromCb(JNIEnv *env, jobject thiz, jstring jmrl,
                      libvlc_media_t *(*pf)(const char *))
{
    vlcjni_object *p_obj;
    const char* p_mrl;

    if (!jmrl || !(p_mrl = (*env)->GetStringUTFChars(env, jmrl, 0)))
    {
        throw_Exception(env, VLCJNI_EX_ILLEGAL_ARGUMENT, "path or location invalid");
        return;
    }

    p_obj = VLCJniObject_newFromLibVlc(env, thiz, NULL);
    if (!p_obj)
    {
        (*env)->ReleaseStringUTFChars(env, jmrl, p_mrl);
        return;
    }

    p_obj->u.p_m = pf(p_mrl);

    (*env)->ReleaseStringUTFChars(env, jmrl, p_mrl);

    if (Media_nativeNewCommon(env, thiz, p_obj) == 0)
        media_register(p_obj);
}

void
Java_org_videolan_libvlc_Media_nativeNewFromPath(JNIEnv *env, jobject thiz,
                                                 jstring jpath)
{
    Media_nativeNewFromCb(env, thiz, jpath, libvlc_media_new_path);
}

void
Java_org_videolan_libvlc_Media_nativeNewFromLocation(JNIEnv *env, jobject thiz,
                                                     jstring jlocation)
{
    Media_nativeNewFromCb(env, thiz, jlocation, libvlc_media_new_location);
}

static int
FDObject_getInt(JNIEnv *env, jobject jfd)
{
    int fd = (*env)->GetIntField(env, jfd, fields.FileDescriptor_descriptor);

    if ((*env)->ExceptionOccurred(env))
    {
        (*env)->ExceptionClear(env);
        fd = -1;
    }
    if (fd == -1)
    {
        throw_Exception(env, VLCJNI_EX_ILLEGAL_ARGUMENT, "fd invalid");
        return -1;
    }
    return fd;
}

void
Java_org_videolan_libvlc_Media_nativeNewFromFd(JNIEnv *env, jobject thiz,
                                               jobject jfd)
{
    vlcjni_object *p_obj;
    int fd = FDObject_getInt(env, jfd);
    if (fd == -1)
        return;

    p_obj = VLCJniObject_newFromLibVlc(env, thiz, NULL);
    if (!p_obj)
        return;

    p_obj->u.p_m = libvlc_media_new_fd(fd);

    if (Media_nativeNewCommon(env, thiz, p_obj) == 0)
        media_register(p_obj);
}

void
Java_org_videolan_libvlc_Media_nativeNewFromInstance(JNIEnv *env, jobject thiz,
                                                     jlong instance)
{
    vlcjni_object *p_obj = VLCJniObject_newFromLibVlc(env, thiz, NULL);
    if (!p_obj)
        return;

    p_obj->u.p_m = libvlc_media_retain((libvlc_media_t *)(intptr_t) instance);

    Media_nativeNewCommon(env, thiz, p_obj);
}

void
Java_org_videolan_libvlc_Media_nativeRelease(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    pthread_mutex_lock(&media_lock);
    if (libvlc_media_get_user_data(p_obj->u.p_m) == p_obj->weak_thiz)
        libvlc_media_set_user_data(p_obj->u.p_m, NULL);
    pthread_mutex_unlock(&media_lock);

    libvlc_media_release(p_obj->u.p_m);

    VLCJniObject_release(env, thiz, p_obj);
}

jstring
Java_org_videolan_libvlc_Media_nativeGetMrl(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);
    jstring jmrl = NULL;

    if (!p_obj)
        return NULL;

    char *psz_mrl = libvlc_media_get_mrl(p_obj->u.p_m);
    if (psz_mrl) {
        jmrl = vlcNewStringUTF(env, psz_mrl);
        free(psz_mrl);
    }

    return jmrl;
}

jstring
Java_org_videolan_libvlc_Media_nativeGetMeta(JNIEnv *env, jobject thiz, jint id)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);
    jstring jmeta = NULL;

    if (!p_obj)
        return NULL;

    if (id >= 0 && id < META_MAX) {
        char *psz_media = libvlc_media_get_meta(p_obj->u.p_m, id);
        if (psz_media) {
            jmeta = vlcNewStringUTF(env,  psz_media);
            free(psz_media);
        }
    }
    return jmeta;
}

jstring
Java_org_videolan_libvlc_Media_nativeGetMetaExtra(JNIEnv *env, jobject thiz, jstring jname)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);
    jstring jvalue = NULL;

    if (!p_obj || !jname)
        return NULL;

    const char *psz_name = (*env)->GetStringUTFChars(env, jname, NULL);
    if (!psz_name)
        return NULL;

    char *psz_value = libvlc_media_get_meta_extra(p_obj->u.p_m, psz_name);
    (*env)->ReleaseStringUTFChars(env, jname, psz_name);

    if (psz_value) {
        jvalue = vlcNewStringUTF(env, psz_value);
        free(psz_value);
    }
    return jvalue;
}

jobject
media_track_to_jobject(JNIEnv *env, libvlc_media_track_t *p_tracks)
{
    const char *psz_desc;
    jstring jid = NULL;
    jstring jname = NULL;
    jstring jcodec = NULL;
    jstring joriginalCodec = NULL;
    jstring jlanguage = NULL;
    jstring jdescription = NULL;

    jid = vlcNewStringUTF(env, p_tracks->psz_id);

    if (p_tracks->psz_name)
        jname = vlcNewStringUTF(env, p_tracks->psz_name);

    psz_desc = libvlc_media_get_codec_description(p_tracks->i_type,
                                                  p_tracks->i_codec);
    if (psz_desc)
        jcodec = vlcNewStringUTF(env, psz_desc);

    psz_desc = libvlc_media_get_codec_description(p_tracks->i_type,
                                                  p_tracks->i_original_fourcc);
    if (psz_desc)
        joriginalCodec = vlcNewStringUTF(env, psz_desc);

    if (p_tracks->psz_language)
        jlanguage = vlcNewStringUTF(env, p_tracks->psz_language);

    if (p_tracks->psz_description)
        jdescription = vlcNewStringUTF(env, p_tracks->psz_description);

    jobject jobj;
    switch (p_tracks->i_type)
    {
        case libvlc_track_audio:
            jobj = (*env)->CallStaticObjectMethod(env, fields.Media_clazz,
                                fields.Media_createAudioTrackFromNative,
                                jid,
                                jname,
                                p_tracks->selected,
                                jcodec,
                                joriginalCodec,
                                (jint)p_tracks->i_original_fourcc,
                                (jint)p_tracks->i_profile,
                                (jint)p_tracks->i_level,
                                (jint)p_tracks->i_bitrate,
                                jlanguage,
                                jdescription,
                                (jint)p_tracks->u.audio->i_channels,
                                (jint)p_tracks->u.audio->i_rate);
            break;
        case libvlc_track_video:
            jobj = (*env)->CallStaticObjectMethod(env, fields.Media_clazz,
                                fields.Media_createVideoTrackFromNative,
                                jid,
                                jname,
                                p_tracks->selected,
                                jcodec,
                                joriginalCodec,
                                (jint)p_tracks->i_original_fourcc,
                                (jint)p_tracks->i_profile,
                                (jint)p_tracks->i_level,
                                (jint)p_tracks->i_bitrate,
                                jlanguage,
                                jdescription,
                                (jint)p_tracks->u.video->i_height,
                                (jint)p_tracks->u.video->i_width,
                                (jint)p_tracks->u.video->i_sar_num,
                                (jint)p_tracks->u.video->i_sar_den,
                                (jint)p_tracks->u.video->i_frame_rate_num,
                                (jint)p_tracks->u.video->i_frame_rate_den,
                                (jint)p_tracks->u.video->i_orientation,
                                (jint)p_tracks->u.video->i_projection);
            break;
        case libvlc_track_text: {
            jstring jencoding = NULL;

            if (p_tracks->u.subtitle->psz_encoding)
                jencoding = vlcNewStringUTF(env, p_tracks->u.subtitle->psz_encoding);

            jobj = (*env)->CallStaticObjectMethod(env, fields.Media_clazz,
                                fields.Media_createSubtitleTrackFromNative,
                                jid,
                                jname,
                                p_tracks->selected,
                                jcodec,
                                joriginalCodec,
                                (jint)p_tracks->i_original_fourcc,
                                (jint)p_tracks->i_profile,
                                (jint)p_tracks->i_level,
                                (jint)p_tracks->i_bitrate,
                                jlanguage,
                                jdescription,
                                jencoding);
            if (jencoding)
                (*env)->DeleteLocalRef(env, jencoding);
            break;
        }
        case libvlc_track_unknown:
            jobj = (*env)->CallStaticObjectMethod(env, fields.Media_clazz,
                                fields.Media_createUnknownTrackFromNative,
                                jid,
                                jname,
                                p_tracks->selected,
                                jcodec,
                                joriginalCodec,
                                (jint)p_tracks->i_original_fourcc,
                                (jint)p_tracks->i_profile,
                                (jint)p_tracks->i_level,
                                (jint)p_tracks->i_bitrate,
                                jlanguage,
                                jdescription);
            break;
    }

    if (jid)
        (*env)->DeleteLocalRef(env, jid);
    if (jname)
        (*env)->DeleteLocalRef(env, jname);
    if (jcodec)
        (*env)->DeleteLocalRef(env, jcodec);
    if (joriginalCodec)
        (*env)->DeleteLocalRef(env, joriginalCodec);
    if (jlanguage)
        (*env)->DeleteLocalRef(env, jlanguage);
    if (jdescription)
        (*env)->DeleteLocalRef(env, jdescription);
    return jobj;
}

jobject
tracklist_to_jobjectArray(JNIEnv *env, libvlc_media_tracklist_t *tracklist)
{
    size_t track_count = libvlc_media_tracklist_count(tracklist);
    if (track_count == 0)
        return NULL;

    jobjectArray array = (*env)->NewObjectArray(env, track_count, fields.Media_Track_clazz,
                                                NULL);
    if (array == NULL)
        return NULL;

    for (size_t i = 0; i < track_count; ++i)
    {
        libvlc_media_track_t *track = libvlc_media_tracklist_at(tracklist, i);
        jobject jtrack = media_track_to_jobject(env, track);

        (*env)->SetObjectArrayElement(env, array, i, jtrack);
        (*env)->DeleteLocalRef(env, jtrack);
    }

    return array;
}

jobject
Java_org_videolan_libvlc_Media_nativeGetTracks(JNIEnv *env, jobject thiz, jint type)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return NULL;

    libvlc_media_tracklist_t *tracklist =
        libvlc_media_get_tracklist(p_obj->u.p_m, type);
    if (tracklist == NULL)
        return NULL;

    jobject array = tracklist_to_jobjectArray(env, tracklist);

    libvlc_media_tracklist_delete(tracklist);

    return array;
}

jobjectArray
Java_org_videolan_libvlc_Media_nativeGetSubItems(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return NULL;

    libvlc_media_list_t *p_ml = libvlc_media_subitems(p_obj->u.p_m);
    if (!p_ml)
        return NULL;

    /* Medias are converted without the list locked: it calls Java code */
    libvlc_media_list_lock(p_ml);
    int count = libvlc_media_list_count(p_ml);
    libvlc_media_t **pp_m = count > 0 ? malloc(count * sizeof(*pp_m)) : NULL;
    if (pp_m)
        for (int i = 0; i < count; ++i)
            pp_m[i] = libvlc_media_list_item_at_index(p_ml, i);
    libvlc_media_list_unlock(p_ml);
    libvlc_media_list_release(p_ml);

    if (count > 0 && !pp_m)
    {
        throw_Exception(env, VLCJNI_EX_OUT_OF_MEMORY, "can't get sub items");
        return NULL;
    }

    jobjectArray array = (*env)->NewObjectArray(env, count, fields.Media_clazz,
                                                NULL);
    int i = 0;
    for (; array && i < count; ++i)
    {
        jobject jmedia = media_to_jobject(env, pp_m[i]);
        if (!jmedia)
            break;
        (*env)->SetObjectArrayElement(env, array, i, jmedia);
        (*env)->DeleteLocalRef(env, jmedia);
    }

    if (array && i < count)
    {
        /* Release the Medias already retained, then throw again */
        jthrowable ex = (*env)->ExceptionOccurred(env);
        (*env)->ExceptionClear(env);
        for (int j = 0; j < i; ++j)
        {
            jobject jmedia = (*env)->GetObjectArrayElement(env, array, j);
            (*env)->CallVoidMethod(env, jmedia, fields.VLCObject_release);
            (*env)->ExceptionClear(env);
            (*env)->DeleteLocalRef(env, jmedia);
        }
        (*env)->DeleteLocalRef(env, array);
        array = NULL;
        if (ex)
        {
            (*env)->Throw(env, ex);
            (*env)->DeleteLocalRef(env, ex);
        }
        else
            throw_Exception(env, VLCJNI_EX_ILLEGAL_STATE, "can't get sub item");
    }

    for (int j = 0; j < count; ++j)
        libvlc_media_release(pp_m[j]);
    free(pp_m);
    return array;
}

jboolean
Java_org_videolan_libvlc_Media_nativeIsParsed(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return false;

    return libvlc_media_is_parsed(p_obj->u.p_m);
}

jlong
Java_org_videolan_libvlc_Media_nativeGetDuration(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return 0;

    return libvlc_media_get_duration(p_obj->u.p_m);
}

jint
Java_org_videolan_libvlc_Media_nativeGetType(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return 0;

    return libvlc_media_get_type(p_obj->u.p_m);
}

void
Java_org_videolan_libvlc_Media_nativeAddOption(JNIEnv *env, jobject thiz,
                                               jstring joption)
{
    const char* p_option;
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    if (!joption || !(p_option = (*env)->GetStringUTFChars(env, joption, 0)))
    {
        throw_Exception(env, VLCJNI_EX_ILLEGAL_ARGUMENT, "option invalid");
        return;
    }

    libvlc_media_add_option(p_obj->u.p_m, p_option);

    (*env)->ReleaseStringUTFChars(env, joption, p_option);
}

void
Java_org_videolan_libvlc_Media_nativeAddSlave(JNIEnv *env, jobject thiz,
                                              jint type, jint priority,
                                              jstring juri)
{
    const char *psz_uri;
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    if (!juri || !(psz_uri = (*env)->GetStringUTFChars(env, juri, 0)))
    {
        throw_Exception(env, VLCJNI_EX_ILLEGAL_ARGUMENT, "uri invalid");
        return;
    }

    int i_ret = libvlc_media_slaves_add(p_obj->u.p_m, type, priority, psz_uri);

    (*env)->ReleaseStringUTFChars(env, juri, psz_uri);
    if (i_ret != 0)
        throw_Exception(env, VLCJNI_EX_ILLEGAL_ARGUMENT,
                        "can't add slaves to libvlc_media");
}

void
Java_org_videolan_libvlc_Media_nativeClearSlaves(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    libvlc_media_slaves_clear(p_obj->u.p_m);
}

unsigned int libvlc_media_slaves_get( libvlc_media_t *p_md,
                                      libvlc_media_slave_t ***ppp_slaves );
void libvlc_media_slaves_release( libvlc_media_slave_t **pp_slaves,
                                  unsigned int i_count );
jobject
Java_org_videolan_libvlc_Media_nativeGetSlaves(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);
    libvlc_media_slave_t **pp_slaves;
    unsigned int i_slaves;
    jobjectArray array;

    if (!p_obj)
        return NULL;

    i_slaves = libvlc_media_slaves_get(p_obj->u.p_m, &pp_slaves);
    if (i_slaves == 0)
        return NULL;

    array = (*env)->NewObjectArray(env, i_slaves, fields.Media_Slave_clazz, NULL);
    if (array == NULL)
        goto error;

    for (unsigned int i = 0; i < i_slaves; ++i)
    {
        libvlc_media_slave_t *p_slave = pp_slaves[i];
        jstring juri = vlcNewStringUTF(env, p_slave->psz_uri);

        jobject jslave =
            (*env)->CallStaticObjectMethod(env, fields.Media_clazz,
                                           fields.Media_createSlaveFromNative,
                                           p_slave->i_type, p_slave->i_priority,
                                           juri);
        (*env)->SetObjectArrayElement(env, array, i, jslave);
        (*env)->DeleteLocalRef(env, jslave);
        (*env)->DeleteLocalRef(env, juri);
    }

error:
    if (pp_slaves)
        libvlc_media_slaves_release(pp_slaves, i_slaves);
    return array;
}

jobject
Java_org_videolan_libvlc_Media_nativeGetStats(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);
    unsigned int i_stats;
    libvlc_media_stats_t stats;

    i_stats = libvlc_media_get_stats(p_obj->u.p_m, &stats);
    if (i_stats == 0)
        return NULL;

    return (*env)->CallStaticObjectMethod(env, fields.Media_clazz,
                                          fields.Media_createStatsFromNative,
                                          stats.i_read_bytes,
                                          stats.f_input_bitrate,
                                          stats.i_demux_read_bytes,
                                          stats.f_demux_bitrate,
                                          stats.i_demux_corrupted,
                                          stats.i_demux_discontinuity,
                                          stats.i_decoded_video,
                                          stats.i_decoded_audio,
                                          stats.i_displayed_pictures,
                                          stats.i_late_pictures,
                                          stats.i_lost_pictures,
                                          stats.i_played_abuffers,
                                          stats.i_lost_abuffers);
}
