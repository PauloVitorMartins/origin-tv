/* A replaceable library. FFmpeg has no network or file protocols. The caller owns all input and the RGB output. */
#include "core/seekpreview.h"
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/intreadwrite.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define EXPORT __declspec(dllexport)
#else
#define EXPORT __attribute__((visibility("default")))
#endif

/* Why the last call on this thread gave nothing, for the app's log (no address, no file name) */
static _Thread_local char why[112];
#define WHY(...) snprintf(why, sizeof why, __VA_ARGS__)

typedef struct {
  SpRead read;
  void *ctx;
  int64_t pos, size;
} Input;

static int read_bytes(void *opaque, uint8_t *dst, int len) {
  Input *in = opaque;
  if (in->size >= 0 && in->pos >= in->size)
    return AVERROR_EOF;
  int n = in->read(in->ctx, in->pos, dst, len, &in->size);
  if (n <= 0 || n > len || in->size < n || in->pos > in->size - n)
    return AVERROR_EXIT;
  in->pos += n;
  return n;
}
static int64_t seek_bytes(void *opaque, int64_t offset, int mode) {
  Input *in = opaque;
  mode &= ~AVSEEK_FORCE;
  if (mode == AVSEEK_SIZE)
    return in->size;
  if (mode != SEEK_SET || offset < 0 || offset > in->size)
    return AVERROR(EINVAL);
  return in->pos = offset;
}

static unsigned char clamp8(int x) {
  return x < 0 ? 0 : x > 255 ? 255 : x;
}
static int sample(const AVFrame *f, int p, int x, int y, int ten) {
  const uint8_t *row = f->data[p] + (ptrdiff_t)y * f->linesize[p];
  return ten ? AV_RL16(row + 2 * x) >> 2 : row[x];
}
/* Read only the pixels needed for a small, letterboxed thumbnail. */
static int scale_frame(const AVFrame *f, unsigned char *rgb) {
  int ten = f->format == AV_PIX_FMT_YUV420P10LE;
  if ((!ten && f->format != AV_PIX_FMT_YUV420P && f->format != AV_PIX_FMT_YUVJ420P) || f->width <= 0 ||
      f->height <= 0 || f->width > 4096 || f->height > 4096) {
    WHY("picture not supported: pixel format %d, %dx%d", f->format, f->width, f->height);
    return 0;
  }
  double scale = fmin((double)SP_WIDTH / f->width, (double)SP_HEIGHT / f->height);
  int w = (int)(f->width * scale + .5), h = (int)(f->height * scale + .5);
  if (!w || !h)
    return 0;
  memset(rgb, 0, SP_BYTES);
  for (int y = 0; y < h; ++y) {
    unsigned char *p = rgb + 3 * ((y + (SP_HEIGHT - h) / 2) * SP_WIDTH + (SP_WIDTH - w) / 2);
    for (int x = 0; x < w; ++x) {
      int sx = x * f->width / w, sy = y * f->height / h;
      int l = 298 * (sample(f, 0, sx, sy, ten) - 16) + 128;
      int u = sample(f, 1, sx / 2, sy / 2, ten) - 128, v = sample(f, 2, sx / 2, sy / 2, ten) - 128;
      *p++ = clamp8((l + 459 * v) >> 8);
      *p++ = clamp8((l - 55 * u - 136 * v) >> 8);
      *p++ = clamp8((l + 541 * u) >> 8);
    }
  }
  return 1;
}

/* A film whose container and index are read: a picture then takes a read or two of its key frame, not the whole head
   again. The decoder is made for each picture and freed after it, as it holds the most memory by far. */
struct SpFile {
  Input in;
  AVFormatContext *fmt;
  int vi;
};

/* Every picture of one decoder in the same memory. Only one key frame is decoded, but an HEVC one that is not an IDR
   (x265's usual ones) names the pictures before it, and FFmpeg makes a grey stand-in for each: four or five times the
   memory of a 4K picture, for pictures nothing reads. They are filled before the key frame is drawn over them. */
