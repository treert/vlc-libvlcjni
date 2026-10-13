/*****************************************************************************
 * libvlcjni-parser.c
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

#include <stdlib.h>

#include "libvlcjni-vlcobject.h"

#define THREAD_NAME "jni-parser"
JNIEnv *jni_get_env(const char *name);

struct parser_task
{
    libvlc_parser_task *task;
    jobject jtask;
};

static void
parser_task_call(struct parser_task *p_ctx, jmethodID method, jobject jarg,
                 jint iarg, bool b_iarg)
{
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (!env)
        return;

    /* p_ctx can be freed by the Java side as soon as the method is called */
    jobject jtask = (*env)->NewLocalRef(env, p_ctx->jtask);
    if (!jtask)
        return;

    if (b_iarg)
        (*env)->CallVoidMethod(env, jtask, method, iarg);
    else
        (*env)->CallVoidMethod(env, jtask, method, jarg);

    if ((*env)->ExceptionCheck(env))
        (*env)->ExceptionClear(env);
    (*env)->DeleteLocalRef(env, jtask);
}

static void
on_parsed(void *opaque, libvlc_parser_task *task, libvlc_parser_status_t status)
{
    (void) task;
    parser_task_call(opaque, fields.Parser_Task_onParsedFromNative, NULL,
                     status, true);
}

static void
on_attachments_added(void *opaque, libvlc_parser_task *task,
                     libvlc_picture_list_t *list)
{
    (void) task;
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

    parser_task_call(opaque, fields.Parser_Task_onAttachmentsAddedFromNative,
                     jpictures, 0, false);
    (*env)->DeleteLocalRef(env, jpictures);
}

static void
on_thumbnail_ended(void *opaque, libvlc_parser_task *task,
                   libvlc_picture_t *picture)
{
    (void) task;
    JNIEnv *env = jni_get_env(THREAD_NAME);
    if (!env)
        return;

    jobject jpicture = picture ? picture_to_jobject(env, picture) : NULL;
    if ((*env)->ExceptionCheck(env))
        (*env)->ExceptionClear(env);

    parser_task_call(opaque, fields.Parser_Task_onThumbnailEndedFromNative,
                     jpicture, 0, false);
    if (jpicture)
        (*env)->DeleteLocalRef(env, jpicture);
}

void
Java_org_videolan_libvlc_Parser_nativeNew(JNIEnv *env, jobject thiz,
                                          jobject libVlc, jint maxParserThreads,
                                          jint maxThumbnailerThreads,
                                          jlong timeout)
{
    vlcjni_object *p_obj = VLCJniObject_newFromJavaLibVlc(env, thiz, libVlc);
    if (!p_obj)
        return;

    const struct libvlc_parser_cfg cfg = {
        .version = 0,
        .max_parser_threads = maxParserThreads,
        .max_thumbnailer_threads = maxThumbnailerThreads,
        .timeout = timeout,
    };

    p_obj->u.p_parser = libvlc_parser_new(p_obj->p_libvlc, &cfg);
    if (!p_obj->u.p_parser)
    {
        VLCJniObject_release(env, thiz, p_obj);
        throw_Exception(env, VLCJNI_EX_ILLEGAL_STATE,
                        "can't create Parser instance");
    }
}

void
Java_org_videolan_libvlc_Parser_nativeRelease(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);

    if (!p_obj)
        return;

    libvlc_parser_destroy(p_obj->u.p_parser);

    VLCJniObject_release(env, thiz, p_obj);
}

static struct parser_task *
parser_task_new(JNIEnv *env, jobject jtask)
{
    struct parser_task *p_ctx = malloc(sizeof(*p_ctx));
    if (!p_ctx)
    {
        throw_Exception(env, VLCJNI_EX_OUT_OF_MEMORY, "Parser.Task");
        return NULL;
    }

    p_ctx->task = NULL;
    p_ctx->jtask = (*env)->NewGlobalRef(env, jtask);
    if (!p_ctx->jtask)
    {
        free(p_ctx);
        throw_Exception(env, VLCJNI_EX_OUT_OF_MEMORY, "Parser.Task");
        return NULL;
    }
    return p_ctx;
}

