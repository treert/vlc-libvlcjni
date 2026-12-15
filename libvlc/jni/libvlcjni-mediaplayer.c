/*****************************************************************************
 * libvlcjni-mediaplayer.c
 *****************************************************************************
 * Copyright © 2010-2015 VLC authors and VideoLAN
 *
 * Authors:     Jean-Baptiste Kempf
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

#include <stdarg.h>
#include <stdlib.h>

#include "libvlcjni-vlcobject.h"

#define THREAD_NAME "libvlcjni"
JNIEnv *jni_get_env(const char *name);

struct vlcjni_object_sys
{
    jobject jwindow;
    libvlc_video_viewpoint_t *p_vp;
};

static libvlc_equalizer_t *
Equalizer_getInstance(JNIEnv *env, jobject thiz)
{
    intptr_t i_ptr = (intptr_t)
        (*env)->GetLongField(env, thiz,
                             fields.MediaPlayer_Equalizer_mInstance);
    if (!i_ptr)
        throw_Exception(env, VLCJNI_EX_ILLEGAL_STATE,
                        "can't get Equalizer instance");
    return (libvlc_equalizer_t*) i_ptr;
}

static void
VLCJniObject_setInstance(JNIEnv *env, jobject thiz, libvlc_equalizer_t *p_eq)
{
    (*env)->SetLongField(env, thiz,
                         fields.MediaPlayer_Equalizer_mInstance,
                         (jlong)(intptr_t)p_eq);
}

static jobject
mediaplayer_title_to_object(JNIEnv *env, const libvlc_title_description_t *p_title);

static jobject
mediaplayer_chapter_to_object(JNIEnv *env,
                              const libvlc_chapter_description_t *p_chapter);

/* Call a MediaPlayer method from a libvlc callback */
static void
MediaPlayer_call(JNIEnv *env, vlcjni_object *p_obj, jmethodID method, ...)
{
    jobject thiz = (*env)->NewLocalRef(env, p_obj->weak_thiz);
    if (!thiz)
        return;

    va_list args;
    va_start(args, method);
    (*env)->CallVoidMethodV(env, thiz, method, args);
    va_end(args);

    if ((*env)->ExceptionCheck(env))
        (*env)->ExceptionClear(env);
    (*env)->DeleteLocalRef(env, thiz);
}

/* Call a MediaPlayer method taking a Media, that the Java side releases, and
   an optional second argument */
static void
MediaPlayer_callWithMedia(JNIEnv *env, vlcjni_object *p_obj, jmethodID method,
                          libvlc_media_t *media, jvalue arg)
{
    jobject thiz = (*env)->NewLocalRef(env, p_obj->weak_thiz);
    if (!thiz)
        return;

    jobject jmedia = media ? media_to_jobject(env, media) : NULL;
    if (!media || jmedia)
    {
        const jvalue args[] = { { .l = jmedia }, arg };
        (*env)->CallVoidMethodA(env, thiz, method, args);
    }

    if ((*env)->ExceptionCheck(env))
        (*env)->ExceptionClear(env);
    if (jmedia)
        (*env)->DeleteLocalRef(env, jmedia);
    (*env)->DeleteLocalRef(env, thiz);
}

static void
on_media_changed(void *opaque, libvlc_media_t *media)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (env)
        MediaPlayer_callWithMedia(env, opaque,
                                  fields.MediaPlayer_onMediaChangedFromNative,
                                  media, (jvalue) { 0 });
}

static void
on_media_stopping(void *opaque, libvlc_media_t *media,
                  libvlc_stopping_reason_t reason)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (env)
        MediaPlayer_callWithMedia(env, opaque,
                                  fields.MediaPlayer_onMediaStoppingFromNative,
                                  media, (jvalue) { .i = reason });
}

static void
on_state_changed(void *opaque, libvlc_state_t state)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (env)
        MediaPlayer_call(env, opaque, fields.MediaPlayer_onStateChangedFromNative,
                         (jint) state);
}

static void
on_buffering_changed(void *opaque, float buffering)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (env)
        MediaPlayer_call(env, opaque,
                         fields.MediaPlayer_onBufferingChangedFromNative,
                         (jfloat) buffering);
}

static void
on_rate_changed(void *opaque, float rate)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (env)
        MediaPlayer_call(env, opaque, fields.MediaPlayer_onRateChangedFromNative,
                         (jfloat) rate);
}

static void
on_capabilities_changed(void *opaque, libvlc_capability_t old_caps,
                        libvlc_capability_t new_caps)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (env)
        MediaPlayer_call(env, opaque,
                         fields.MediaPlayer_onCapabilitiesChangedFromNative,
                         (jint) old_caps, (jint) new_caps);
}

static void
on_position_changed(void *opaque, libvlc_time_t time, double pos)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (env)
        MediaPlayer_call(env, opaque,
                         fields.MediaPlayer_onPositionChangedFromNative,
                         (jlong) time, (jdouble) pos);
}

static void
on_length_changed(void *opaque, libvlc_time_t length)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (env)
        MediaPlayer_call(env, opaque, fields.MediaPlayer_onLengthChangedFromNative,
                         (jlong) length);
}

static void
on_track_list_changed(void *opaque, libvlc_list_action_t action,
                      libvlc_track_type_t type, const char *id)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (!env)
        return;

    jstring jid = vlcNewStringUTF(env, id);
    if (!jid)
        return;

    MediaPlayer_call(env, opaque, fields.MediaPlayer_onTrackListChangedFromNative,
                     (jint) action, (jint) type, jid);
    (*env)->DeleteLocalRef(env, jid);
}