static int one_picture(AVCodecContext *dec, AVFrame *f, int flags) {
  AVFrame *kept = dec->opaque;
  if (!kept->buf[0]) {
    int rc = avcodec_default_get_buffer2(dec, f, flags);
    return rc < 0 ? rc : av_frame_ref(kept, f);
  }
  if (kept->format != f->format || kept->width != f->width || kept->height != f->height)
    return avcodec_default_get_buffer2(dec, f, flags);
  for (int i = 0; i < AV_NUM_DATA_POINTERS; i++) {
    if (kept->buf[i] && !(f->buf[i] = av_buffer_ref(kept->buf[i])))
      return AVERROR(ENOMEM); /* (the caller lets go of what it has) */
    f->data[i] = kept->data[i];
    f->linesize[i] = kept->linesize[i];
  }
  f->extended_data = f->data;
  return 0;
}

EXPORT void sp_close_v2(SpFile *s) {
  if (!s)
    return;
  AVIOContext *io = s->fmt ? s->fmt->pb : NULL;
  avformat_close_input(&s->fmt);
  if (io)
    av_freep(&io->buffer);
  avio_context_free(&io);
  av_free(s);
}
EXPORT SpFile *sp_open_v2(SpRead read, void *ctx) {
  why[0] = 0;
  /* The plugin links its own hidden FFmpeg. Bound individual allocations from container metadata. */
  av_max_alloc(24 * 1024 * 1024);
  av_log_set_level(AV_LOG_QUIET);
  int len = 128 * 1024;
  SpFile *f = av_mallocz(sizeof *f);
  unsigned char *buf = f ? av_malloc(len) : NULL;
  AVIOContext *io = NULL;
  AVFormatContext *fmt = NULL;
  if (f) {
    f->in = (Input){ read, ctx, 0, -1 };
    f->vi = -1;
  }
  if (!buf || !(io = avio_alloc_context(buf, len, 0, &f->in, read_bytes, NULL, seek_bytes)) ||
      !(fmt = avformat_alloc_context())) {
    WHY("no memory for the reader");
    if (io)
      av_freep(&io->buffer);
    else
      av_free(buf);
    avio_context_free(&io);
    av_free(f);
    return NULL;
  }
  fmt->pb = io;
  fmt->flags |= AVFMT_FLAG_CUSTOM_IO;
  fmt->max_streams = 64;
  fmt->max_index_size = 2 << 20;
  fmt->format_probesize = len;
  int rc = avformat_open_input(&fmt, NULL, NULL, NULL);
  if (rc < 0) { /* (fmt is freed, io is not) */
    WHY("container not opened (error %d): not a file this reader knows, or its head could not be read", rc);
    av_freep(&io->buffer);
    avio_context_free(&io);
    av_free(f);
    return NULL;
  }
  f->fmt = fmt;
  for (unsigned i = 0; i < fmt->nb_streams && f->vi < 0; i++) {
    AVStream *s = fmt->streams[i];
    if (s->codecpar->codec_type == AVMEDIA_TYPE_VIDEO && !(s->disposition & AV_DISPOSITION_ATTACHED_PIC))
      f->vi = (int)i;
  }
  if (f->vi < 0) {
    WHY("no video stream in %s", fmt->iformat ? fmt->iformat->name : "the container");
    goto bad;
  }
  const AVCodecParameters *par = fmt->streams[f->vi]->codecpar;
  if ((par->codec_id != AV_CODEC_ID_H264 && par->codec_id != AV_CODEC_ID_HEVC) || par->width <= 0 || par->height <= 0 ||
      (int64_t)par->width * par->height > 4096 * 2160) {
    WHY("video not supported: %s profile %d level %d, %dx%d in %s (H.264 and HEVC up to 4096x2160 only)",
        avcodec_get_name(par->codec_id), par->profile, par->level, par->width, par->height,
        fmt->iformat ? fmt->iformat->name : "?");
    goto bad;
  }
  /* (Matroska reads its index at the first seek) */
  if (av_seek_frame(fmt, f->vi, 0, AVSEEK_FLAG_BACKWARD) < 0) {
    WHY("no index for %s in the bytes read (%s)", avcodec_get_name(par->codec_id), fmt->iformat->name);
    goto bad;
  }
  return f;
bad:
  sp_close_v2(f);
  return NULL;
}
/* The memory one picture of this film takes at its most, in MB (measured: docs/building.md): the picture, what the
   decoder keeps beside it, and the compressed key frame */
