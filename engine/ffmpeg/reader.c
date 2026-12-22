#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#else
#define _POSIX_C_SOURCE 200809L
#endif
#define _FILE_OFFSET_BITS 64
#include "reader_internal.h"

#include <libavcodec/avcodec.h>
#include <libavutil/avstring.h>
#include <libavutil/error.h>

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <windows.h>
#endif

static int file_identity(const char *path, kadrio_media_info *info)
{
    if (!path || !*path || !strncmp(path, "//", 2) || !strncmp(path, "\\\\", 2)) {
        return AVERROR(EINVAL);
    }
#ifdef _WIN32
    int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, NULL, 0);
    if (!count) {
        return AVERROR(EINVAL);
    }
    wchar_t *wide = av_malloc_array(count, sizeof(*wide));
    if (!wide) {
        return AVERROR(ENOMEM);
    }
    struct _stat64 st;
    int result = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, count)
        ? _wstat64(wide, &st) : -1;
    HANDLE file = CreateFileW(wide, FILE_READ_ATTRIBUTES,
                              FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    av_free(wide);
    if (file == INVALID_HANDLE_VALUE) {
        return AVERROR(EINVAL);
    }
    BY_HANDLE_FILE_INFORMATION id;
    BOOL ok = GetFileInformationByHandle(file, &id);
    CloseHandle(file);
    if (!ok) {
        return AVERROR(EIO);
    }
    snprintf(info->identity, sizeof(info->identity), "%lx:%lx:%lx:%lx:%lx",
             id.dwVolumeSerialNumber, id.nFileIndexHigh, id.nFileIndexLow,
             id.ftLastWriteTime.dwHighDateTime, id.ftLastWriteTime.dwLowDateTime);
    if (result != 0 || (st.st_mode & _S_IFMT) != _S_IFREG) {
        return AVERROR(EINVAL);
    }
#else
    struct stat st;
    if (stat(path, &st) < 0) {
        return AVERROR(errno);
    }
#ifdef __APPLE__
    const long ns = st.st_mtimespec.tv_nsec;
#else
    const long ns = st.st_mtim.tv_nsec;
#endif
    snprintf(info->identity, sizeof(info->identity), "%llu:%llu:%ld",
             (unsigned long long)st.st_dev, (unsigned long long)st.st_ino, ns);
    if (!S_ISREG(st.st_mode)) {
        return AVERROR(EINVAL);
    }
#endif
    info->size_bytes = st.st_size;
    info->modified_seconds = st.st_mtime;
    return 0;
}

// Only the caller-supplied file may be read, even if a demuxer requests a
// second local resource (for instance, a reference movie or a playlist).
static int reject_nested_input(AVFormatContext *ctx, AVIOContext **io, const char *url,
                               int flags, AVDictionary **options)
{
    (void)ctx;
    (void)io;
    (void)url;
    (void)flags;
    (void)options;
    return AVERROR(EPERM);
}

static int inspect_tracks(AVFormatContext *input, kadrio_media_info *info)
{
    info->duration_us = input->duration == AV_NOPTS_VALUE ? KADRIO_TIME_UNKNOWN : input->duration;
    info->audio_index = -1;
    info->video_index = -1;
    av_strlcpy(info->container, input->iformat->name, sizeof(info->container));
    if (input->nb_streams > KADRIO_MAX_TRACKS) {
        return AVERROR_INVALIDDATA;
    }
    info->track_count = (int)input->nb_streams;
    for (int i = 0; i < info->track_count; ++i) {
        AVStream *stream = input->streams[i];
        const AVCodecParameters *par = stream->codecpar;
        kadrio_track *track = &info->tracks[i];
        track->index = i;
        track->end_us = KADRIO_TIME_UNKNOWN;
        if (stream->duration > 0 && stream->start_time != AV_NOPTS_VALUE) {
            int64_t end = av_sat_add64(stream->start_time, stream->duration);
            int64_t origin = input->start_time == AV_NOPTS_VALUE ? 0 : input->start_time;
            track->end_us = av_sat_sub64(av_rescale_q(end, stream->time_base, AV_TIME_BASE_Q), origin);
        }
        track->kind = par->codec_type == AVMEDIA_TYPE_VIDEO ? KADRIO_VIDEO
            : par->codec_type == AVMEDIA_TYPE_AUDIO ? KADRIO_AUDIO
            : par->codec_type == AVMEDIA_TYPE_SUBTITLE ? KADRIO_SUBTITLE : KADRIO_OTHER;
        track->text_subtitle = track->kind == KADRIO_SUBTITLE
            && (par->codec_id == AV_CODEC_ID_SUBRIP || par->codec_id == AV_CODEC_ID_WEBVTT
                || par->codec_id == AV_CODEC_ID_ASS || par->codec_id == AV_CODEC_ID_MOV_TEXT);
        track->is_default = (stream->disposition & AV_DISPOSITION_DEFAULT) != 0;
        track->attached_picture = (stream->disposition & AV_DISPOSITION_ATTACHED_PIC) != 0;
        track->decoder_available = avcodec_find_decoder(par->codec_id) != NULL;
        track->hdr = par->color_trc == AVCOL_TRC_SMPTE2084 || par->color_trc == AVCOL_TRC_ARIB_STD_B67;
        track->width = par->width;
        track->height = par->height;
        track->channels = par->ch_layout.nb_channels;
        track->sample_rate = par->sample_rate;
        av_strlcpy(track->codec, avcodec_get_name(par->codec_id), sizeof(track->codec));
        const AVDictionaryEntry *language = av_dict_get(stream->metadata, "language", NULL, 0);
        if (language) {
            av_strlcpy(track->language, language->value, sizeof(track->language));
        }
        if (!track->decoder_available || track->attached_picture || track->kind == KADRIO_OTHER
            || track->kind == KADRIO_SUBTITLE) {
            continue;
        }
        if (track->kind == KADRIO_VIDEO && (par->width <= 0 || par->height <= 0
            || (int64_t)par->width * par->height > KADRIO_MAX_PIXELS)) {
            continue;
        }
        int *selected = track->kind == KADRIO_VIDEO ? &info->video_index : &info->audio_index;
        if (*selected < 0 || (track->is_default && !info->tracks[*selected].is_default)) {
            *selected = i;
        }
    }
    return info->video_index < 0 && info->audio_index < 0 ? AVERROR_DECODER_NOT_FOUND : 0;
}