static void
on_track_selection_changed(void *opaque, libvlc_track_type_t type,
                           const char *unselected_id, const char *selected_id)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (!env)
        return;

    jstring junselected = vlcNewStringUTF(env, unselected_id);
    jstring jselected = vlcNewStringUTF(env, selected_id);

    MediaPlayer_call(env, opaque,
                     fields.MediaPlayer_onTrackSelectionChangedFromNative,
                     (jint) type, junselected, jselected);

    if (junselected)
        (*env)->DeleteLocalRef(env, junselected);
    if (jselected)
        (*env)->DeleteLocalRef(env, jselected);
}

static void
on_program_list_changed(void *opaque, libvlc_list_action_t action, int group_id)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (env)
        MediaPlayer_call(env, opaque,
                         fields.MediaPlayer_onProgramListChangedFromNative,
                         (jint) action, (jint) group_id);
}

static void
on_program_selection_changed(void *opaque, int unselected_group_id,
                             int selected_group_id)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (env)
        MediaPlayer_call(env, opaque,
                         fields.MediaPlayer_onProgramSelectionChangedFromNative,
                         (jint) unselected_group_id, (jint) selected_group_id);
}

static void
on_titles_changed(void *opaque)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (env)
        MediaPlayer_call(env, opaque, fields.MediaPlayer_onTitlesChangedFromNative);
}

static void
on_title_selection_changed(void *opaque, const libvlc_title_description_t *title,
                           unsigned idx)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (!env)
        return;

    jobject jtitle = mediaplayer_title_to_object(env, title);
    if (!jtitle)
        return;

    MediaPlayer_call(env, opaque,
                     fields.MediaPlayer_onTitleSelectionChangedFromNative,
                     jtitle, (jint) idx);
    (*env)->DeleteLocalRef(env, jtitle);
}

static void
on_chapter_selection_changed(void *opaque,
                             const libvlc_title_description_t *title,
                             unsigned title_idx,
                             const libvlc_chapter_description_t *chapter,
                             unsigned chapter_idx)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (!env)
        return;

    jobject jtitle = mediaplayer_title_to_object(env, title);
    jobject jchapter = mediaplayer_chapter_to_object(env, chapter);

    if (jtitle && jchapter)
        MediaPlayer_call(env, opaque,
                         fields.MediaPlayer_onChapterSelectionChangedFromNative,
                         jtitle, (jint) title_idx, jchapter, (jint) chapter_idx);

    if (jtitle)
        (*env)->DeleteLocalRef(env, jtitle);
    if (jchapter)
        (*env)->DeleteLocalRef(env, jchapter);
}

static void
on_recording_changed(void *opaque, bool recording, const char *file_path)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (!env)
        return;

    jstring jpath = vlcNewStringUTF(env, file_path);

    MediaPlayer_call(env, opaque, fields.MediaPlayer_onRecordingChangedFromNative,
                     (jboolean) recording, jpath);

    if (jpath)
        (*env)->DeleteLocalRef(env, jpath);
}

static void
on_screenshot_taken(void *opaque, const char *file_path)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (!env)
        return;

    jstring jpath = vlcNewStringUTF(env, file_path);
    if (!jpath)
        return;

    MediaPlayer_call(env, opaque, fields.MediaPlayer_onScreenshotTakenFromNative,
                     jpath);
    (*env)->DeleteLocalRef(env, jpath);
}

static void
on_media_parsed(void *opaque, libvlc_media_t *media)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (env)
        MediaPlayer_callWithMedia(env, opaque,
                                  fields.MediaPlayer_onMediaParsedFromNative,
                                  media, (jvalue) { 0 });
}

static void
on_media_meta_changed(void *opaque, libvlc_media_t *media)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (env)
        MediaPlayer_callWithMedia(env, opaque,
                                  fields.MediaPlayer_onMediaMetaChangedFromNative,
                                  media, (jvalue) { 0 });
}

static void
on_media_subitems_changed(void *opaque, libvlc_media_t *media)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (env)
        MediaPlayer_callWithMedia(env, opaque,
                                  fields.MediaPlayer_onMediaSubItemsChangedFromNative,
                                  media, (jvalue) { 0 });
}

static void
on_media_attachments_added(void *opaque, libvlc_media_t *media,
                           libvlc_picture_list_t *list)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (!env)
        return;

    jobjectArray jpictures = picture_list_to_jobjectArray(env, list);
    if (!jpictures)
    {
        if ((*env)->ExceptionCheck(env))
            (*env)->ExceptionClear(env);
        return;
    }

    MediaPlayer_callWithMedia(env, opaque,
                              fields.MediaPlayer_onMediaAttachmentsAddedFromNative,
                              media, (jvalue) { .l = jpictures });
    (*env)->DeleteLocalRef(env, jpictures);
}

static void
on_next_frame_status(void *opaque, int status)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (env)
        MediaPlayer_call(env, opaque, fields.MediaPlayer_onNextFrameStatusFromNative,
                         (jint) status);
}

static void
on_prev_frame_status(void *opaque, int status)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (env)
        MediaPlayer_call(env, opaque,
                         fields.MediaPlayer_onPreviousFrameStatusFromNative,
                         (jint) status);
}

static void
on_vout_changed(void *opaque, unsigned vout_count)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (env)
        MediaPlayer_call(env, opaque, fields.MediaPlayer_onVoutChangedFromNative,
                         (jint) vout_count);
}