EXPORT int sp_need_v2(const SpFile *f) {
  const AVCodecParameters *par = f->fmt->streams[f->vi]->codecpar;
  double px = (double)par->width * par->height;
  int hevc = par->codec_id == AV_CODEC_ID_HEVC, deep = hevc && par->profile != AV_PROFILE_HEVC_MAIN;
  return (int)((px * (deep ? 3 : 1.5) + (hevc ? px * 4.2 : px)) / (1 << 20)) + 8;
}
EXPORT int sp_frame_v2(SpFile *f, double seconds, unsigned char *rgb) {
  why[0] = 0;
  if (!isfinite(seconds) || seconds < 0 || seconds > 86400) {
    WHY("time out of range");
    return 0;
  }
  int ok = 0;
  AVStream *s = f->fmt->streams[f->vi];
  const AVCodecParameters *par = s->codecpar;
  const AVCodec *codec = avcodec_find_decoder(par->codec_id);
  AVCodecContext *dec = NULL;
  AVFrame *frame = av_frame_alloc(), *kept = av_frame_alloc();
  AVPacket *pkt = av_packet_alloc();
  if (!frame || !kept || !pkt) {
    WHY("no memory for the decoder");
    goto done;
  }
  if (!codec || !(dec = avcodec_alloc_context3(codec)) || avcodec_parameters_to_context(dec, par) < 0) {
    WHY("no decoder for %s", avcodec_get_name(par->codec_id));
    goto done;
  }
  dec->max_pixels = 4096 * 2304;
  dec->thread_count = 1;
  dec->skip_frame = AVDISCARD_NONKEY;
  dec->skip_loop_filter = AVDISCARD_ALL;
  dec->opaque = kept;
  dec->get_buffer2 = one_picture;
  if (avcodec_open2(dec, codec, NULL) < 0) {
    WHY("decoder for %s profile %d level %d would not open", avcodec_get_name(par->codec_id), par->profile,
        par->level);
    goto done;
  }
  f->fmt->pb->eof_reached = f->fmt->pb->error = 0; /* (a read that was given up is not the end of the file) */
  int64_t ts = av_rescale_q((int64_t)(seconds * 1000), (AVRational){ 1, 1000 }, s->time_base);
  if (av_seek_frame(f->fmt, f->vi, ts, AVSEEK_FLAG_BACKWARD) < 0) {
    WHY("seek failed: no index for %s in the bytes read (%s)", avcodec_get_name(par->codec_id), f->fmt->iformat->name);
    goto done;
  }
  WHY("no key frame found in 128 packets after the seek");
  for (int i = 0; i < 128 && av_read_frame(f->fmt, pkt) >= 0; i++) {
    if (pkt->stream_index == f->vi && (pkt->flags & AV_PKT_FLAG_KEY)) {
      if (pkt->pts == AV_NOPTS_VALUE || fabs(pkt->pts * av_q2d(s->time_base) - seconds) > 15) {
        WHY("nearest key frame is not within 15 s of the target");
        break;
      }
      WHY("%s key frame did not decode (profile %d level %d)", avcodec_get_name(par->codec_id), par->profile,
          par->level);
      if (avcodec_send_packet(dec, pkt) >= 0) {
        avcodec_send_packet(dec, NULL);
        if (avcodec_receive_frame(dec, frame) >= 0) {
          why[0] = 0;
          ok = scale_frame(frame, rgb);
        }
      }
      break;
    }
    av_packet_unref(pkt);
  }
done:
  av_packet_free(&pkt);
  av_frame_free(&frame);
  avcodec_free_context(&dec);
  av_frame_free(&kept);
  return ok;
}

/* The reason for the last empty answer on this thread ("" after a good one) */
EXPORT const char *sp_why_v2(void) {
  return why;
}

/* ---- CUSTOM_FORK: Audio-Only Container Open + Voice Activity Detection (ffsubsync in C) ----
   Opens MKV/MP4 for audio extraction regardless of video codec (works on AV1/VP9/H264/HEVC/BluRay Remux PGS!). */
