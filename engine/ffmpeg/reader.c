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

#define MEDIA_FORMATS "mov,mp4,m4a,3gp,3g2,mj2,matroska,webm,avi,mpegts,mpeg,flac,ogg,mp3,aac,asf,wav," \
                      "flv,aiff,caf,wv,ac3,eac3,nut,gif"
static const char network_protocols[] = "http,https,tcp,tls";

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

static bool network_url(const char *path)
{
    if (!path) {
        return false;
    }
    const size_t scheme_length = !av_strncasecmp(path, "http://", 7) ? 7
        : !av_strncasecmp(path, "https://", 8) ? 8 : 0;
    if (!scheme_length) {
        return false;
    }
    const char *authority = path + scheme_length;
    const char *end = strpbrk(authority, "/?#");
    if (!end) {
        end = path + strlen(path);
    }
    return end > authority && !memchr(authority, '@', (size_t)(end - authority));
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

static int open_network_input(AVFormatContext *ctx, AVIOContext **io, const char *url,
                              int flags, AVDictionary **options)
{
    if (!network_url(url) || (flags & AVIO_FLAG_WRITE)) {
        return AVERROR(EPERM);
    }
    AVDictionary *local = NULL;
    AVDictionary **opts = options ? options : &local;
    int result = av_dict_set(opts, "protocol_whitelist", network_protocols, 0);
    if (result >= 0) {
        result = av_dict_set(opts, "rw_timeout", "15000000", 0);
    }
    // Resume seekable responses only. Restarting a live stream or retrying
    // normal EOF can replay samples from the wrong timeline.
    if (result >= 0) {
        result = av_dict_set(opts, "reconnect", "1", 0);
    }
    if (result >= 0) {
        result = av_dict_set(opts, "reconnect_on_http_error", "502,503,504", 0);
    }
    if (result >= 0) {
        result = av_dict_set(opts, "reconnect_delay_max", "1", 0);
    }
    if (result >= 0) {
        result = avio_open2(io, url, flags, &ctx->interrupt_callback, opts);
    }
    av_dict_free(&local);
    return result;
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
        track->forced = (stream->disposition & AV_DISPOSITION_FORCED) != 0;
        track->attached_picture = (stream->disposition & AV_DISPOSITION_ATTACHED_PIC) != 0;
        track->decoder_available = avcodec_find_decoder(par->codec_id) != NULL;
        track->bitmap_subtitle = track->kind == KADRIO_SUBTITLE && track->decoder_available
            && (par->codec_id == AV_CODEC_ID_HDMV_PGS_SUBTITLE || par->codec_id == AV_CODEC_ID_DVD_SUBTITLE
                || par->codec_id == AV_CODEC_ID_DVB_SUBTITLE);
        track->color_transfer = par->color_trc == AVCOL_TRC_SMPTE2084 ? KADRIO_COLOR_TRANSFER_PQ
            : par->color_trc == AVCOL_TRC_ARIB_STD_B67 ? KADRIO_COLOR_TRANSFER_HLG
            : par->color_trc == AVCOL_TRC_BT2020_10 || par->color_trc == AVCOL_TRC_BT2020_12
                ? KADRIO_COLOR_TRANSFER_BT2020
                : par->color_trc == AVCOL_TRC_BT709 ? KADRIO_COLOR_TRANSFER_BT709
                : KADRIO_COLOR_TRANSFER_UNKNOWN;
        track->hdr = track->color_transfer == KADRIO_COLOR_TRANSFER_PQ
            || track->color_transfer == KADRIO_COLOR_TRANSFER_HLG;
        if (stream->avg_frame_rate.num > 0 && stream->avg_frame_rate.den > 0)
            track->average_fps = av_q2d(stream->avg_frame_rate);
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

struct kadrio_seek_reader {
    char *path;
    interrupt_context interrupt;
    AVFormatContext *input;
    AVIOContext *io;
    kadrio_media_info info;
};

// Coalesce small demuxer requests on mounted files. Each playback worker
// owns one bounded buffer, so audio and video can seek independently.
static int read_block(void *opaque, uint8_t *buffer, int size)
{
    return avio_read(opaque, buffer, size);
}

static int64_t seek_block(void *opaque, int64_t offset, int whence)
{
    if (whence & AVSEEK_SIZE)
        return avio_size(opaque);
    return avio_seek(opaque, offset, whence & ~AVSEEK_FORCE);
}

static void buffer_playback_file(AVIOContext **file)
{
    const int size = 256 * 1024;
    uint8_t *buffer = av_malloc(size);
    if (!buffer)
        return;
    AVIOContext *io = avio_alloc_context(buffer, size, 0, *file, read_block, NULL, seek_block);
    if (!io) {
        av_free(buffer);
        return;
    }
    *file = io;
}

static void close_file_io(AVIOContext **file)
{
    if (*file && (*file)->read_packet == read_block) {
        AVIOContext *source = (*file)->opaque;
        av_freep(&(*file)->buffer);
        avio_context_free(file);
        *file = source;
    }
    avio_closep(file);
}

static void close_reader(kadrio_seek_reader *reader)
{
    avformat_close_input(&reader->input);
    close_file_io(&reader->io);
}

kadrio_seek_reader *kadrio_seek_reader_create(const char *path)
{
    if (!path)
        return NULL;
    kadrio_seek_reader *reader = av_mallocz(sizeof(*reader));
    if (reader && !(reader->path = av_strdup(path))) {
        av_free(reader);
        return NULL;
    }
    return reader;
}

void kadrio_seek_reader_destroy(kadrio_seek_reader *reader)
{
    if (reader) {
        close_reader(reader);
        av_free(reader->path);
        av_free(reader);
    }
}

static int interrupted(void *opaque)
{
    const interrupt_context *ctx = opaque;
    return ctx->cancelled && ctx->cancelled(ctx->user);
}

typedef struct {
    int index;
    const kadrio_subtitle_callbacks *callbacks;
} subtitle_request;

static int read_bitmaps(AVFormatContext *input, const subtitle_request *request, void *user,
                        int index, int64_t origin)
{
    const AVStream *stream = input->streams[index];
    const AVCodec *codec = avcodec_find_decoder(stream->codecpar->codec_id);
    if (!codec || !request->callbacks->bitmap) {
        return AVERROR_DECODER_NOT_FOUND;
    }
    AVCodecContext *decoder = avcodec_alloc_context3(codec);
    AVPacket *packet = av_packet_alloc();
    int result = AVERROR(ENOMEM);
    if (!decoder || !packet) {
        goto done;
    }
    result = avcodec_parameters_to_context(decoder, stream->codecpar);
    if (result < 0) {
        goto done;
    }
    decoder->pkt_timebase = stream->time_base;
    decoder->max_pixels = KADRIO_MAX_PIXELS;
    result = avcodec_open2(decoder, codec, NULL);
    if (result < 0) {
        goto done;
    }
    while ((result = av_read_frame(input, packet)) >= 0) {
        if (input->interrupt_callback.callback(input->interrupt_callback.opaque)) {
            result = AVERROR_EXIT;
            break;
        }
        if (packet->stream_index == index) {
            AVSubtitle sub = {0};
            int got = 0;
            result = avcodec_decode_subtitle2(decoder, &sub, &got, packet);
            if (result >= 0 && got && (sub.pts != AV_NOPTS_VALUE || packet->pts != AV_NOPTS_VALUE)) {
                int64_t pts = sub.pts != AV_NOPTS_VALUE ? sub.pts
                    : av_rescale_q(packet->pts, stream->time_base, AV_TIME_BASE_Q);
                pts = av_sat_sub64(pts, origin);
                const int64_t start = av_sat_add64(pts, sub.start_display_time * 1000LL);
                int64_t end = INT64_MAX;
                if (sub.end_display_time > sub.start_display_time && sub.end_display_time != UINT32_MAX) {
                    end = av_sat_add64(pts, sub.end_display_time * 1000LL);
                } else if (packet->duration > 0) {
                    end = av_sat_add64(pts, av_rescale_q(packet->duration, stream->time_base, AV_TIME_BASE_Q));
                }
                if (!request->callbacks->bitmap(start, end, NULL, user)) {
                    result = AVERROR_INVALIDDATA;
                }
                for (unsigned i = 0; result >= 0 && i < sub.num_rects; ++i) {
                    const AVSubtitleRect *r = sub.rects[i];
                    if (r->type != SUBTITLE_BITMAP || !r->data[0] || !r->data[1]
                        || r->w <= 0 || r->h <= 0 || (int64_t)r->w * r->h > KADRIO_MAX_PIXELS
                        || r->linesize[0] < r->w || r->nb_colors < 1 || r->nb_colors > 256) {
                        result = AVERROR_INVALIDDATA;
                        break;
                    }
                    const kadrio_subtitle_bitmap rect = {
                        decoder->width, decoder->height, r->x, r->y, r->w, r->h, r->linesize[0],
                        r->data[0], (const uint32_t *)r->data[1], r->nb_colors};
                    if (!request->callbacks->bitmap(start, end, &rect, user)) {
                        result = AVERROR_INVALIDDATA;
                    }
                }
            }
            avsubtitle_free(&sub);
            if (result < 0) {
                break;
            }
        }
        av_packet_unref(packet);
    }
    if (result == AVERROR_EOF) {
        result = input->pb ? input->pb->error : 0;
    }
done:
    av_packet_free(&packet);
    avcodec_free_context(&decoder);
    return result;
}

static int read_cues(AVFormatContext *input, const subtitle_request *request, void *user)
{
    const int index = request->index < 0 ? 0 : request->index;
    if (index >= (int)input->nb_streams || input->streams[index]->codecpar->codec_type != AVMEDIA_TYPE_SUBTITLE) {
        return AVERROR_STREAM_NOT_FOUND;
    }
    const AVStream *stream = input->streams[index];
    const enum AVCodecID codec = stream->codecpar->codec_id;
    const int64_t origin = request->index < 0 || input->start_time == AV_NOPTS_VALUE ? 0 : input->start_time;
    const kadrio_subtitle_callbacks *callbacks = request->callbacks;
    if (codec == AV_CODEC_ID_ASS && callbacks->ass_header
        && !callbacks->ass_header(stream->codecpar->extradata, stream->codecpar->extradata_size, user)) {
        return AVERROR_INVALIDDATA;
    }
    for (unsigned i = 0; i < input->nb_streams; ++i) {
        const AVStream *other = input->streams[i];
        const AVCodecParameters *par = other->codecpar;
        if (codec == AV_CODEC_ID_ASS && callbacks->font && par->codec_type == AVMEDIA_TYPE_ATTACHMENT
            && (par->codec_id == AV_CODEC_ID_TTF || par->codec_id == AV_CODEC_ID_OTF)) {
            const AVDictionaryEntry *file = av_dict_get(other->metadata, "filename", NULL, 0);
            if (file && !callbacks->font(file->value, par->extradata, par->extradata_size, user)) {
                return AVERROR_INVALIDDATA;
            }
        }
        if ((int)i != index) {
            input->streams[i]->discard = AVDISCARD_ALL;
        }
    }
    if (codec == AV_CODEC_ID_HDMV_PGS_SUBTITLE || codec == AV_CODEC_ID_DVD_SUBTITLE
        || codec == AV_CODEC_ID_DVB_SUBTITLE) {
        return read_bitmaps(input, request, user, index, origin);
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
                && !callbacks->text(start, end, text, length, codec == AV_CODEC_ID_ASS, user)) {
                result = AVERROR_INVALIDDATA;
                break;
            }
        }
        av_packet_unref(packet);
    }
    av_packet_free(&packet);
    return result == AVERROR_EOF ? (input->pb ? input->pb->error : 0) : result;
}