static void
on_cork_changed(void *opaque, bool corked)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (env)
        MediaPlayer_call(env, opaque, fields.MediaPlayer_onCorkChangedFromNative,
                         (jboolean) corked);
}

static void
on_audio_volume_changed(void *opaque, float volume)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (env)
        MediaPlayer_call(env, opaque,
                         fields.MediaPlayer_onAudioVolumeChangedFromNative,
                         (jfloat) volume);
}

static void
on_audio_mute_changed(void *opaque, bool muted)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (env)
        MediaPlayer_call(env, opaque,
                         fields.MediaPlayer_onAudioMuteChangedFromNative,
                         (jboolean) muted);
}

static void
on_audio_device_changed(void *opaque, const char *device)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (!env)
        return;

    jstring jdevice = vlcNewStringUTF(env, device);

    MediaPlayer_call(env, opaque,
                     fields.MediaPlayer_onAudioDeviceChangedFromNative, jdevice);

    if (jdevice)
        (*env)->DeleteLocalRef(env, jdevice);
}

static const struct libvlc_media_player_cbs mp_cbs = {
    .version = 0,
    .on_media_changed = on_media_changed,
    .on_media_stopping = on_media_stopping,
    .on_state_changed = on_state_changed,
    .on_buffering_changed = on_buffering_changed,
    .on_rate_changed = on_rate_changed,
    .on_capabilities_changed = on_capabilities_changed,
    .on_position_changed = on_position_changed,
    .on_length_changed = on_length_changed,
    .on_track_list_changed = on_track_list_changed,
    .on_track_selection_changed = on_track_selection_changed,
    .on_program_list_changed = on_program_list_changed,
    .on_program_selection_changed = on_program_selection_changed,
    .on_titles_changed = on_titles_changed,
    .on_title_selection_changed = on_title_selection_changed,
    .on_chapter_selection_changed = on_chapter_selection_changed,
    .on_recording_changed = on_recording_changed,
    .on_screenshot_taken = on_screenshot_taken,
    .on_media_parsed = on_media_parsed,
    .on_media_meta_changed = on_media_meta_changed,
    .on_media_subitems_changed = on_media_subitems_changed,
    .on_media_attachments_added = on_media_attachments_added,
    .on_next_frame_status = on_next_frame_status,
    .on_prev_frame_status = on_prev_frame_status,
    .on_vout_changed = on_vout_changed,
    .on_cork_changed = on_cork_changed,
    .on_audio_volume_changed = on_audio_volume_changed,
    .on_audio_mute_changed = on_audio_mute_changed,
    .on_audio_device_changed = on_audio_device_changed,
};

static bool
MediaPlayer_newPrepare(JNIEnv *env, jobject thiz, vlcjni_object *p_obj,
                       jobject jwindow)
{
    p_obj->p_sys = calloc(1, sizeof(vlcjni_object_sys));
    if (p_obj->p_sys)
        p_obj->p_sys->jwindow = (*env)->NewGlobalRef(env, jwindow);

    if (!p_obj->p_sys || !p_obj->p_sys->jwindow)
    {
        free(p_obj->p_sys);
        VLCJniObject_release(env, thiz, p_obj);
        throw_Exception(env, VLCJNI_EX_OUT_OF_MEMORY,
                        "can't create MediaPlayer instance");
        return false;
    }
    return true;
}

static void
MediaPlayer_newCommon(JNIEnv *env, jobject thiz, vlcjni_object *p_obj)
{
    if (!p_obj->u.p_mp)
    {
        (*env)->DeleteGlobalRef(env, p_obj->p_sys->jwindow);
        free(p_obj->p_sys);
        VLCJniObject_release(env, thiz, p_obj);
        throw_Exception(env, VLCJNI_EX_ILLEGAL_STATE,
                        "can't create MediaPlayer instance");
        return;
    }
    libvlc_media_player_set_android_context(p_obj->u.p_mp, p_obj->p_sys->jwindow);
}

void
Java_org_videolan_libvlc_MediaPlayer_nativeNewFromLibVlc(JNIEnv *env,
                                                         jobject thiz,
                                                         jobject libvlc,
                                                         jobject jwindow)
{
    vlcjni_object *p_obj = VLCJniObject_newFromJavaLibVlc(env, thiz, libvlc);
    if (!p_obj || !MediaPlayer_newPrepare(env, thiz, p_obj, jwindow))
        return;

    /* Create a media player playing environment */
    p_obj->u.p_mp = libvlc_media_player_new(p_obj->p_libvlc, &mp_cbs, p_obj);
    MediaPlayer_newCommon(env, thiz, p_obj);
}

void
Java_org_videolan_libvlc_MediaPlayer_nativeNewFromMedia(JNIEnv *env,
                                                        jobject thiz,
                                                        jobject libvlc,
                                                        jobject jmedia,
                                                        jobject jwindow)
{
    vlcjni_object *p_obj;
    vlcjni_object *p_m_obj = VLCJniObject_getInstance(env, jmedia);

    if (!p_m_obj)
        return;

    p_obj = VLCJniObject_newFromJavaLibVlc(env, thiz, libvlc);
    if (!p_obj || !MediaPlayer_newPrepare(env, thiz, p_obj, jwindow))
        return;

    p_obj->u.p_mp = libvlc_media_player_new_from_media(p_obj->p_libvlc,
                                                       p_m_obj->u.p_m,
                                                       &mp_cbs, p_obj);
    MediaPlayer_newCommon(env, thiz, p_obj);
}