EXPORT SpFile *sp_open_audio_v2(SpRead read, void *ctx) {
  why[0] = 0;
  av_max_alloc(24 * 1024 * 1024);
  av_log_set_level(AV_LOG_QUIET);
  int len = 128 * 1024;
  SpFile *f = av_mallocz(sizeof *f);
  unsigned char *buf = f ? av_malloc(len) : NULL;
  AVIOContext *io = NULL;
  AVFormatContext *fmt = NULL;
  if (f) {
    f->in = (Input){ read, ctx, 0, -1 };
    f->vi = -1;
  }
  if (!buf || !(io = avio_alloc_context(buf, len, 0, &f->in, read_bytes, NULL, seek_bytes)) ||
      !(fmt = avformat_alloc_context())) {
    WHY("no memory for the audio reader");
    if (io)
      av_freep(&io->buffer);
    else
      av_free(buf);
    avio_context_free(&io);
    av_free(f);
    return NULL;
  }
  fmt->pb = io;
  fmt->flags |= AVFMT_FLAG_CUSTOM_IO;
  fmt->max_streams = 64;
  fmt->max_index_size = 2 << 20;
  fmt->format_probesize = len;
  int rc = avformat_open_input(&fmt, NULL, NULL, NULL);
  if (rc < 0) {
    WHY("audio container not opened (error %d)", rc);
    av_freep(&io->buffer);
    avio_context_free(&io);
    av_free(f);
    return NULL;
  }
  f->fmt = fmt;
  return f;
}

/* Pure C 2nd-order biquad filter (bandpass 300-3400 Hz for human speech isolation) */
typedef struct {
  double b0, b1, b2, a1, a2;
  double z1, z2;
} Biquad;

static void bq_highpass(Biquad *q, double sr, double fc) {
  double w0 = 2.0 * 3.14159265358979323846 * fc / sr;
  double cw = cos(w0), sw = sin(w0), alpha = sw / 1.4142135623730951;
  double a0 = 1.0 + alpha;
  q->b0 = ((1.0 + cw) * 0.5) / a0;
  q->b1 = -(1.0 + cw) / a0;
  q->b2 = ((1.0 + cw) * 0.5) / a0;
  q->a1 = (-2.0 * cw) / a0;
  q->a2 = (1.0 - alpha) / a0;
  q->z1 = q->z2 = 0.0;
}

static void bq_lowpass(Biquad *q, double sr, double fc) {
  double w0 = 2.0 * 3.14159265358979323846 * fc / sr;
  double cw = cos(w0), sw = sin(w0), alpha = sw / 1.4142135623730951;
  double a0 = 1.0 + alpha;
  q->b0 = ((1.0 - cw) * 0.5) / a0;
  q->b1 = (1.0 - cw) / a0;
  q->b2 = ((1.0 - cw) * 0.5) / a0;
  q->a1 = (-2.0 * cw) / a0;
  q->a2 = (1.0 - alpha) / a0;
  q->z1 = q->z2 = 0.0;
}

static inline double bq_step(Biquad *q, double x) {
  double y = q->b0 * x + q->z1;
  q->z1 = q->b1 * x - q->a1 * y + q->z2;
  q->z2 = q->b2 * x - q->a2 * y;
  return y;
}

static double frame_sample_mono(const AVFrame *fr, int ch, int i) {
  /* Downmix to mono; on 5.1/7.1 surround (ch >= 5) emphasize Center channel (idx 2) where 90% of movie dialogue lives */
  double sum = 0.0, wsum = 0.0;
  int useCh = ch > 8 ? 8 : ch;
  for (int c = 0; c < useCh; c++) {
    if (ch >= 6 && c == 3)
      continue; /* skip LFE subwoofer channel */
    double w = (ch >= 5 && c == 2) ? 1.65 : (ch >= 5 && c >= 4) ? 0.45 : 1.0;
    double v = 0.0;
    switch (fr->format) {
      case AV_SAMPLE_FMT_FLTP:
        v = ((const float *)fr->extended_data[c])[i];
        break;
      case AV_SAMPLE_FMT_FLT:
        v = ((const float *)fr->data[0])[i * ch + c];
        break;
      case AV_SAMPLE_FMT_S16P:
        v = ((const int16_t *)fr->extended_data[c])[i] / 32768.0;
        break;
      case AV_SAMPLE_FMT_S16:
        v = ((const int16_t *)fr->data[0])[i * ch + c] / 32768.0;
        break;
      case AV_SAMPLE_FMT_S32P:
        v = ((const int32_t *)fr->extended_data[c])[i] / 2147483648.0;
        break;
      case AV_SAMPLE_FMT_S32:
        v = ((const int32_t *)fr->data[0])[i * ch + c] / 2147483648.0;
        break;
      default:
        return 0.0;
    }
    sum += v * w;
    wsum += w;
  }
  return wsum > 0.0 ? sum / wsum : 0.0;
}