static bool read_input(const char *path, kadrio_media_info *info,
                       const kadrio_stream_request *request, kadrio_frame_sink sink,
                       void *user, kadrio_error *error, bool (*cancelled)(void *),
                       const subtitle_request *subtitles, kadrio_seek_reader *reader,
                       kadrio_chapter_sink chapter)
{
    interrupt_context interrupt = {cancelled, user};
    if (interrupted(&interrupt)) {
        if (error) {
            av_strerror(AVERROR_EXIT, error->message, sizeof(error->message));
        }
        return false;
    }
    bool opening_media = false;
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
            || request->channels < 1 || request->channels > 8))))) {
        goto done;
    }
    memset(info, 0, sizeof(*info));
    const bool remote = network_url(path);
    if (reader) {
        // The AVIO callback also retains its opaque pointer across seeks.
        reader->interrupt = interrupt;
        if (reader->input) {
            // Short seeks inside the audio preroll decode from the beginning
            // and therefore need a fresh input at byte zero.
            if (request->start_us > (request->kind == KADRIO_AUDIO ? 200000 : 0)) {
                input = reader->input;
                io = reader->io;
                reader->input = NULL;
                reader->io = NULL;
                *info = reader->info;
                result = 0;
                goto select_track;
            }
            close_reader(reader);
        }
    }
    if (remote) {
        av_strlcpy(info->identity, "network", sizeof(info->identity));
    } else {
        result = file_identity(path, info);
        if (result < 0) {
            goto done;
        }
    }
    const bool external = subtitles && subtitles->index < 0;
    const char *suffix = strrchr(path, '.');
    const int limit_mb = suffix && !av_strcasecmp(suffix, ".sup") ? 128 : 8;
    if (external && info->size_bytes > limit_mb * 1024 * 1024) {
        result = AVERROR(EFBIG);
        goto done;
    }
    input = avformat_alloc_context();
    url = remote ? NULL : av_asprintf("file:%s", path);
    if (!input || (!remote && !url)) {
        result = AVERROR(ENOMEM);
        goto done;
    }
    input->interrupt_callback = (AVIOInterruptCB){interrupted, reader ? &reader->interrupt : &interrupt};
    if (remote) {
        // Manifest demuxers can open child streams while reading the header.
        input->io_open = open_network_input;
    } else {
        input->io_open = reject_nested_input;
        result = avio_open2(&io, url, AVIO_FLAG_READ, &input->interrupt_callback, NULL);
        if (result < 0) {
            goto done;
        }
        if (reader && info->size_bytes >= 1024 * 1024 && (io->seekable & AVIO_SEEKABLE_NORMAL))
            buffer_playback_file(&io);
        input->pb = io;
        input->flags |= AVFMT_FLAG_CUSTOM_IO;
    }
    input->max_streams = KADRIO_MAX_TRACKS;
    result = av_dict_set(&options, "protocol_whitelist", remote ? network_protocols : "file", 0);
    if (result >= 0) {
        const char *media_formats = remote ? MEDIA_FORMATS ",hls,dash" : MEDIA_FORMATS;
        result = av_dict_set(&options, "format_whitelist",
                             external ? "srt,webvtt,ass,sup" : media_formats, 0);
    }
    if (result >= 0) {
        opening_media = !subtitles;
        result = avformat_open_input(&input, remote ? path : NULL, NULL, &options);
    }
    if (result >= 0) {
        result = avformat_find_stream_info(input, NULL);
    }
    if (result >= 0 && !external) {
        result = inspect_tracks(input, info);
        if (result >= 0 && chapter) {
            const int64_t origin = input->start_time == AV_NOPTS_VALUE ? 0 : input->start_time;
            for (unsigned i = 0; i < input->nb_chapters; ++i) {
                const AVChapter *entry = input->chapters[i];
                if (entry->start == AV_NOPTS_VALUE || entry->time_base.den <= 0
                    || entry->time_base.num <= 0)
                    continue;
                int64_t start = av_rescale_q(entry->start, entry->time_base, AV_TIME_BASE_Q);
                start = av_sat_sub64(start, origin);
                if (info->duration_us > 0 && start >= info->duration_us)
                    continue;
                const AVDictionaryEntry *title = av_dict_get(entry->metadata, "title", NULL, 0);
                chapter(start < 0 ? 0 : start, title ? title->value : "", user);
            }
        }
        opening_media = false;
        if (reader && result >= 0)
            reader->info = *info;
    }
    if (result >= 0 && subtitles) {
        int index = subtitles->index;
        if (!external && (index >= info->track_count || (!info->tracks[index].text_subtitle
            && !info->tracks[index].bitmap_subtitle))) {
            result = AVERROR_STREAM_NOT_FOUND;
        } else {
            result = read_cues(input, subtitles, user);
        }
        goto done;
    }