void
Java_org_videolan_libvlc_MediaPlayer_nativeRelease(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    libvlc_media_player_release(p_obj->u.p_mp);

    if (p_obj->p_sys && p_obj->p_sys->jwindow)
        (*env)->DeleteGlobalRef(env, p_obj->p_sys->jwindow);

    free(p_obj->p_sys->p_vp);

    free(p_obj->p_sys);

    VLCJniObject_release(env, thiz, p_obj);
}

void
Java_org_videolan_libvlc_MediaPlayer_nativeSetMedia(JNIEnv *env,
                                                    jobject thiz,
                                                    jobject jmedia)
{
    libvlc_media_t *p_m = NULL;
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    if (jmedia)
    {
        vlcjni_object *p_m_obj = VLCJniObject_getInstance(env, jmedia);

        if (!p_m_obj)
            return;
        p_m = p_m_obj->u.p_m;
    }

    libvlc_media_player_set_media(p_obj->u.p_mp, p_m);
}

jboolean
Java_org_videolan_libvlc_MediaPlayer_nativeHasMedia(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return false;

    libvlc_media_t *p_m = libvlc_media_player_get_media(p_obj->u.p_mp);
    if (!p_m)
        return false;
    libvlc_media_release(p_m);
    return true;
}

jobject
Java_org_videolan_libvlc_MediaPlayer_nativeGetMedia(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return NULL;

    libvlc_media_t *p_m = libvlc_media_player_get_media(p_obj->u.p_mp);
    if (!p_m)
        return NULL;

    jobject jmedia = media_to_jobject(env, p_m);
    libvlc_media_release(p_m);
    return jmedia;
}

jint
Java_org_videolan_libvlc_MediaPlayer_nativeSetRenderer(JNIEnv *env,
                                                       jobject thiz,
                                                       jobject jrenderer)
{
    libvlc_renderer_item_t *p_m = NULL;
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);
    if (!p_obj)
        return -1;
    if (jrenderer)
    {
        vlcjni_object *p_m_obj = VLCJniObject_getInstance(env, jrenderer);

        if (!p_m_obj)
            return -1;
        p_m = p_m_obj->u.p_r;
    }
    return libvlc_media_player_set_renderer(p_obj->u.p_mp, p_m);
}

void
Java_org_videolan_libvlc_MediaPlayer_nativeSetVideoTitleDisplay(JNIEnv *env,
                                                                jobject thiz,
                                                                jint jposition,
                                                                jint jtimeout)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    libvlc_media_player_set_video_title_display(p_obj->u.p_mp, jposition,
                                                jtimeout);
}

jfloat
Java_org_videolan_libvlc_MediaPlayer_getRate(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return 0.0f;

    return libvlc_media_player_get_rate(p_obj->u.p_mp);
}

void
Java_org_videolan_libvlc_MediaPlayer_setRate(JNIEnv *env, jobject thiz,
                                                  jfloat rate)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    libvlc_media_player_set_rate(p_obj->u.p_mp, rate);
}

jboolean
Java_org_videolan_libvlc_MediaPlayer_isPlaying(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return false;

    return !!libvlc_media_player_is_playing(p_obj->u.p_mp);
}

jboolean
Java_org_videolan_libvlc_MediaPlayer_isSeekable(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return false;

    return !!libvlc_media_player_is_seekable(p_obj->u.p_mp);
}

void
Java_org_videolan_libvlc_MediaPlayer_nativePlay(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    libvlc_media_player_play(p_obj->u.p_mp);
}

jboolean
Java_org_videolan_libvlc_MediaPlayer_nativeStopAsync(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return JNI_FALSE;

    return libvlc_media_player_stop_async(p_obj->u.p_mp) == 0;
}

void
Java_org_videolan_libvlc_MediaPlayer_nextFrame(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    libvlc_media_player_next_frame(p_obj->u.p_mp);
}

void
Java_org_videolan_libvlc_MediaPlayer_previousFrame(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    libvlc_media_player_previous_frame(p_obj->u.p_mp);
}

void
Java_org_videolan_libvlc_MediaPlayer_pause(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    libvlc_media_player_set_pause(p_obj->u.p_mp, 1);
}

jint
Java_org_videolan_libvlc_MediaPlayer_getPlayerState(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return -1;

    return (jint) libvlc_media_player_get_state(p_obj->u.p_mp);
}

jint
Java_org_videolan_libvlc_MediaPlayer_getVolume(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return -1;

    return (jint) libvlc_audio_get_volume(p_obj->u.p_mp);
}

/* Returns 0 if the volume was set, -1 if it was out of range or error */
jint
Java_org_videolan_libvlc_MediaPlayer_setVolume(JNIEnv *env, jobject thiz,
                                               jint volume)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return -1;

    return (jint) libvlc_audio_set_volume(p_obj->u.p_mp, (int) volume);
}

jlong
Java_org_videolan_libvlc_MediaPlayer_getTime(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return -1;

    return libvlc_media_player_get_time(p_obj->u.p_mp);
}

jint
Java_org_videolan_libvlc_MediaPlayer_nativeSetTime(JNIEnv *env, jobject thiz,
                                                   jlong time, jboolean fast)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return -1;

    return libvlc_media_player_set_time(p_obj->u.p_mp, time, fast);
}

jfloat
Java_org_videolan_libvlc_MediaPlayer_getPosition(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return -1;

    return (jfloat) libvlc_media_player_get_position(p_obj->u.p_mp);
}

void
Java_org_videolan_libvlc_MediaPlayer_nativeSetPosition(JNIEnv *env, jobject thiz,
                                                       jfloat pos, jboolean fast)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    libvlc_media_player_set_position(p_obj->u.p_mp, pos, fast);

}