typedef struct {
    bool (*cancelled)(void *);
    void *user;
} interrupt_context;

static int interrupted(void *opaque)
{
    const interrupt_context *ctx = opaque;
    return ctx->cancelled && ctx->cancelled(ctx->user);
}

typedef struct {
    int index;
    kadrio_subtitle_sink sink;
} subtitle_request;

static int read_cues(AVFormatContext *input, const subtitle_request *request, void *user)
{
    const int index = request->index < 0 ? 0 : request->index;
    if (index >= (int)input->nb_streams || input->streams[index]->codecpar->codec_type != AVMEDIA_TYPE_SUBTITLE) {
        return AVERROR_STREAM_NOT_FOUND;
    }
    const AVStream *stream = input->streams[index];
    const enum AVCodecID codec = stream->codecpar->codec_id;
    const int64_t origin = request->index < 0 || input->start_time == AV_NOPTS_VALUE ? 0 : input->start_time;
    for (unsigned i = 0; i < input->nb_streams; ++i) {
        if ((int)i != index) {
            input->streams[i]->discard = AVDISCARD_ALL;
        }
    }
    AVPacket *packet = av_packet_alloc();
    if (!packet) {
        return AVERROR(ENOMEM);
    }
    int result;
    while ((result = av_read_frame(input, packet)) >= 0) {
        if (input->interrupt_callback.callback(input->interrupt_callback.opaque)) {
            result = AVERROR_EXIT;
            break;
        }
        if (packet->stream_index == index && packet->pts != AV_NOPTS_VALUE && packet->duration > 0) {
            const char *text = (const char *)packet->data;
            int length = packet->size;
            if (codec == AV_CODEC_ID_MOV_TEXT) {
                // tx3g prefixes the text with its byte count, followed by optional style boxes.
                int count = length >= 2 ? packet->data[0] * 256 + packet->data[1] : 0;
                length = count <= length - 2 ? count : 0;
                if (length) {
                    text += 2;
                }
            }
            int64_t start = av_sat_sub64(av_rescale_q(packet->pts, stream->time_base, AV_TIME_BASE_Q), origin);
            int64_t end = av_sat_add64(start, av_rescale_q(packet->duration, stream->time_base, AV_TIME_BASE_Q));
            if (length > 0 && end > 0 && end > start
                && !request->sink(start, end, text, length, codec == AV_CODEC_ID_ASS, user)) {
                result = AVERROR_INVALIDDATA;
                break;
            }
        }
        av_packet_unref(packet);
    }
    av_packet_free(&packet);
    return result == AVERROR_EOF ? input->pb->error : result;
}