select_track:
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
        if (reader && io && !io->error && (io->seekable & AVIO_SEEKABLE_NORMAL)
            && (result >= 0 || result == AVERROR_EXIT)
            && (av_match_name("mov", input->iformat->name)
                || av_match_name("matroska", input->iformat->name))) {
            reader->input = input;
            reader->io = io;
            input = NULL;
            io = NULL;
        }
    }

done:
    av_dict_free(&options);
    avformat_close_input(&input);
    close_file_io(&io);
    if (reader)
        reader->interrupt = (interrupt_context){0};
    av_free(url);
    if (error) {
        error->message[0] = '\0';
        if (result == AVERROR(ETIMEDOUT)) {
            av_strlcpy(error->message, "Network timeout. Check your connection and try again.",
                       sizeof(error->message));
        } else if (result == AVERROR_DECODER_NOT_FOUND) {
            av_strlcpy(error->message, "No usable audio or video decoder was found for this media.",
                       sizeof(error->message));
        } else if (opening_media && (result == AVERROR_INVALIDDATA || result == AVERROR(EINVAL)
                                    || result == AVERROR_EOF)) {
            av_strlcpy(error->message, "Unsupported format or incomplete media header. "
                       "Check the file or try another format.", sizeof(error->message));
        } else if (result < 0) {
            av_strerror(result, error->message, sizeof(error->message));
        }
    }
    return result >= 0;
}