jlong
Java_org_videolan_libvlc_MediaPlayer_getLength(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return -1;

    return (jlong) libvlc_media_player_get_length(p_obj->u.p_mp);
}

jint
Java_org_videolan_libvlc_MediaPlayer_getTitle(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return -1;

    return libvlc_media_player_get_title(p_obj->u.p_mp);
}

void
Java_org_videolan_libvlc_MediaPlayer_setTitle(JNIEnv *env, jobject thiz,
                                              jint title)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    libvlc_media_player_set_title(p_obj->u.p_mp, title);
}

jint
Java_org_videolan_libvlc_MediaPlayer_getChapter(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return -1;

    return libvlc_media_player_get_chapter(p_obj->u.p_mp);
}

void
Java_org_videolan_libvlc_MediaPlayer_setChapter(JNIEnv *env, jobject thiz,
                                                jint chapter)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    libvlc_media_player_set_chapter(p_obj->u.p_mp, chapter);
}

void
Java_org_videolan_libvlc_MediaPlayer_previousChapter(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    libvlc_media_player_previous_chapter(p_obj->u.p_mp);
}

void
Java_org_videolan_libvlc_MediaPlayer_nextChapter(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    libvlc_media_player_next_chapter(p_obj->u.p_mp);
}

void
Java_org_videolan_libvlc_MediaPlayer_navigate(JNIEnv *env, jobject thiz,
                                                    jint navigate)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    libvlc_media_player_navigate(p_obj->u.p_mp, (unsigned) navigate);
}

jboolean
Java_org_videolan_libvlc_MediaPlayer_nativeSetAudioOutput(JNIEnv *env,
                                                          jobject thiz,
                                                          jstring jaout)
{
    const char* psz_aout;
    int i_ret;
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return false;

    if (!jaout || !(psz_aout = (*env)->GetStringUTFChars(env, jaout, 0)))
    {
        throw_Exception(env, VLCJNI_EX_ILLEGAL_ARGUMENT, "aout invalid");
        return false;
    }

    i_ret = libvlc_audio_output_set(p_obj->u.p_mp, psz_aout);
    (*env)->ReleaseStringUTFChars(env, jaout, psz_aout);

    return i_ret == 0 ? true : false;
}

jboolean
Java_org_videolan_libvlc_MediaPlayer_nativeSetAudioOutputDevice(JNIEnv *env,
                                                                jobject thiz,
                                                                jstring jid)
{
    const char* psz_id;
    int i_ret;
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return false;

    if (!jid || !(psz_id = (*env)->GetStringUTFChars(env, jid, 0)))
    {
        throw_Exception(env, VLCJNI_EX_ILLEGAL_ARGUMENT, "aout invalid");
        return false;
    }

    libvlc_audio_output_device_set(p_obj->u.p_mp, psz_id);
    (*env)->ReleaseStringUTFChars(env, jid, psz_id);
    return true;
}

static jobject
mediaplayer_title_to_object(JNIEnv *env, const libvlc_title_description_t *p_title)
{
    jstring jname = NULL;

    if (!p_title)
        return NULL;

    if (p_title->psz_name)
        jname = vlcNewStringUTF(env, p_title->psz_name);

    jobject jobj = (*env)->CallStaticObjectMethod(env, fields.MediaPlayer_clazz,
                        fields.MediaPlayer_createTitleFromNative,
                        p_title->i_duration,
                        jname,
                        p_title->i_flags);

    if (jname)
        (*env)->DeleteLocalRef(env, jname);
    return jobj;
}

jobject
Java_org_videolan_libvlc_MediaPlayer_nativeGetTitles(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);
    libvlc_title_description_t **pp_titles = NULL;
    int i_nb_titles;
    jobjectArray array;

    if (!p_obj)
        return NULL;

    i_nb_titles = libvlc_media_player_get_full_title_descriptions(p_obj->u.p_mp,
                                                                  &pp_titles);
    if (i_nb_titles <= 0)
        return NULL;

    array = (*env)->NewObjectArray(env, i_nb_titles,
                                   fields.MediaPlayer_Title_clazz, NULL);
    if (!array)
        goto error;

    for (int i = 0; i < i_nb_titles; ++i)
    {
        jobject jtitle = mediaplayer_title_to_object(env, pp_titles[i]);

        if (jtitle)
        {
            (*env)->SetObjectArrayElement(env, array, i, jtitle);
            (*env)->DeleteLocalRef(env, jtitle);
        }
    }

error:
    if (pp_titles)
        libvlc_title_descriptions_release(pp_titles, i_nb_titles);
    return array;
}

static jobject
mediaplayer_chapter_to_object(JNIEnv *env,
                              const libvlc_chapter_description_t *p_chapter)
{
    jstring jname = NULL;

    if (!p_chapter)
        return NULL;

    if (p_chapter->psz_name)
        jname = vlcNewStringUTF(env, p_chapter->psz_name);

    jobject jobj = (*env)->CallStaticObjectMethod(env, fields.MediaPlayer_clazz,
                        fields.MediaPlayer_createChapterFromNative,
                        p_chapter->i_time_offset,
                        p_chapter->i_duration,
                        jname);

    if (jname)
        (*env)->DeleteLocalRef(env, jname);
    return jobj;
}