static bool read_input(const char *path, kadrio_media_info *info,
                       const kadrio_stream_request *request, kadrio_frame_sink sink,
                       void *user, kadrio_error *error, bool (*cancelled)(void *),
                       const subtitle_request *subtitles)
{
    interrupt_context interrupt = {cancelled, user};
    if (interrupted(&interrupt)) {
        if (error) {
            av_strerror(AVERROR_EXIT, error->message, sizeof(error->message));
        }
        return false;
    }
    AVFormatContext *input = NULL;
    AVIOContext *io = NULL;
    AVDictionary *options = NULL;
    char *url = NULL;
    int result = AVERROR(EINVAL);
    if (!info || (request && (request->start_us < 0 || !sink
        || (request->kind != KADRIO_VIDEO && request->kind != KADRIO_AUDIO)
        || (request->kind == KADRIO_AUDIO && (request->sample_rate < 8000
            || request->sample_rate > 384000
            || (request->pcm_format != KADRIO_PCM_S16 && request->pcm_format != KADRIO_PCM_F32)
            || request->channels < 1 || request->channels > 2))))) {
        goto done;
    }
    memset(info, 0, sizeof(*info));
    result = file_identity(path, info);
    if (result < 0) {
        goto done;
    }
    const bool external = subtitles && subtitles->index < 0;
    if (external && info->size_bytes > 8 * 1024 * 1024) {
        result = AVERROR(EFBIG);
        goto done;
    }
    input = avformat_alloc_context();
    url = av_asprintf("file:%s", path);
    if (!input || !url) {
        result = AVERROR(ENOMEM);
        goto done;
    }
    input->interrupt_callback = (AVIOInterruptCB){interrupted, &interrupt};
    result = avio_open2(&io, url, AVIO_FLAG_READ, &input->interrupt_callback, NULL);
    if (result < 0) {
        goto done;
    }
    input->pb = io;
    input->flags |= AVFMT_FLAG_CUSTOM_IO;
    input->io_open = reject_nested_input;
    input->max_streams = KADRIO_MAX_TRACKS;
    result = av_dict_set(&options, "protocol_whitelist", "file", 0);
    if (result >= 0) {
        result = av_dict_set(&options, "format_whitelist",
                             external ? "srt,webvtt,ass" : "mov,mp4,m4a,3gp,3g2,mj2,matroska,webm,mp3,wav", 0);
    }
    if (result >= 0) {
        result = avformat_open_input(&input, NULL, NULL, &options);
    }
    if (result >= 0) {
        result = avformat_find_stream_info(input, NULL);
    }
    if (result >= 0 && !external) {
        result = inspect_tracks(input, info);
    }
    if (result >= 0 && subtitles) {
        int index = subtitles->index;
        if (!external && (index >= info->track_count || !info->tracks[index].text_subtitle)) {
            result = AVERROR_STREAM_NOT_FOUND;
        } else {
            result = read_cues(input, subtitles, user);
        }
        goto done;
    }
    if (result >= 0 && request && request->select_stream) {
        int index = request->stream_index;
        if (index < 0 || index >= info->track_count
            || info->tracks[index].kind != request->kind || info->tracks[index].attached_picture) {
            result = AVERROR_STREAM_NOT_FOUND;
        } else if (!info->tracks[index].decoder_available) {
            result = AVERROR_DECODER_NOT_FOUND;
        } else if (request->kind == KADRIO_AUDIO) {
            info->audio_index = index;
        } else {
            const kadrio_track *track = &info->tracks[index];
            if (track->width <= 0 || track->height <= 0
                || (int64_t)track->width * track->height > KADRIO_MAX_PIXELS) {
                result = AVERROR_INVALIDDATA;
            } else {
                info->video_index = index;
            }
        }
    }
    if (result >= 0 && sink) {
        result = kadrio_decode_streams(input, info, request, sink, user);
    }

done:
    av_dict_free(&options);
    avformat_close_input(&input);
    avio_closep(&io);
    av_free(url);
    if (error) {
        error->message[0] = '\0';
        if (result < 0) {
            av_strerror(result, error->message, sizeof(error->message));
        }
    }
    return result >= 0;
}

bool kadrio_read_file(const char *path, kadrio_media_info *info,
                      kadrio_frame_sink sink, void *user, kadrio_error *error)
{
    return read_input(path, info, NULL, sink, user, error, NULL, NULL);
}

bool kadrio_inspect_file(const char *path, kadrio_media_info *info,
                         bool (*cancelled)(void *), void *user, kadrio_error *error)
{
    return read_input(path, info, NULL, NULL, user, error, cancelled, NULL);
}

bool kadrio_read_stream(const char *path, const kadrio_stream_request *request,
                        kadrio_frame_sink sink, void *user, kadrio_error *error)
{
    kadrio_media_info info;
    return read_input(path, request ? &info : NULL, request, sink, user, error,
                      request ? request->cancelled : NULL, NULL);
}

bool kadrio_read_subtitles(const char *path, int stream_index, kadrio_subtitle_sink sink,
                           bool (*cancelled)(void *), void *user, kadrio_error *error)
{
    kadrio_media_info info;
    subtitle_request request = {stream_index, sink};
    return read_input(path, sink && stream_index >= -1 ? &info : NULL, NULL, NULL,
                      user, error, cancelled, &request);
}