static int cmp_flt(const void *a, const void *b) {
  float x = *(const float *)a, y = *(const float *)b;
  return (x > y) - (x < y);
}

EXPORT int sp_audio_vad_v2(SpFile *f, const double *winStarts, int nwin, double winLenS, unsigned char *binsOut,
                           int binsPerWin) {
  why[0] = 0;
  if (!f || !f->fmt || !winStarts || nwin <= 0 || nwin > 8 || winLenS <= 1.0 || !binsOut || binsPerWin <= 0) {
    WHY("invalid audio vad arguments");
    return 0;
  }
  memset(binsOut, 0, (size_t)nwin * (size_t)binsPerWin);
  /* Pick best decodable audio track (prefer DEFAULT, skip commentary/visual-impaired) */
  int ai = -1, bestScore = -1000;
  for (unsigned i = 0; i < f->fmt->nb_streams; i++) {
    AVStream *s = f->fmt->streams[i];
    if (s->codecpar->codec_type != AVMEDIA_TYPE_AUDIO)
      continue;
    if (!avcodec_find_decoder(s->codecpar->codec_id))
      continue;
    int sc = 0;
    if (s->disposition & AV_DISPOSITION_DEFAULT)
      sc += 20;
    if (s->disposition & (AV_DISPOSITION_COMMENT | AV_DISPOSITION_VISUAL_IMPAIRED))
      sc -= 50;
    if (s->codecpar->ch_layout.nb_channels >= 6)
      sc += 5; /* 5.1 center channel isolates speech cleanly */
    if (ai < 0 || sc > bestScore) {
      bestScore = sc;
      ai = (int)i;
    }
  }
  if (ai < 0) {
    WHY("no supported audio stream");
    return 0;
  }
  AVStream *st = f->fmt->streams[ai];
  const AVCodec *codec = avcodec_find_decoder(st->codecpar->codec_id);
  AVCodecContext *dec = codec ? avcodec_alloc_context3(codec) : NULL;
  AVFrame *frame = av_frame_alloc();
  AVPacket *pkt = av_packet_alloc();
  double *en = calloc((size_t)binsPerWin, sizeof *en);
  int *cnt = calloc((size_t)binsPerWin, sizeof *cnt);
  int *zc = calloc((size_t)binsPerWin, sizeof *zc);
  float *logv = calloc((size_t)binsPerWin, sizeof *logv);
  float *sorted = calloc((size_t)binsPerWin, sizeof *sorted);
  int totalValid = 0;
  if (!dec || !frame || !pkt || !en || !cnt || !zc || !logv || !sorted ||
      avcodec_parameters_to_context(dec, st->codecpar) < 0 || avcodec_open2(dec, codec, NULL) < 0) {
    WHY("audio decoder open failed for %s", avcodec_get_name(st->codecpar->codec_id));
    goto done;
  }
  double binS = winLenS / (double)binsPerWin;
  for (int w = 0; w < nwin; w++) {
    double ws = winStarts[w];
    if (ws < 0.0)
      ws = 0.0;
    double we = ws + winLenS;
    memset(en, 0, (size_t)binsPerWin * sizeof *en);
    memset(cnt, 0, (size_t)binsPerWin * sizeof *cnt);
    memset(zc, 0, (size_t)binsPerWin * sizeof *zc);
    f->fmt->pb->eof_reached = f->fmt->pb->error = 0;
    avcodec_flush_buffers(dec);
    int64_t seekTs = av_rescale_q((int64_t)(ws * 1000.0), (AVRational){ 1, 1000 }, st->time_base);
    if (av_seek_frame(f->fmt, ai, seekTs, AVSEEK_FLAG_BACKWARD) < 0)
      continue;
    Biquad hp, lp;
    int bqInit = 0;
    double prevY = 0.0;
    int packetsRead = 0, audioPkts = 0;
    double curPts = ws;
    while (packetsRead < 8000 && av_read_frame(f->fmt, pkt) >= 0) {
      packetsRead++;
      if (pkt->stream_index != ai) {
        av_packet_unref(pkt);
        continue;
      }
      double pts = pkt->pts != AV_NOPTS_VALUE ? pkt->pts * av_q2d(st->time_base)
                 : pkt->dts != AV_NOPTS_VALUE ? pkt->dts * av_q2d(st->time_base)
                                              : curPts;
      if (pts > we + 1.5) {
        av_packet_unref(pkt);
        break;
      }
      if (pts < ws - 3.0) {
        av_packet_unref(pkt);
        continue;
      }
      audioPkts++;
      if (avcodec_send_packet(dec, pkt) >= 0) {
        while (avcodec_receive_frame(dec, frame) >= 0) {
          int sr = frame->sample_rate > 0 ? frame->sample_rate : 48000;
          int ch = frame->ch_layout.nb_channels > 0 ? frame->ch_layout.nb_channels : 2;
          if (!bqInit) {
            double hiCut = sr * 0.42 < 3400.0 ? sr * 0.42 : 3400.0;
            bq_highpass(&hp, (double)sr, 300.0);
            bq_lowpass(&lp, (double)sr, hiCut);
            bqInit = 1;
          }
          double fPts = frame->pts != AV_NOPTS_VALUE ? frame->pts * av_q2d(st->time_base) : pts;
          int step = sr >= 44100 ? 2 : 1; /* 24 kHz effective rate: 2x faster, preserves full 300-3400 Hz speech band */
          double invSr = 1.0 / (double)sr;
          for (int i = 0; i < frame->nb_samples; i += step) {
            double t = fPts + i * invSr;
            if (t < ws || t >= we)
              continue;
            double x = frame_sample_mono(frame, ch, i);
            double y = bq_step(&lp, bq_step(&hp, x));
            int b = (int)((t - ws) / binS);
            if (b >= 0 && b < binsPerWin) {
              en[b] += y * y;
              if ((y >= 0.0) != (prevY >= 0.0))
                zc[b]++;
              cnt[b]++;
            }
            prevY = y;
          }
          curPts = fPts + frame->nb_samples * invSr;
        }
      }
      av_packet_unref(pkt);
      if (audioPkts > 2600)
        break;
    }
    int nValid = 0;
    for (int b = 0; b < binsPerWin; b++) {
      if (cnt[b] <= 0) {
        logv[b] = -999.0f;
        continue;
      }
      double rms = sqrt(en[b] / (double)cnt[b]);
      double zcr = (double)zc[b] / (double)cnt[b];
      /* Speech weight: human voiced speech has moderate ZCR; pure high-freq hiss/cymbals (>0.50) gets attenuated */
      double zWeight = zcr > 0.52 ? 0.35 : (zcr > 0.38 ? 0.70 : 1.0);
      float db = (float)(20.0 * log10(rms * zWeight + 1e-6));
      logv[b] = db;
      sorted[nValid++] = db;
    }
    if (nValid < binsPerWin / 4)
      continue;
    qsort(sorted, (size_t)nValid, sizeof *sorted, cmp_flt);
    float floorDb = sorted[(int)(nValid * 0.25)];
    float peakDb = sorted[(int)(nValid * 0.92)];
    float span = peakDb - floorDb;
    if (span < 4.0f)
      span = 4.0f;
    unsigned char *dst = binsOut + (size_t)w * (size_t)binsPerWin;
    for (int b = 0; b < binsPerWin; b++) {
      if (logv[b] <= -900.0f) {
        dst[b] = 0;
        continue;
      }
      float v = (logv[b] - floorDb) / span;
      if (v < 0.0f)
        v = 0.0f;
      if (v > 1.0f)
        v = 1.0f;
      /* Soft gamma sharpens silence vs speech contrast like WebRTC VAD */
      v = v * v;
      dst[b] = (unsigned char)(v * 255.0f + 0.5f);
      totalValid++;
    }
  }
done:
  free(en);
  free(cnt);
  free(zc);
  free(logv);
  free(sorted);
  av_packet_free(&pkt);
  av_frame_free(&frame);
  avcodec_free_context(&dec);
  return totalValid;
}