jobject
Java_org_videolan_libvlc_MediaPlayer_nativeGetChapters(JNIEnv *env,
                                                       jobject thiz,
                                                       jint jtitle)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);
    libvlc_chapter_description_t **pp_chapters = NULL;
    int i_nb_chapters;
    jobjectArray array;

    if (!p_obj)
        return NULL;

    i_nb_chapters =
        libvlc_media_player_get_full_chapter_descriptions(p_obj->u.p_mp,
                                                          jtitle, &pp_chapters);
    if (i_nb_chapters <= 0)
        return NULL;

    array = (*env)->NewObjectArray(env, i_nb_chapters,
                                   fields.MediaPlayer_Chapter_clazz, NULL);
    if (!array)
        goto error;

    for (int i = 0; i < i_nb_chapters; ++i)
    {
        jobject jchapter = mediaplayer_chapter_to_object(env, pp_chapters[i]);

        if (jchapter)
        {
            (*env)->SetObjectArrayElement(env, array, i, jchapter);
            (*env)->DeleteLocalRef(env, jchapter);
        }
    }

error:
    if (pp_chapters)
        libvlc_chapter_descriptions_release(pp_chapters, i_nb_chapters);
    return array;
}

jobject
Java_org_videolan_libvlc_MediaPlayer_nativeGetTracks(JNIEnv *env, jobject thiz,
                                                     jint type, jboolean selected)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return NULL;

    libvlc_media_tracklist_t *tracklist =
        libvlc_media_player_get_tracklist(p_obj->u.p_mp, type, selected);
    if (tracklist == NULL)
        return NULL;

    jobject array = tracklist_to_jobjectArray(env, tracklist);

    libvlc_media_tracklist_delete(tracklist);

    return array;
}

jobject
Java_org_videolan_libvlc_MediaPlayer_nativeGetSelectedTrack(JNIEnv *env,
                                                            jobject thiz,
                                                            jint type)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return NULL;

    libvlc_media_track_t *track =
        libvlc_media_player_get_selected_track(p_obj->u.p_mp, type);

    if (track == NULL)
        return NULL;

    jobject jtrack = media_track_to_jobject(env, track);

    libvlc_media_track_release(track);

    return jtrack;
}

jobject
Java_org_videolan_libvlc_MediaPlayer_nativeGetTrackFromID(JNIEnv *env,
                                                          jobject thiz,
                                                          jstring jtrack)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return NULL;

    const char *psz_track;
    if (!jtrack || !(psz_track = (*env)->GetStringUTFChars(env, jtrack, 0)))
    {
        throw_Exception(env, VLCJNI_EX_ILLEGAL_ARGUMENT, "track str invalid");
        return NULL;
    }

    libvlc_media_track_t *track =
        libvlc_media_player_get_track_from_id(p_obj->u.p_mp, psz_track);

    (*env)->ReleaseStringUTFChars(env, jtrack, psz_track);

    if (track == NULL)
        return NULL;

    jobject jtrack_obj = media_track_to_jobject(env, track);

    libvlc_media_track_release(track);

    return jtrack_obj;
}

jboolean
Java_org_videolan_libvlc_MediaPlayer_nativeSelectTrack(JNIEnv *env,
                                                       jobject thiz,
                                                       jstring jtrack)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return false;

    const char *psz_track;
    if (!jtrack || !(psz_track = (*env)->GetStringUTFChars(env, jtrack, 0)))
    {
        throw_Exception(env, VLCJNI_EX_ILLEGAL_ARGUMENT, "track str invalid");
        return false;
    }

    libvlc_media_track_t *track =
        libvlc_media_player_get_track_from_id(p_obj->u.p_mp, psz_track);

    (*env)->ReleaseStringUTFChars(env, jtrack, psz_track);

    if (track == NULL)
        return false;

    libvlc_media_player_select_track(p_obj->u.p_mp, track);
    libvlc_media_track_release(track);

    return true;
}

void
Java_org_videolan_libvlc_MediaPlayer_nativeSelectTracks(JNIEnv *env,
                                                        jobject thiz,
                                                        jint type,
                                                        jstring jtracks)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    const char *psz_tracks = NULL;
    if (jtracks && !(psz_tracks = (*env)->GetStringUTFChars(env, jtracks, 0)))
    {
        throw_Exception(env, VLCJNI_EX_ILLEGAL_ARGUMENT, "tracks str invalid");
        return;
    }

    libvlc_media_player_select_tracks_by_ids(p_obj->u.p_mp, type, psz_tracks);

    (*env)->ReleaseStringUTFChars(env, jtracks, psz_tracks);
}
void
Java_org_videolan_libvlc_MediaPlayer_nativeUnselectTrackType(JNIEnv *env,
                                                             jobject thiz,
                                                             jint type)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    libvlc_media_player_unselect_track_type(p_obj->u.p_mp, type);
}


jlong
Java_org_videolan_libvlc_MediaPlayer_nativeGetAudioDelay(JNIEnv *env,
                                                         jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return 0;

    return libvlc_audio_get_delay(p_obj->u.p_mp);
}

jboolean
Java_org_videolan_libvlc_MediaPlayer_nativeSetAudioDelay(JNIEnv *env,
                                                         jobject thiz,
                                                         jlong delay)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return false;

    return libvlc_audio_set_delay(p_obj->u.p_mp, delay) == 0 ? true : false;
}

jlong
Java_org_videolan_libvlc_MediaPlayer_nativeGetSpuDelay(JNIEnv *env,
                                                       jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return 0;

    return libvlc_video_get_spu_delay(p_obj->u.p_mp);
}