static jlong
parser_task_init(JNIEnv *env, struct parser_task *p_ctx,
                 libvlc_parser_task *task)
{
    if (!task)
    {
        (*env)->DeleteGlobalRef(env, p_ctx->jtask);
        free(p_ctx);
        return 0;
    }
    p_ctx->task = task;
    return (jlong)(intptr_t) p_ctx;
}

jlong
Java_org_videolan_libvlc_Parser_nativeNewParseTask(JNIEnv *env, jobject thiz,
                                                   jobject jtask, jobject jmedia,
                                                   jint flags)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);
    if (!p_obj)
        return 0;

    vlcjni_object *p_m_obj = VLCJniObject_getInstance(env, jmedia);
    if (!p_m_obj)
        return 0;

    struct parser_task *p_ctx = parser_task_new(env, jtask);
    if (!p_ctx)
        return 0;

    static const struct libvlc_parser_cbs cbs = {
        .version = 0,
        .on_parsed = on_parsed,
        .on_attachments_added = on_attachments_added,
    };

    const libvlc_parser_request_t req = {
        .version = 0,
        .media = p_m_obj->u.p_m,
        .parse_flags = flags,
    };

    return parser_task_init(env, p_ctx,
        libvlc_parser_task_new_parse(p_obj->u.p_parser, &req, &cbs, p_ctx));
}

jlong
Java_org_videolan_libvlc_Parser_nativeNewThumbnailTask(JNIEnv *env,
    jobject thiz, jobject jtask, jobject jmedia, jint width, jint height,
    jboolean crop, jint pictureType, jint seekType, jlong seekTime,
    jdouble seekPosition, jint seekSpeed, jboolean hwDecoding)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);
    if (!p_obj)
        return 0;

    vlcjni_object *p_m_obj = VLCJniObject_getInstance(env, jmedia);
    if (!p_m_obj)
        return 0;

    struct parser_task *p_ctx = parser_task_new(env, jtask);
    if (!p_ctx)
        return 0;

    static const struct libvlc_thumbnailer_cbs cbs = {
        .version = 0,
        .on_ended = on_thumbnail_ended,
    };

    libvlc_thumbnailer_request_t req = {
        .version = 0,
        .media = p_m_obj->u.p_m,
        .width = width,
        .height = height,
        .crop = crop,
        .type = pictureType,
        .seek = {
            .type = seekType,
            .speed = seekSpeed,
        },
        .hw_dec = hwDecoding,
    };
    if (seekType == libvlc_thumbnailer_seek_pos)
        req.seek.value.pos = seekPosition;
    else
        req.seek.value.time = seekTime;

    return parser_task_init(env, p_ctx,
        libvlc_parser_task_new_thumbnail(p_obj->u.p_parser, &req, &cbs, p_ctx));
}

jboolean
Java_org_videolan_libvlc_Parser_nativeSubmit(JNIEnv *env, jobject thiz,
                                             jlong task)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);
    if (!p_obj)
        return false;

    struct parser_task *p_ctx = (struct parser_task *)(intptr_t) task;
    return libvlc_parser_submit(p_obj->u.p_parser, p_ctx->task) == 0;
}

jboolean
Java_org_videolan_libvlc_Parser_nativeCancel(JNIEnv *env, jobject thiz,
                                             jlong task)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);
    if (!p_obj)
        return false;

    struct parser_task *p_ctx = (struct parser_task *)(intptr_t) task;
    return libvlc_parser_cancel_request(p_obj->u.p_parser, p_ctx->task) > 0;
}

jint
Java_org_videolan_libvlc_Parser_nativeCancelAll(JNIEnv *env, jobject thiz)
{
    vlcjni_object *p_obj = VLCJniObject_getInstance(env, thiz);
    if (!p_obj)
        return 0;

    return libvlc_parser_cancel_request(p_obj->u.p_parser, NULL);
}

void
Java_org_videolan_libvlc_Parser_nativeReleaseTask(JNIEnv *env, jclass clazz,
                                                  jlong task)
{
    struct parser_task *p_ctx = (struct parser_task *)(intptr_t) task;

    libvlc_parser_task_release(p_ctx->task);
    (*env)->DeleteGlobalRef(env, p_ctx->jtask);
    free(p_ctx);
}
