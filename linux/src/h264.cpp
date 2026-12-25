// H.264 through FFmpeg's libavcodec (LGPL; lib/libffh264.so holds its H.264 decoder alone: linux/tools/ffmpeg.py). See runtime/src/h264.h.
#include "../../runtime/src/h264.h"
#include <cstdio>
#include <cstring>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/frame.h>
#include <libavutil/log.h>
}
struct H264Decoder::State {
    AVCodecContext* c = nullptr; AVPacket* p = av_packet_alloc(); AVFrame* f = av_frame_alloc(); std::vector<uint8_t> in; char err[96]; ~State() { avcodec_free_context(&c); av_packet_free(&p); av_frame_free(&f); }
    const char* bad(const char* what, int r) { snprintf(err, sizeof err, "%s failed (%d)", what, r); return err; }
    const char* pull(const std::function<void(Picture&&)>& out) {
        for (;;) {
            const int r = avcodec_receive_frame(c, f); if (r == AVERROR(EAGAIN) || r == AVERROR_EOF) return nullptr; if (r < 0) return bad("decoding", r); if (f->format != AV_PIX_FMT_YUV420P && f->format != AV_PIX_FMT_YUVJ420P) return bad("decoding: picture format", f->format);
            Picture q; const int w = f->width, h = f->height, cw = (w + 1) / 2, ch = (h + 1) / 2; q.width = w; q.height = h; q.tag = (uint64_t)f->pts; q.y.resize((size_t)w * h); q.uv.resize((size_t)cw * 2 * ch); // FFmpeg has cut off what lies outside the visible part
            for (int y = 0; y < h; y++) memcpy(&q.y[(size_t)y * w], f->data[0] + (ptrdiff_t)y * f->linesize[0], (size_t)w);
            for (int y = 0; y < ch; y++) { const uint8_t* u = f->data[1] + (ptrdiff_t)y * f->linesize[1], * v = f->data[2] + (ptrdiff_t)y * f->linesize[2]; uint8_t* o = &q.uv[(size_t)y * cw * 2]; for (int x = 0; x < cw; x++) { o[x * 2] = u[x]; o[x * 2 + 1] = v[x]; } }
            av_frame_unref(f); out(std::move(q));
        }
    }
};
H264Decoder::H264Decoder() : s_(new State) {}
H264Decoder::~H264Decoder() = default;
const char* H264Decoder::open() {
    State& s = *s_; av_log_set_level(AV_LOG_ERROR); const AVCodec* k = avcodec_find_decoder(AV_CODEC_ID_H264); if (!k) return "this build has no H.264 decoder"; s.c = avcodec_alloc_context3(k); if (!s.c) return "out of memory";
    s.c->thread_type = FF_THREAD_SLICE; s.c->thread_count = 2; s.c->pkt_timebase = { 1, 1000 }; // threads per frame would put pictures off by as many frames as there are threads
    const int r = avcodec_open2(s.c, k, nullptr); return r < 0 ? s.bad("opening the H.264 decoder", r) : nullptr;
}
const char* H264Decoder::decode(const uint8_t* d, size_t n, uint64_t tag, const std::function<void(Picture&&)>& out) {
    State& s = *s_; if (!s.c) return "decoder is not open"; s.in.assign(d, d + n); s.in.resize(n + AV_INPUT_BUFFER_PADDING_SIZE); s.p->data = s.in.data(); s.p->size = (int)n; s.p->pts = (int64_t)tag;
    for (;;) { const int r = avcodec_send_packet(s.c, s.p); if (r == AVERROR(EAGAIN)) { if (auto e = s.pull(out)) return e; continue; } if (r < 0) return s.bad("feeding the decoder", r); break; } return s.pull(out);
}
const char* H264Decoder::finish(const std::function<void(Picture&&)>& out) { State& s = *s_; if (!s.c) return nullptr; avcodec_send_packet(s.c, nullptr); auto e = s.pull(out); avcodec_flush_buffers(s.c); return e; }