jboolean
Java_org_videolan_libvlc_MediaPlayer_nativeSetSpuDelay(JNIEnv *env,
                                                       jobject thiz,
                                                       jlong delay)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
       return false;

    return libvlc_video_set_spu_delay(p_obj->u.p_mp, delay) == 0 ? true : false;
}

float
Java_org_videolan_libvlc_MediaPlayer_nativeGetScale(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return 0.f;

    return libvlc_video_get_scale(p_obj->u.p_mp);
}

void
Java_org_videolan_libvlc_MediaPlayer_nativeSetScale(JNIEnv *env, jobject thiz,
                                                    jfloat factor)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    libvlc_video_set_scale(p_obj->u.p_mp, factor);
}

jstring
Java_org_videolan_libvlc_MediaPlayer_nativeGetAspectRatio(JNIEnv *env,
                                                          jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return NULL;

    char *psz_aspect = libvlc_video_get_aspect_ratio(p_obj->u.p_mp);
    jstring jaspect = psz_aspect ? vlcNewStringUTF(env, psz_aspect) : NULL;
    free(psz_aspect);
    return jaspect;
}

void
Java_org_videolan_libvlc_MediaPlayer_nativeSetAspectRatio(JNIEnv *env,
                                                          jobject thiz,
                                                          jstring jaspect)
{
    const char* psz_aspect;
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    if (!jaspect)
    {
        libvlc_video_set_aspect_ratio(p_obj->u.p_mp, NULL);
        return;
    }
    if (!(psz_aspect = (*env)->GetStringUTFChars(env, jaspect, 0)))
    {
        throw_Exception(env, VLCJNI_EX_ILLEGAL_ARGUMENT, "aspect invalid");
        return;
    }

    libvlc_video_set_aspect_ratio(p_obj->u.p_mp, psz_aspect);
    (*env)->ReleaseStringUTFChars(env, jaspect, psz_aspect);
}

jint
Java_org_videolan_libvlc_MediaPlayer_nativeGetDisplayFit(JNIEnv *env,
                                                         jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return libvlc_video_fit_smaller; // default mode
    _Static_assert(libvlc_video_fit_height == 4, "Fit mode mismatch");

    return libvlc_video_get_display_fit(p_obj->u.p_mp);
}

void
Java_org_videolan_libvlc_MediaPlayer_nativeSetDisplayFit(JNIEnv *env,
                                                         jobject thiz,
                                                         jint fit)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    libvlc_video_set_display_fit(p_obj->u.p_mp, fit);
}

jboolean
Java_org_videolan_libvlc_MediaPlayer_nativeUpdateViewpoint(JNIEnv *env,
                                                           jobject thiz,
                                                           jfloat yaw,
                                                           jfloat pitch,
                                                           jfloat roll,
                                                           jfloat fov,
                                                           jboolean absolute)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);
    if (!p_obj)
        return false;

    if (p_obj->p_sys->p_vp == NULL)
    {
        p_obj->p_sys->p_vp = libvlc_video_new_viewpoint();
        if (p_obj->p_sys->p_vp == NULL)
            return false;
    }
    p_obj->p_sys->p_vp->f_yaw = yaw;
    p_obj->p_sys->p_vp->f_pitch = pitch;
    p_obj->p_sys->p_vp->f_roll = roll;
    p_obj->p_sys->p_vp->f_field_of_view = fov;

    return libvlc_video_update_viewpoint(p_obj->u.p_mp, p_obj->p_sys->p_vp,
                                         absolute) == 0 ? true : false;
}

jboolean
Java_org_videolan_libvlc_MediaPlayer_nativeAddSlave(JNIEnv *env,
                                                    jobject thiz, jint type,
                                                    jstring jmrl, jboolean select)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);
    const char* psz_mrl;

    if (!p_obj)
        return false;

    if (!jmrl || !(psz_mrl = (*env)->GetStringUTFChars(env, jmrl, 0)))
    {
        throw_Exception(env, VLCJNI_EX_ILLEGAL_ARGUMENT, "mrl invalid");
        return false;
    }

    jboolean ret = libvlc_media_player_add_slave(p_obj->u.p_mp, type, psz_mrl, select) == 0;

    (*env)->ReleaseStringUTFChars(env, jmrl, psz_mrl);
    return ret;
}

jboolean
Java_org_videolan_libvlc_MediaPlayer_nativeSetEqualizer(JNIEnv *env,
                                                        jobject thiz,
                                                        jobject jequalizer)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);
    libvlc_equalizer_t *p_eq = NULL;

    if (!p_obj)
       return false;

    if (jequalizer)
    {
        p_eq = Equalizer_getInstance(env, jequalizer);
        if (!p_eq)
            return false;
    }

    return libvlc_media_player_set_equalizer(p_obj->u.p_mp, p_eq) == 0 ? true: false;
}

jboolean
Java_org_videolan_libvlc_MediaPlayer_nativeRecord(JNIEnv *env, jobject thiz,
                                                  jstring jdirectory, jboolean enable)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);
    const char *psz_directory;

    if (!p_obj)
        return false;

    if (jdirectory)
    {
        psz_directory = (*env)->GetStringUTFChars(env, jdirectory, 0);
        if (!psz_directory)
        {
            throw_Exception(env, VLCJNI_EX_ILLEGAL_ARGUMENT, "directory invalid");
            return false;
        }
    }
    else
        psz_directory = NULL;

    libvlc_media_player_record(p_obj->u.p_mp, enable, psz_directory);

    if (psz_directory)
    {
        (*env)->ReleaseStringUTFChars(env, jdirectory, psz_directory);
    }

    return true;
}