bool kadrio_read_file(const char *path, kadrio_media_info *info,
                      kadrio_frame_sink sink, void *user, kadrio_error *error)
{
    return read_input(path, info, NULL, sink, user, error, NULL, NULL, NULL, NULL);
}

bool kadrio_inspect_file(const char *path, kadrio_media_info *info,
                         bool (*cancelled)(void *), void *user, kadrio_error *error)
{
    return kadrio_inspect_chapters(path, info, NULL, cancelled, user, error);
}

bool kadrio_inspect_chapters(const char *path, kadrio_media_info *info,
                             kadrio_chapter_sink chapter, bool (*cancelled)(void *),
                             void *user, kadrio_error *error)
{
    return read_input(path, info, NULL, NULL, user, error, cancelled, NULL, NULL, chapter);
}

bool kadrio_read_stream(const char *path, const kadrio_stream_request *request,
                        kadrio_frame_sink sink, void *user, kadrio_error *error)
{
    kadrio_media_info info;
    return read_input(path, request ? &info : NULL, request, sink, user, error,
                      request ? request->cancelled : NULL, NULL, NULL, NULL);
}

bool kadrio_seek_reader_read(kadrio_seek_reader *reader, const kadrio_stream_request *request,
                             kadrio_frame_sink sink, void *user, kadrio_error *error)
{
    if (!reader || !request)
        return false;
    kadrio_media_info info;
    return read_input(reader->path, &info, request, sink, user, error,
                      request->cancelled, NULL, reader, NULL);
}

bool kadrio_read_subtitles(const char *path, int stream_index, kadrio_subtitle_sink sink,
                           bool (*cancelled)(void *), void *user, kadrio_error *error)
{
    const kadrio_subtitle_callbacks callbacks = {.text = sink};
    return kadrio_read_subtitle_track(path, stream_index, &callbacks, cancelled, user, error);
}

bool kadrio_read_subtitle_track(const char *path, int stream_index,
                                const kadrio_subtitle_callbacks *callbacks,
                                bool (*cancelled)(void *), void *user, kadrio_error *error)
{
    kadrio_media_info info;
    subtitle_request request = {stream_index, callbacks};
    return read_input(path, callbacks && callbacks->text && stream_index >= -1 ? &info : NULL, NULL, NULL,
                      user, error, cancelled, &request, NULL, NULL);
}