jint
Java_org_videolan_libvlc_MediaPlayer_00024Equalizer_nativeGetPresetCount(JNIEnv *env,
                                                                         jobject thiz)
{
    return libvlc_audio_equalizer_get_preset_count();
}

jstring
Java_org_videolan_libvlc_MediaPlayer_00024Equalizer_nativeGetPresetName(JNIEnv *env,
                                                                        jobject thiz,
                                                                        jint index)
{
    const char *psz_name;

    if (index < 0)
    {
        throw_Exception(env, VLCJNI_EX_ILLEGAL_ARGUMENT, "index invalid");
        return NULL;
    }

    psz_name = libvlc_audio_equalizer_get_preset_name(index);

    return psz_name ? vlcNewStringUTF(env, psz_name) : NULL;
}

jint
Java_org_videolan_libvlc_MediaPlayer_00024Equalizer_nativeGetBandCount(JNIEnv *env,
                                                                       jobject thiz)
{
    return libvlc_audio_equalizer_get_band_count();
}

jfloat
Java_org_videolan_libvlc_MediaPlayer_00024Equalizer_nativeGetBandFrequency(JNIEnv *env,
                                                                           jobject thiz,
                                                                           jint index)
{
    if (index < 0)
    {
        throw_Exception(env, VLCJNI_EX_ILLEGAL_ARGUMENT, "index invalid");
        return 0.0;
    }

    return libvlc_audio_equalizer_get_band_frequency(index);
}

void
Java_org_videolan_libvlc_MediaPlayer_00024Equalizer_nativeNew(JNIEnv *env,
                                                              jobject thiz)
{
    libvlc_equalizer_t *p_eq = libvlc_audio_equalizer_new();
    if (!p_eq)
        throw_Exception(env, VLCJNI_EX_OUT_OF_MEMORY, "Equalizer");

    VLCJniObject_setInstance(env, thiz, p_eq);
}

void
Java_org_videolan_libvlc_MediaPlayer_00024Equalizer_nativeNewFromPreset(JNIEnv *env,
                                                                        jobject thiz,
                                                                        jint index)
{
    libvlc_equalizer_t *p_eq = libvlc_audio_equalizer_new_from_preset(index);
    if (!p_eq)
        throw_Exception(env, VLCJNI_EX_OUT_OF_MEMORY, "Equalizer");

    VLCJniObject_setInstance(env, thiz, p_eq);
}

void
Java_org_videolan_libvlc_MediaPlayer_00024Equalizer_nativeRelease(JNIEnv *env,
                                                                  jobject thiz)
{
    libvlc_equalizer_t *p_eq = Equalizer_getInstance(env, thiz);
    if (!p_eq)
        return;

    libvlc_audio_equalizer_release(p_eq);
    VLCJniObject_setInstance(env, thiz, NULL);
}

jfloat
Java_org_videolan_libvlc_MediaPlayer_00024Equalizer_nativeGetPreAmp(JNIEnv *env,
                                                                    jobject thiz)
{
    libvlc_equalizer_t *p_eq = Equalizer_getInstance(env, thiz);
    if (!p_eq)
        return 0.0;

    return libvlc_audio_equalizer_get_preamp(p_eq);
}

jboolean
Java_org_videolan_libvlc_MediaPlayer_00024Equalizer_nativeSetPreAmp(JNIEnv *env,
                                                                    jobject thiz,
                                                                    jfloat preamp)
{
    libvlc_equalizer_t *p_eq = Equalizer_getInstance(env, thiz);
    if (!p_eq)
        return false;

    return libvlc_audio_equalizer_set_preamp(p_eq, preamp) == 0 ? true : false;
}

jfloat
Java_org_videolan_libvlc_MediaPlayer_00024Equalizer_nativeGetAmp(JNIEnv *env,
                                                                 jobject thiz,
                                                                 jint index)
{
    libvlc_equalizer_t *p_eq = Equalizer_getInstance(env, thiz);
    if (!p_eq)
        return 0.0;

    return libvlc_audio_equalizer_get_amp_at_index(p_eq, index);
}

jboolean
Java_org_videolan_libvlc_MediaPlayer_00024Equalizer_nativeSetAmp(JNIEnv *env,
                                                                 jobject thiz,
                                                                 jint index,
                                                                 jfloat amp)
{
    libvlc_equalizer_t *p_eq = Equalizer_getInstance(env, thiz);
    if (!p_eq)
        return false;

    return libvlc_audio_equalizer_set_amp_at_index(p_eq, amp, index) == 0 ? true : false;
}

void
Java_org_videolan_libvlc_MediaPlayer_nativeSetTeletext(JNIEnv *env,
                                                       jobject thiz,
                                                       jint page)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    libvlc_video_set_teletext(p_obj->u.p_mp, page);
}

jint
Java_org_videolan_libvlc_MediaPlayer_nativeGetTeletext(JNIEnv *env,
                                                       jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return 100;

    return libvlc_video_get_teletext(p_obj->u.p_mp);
}

void
Java_org_videolan_libvlc_MediaPlayer_nativeSetTeletextTransparency(JNIEnv *env,
                                                                   jobject thiz,
                                                                   jboolean transparent)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);
    if (!p_obj)
        return;

    libvlc_video_set_teletext_transparency (p_obj->u.p_mp, transparent);
}

jboolean
Java_org_videolan_libvlc_MediaPlayer_nativeGetTeletextTransparency(JNIEnv *env,
                                                                   jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);
    if (!p_obj)
        return false;

    return !!libvlc_video_get_teletext_transparency (p_obj->u.p_mp);
}
