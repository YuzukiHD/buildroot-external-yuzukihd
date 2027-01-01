/*
 * camera-capture - V821 VIN + ISP capture tool with software OpenCV encoding
 * and Allwinner CedarC VE hardware JPEG (--hw-jpeg) / H.264 (--h264) encoding.
 *
 * The VIN driver exposes a V4L2 mplane capture node (/dev/video0). For a RAW
 * sensor (GC2083), userspace ISP (libAWIspApi) is started while the VIN
 * pipeline is streaming so 3A (AE/AWB/AF) converges on live frames.
 *
 * Frames come out as NV12 (or NV21) with 16-line aligned internal Y height
 * (e.g. 1080 -> 1088). Supported output modes:
 *   - default:   OpenCV NV12 -> BGR -> JPEG/PNG
 *   - --hw-jpeg: V821 CedarC VE hardware JPEG encoder (VENC_CODEC_JPEG)
 *   - --h264:    V821 CedarC VE hardware H.264 encoder (VENC_CODEC_H264)
 */

#include <atomic>
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#include <vector>

#include <linux/videodev2.h>
#include <linux/usb/ch9.h>
#include <linux/usb/video.h>
#include <linux/usb/g_uvc.h>

#include <opencv2/core.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

extern "C" {
#include <AWIspApi.h>
#include <libisp/include/V4l2Camera/sunxi_camera_v2.h>
#include <memoryAdapter.h>
#include <vencoder.h>
}

#define DEFAULT_DEVICE        "/dev/video0"
#define DEFAULT_OUTPUT_IMG    "/mnt/tf/camera/capture.jpg"
#define DEFAULT_OUTPUT_H264   "/mnt/tf/camera/capture.h264"
#define DEFAULT_WIDTH         1920
#define DEFAULT_HEIGHT        1080
#define DEFAULT_FPS           15
#define DEFAULT_FRAMES_IMG    20
#define DEFAULT_FRAMES_H264   30
#define DEFAULT_WARMUP_H264   15
#define DEFAULT_JPEG_QUALITY  90
#define DEFAULT_BITRATE       2000000
#define BUFFER_COUNT          3
#define MAX_PLANES            4

#define ALIGN16(x) (((unsigned int)(x) + 15u) & ~15u)

enum CaptureMode {
	MODE_OPENCV = 0,
	MODE_HW_JPEG = 1,
	MODE_HW_H264 = 2,
	MODE_HW_UVC = 3,
};

struct CaptureBuffer {
	void *start[MAX_PLANES];
	size_t length[MAX_PLANES];
	unsigned int nplanes;
};

struct Nv12View {
	const uint8_t *y;
	const uint8_t *uv;
	unsigned int width;
	unsigned int height;
	unsigned int y_stride;
	unsigned int uv_stride;
	bool is_nv21;
};

struct HwEncCbState {
	std::atomic<bool> input_done{false};
};

static volatile sig_atomic_t g_stop = 0;

/* Per-buffer mmap table, filled at setup. */
static CaptureBuffer g_buffers[BUFFER_COUNT];
static struct v4l2_format g_fmt;

static void on_signal(int sig)
{
	(void)sig;
	g_stop = 1;
}

static int64_t now_us(void)
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (int64_t)ts.tv_sec * 1000000LL + ts.tv_nsec / 1000LL;
}

static void usage(const char *name)
{
	fprintf(stderr,
		"Usage: %s [options]\n"
		"  -d, --device PATH    V4L2 capture node (default %s)\n"
		"  -o, --output FILE    output file (default %s, or %s for --h264)\n"
		"  -W, --width N        requested width (default %d)\n"
		"  -H, --height N       requested height (default %d)\n"
		"  -f, --fps N          requested frame rate (default %d)\n"
		"  -n, --frames N       still warmup+capture frames (default %d) or\n"
		"                       encoded H.264 frames (default %d)\n"
		"  -J, --hw-jpeg        encode JPEG with V821 CedarC VE hardware\n"
		"  -V, --h264           encode H.264 stream with V821 CedarC VE hardware\n"
		"  -U, --uvc            stream VE hardware MJPEG over USB UVC gadget\n"
		"      --uvc-dev PATH   UVC gadget V4L2 output node (default auto)\n"
		"  -w, --warmup N       ISP 3A warmup frames before --h264 (default %d)\n"
		"  -q, --quality N      JPEG quality 1-100 (default %d)\n"
		"  -b, --bitrate N      H.264 target bitrate in bps (default %d)\n"
		"  -h, --help           show this help\n",
		name, DEFAULT_DEVICE, DEFAULT_OUTPUT_IMG, DEFAULT_OUTPUT_H264,
		DEFAULT_WIDTH, DEFAULT_HEIGHT, DEFAULT_FPS, DEFAULT_FRAMES_IMG,
		DEFAULT_FRAMES_H264, DEFAULT_WARMUP_H264, DEFAULT_JPEG_QUALITY,
		DEFAULT_BITRATE);
}

static void fourcc_str(uint32_t f, char out[5])
{
	out[0] = f & 0xff;
	out[1] = (f >> 8) & 0xff;
	out[2] = (f >> 16) & 0xff;
	out[3] = (f >> 24) & 0xff;
	out[4] = '\0';
}

static int parse_video_index(const char *path)
{
	int idx = -1;
	const char *p = strstr(path, "/dev/video");
	if (p && sscanf(p, "/dev/video%d", &idx) == 1)
		return idx;
	return 0;
}

static int make_parent_dirs(const char *path)
{
	char tmp[512];
	size_t len;
	char *p;

	if (strlen(path) >= sizeof(tmp))
		return -1;
	strcpy(tmp, path);
	len = strlen(tmp);
	while (len > 1 && tmp[len - 1] != '/')
		len--;
	if (len <= 1)
		return 0;
	tmp[len] = '\0';
	for (p = tmp + 1; *p; p++) {
		if (*p == '/') {
			*p = '\0';
			if (mkdir(tmp, 0755) < 0 && errno != EEXIST)
				return -1;
			*p = '/';
		}
	}
	if (mkdir(tmp, 0755) < 0 && errno != EEXIST)
		return -1;
	return 0;
}

static bool get_sensor_type(int fd, int *type)
{
	struct v4l2_queryctrl qc;
	struct v4l2_control ctrl;

	memset(&qc, 0, sizeof(qc));
	qc.id = V4L2_CID_SENSOR_TYPE;
	if (ioctl(fd, VIDIOC_QUERYCTRL, &qc) < 0) {
		fprintf(stderr, "VIDIOC_QUERYCTRL(V4L2_CID_SENSOR_TYPE) failed: %s\n",
			strerror(errno));
		return false;
	}
	memset(&ctrl, 0, sizeof(ctrl));
	ctrl.id = V4L2_CID_SENSOR_TYPE;
	if (ioctl(fd, VIDIOC_G_CTRL, &ctrl) < 0) {
		fprintf(stderr, "VIDIOC_G_CTRL(V4L2_CID_SENSOR_TYPE) failed: %s\n",
			strerror(errno));
		return false;
	}
	*type = ctrl.value;
	return true;
}

static bool set_fps(int fd, int fps)
{
	struct v4l2_streamparm parm;

	memset(&parm, 0, sizeof(parm));
	parm.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
	parm.parm.capture.timeperframe.numerator = 1;
	parm.parm.capture.timeperframe.denominator = fps;
	if (ioctl(fd, VIDIOC_S_PARM, &parm) < 0) {
		fprintf(stderr, "warning: VIDIOC_S_PARM(%d fps) failed: %s\n",
			fps, strerror(errno));
		return false;
	}
	return true;
}

static bool set_format(int fd, int width, int height, struct v4l2_format *out)
{
	static const uint32_t formats[] = {
		V4L2_PIX_FMT_NV12,
		V4L2_PIX_FMT_NV21,
		V4L2_PIX_FMT_NV12M,
		V4L2_PIX_FMT_NV21M,
	};
	struct v4l2_format fmt;
	uint32_t chosen = 0;
	char cc[5];

	for (size_t i = 0; i < sizeof(formats) / sizeof(formats[0]); i++) {
		memset(&fmt, 0, sizeof(fmt));
		fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
		fmt.fmt.pix_mp.width = width;
		fmt.fmt.pix_mp.height = height;
		fmt.fmt.pix_mp.pixelformat = formats[i];
		fmt.fmt.pix_mp.field = V4L2_FIELD_NONE;
		fmt.fmt.pix_mp.colorspace = V4L2_COLORSPACE_JPEG;
		if (ioctl(fd, VIDIOC_S_FMT, &fmt) == 0) {
			chosen = formats[i];
			break;
		}
		fprintf(stderr, "VIDIOC_S_FMT(");
		fourcc_str(formats[i], cc);
		fprintf(stderr, "%s %dx%d) failed: %s\n", cc, width, height,
			strerror(errno));
	}
	if (!chosen) {
		fprintf(stderr, "no supported NV12/NV21 pixel format\n");
		return false;
	}

	memset(out, 0, sizeof(*out));
	out->type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
	if (ioctl(fd, VIDIOC_G_FMT, out) < 0) {
		fprintf(stderr, "VIDIOC_G_FMT failed: %s\n", strerror(errno));
		return false;
	}

	fourcc_str(out->fmt.pix_mp.pixelformat, cc);
	printf("capture format: %ux%u %s, %u plane(s), stride %u, size %u\n",
	       out->fmt.pix_mp.width, out->fmt.pix_mp.height, cc,
	       out->fmt.pix_mp.num_planes,
	       out->fmt.pix_mp.plane_fmt[0].bytesperline,
	       out->fmt.pix_mp.plane_fmt[0].sizeimage);
	if (out->fmt.pix_mp.num_planes < 1 ||
	    out->fmt.pix_mp.num_planes > MAX_PLANES) {
		fprintf(stderr, "unsupported plane count %u\n",
			out->fmt.pix_mp.num_planes);
		return false;
	}
	return true;
}

static bool queue_all_buffers(int fd, unsigned int count, unsigned int nplanes)
{
	for (unsigned int i = 0; i < count; i++) {
		struct v4l2_buffer buf;
		struct v4l2_plane planes[MAX_PLANES];

		memset(&buf, 0, sizeof(buf));
		memset(planes, 0, sizeof(planes));
		buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
		buf.memory = V4L2_MEMORY_MMAP;
		buf.index = i;
		buf.length = nplanes;
		buf.m.planes = planes;
		if (ioctl(fd, VIDIOC_QBUF, &buf) < 0) {
			fprintf(stderr, "VIDIOC_QBUF(%u) failed: %s\n", i,
				strerror(errno));
			return false;
		}
	}
	return true;
}

static bool requeue_buffer(int fd, unsigned int index, unsigned int nplanes)
{
	struct v4l2_buffer buf;
	struct v4l2_plane planes[MAX_PLANES];

	memset(&buf, 0, sizeof(buf));
	memset(planes, 0, sizeof(planes));
	buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
	buf.memory = V4L2_MEMORY_MMAP;
	buf.index = index;
	buf.length = nplanes;
	buf.m.planes = planes;
	if (ioctl(fd, VIDIOC_QBUF, &buf) < 0) {
		fprintf(stderr, "VIDIOC_QBUF(requeue %u) failed: %s\n",
			index, strerror(errno));
		return false;
	}
	return true;
}

static bool dequeue_v4l2_frame(int fd, unsigned int *buf_index, Nv12View *view,
			       bool parse_view)
{
	unsigned int width = g_fmt.fmt.pix_mp.width;
	unsigned int height = g_fmt.fmt.pix_mp.height;
	uint32_t fourcc = g_fmt.fmt.pix_mp.pixelformat;
	unsigned int nplanes = g_fmt.fmt.pix_mp.num_planes;
	struct v4l2_buffer buf;
	struct v4l2_plane planes[MAX_PLANES];
	struct pollfd pfd;
	int ret;

	memset(&planes, 0, sizeof(planes));
	memset(&buf, 0, sizeof(buf));
	buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
	buf.memory = V4L2_MEMORY_MMAP;
	buf.length = nplanes;
	buf.m.planes = planes;

	pfd.fd = fd;
	pfd.events = POLLIN;
	do {
		ret = poll(&pfd, 1, 3000);
	} while (ret < 0 && errno == EINTR && !g_stop);
	if (g_stop)
		return false;
	if (ret <= 0) {
		fprintf(stderr, "timed out waiting for a frame\n");
		return false;
	}
	if (pfd.revents & (POLLERR | POLLHUP)) {
		fprintf(stderr, "V4L2 device error (revents 0x%x)\n", pfd.revents);
		return false;
	}
	if (ioctl(fd, VIDIOC_DQBUF, &buf) < 0) {
		fprintf(stderr, "VIDIOC_DQBUF failed: %s\n", strerror(errno));
		return false;
	}
	if (buf.index >= BUFFER_COUNT) {
		fprintf(stderr, "unexpected buffer index %u\n", buf.index);
		return false;
	}

	*buf_index = buf.index;
	if (!parse_view || !view)
		return true;

	bool is_nv21 = (fourcc == V4L2_PIX_FMT_NV21 ||
			fourcc == V4L2_PIX_FMT_NV21M);
	bool is_mplane_2p = (fourcc == V4L2_PIX_FMT_NV12M ||
			     fourcc == V4L2_PIX_FMT_NV21M);
	if (fourcc != V4L2_PIX_FMT_NV12 && fourcc != V4L2_PIX_FMT_NV21 &&
	    fourcc != V4L2_PIX_FMT_NV12M && fourcc != V4L2_PIX_FMT_NV21M) {
		char cc[5];
		fourcc_str(fourcc, cc);
		fprintf(stderr, "unsupported frame format %s\n", cc);
		requeue_buffer(fd, buf.index, nplanes);
		return false;
	}
	if (!is_mplane_2p && nplanes != 1) {
		fprintf(stderr, "single-plane NV12/NV21 returned %u planes\n",
			nplanes);
		requeue_buffer(fd, buf.index, nplanes);
		return false;
	}
	if (is_mplane_2p && nplanes < 2) {
		fprintf(stderr, "multi-plane NV12M/NV21M returned %u planes\n",
			nplanes);
		requeue_buffer(fd, buf.index, nplanes);
		return false;
	}

	size_t plane0_len = planes[0].bytesused ? planes[0].bytesused :
		planes[0].length;
	unsigned int y_stride = g_fmt.fmt.pix_mp.plane_fmt[0].bytesperline;
	if (y_stride < width)
		y_stride = width;
	/*
	 * Allwinner's VIN driver reports bytesperline = width * bpp / 8
	 * (e.g. 2880 for 1920-wide NV12) on single-plane NV12/NV21, whereas
	 * the actual Y and UV row stride in memory is width.
	 */
	if (!is_mplane_2p &&
	    (size_t)y_stride * height + (size_t)y_stride * (height / 2) > plane0_len &&
	    (size_t)width * height + (size_t)width * (height / 2) <= plane0_len) {
		y_stride = width;
	}
	unsigned int uv_stride = is_mplane_2p ?
		g_fmt.fmt.pix_mp.plane_fmt[1].bytesperline : y_stride;
	if (uv_stride < width)
		uv_stride = width;

	/*
	 * VIN aligns internal Y plane height to 16 lines ("height is towards
	 * 16 alignment") when height is not a multiple of 16 (e.g. 1080 -> 1088),
	 * placing the UV plane at y_stride * align16(height) while reporting
	 * fmt.height = 1080.
	 */
	unsigned int y_height = height;
	unsigned int aligned_h = ALIGN16(height);
	if (!is_mplane_2p && aligned_h != height &&
	    plane0_len >= (size_t)y_stride * aligned_h +
			  (size_t)uv_stride * (aligned_h / 2)) {
		y_height = aligned_h;
	}

	const uint8_t *y_plane = (const uint8_t *)g_buffers[buf.index].start[0];
	const uint8_t *uv_plane;
	if (is_mplane_2p) {
		if (!g_buffers[buf.index].start[1]) {
			fprintf(stderr, "missing UV plane\n");
			requeue_buffer(fd, buf.index, nplanes);
			return false;
		}
		uv_plane = (const uint8_t *)g_buffers[buf.index].start[1];
	} else {
		uv_plane = y_plane + (size_t)y_stride * y_height;
	}

	if (!is_mplane_2p) {
		size_t need = (size_t)y_stride * y_height +
			      (size_t)uv_stride * (height / 2);
		if (plane0_len < need) {
			fprintf(stderr, "short NV12 buffer: %zu < %zu\n",
				plane0_len, need);
			requeue_buffer(fd, buf.index, nplanes);
			return false;
		}
	} else {
		size_t uv_need = (size_t)uv_stride * (height / 2);
		size_t uv_len = planes[1].bytesused ? planes[1].bytesused :
			planes[1].length;
		if (uv_len < uv_need) {
			fprintf(stderr, "short UV plane: %zu < %zu\n",
				uv_len, uv_need);
			requeue_buffer(fd, buf.index, nplanes);
			return false;
		}
	}

	view->y = y_plane;
	view->uv = uv_plane;
	view->width = width;
	view->height = height;
	view->y_stride = y_stride;
	view->uv_stride = uv_stride;
	view->is_nv21 = is_nv21;
	return true;
}

static void nv12_to_bgr(const Nv12View &view, cv::Mat &bgr)
{
	unsigned int w = view.width;
	unsigned int h = view.height;
	cv::Mat yuv(h + h / 2, (int)w, CV_8UC1);
	for (unsigned int r = 0; r < h; r++)
		memcpy(yuv.ptr((int)r), view.y + (size_t)r * view.y_stride, w);
	for (unsigned int r = 0; r < h / 2; r++)
		memcpy(yuv.ptr((int)(h + r)),
		       view.uv + (size_t)r * view.uv_stride, w);
	cv::cvtColor(yuv, bgr, view.is_nv21 ? cv::COLOR_YUV2BGR_NV21 :
		     cv::COLOR_YUV2BGR_NV12);
}

static void copy_nv12_to_ve_buf(unsigned char *dst_y, unsigned char *dst_uv,
				unsigned int dst_w_al, unsigned int dst_h_al,
				const uint8_t *src_y, unsigned int src_y_stride,
				const uint8_t *src_uv, unsigned int src_uv_stride,
				unsigned int width, unsigned int height)
{
	for (unsigned int r = 0; r < height; r++) {
		unsigned char *row = dst_y + (size_t)r * dst_w_al;
		memcpy(row, src_y + (size_t)r * src_y_stride, width);
		if (dst_w_al > width)
			memset(row + width, row[width - 1], dst_w_al - width);
	}
	for (unsigned int r = height; r < dst_h_al; r++) {
		memcpy(dst_y + (size_t)r * dst_w_al,
		       dst_y + (size_t)(height - 1) * dst_w_al, dst_w_al);
	}

	unsigned int uv_h = height / 2;
	unsigned int uv_h_al = dst_h_al / 2;
	for (unsigned int r = 0; r < uv_h; r++) {
		unsigned char *row = dst_uv + (size_t)r * dst_w_al;
		memcpy(row, src_uv + (size_t)r * src_uv_stride, width);
		if (dst_w_al > width) {
			for (unsigned int c = width; c + 1 < dst_w_al; c += 2) {
				row[c] = row[width - 2];
				row[c + 1] = row[width - 1];
			}
		}
	}
	for (unsigned int r = uv_h; r < uv_h_al; r++) {
		memcpy(dst_uv + (size_t)r * dst_w_al,
		       dst_uv + (size_t)(uv_h - 1) * dst_w_al, dst_w_al);
	}
}

static int ve_event_handler(VideoEncoder *pEncoder, void *pAppData,
			    VencEventType eEvent, unsigned int nData1,
			    unsigned int nData2, void *pEventData)
{
	(void)pEncoder;
	(void)pAppData;
	(void)eEvent;
	(void)nData1;
	(void)nData2;
	(void)pEventData;
	return -1;
}

static int ve_input_done(VideoEncoder *pEncoder, void *pAppData,
			 VencCbInputBufferDoneInfo *pBufferDoneInfo)
{
	(void)pEncoder;
	(void)pBufferDoneInfo;
	HwEncCbState *st = (HwEncCbState *)pAppData;
	if (st)
		st->input_done.store(true, std::memory_order_release);
	return 0;
}

static bool write_venc_output(FILE *fp, const VencOutputBuffer &out,
			      size_t *bytes_written)
{
	size_t total = 0;
	if (out.nSize0 > 0 && out.pData0) {
		if (fwrite(out.pData0, 1, out.nSize0, fp) != out.nSize0)
			return false;
		total += out.nSize0;
	}
	if (out.nSize1 > 0 && out.pData1) {
		if (fwrite(out.pData1, 1, out.nSize1, fp) != out.nSize1)
			return false;
		total += out.nSize1;
	}
	if (out.nSize2 > 0 && out.pData2) {
		if (fwrite(out.pData2, 1, out.nSize2, fp) != out.nSize2)
			return false;
		total += out.nSize2;
	}
	if (bytes_written)
		*bytes_written += total;
	return true;
}

static bool encode_hw_jpeg(const uint8_t *raw_y, const uint8_t *raw_uv,
			   unsigned int width, unsigned int height,
			   bool is_nv21, int quality, const char *output)
{
	struct ScMemOpsS *memops = NULL;
	VideoEncoder *pEnc = NULL;
	bool mem_opened = false;
	bool started = false;
	bool ok = false;
	FILE *fp = NULL;

	unsigned int w_al = ALIGN16(width);
	unsigned int h_al = ALIGN16(height);

	VencBaseConfig baseConfig;
	VencAllocateBufferParam bufParam;
	VencInputBuffer inBuf;
	VencOutputBuffer outBuf;
	VencCbType cb;
	HwEncCbState cb_state;
	unsigned int vbv_size = 3 * 1024 * 1024;
	int jpeg_mode = 1;
	int jpeg_fps = 15;
	int ret;
	int64_t t0, t1;
	size_t written = 0;

	memset(&baseConfig, 0, sizeof(baseConfig));
	memset(&bufParam, 0, sizeof(bufParam));
	memset(&inBuf, 0, sizeof(inBuf));
	memset(&outBuf, 0, sizeof(outBuf));
	memset(&cb, 0, sizeof(cb));

	memops = MemAdapterGetOpsS();
	if (!memops) {
		fprintf(stderr, "MemAdapterGetOpsS failed\n");
		goto cleanup;
	}
	if (CdcMemOpen(memops) != 0) {
		fprintf(stderr, "CdcMemOpen failed\n");
		goto cleanup;
	}
	mem_opened = true;

	pEnc = VencCreate(VENC_CODEC_JPEG);
	if (!pEnc) {
		fprintf(stderr, "VencCreate(JPEG) failed\n");
		goto cleanup;
	}

	VencSetParameter(pEnc, VENC_IndexParamSetVbvSize, &vbv_size);
	VencSetParameter(pEnc, VENC_IndexParamJpegEncMode, &jpeg_mode);
	VencSetParameter(pEnc, VENC_IndexParamJpegQuality, &quality);
	VencSetParameter(pEnc, VENC_IndexParamFramerate, &jpeg_fps);

	baseConfig.memops = memops;
	baseConfig.bOnlineMode = 1;
	baseConfig.bOnlineChannel = 0;
	baseConfig.nInputWidth = width;
	baseConfig.nInputHeight = height;
	baseConfig.nStride = w_al;
	baseConfig.nDstWidth = width;
	baseConfig.nDstHeight = height;
	baseConfig.eInputFormat = is_nv21 ? VENC_PIXEL_YVU420SP :
					    VENC_PIXEL_YUV420SP;
	baseConfig.eOutputFormat = VENC_OUTPUT_SAME_AS_INPUT;
	baseConfig.nBsFrmBufNum = 8;

	ret = VencInit(pEnc, &baseConfig);
	if (ret != 0) {
		fprintf(stderr, "VencInit(JPEG) failed: %d\n", ret);
		goto cleanup;
	}

	bufParam.nSizeY = w_al * h_al + 64;
	bufParam.nSizeC = w_al * h_al / 2 + 64;
	ret = VencAllocateInputBuf(pEnc, &bufParam, &inBuf);
	if (ret != 0) {
		fprintf(stderr, "VencAllocateInputBuf(JPEG) failed: %d\n", ret);
		goto cleanup;
	}

	cb.EventHandler = ve_event_handler;
	cb.InputBufferDone = ve_input_done;
	VencSetCallbacks(pEnc, &cb, &cb_state);

	ret = VencStart(pEnc);
	if (ret != 0) {
		fprintf(stderr, "VencStart(JPEG) failed: %d\n", ret);
		goto cleanup;
	}
	started = true;

	copy_nv12_to_ve_buf(inBuf.pAddrVirY, inBuf.pAddrVirC, w_al, h_al,
			    raw_y, width, raw_uv, width, width, height);
	inBuf.bEnableCorp = 0;
	inBuf.nPts = 0;
	inBuf.bNeedFlushCache = 1;

	t0 = now_us();
	cb_state.input_done.store(false, std::memory_order_release);
	ret = VencQueueInputBuf(pEnc, &inBuf);
	if (ret != 0) {
		fprintf(stderr, "VencQueueInputBuf(JPEG) failed: %d\n", ret);
		goto cleanup;
	}

	ret = -1;
	for (int tries = 0; tries < 400 && !g_stop; tries++) {
		ret = VencDequeueOutputBuf(pEnc, &outBuf);
		if (ret == 0)
			break;
		usleep(5000);
	}
	t1 = now_us();
	if (ret != 0) {
		fprintf(stderr, "VencDequeueOutputBuf(JPEG) timed out/failed: %d\n",
			ret);
		goto cleanup;
	}

	fp = fopen(output, "wb");
	if (!fp) {
		fprintf(stderr, "cannot open %s: %s\n", output, strerror(errno));
		VencQueueOutputBuf(pEnc, &outBuf);
		goto cleanup;
	}
	if (!write_venc_output(fp, outBuf, &written)) {
		fprintf(stderr, "failed writing %s: %s\n", output, strerror(errno));
		VencQueueOutputBuf(pEnc, &outBuf);
		goto cleanup;
	}
	fflush(fp);
	fclose(fp);
	fp = NULL;

	VencQueueOutputBuf(pEnc, &outBuf);
	printf("VE HW JPEG saved %s (%ux%u, quality=%d, %zu bytes, %.2f ms)\n",
	       output, width, height, quality, written, (t1 - t0) / 1000.0);
	ok = true;

cleanup:
	if (fp)
		fclose(fp);
	if (started && pEnc)
		VencPause(pEnc);
	if (pEnc)
		VencDestroy(pEnc);
	if (mem_opened && memops)
		CdcMemClose(memops);
	return ok;
}

static bool encode_hw_h264_stream(int fd, int warmup_frames, int encode_frames,
				  int fps, int bitrate, const char *output,
				  int *captured_total)
{
	unsigned int width = g_fmt.fmt.pix_mp.width;
	unsigned int height = g_fmt.fmt.pix_mp.height;
	unsigned int nplanes = g_fmt.fmt.pix_mp.num_planes;
	uint32_t fourcc = g_fmt.fmt.pix_mp.pixelformat;
	bool is_nv21 = (fourcc == V4L2_PIX_FMT_NV21 ||
			fourcc == V4L2_PIX_FMT_NV21M);
	unsigned int w_al = ALIGN16(width);
	unsigned int h_al = ALIGN16(height);

	struct ScMemOpsS *memops = NULL;
	VideoEncoder *pEnc = NULL;
	bool mem_opened = false;
	bool started = false;
	bool ok = false;
	FILE *fp = NULL;

	VencBaseConfig baseConfig;
	VencH264Param h264Param;
	VencProductModeInfo prodMode;
	VencForceConfWin confWin;
	VencAllocateBufferParam bufParam;
	VencInputBuffer inBuf;
	VencOutputBuffer outBuf;
	VencHeaderData sps_pps;
	VencCbType cb;
	HwEncCbState cb_state;
	unsigned int vbv_size = 1024 * 1024;
	int frame_len_thresh = 512 * 1024;
	int ret;
	int encoded = 0;
	size_t total_bytes = 0;
	int64_t t_enc_sum = 0;
	int64_t t_stream_start = 0;
	int64_t t_stream_end = 0;

	memset(&baseConfig, 0, sizeof(baseConfig));
	memset(&h264Param, 0, sizeof(h264Param));
	memset(&prodMode, 0, sizeof(prodMode));
	memset(&confWin, 0, sizeof(confWin));
	memset(&bufParam, 0, sizeof(bufParam));
	memset(&inBuf, 0, sizeof(inBuf));
	memset(&outBuf, 0, sizeof(outBuf));
	memset(&sps_pps, 0, sizeof(sps_pps));
	memset(&cb, 0, sizeof(cb));

	/* Warm up ISP 3A before recording video frames. */
	for (int n = 0; n < warmup_frames && !g_stop; n++) {
		unsigned int idx = 0;
		if (!dequeue_v4l2_frame(fd, &idx, NULL, false)) {
			if (g_stop)
				break;
			continue;
		}
		requeue_buffer(fd, idx, nplanes);
		(*captured_total)++;
	}
	if (g_stop)
		return false;

	memops = MemAdapterGetOpsS();
	if (!memops) {
		fprintf(stderr, "MemAdapterGetOpsS failed\n");
		goto cleanup;
	}
	if (CdcMemOpen(memops) != 0) {
		fprintf(stderr, "CdcMemOpen failed\n");
		goto cleanup;
	}
	mem_opened = true;

	pEnc = VencCreate(VENC_CODEC_H264);
	if (!pEnc) {
		fprintf(stderr, "VencCreate(H264) failed\n");
		goto cleanup;
	}

	prodMode.eProductMode = PRODUCT_STATIC_IPC;
	prodMode.nDstWidth = width;
	prodMode.nDstHeight = height;
	prodMode.nBitrate = bitrate;
	prodMode.nFrameRate = fps;
	VencSetParameter(pEnc, VENC_IndexParamProductCase, &prodMode);

	if (w_al != width || h_al != height) {
		confWin.en_force_conf = 1;
		confWin.left_offset = 0;
		confWin.right_offset = w_al - width;
		confWin.top_offset = 0;
		confWin.bottom_offset = h_al - height;
		VencSetParameter(pEnc, VENC_IndexParamForceConfWin, &confWin);
	}

	h264Param.sProfileLevel.nProfile = VENC_H264ProfileHigh;
	h264Param.sProfileLevel.nLevel = VENC_H264Level41;
	h264Param.bEntropyCodingCABAC = 1;
	h264Param.nFramerate = fps;
	h264Param.nSrcFramerate = fps;
	h264Param.nBitrate = bitrate;
	h264Param.nMaxKeyInterval = fps * 2;
	h264Param.nCodingMode = VENC_FRAME_CODING;
	h264Param.sQPRange.nMinqp = 15;
	h264Param.sQPRange.nMaxqp = 45;
	h264Param.sQPRange.nMinPqp = 15;
	h264Param.sQPRange.nMaxPqp = 45;
	h264Param.sQPRange.nQpInit = 28;
	h264Param.sRcParam.eRcMode = AW_CBR;

	VencSetParameter(pEnc, VENC_IndexParamSetVbvSize, &vbv_size);
	VencSetParameter(pEnc, VENC_IndexParamSetFrameLenThreshold,
			 &frame_len_thresh);
	VencSetParameter(pEnc, VENC_IndexParamH264Param, &h264Param);

	baseConfig.memops = memops;
	baseConfig.bOnlineMode = 1;
	baseConfig.bOnlineChannel = 0;
	baseConfig.nInputWidth = w_al;
	baseConfig.nInputHeight = h_al;
	baseConfig.nStride = w_al;
	baseConfig.nDstWidth = w_al;
	baseConfig.nDstHeight = h_al;
	baseConfig.eInputFormat = is_nv21 ? VENC_PIXEL_YVU420SP :
					    VENC_PIXEL_YUV420SP;
	baseConfig.eOutputFormat = VENC_OUTPUT_SAME_AS_INPUT;
	baseConfig.rec_lbc_mode = LBC_MODE_2_5X;
	baseConfig.nBsFrmBufNum = 16;

	ret = VencInit(pEnc, &baseConfig);
	if (ret != 0) {
		fprintf(stderr, "VencInit(H264) failed: %d\n", ret);
		goto cleanup;
	}

	ret = VencGetParameter(pEnc, VENC_IndexParamH264SPSPPS, &sps_pps);
	if (ret != 0 || !sps_pps.pBuffer || sps_pps.nLength == 0) {
		fprintf(stderr, "VencGetParameter(H264SPSPPS) failed: %d\n", ret);
		goto cleanup;
	}

	bufParam.nSizeY = w_al * h_al + 64;
	bufParam.nSizeC = w_al * h_al / 2 + 64;
	ret = VencAllocateInputBuf(pEnc, &bufParam, &inBuf);
	if (ret != 0) {
		fprintf(stderr, "VencAllocateInputBuf(H264) failed: %d\n", ret);
		goto cleanup;
	}

	cb.EventHandler = ve_event_handler;
	cb.InputBufferDone = ve_input_done;
	VencSetCallbacks(pEnc, &cb, &cb_state);

	fp = fopen(output, "wb");
	if (!fp) {
		fprintf(stderr, "cannot open %s: %s\n", output, strerror(errno));
		goto cleanup;
	}
	if (fwrite(sps_pps.pBuffer, 1, sps_pps.nLength, fp) != sps_pps.nLength) {
		fprintf(stderr, "failed writing SPS/PPS to %s\n", output);
		goto cleanup;
	}
	total_bytes += sps_pps.nLength;

	ret = VencStart(pEnc);
	if (ret != 0) {
		fprintf(stderr, "VencStart(H264) failed: %d\n", ret);
		goto cleanup;
	}
	started = true;

	t_stream_start = now_us();
	for (int n = 0; n < encode_frames && !g_stop; n++) {
		unsigned int idx = 0;
		Nv12View view;
		if (!dequeue_v4l2_frame(fd, &idx, &view, true)) {
			if (g_stop)
				break;
			continue;
		}
		(*captured_total)++;

		copy_nv12_to_ve_buf(inBuf.pAddrVirY, inBuf.pAddrVirC, w_al, h_al,
				    view.y, view.y_stride, view.uv,
				    view.uv_stride, view.width, view.height);
		requeue_buffer(fd, idx, nplanes);

		if (w_al != width || h_al != height) {
			inBuf.bEnableCorp = 1;
			inBuf.sCropInfo.nLeft = 0;
			inBuf.sCropInfo.nTop = 0;
			inBuf.sCropInfo.nWidth = (int)width;
			inBuf.sCropInfo.nHeight = (int)height;
		} else {
			inBuf.bEnableCorp = 0;
		}
		inBuf.nPts = (long long)n * (1000000LL / fps);
		inBuf.bNeedFlushCache = 1;

		int64_t t0 = now_us();
		cb_state.input_done.store(false, std::memory_order_release);
		ret = VencQueueInputBuf(pEnc, &inBuf);
		if (ret != 0) {
			fprintf(stderr, "VencQueueInputBuf(H264 #%d) failed: %d\n",
				n, ret);
			goto cleanup;
		}

		ret = -1;
		for (int tries = 0; tries < 500 && !g_stop; tries++) {
			ret = VencDequeueOutputBuf(pEnc, &outBuf);
			if (ret == 0)
				break;
			usleep(2000);
		}
		int64_t t1 = now_us();
		if (ret != 0) {
			fprintf(stderr, "VencDequeueOutputBuf(H264 #%d) failed: %d\n",
				n, ret);
			goto cleanup;
		}
		t_enc_sum += (t1 - t0);

		if (!write_venc_output(fp, outBuf, &total_bytes)) {
			fprintf(stderr, "failed writing H.264 frame %d\n", n);
			VencQueueOutputBuf(pEnc, &outBuf);
			goto cleanup;
		}
		VencQueueOutputBuf(pEnc, &outBuf);

		for (int tries = 0;
		     tries < 200 && !cb_state.input_done.load(std::memory_order_acquire);
		     tries++) {
			usleep(1000);
		}

		encoded++;
		if (encoded == encode_frames || (encoded % 10) == 0) {
			printf("VE HW H.264 frame %d/%d (size=%u+%u, key=%d)\n",
			       encoded, encode_frames, outBuf.nSize0,
			       outBuf.nSize1,
			       (outBuf.nFlag & VENC_BUFFERFLAG_KEYFRAME) ? 1 : 0);
		}
	}
	t_stream_end = now_us();

	fflush(fp);
	fclose(fp);
	fp = NULL;

	if (encoded > 0) {
		double avg_ms = (double)t_enc_sum / encoded / 1000.0;
		double wall_s = (t_stream_end - t_stream_start) / 1000000.0;
		printf("VE HW H.264 saved %s (%ux%u, %d frames, %zu bytes, "
		       "avg VE %.2f ms/frame, wall %.2f s / %.1f fps)\n",
		       output, width, height, encoded, total_bytes, avg_ms,
		       wall_s, wall_s > 0 ? encoded / wall_s : 0.0);
		ok = true;
	}

cleanup:
	if (fp)
		fclose(fp);
	if (started && pEnc)
		VencPause(pEnc);
	if (pEnc)
		VencDestroy(pEnc);
	if (mem_opened && memops)
		CdcMemClose(memops);
	return ok;
}

/* --------------------------------------------------------------------------
 * USB UVC Gadget streaming mode (VIN + ISP603 + CedarC VE MJPEG -> f_uvc)
 * -------------------------------------------------------------------------- */

struct UvcFrameDesc {
	unsigned int width;
	unsigned int height;
	uint32_t interval;       /* 100ns units (666666 = 15 fps) */
	uint32_t max_frame_size;
};

static const UvcFrameDesc g_uvc_frames[] = {
	{ 1920, 1080, 666666, 1048576 },
	{ 1280,  720, 666666,  786432 },
};

static const unsigned int g_uvc_frame_count =
	sizeof(g_uvc_frames) / sizeof(g_uvc_frames[0]);

struct UvcMmapBuf {
	void *start;
	size_t length;
};

struct UvcPipeline {
	int vin_fd;
	AWIspApi *isp_port;
	int isp_id;
	bool vin_stream_on;
	unsigned int vin_buf_count;
	unsigned int vin_nplanes;

	struct ScMemOpsS *memops;
	bool mem_opened;
	VideoEncoder *enc;
	bool enc_started;
	VencInputBuffer in_buf;
	HwEncCbState cb_state;
	unsigned int w_al;
	unsigned int h_al;
	unsigned int width;
	unsigned int height;
};

static int find_uvc_output_device(char *out_path, size_t out_len)
{
	for (int retry = 0; retry < 60 && !g_stop; retry++) {
		for (int i = 0; i < 16; i++) {
			char sys_name[64];
			char name_buf[64] = {0};
			snprintf(sys_name, sizeof(sys_name),
				 "/sys/class/video4linux/video%d/name", i);
			FILE *fp = fopen(sys_name, "r");
			if (!fp)
				continue;
			if (!fgets(name_buf, sizeof(name_buf), fp)) {
				fclose(fp);
				continue;
			}
			fclose(fp);
			/* Never touch VIN capture nodes while scanning for UVC gadget. */
			if (strstr(name_buf, "vin_video") != NULL)
				continue;

			char path[32];
			snprintf(path, sizeof(path), "/dev/video%d", i);
			int fd = open(path, O_RDWR | O_NONBLOCK);
			if (fd < 0)
				continue;
			struct v4l2_capability cap;
			memset(&cap, 0, sizeof(cap));
			if (ioctl(fd, VIDIOC_QUERYCAP, &cap) == 0) {
				uint32_t caps = (cap.capabilities & V4L2_CAP_DEVICE_CAPS) ?
					cap.device_caps : cap.capabilities;
				if (caps & V4L2_CAP_VIDEO_OUTPUT) {
					snprintf(out_path, out_len, "%s", path);
					printf("UVC: found output device %s (%s, %s)\n",
					       path, cap.driver, cap.card);
					return fd;
				}
			}
			close(fd);
		}
		usleep(50000);
	}
	return -1;
}

static void uvc_pipeline_stop(UvcPipeline *p)
{
	enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;

	if (p->enc_started && p->enc) {
		VencPause(p->enc);
		p->enc_started = false;
	}
	if (p->enc) {
		VencDestroy(p->enc);
		p->enc = NULL;
	}
	if (p->mem_opened && p->memops) {
		CdcMemClose(p->memops);
		p->mem_opened = false;
	}

	if (p->vin_stream_on && p->vin_fd >= 0) {
		ioctl(p->vin_fd, VIDIOC_STREAMOFF, &type);
		p->vin_stream_on = false;
	}
	if (p->isp_port && p->isp_id >= 0) {
		p->isp_port->ispStop(p->isp_id);
		p->isp_id = -1;
	}
	if (p->isp_port) {
		if (p->isp_port->ispApiUnInit)
			p->isp_port->ispApiUnInit();
		DestroyAWIspApi(p->isp_port);
		p->isp_port = NULL;
	}
	for (unsigned int i = 0; i < p->vin_buf_count; i++) {
		for (unsigned int pl = 0; pl < MAX_PLANES; pl++) {
			if (g_buffers[i].start[pl] &&
			    g_buffers[i].start[pl] != MAP_FAILED) {
				munmap(g_buffers[i].start[pl],
				       g_buffers[i].length[pl]);
				g_buffers[i].start[pl] = NULL;
			}
		}
	}
	if (p->vin_fd >= 0) {
		struct v4l2_requestbuffers req;
		memset(&req, 0, sizeof(req));
		req.count = 0;
		req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
		req.memory = V4L2_MEMORY_MMAP;
		ioctl(p->vin_fd, VIDIOC_REQBUFS, &req);
		close(p->vin_fd);
		p->vin_fd = -1;
	}
	p->vin_buf_count = 0;
}

static bool uvc_pipeline_start(UvcPipeline *p, const char *vin_dev,
			       unsigned int width, unsigned int height,
			       int fps, int quality)
{
	p->vin_fd = -1;
	p->isp_port = NULL;
	p->isp_id = -1;
	p->vin_stream_on = false;
	p->vin_buf_count = 0;
	p->vin_nplanes = 0;
	p->memops = NULL;
	p->mem_opened = false;
	p->enc = NULL;
	p->enc_started = false;
	memset(&p->in_buf, 0, sizeof(p->in_buf));
	p->cb_state.input_done.store(false, std::memory_order_relaxed);
	p->w_al = 0;
	p->h_al = 0;
	p->width = width;
	p->height = height;

	p->vin_fd = open(vin_dev, O_RDWR | O_NONBLOCK);
	if (p->vin_fd < 0) {
		fprintf(stderr, "UVC: cannot open %s: %s\n", vin_dev,
			strerror(errno));
		return false;
	}

	struct v4l2_input input;
	memset(&input, 0, sizeof(input));
	input.index = 0;
	input.type = V4L2_INPUT_TYPE_CAMERA;
	ioctl(p->vin_fd, VIDIOC_S_INPUT, &input);

	int sensor_type = -1;
	bool have_sensor_type = get_sensor_type(p->vin_fd, &sensor_type);
	int vid_idx = parse_video_index(vin_dev);
	if (have_sensor_type && sensor_type == V4L2_SENSOR_TYPE_RAW) {
		p->isp_port = CreateAWIspApi();
		if (p->isp_port && p->isp_port->ispApiInit)
			p->isp_port->ispApiInit();
	}

	set_fps(p->vin_fd, fps);
	if (!set_format(p->vin_fd, (int)width, (int)height, &g_fmt))
		goto fail;

	struct v4l2_requestbuffers req;
	memset(&req, 0, sizeof(req));
	req.count = BUFFER_COUNT;
	req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
	req.memory = V4L2_MEMORY_MMAP;
	if (ioctl(p->vin_fd, VIDIOC_REQBUFS, &req) < 0) {
		fprintf(stderr, "UVC: VIN REQBUFS failed: %s\n", strerror(errno));
		goto fail;
	}
	p->vin_buf_count = req.count;
	p->vin_nplanes = g_fmt.fmt.pix_mp.num_planes;
	memset(g_buffers, 0, sizeof(g_buffers));

	for (unsigned int i = 0; i < p->vin_buf_count; i++) {
		struct v4l2_buffer buf;
		struct v4l2_plane planes[MAX_PLANES];
		memset(&buf, 0, sizeof(buf));
		memset(planes, 0, sizeof(planes));
		buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
		buf.memory = V4L2_MEMORY_MMAP;
		buf.index = i;
		buf.length = p->vin_nplanes;
		buf.m.planes = planes;
		if (ioctl(p->vin_fd, VIDIOC_QUERYBUF, &buf) < 0)
			goto fail;
		g_buffers[i].nplanes = p->vin_nplanes;
		for (unsigned int pl = 0; pl < p->vin_nplanes; pl++) {
			g_buffers[i].length[pl] = planes[pl].length;
			g_buffers[i].start[pl] = mmap(NULL, planes[pl].length,
				PROT_READ | PROT_WRITE, MAP_SHARED, p->vin_fd,
				planes[pl].m.mem_offset);
			if (g_buffers[i].start[pl] == MAP_FAILED) {
				g_buffers[i].start[pl] = NULL;
				goto fail;
			}
		}
	}

	if (!queue_all_buffers(p->vin_fd, p->vin_buf_count, p->vin_nplanes))
		goto fail;

	{
		enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
		if (ioctl(p->vin_fd, VIDIOC_STREAMON, &type) < 0) {
			fprintf(stderr, "UVC: VIN STREAMON failed: %s\n",
				strerror(errno));
			goto fail;
		}
		p->vin_stream_on = true;
	}

	if (p->isp_port) {
		p->isp_id = p->isp_port->ispGetIspId(vid_idx);
		if (p->isp_id >= 0 && p->isp_port->ispStart(p->isp_id) < 0)
			p->isp_id = -1;
	}

	/* Quick 3-frame warmup so ISP 3A initializes before streaming. */
	for (int n = 0; n < 3 && !g_stop; n++) {
		unsigned int idx = 0;
		if (dequeue_v4l2_frame(p->vin_fd, &idx, NULL, false))
			requeue_buffer(p->vin_fd, idx, p->vin_nplanes);
	}

	p->memops = MemAdapterGetOpsS();
	if (!p->memops || CdcMemOpen(p->memops) != 0) {
		fprintf(stderr, "UVC: CdcMemOpen failed\n");
		goto fail;
	}
	p->mem_opened = true;

	p->enc = VencCreate(VENC_CODEC_JPEG);
	if (!p->enc) {
		fprintf(stderr, "UVC: VencCreate(JPEG) failed\n");
		goto fail;
	}

	{
		unsigned int vbv_size = 3 * 1024 * 1024;
		int jpeg_mode = 1;
		unsigned int actual_w = g_fmt.fmt.pix_mp.width;
		unsigned int actual_h = g_fmt.fmt.pix_mp.height;
		uint32_t fourcc = g_fmt.fmt.pix_mp.pixelformat;
		bool is_nv21 = (fourcc == V4L2_PIX_FMT_NV21 ||
				fourcc == V4L2_PIX_FMT_NV21M);
		VencBaseConfig baseConfig;
		VencAllocateBufferParam bufParam;
		VencCbType cb;

		p->width = actual_w;
		p->height = actual_h;
		p->w_al = ALIGN16(actual_w);
		p->h_al = ALIGN16(actual_h);

		VencSetParameter(p->enc, VENC_IndexParamSetVbvSize, &vbv_size);
		VencSetParameter(p->enc, VENC_IndexParamJpegEncMode, &jpeg_mode);
		VencSetParameter(p->enc, VENC_IndexParamJpegQuality, &quality);
		VencSetParameter(p->enc, VENC_IndexParamFramerate, &fps);

		memset(&baseConfig, 0, sizeof(baseConfig));
		baseConfig.memops = p->memops;
		baseConfig.bOnlineMode = 1;
		baseConfig.bOnlineChannel = 0;
		baseConfig.nInputWidth = actual_w;
		baseConfig.nInputHeight = actual_h;
		baseConfig.nStride = p->w_al;
		baseConfig.nDstWidth = actual_w;
		baseConfig.nDstHeight = actual_h;
		baseConfig.eInputFormat = is_nv21 ? VENC_PIXEL_YVU420SP :
						    VENC_PIXEL_YUV420SP;
		baseConfig.eOutputFormat = VENC_OUTPUT_SAME_AS_INPUT;
		baseConfig.nBsFrmBufNum = 8;

		if (VencInit(p->enc, &baseConfig) != 0) {
			fprintf(stderr, "UVC: VencInit(JPEG) failed\n");
			goto fail;
		}

		memset(&bufParam, 0, sizeof(bufParam));
		bufParam.nSizeY = p->w_al * p->h_al + 64;
		bufParam.nSizeC = p->w_al * p->h_al / 2 + 64;
		if (VencAllocateInputBuf(p->enc, &bufParam, &p->in_buf) != 0) {
			fprintf(stderr, "UVC: VencAllocateInputBuf failed\n");
			goto fail;
		}

		memset(&cb, 0, sizeof(cb));
		cb.EventHandler = ve_event_handler;
		cb.InputBufferDone = ve_input_done;
		VencSetCallbacks(p->enc, &cb, &p->cb_state);

		if (VencStart(p->enc) != 0) {
			fprintf(stderr, "UVC: VencStart(JPEG) failed\n");
			goto fail;
		}
		p->enc_started = true;
	}

	printf("UVC: pipeline started (%ux%u @ %d fps, quality=%d)\n",
	       p->width, p->height, fps, quality);
	return true;

fail:
	uvc_pipeline_stop(p);
	return false;
}

static size_t uvc_pipeline_encode_frame(UvcPipeline *p, uint8_t *dst,
					size_t dst_cap, int64_t pts)
{
	unsigned int idx = 0;
	Nv12View view;
	VencOutputBuffer outBuf;
	int ret;

	if (!dequeue_v4l2_frame(p->vin_fd, &idx, &view, true))
		return 0;

	copy_nv12_to_ve_buf(p->in_buf.pAddrVirY, p->in_buf.pAddrVirC,
			    p->w_al, p->h_al, view.y, view.y_stride,
			    view.uv, view.uv_stride, view.width, view.height);
	requeue_buffer(p->vin_fd, idx, p->vin_nplanes);

	p->in_buf.bEnableCorp = 0;
	p->in_buf.nPts = pts;
	p->in_buf.bNeedFlushCache = 1;
	p->cb_state.input_done.store(false, std::memory_order_release);

	if (VencQueueInputBuf(p->enc, &p->in_buf) != 0)
		return 0;

	ret = -1;
	for (int tries = 0; tries < 250 && !g_stop; tries++) {
		ret = VencDequeueOutputBuf(p->enc, &outBuf);
		if (ret == 0)
			break;
		usleep(2000);
	}
	if (ret != 0)
		return 0;

	size_t total = (size_t)outBuf.nSize0 + outBuf.nSize1 + outBuf.nSize2;
	size_t copied = 0;
	if (total > 0 && total <= dst_cap) {
		if (outBuf.nSize0 && outBuf.pData0) {
			memcpy(dst + copied, outBuf.pData0, outBuf.nSize0);
			copied += outBuf.nSize0;
		}
		if (outBuf.nSize1 && outBuf.pData1) {
			memcpy(dst + copied, outBuf.pData1, outBuf.nSize1);
			copied += outBuf.nSize1;
		}
		if (outBuf.nSize2 && outBuf.pData2) {
			memcpy(dst + copied, outBuf.pData2, outBuf.nSize2);
			copied += outBuf.nSize2;
		}
	}
	VencQueueOutputBuf(p->enc, &outBuf);

	for (int tries = 0;
	     tries < 100 && !p->cb_state.input_done.load(std::memory_order_acquire);
	     tries++) {
		usleep(1000);
	}
	return copied;
}

static void uvc_fill_ctrl(struct uvc_streaming_control *ctrl,
			  unsigned int frame_idx)
{
	if (frame_idx >= g_uvc_frame_count)
		frame_idx = 0;
	memset(ctrl, 0, sizeof(*ctrl));
	ctrl->bmHint = 1;
	ctrl->bFormatIndex = 1;
	ctrl->bFrameIndex = (uint8_t)(frame_idx + 1);
	ctrl->dwFrameInterval = g_uvc_frames[frame_idx].interval;
	ctrl->dwMaxVideoFrameSize = g_uvc_frames[frame_idx].max_frame_size;
	ctrl->dwMaxPayloadTransferSize = 1024;
	ctrl->bmFramingInfo = 3;
	ctrl->bPreferedVersion = 1;
	ctrl->bMinVersion = 1;
	ctrl->bMaxVersion = 1;
}

static int run_uvc_gadget(const char *vin_dev, const char *uvc_dev_opt,
			  int fps, int quality)
{
	char uvc_path[64];
	int uvc_fd = -1;

	if (uvc_dev_opt && uvc_dev_opt[0]) {
		snprintf(uvc_path, sizeof(uvc_path), "%s", uvc_dev_opt);
		uvc_fd = open(uvc_path, O_RDWR | O_NONBLOCK);
	} else {
		uvc_fd = find_uvc_output_device(uvc_path, sizeof(uvc_path));
	}
	if (uvc_fd < 0) {
		fprintf(stderr, "UVC: no UVC gadget V4L2 output device found\n");
		return 1;
	}

	struct uvc_streaming_control probe_ctrl, commit_ctrl;
	uvc_fill_ctrl(&probe_ctrl, 0);
	uvc_fill_ctrl(&commit_ctrl, 0);
	int pending_cs = 0;

	static const uint32_t ev_types[] = {
		UVC_EVENT_CONNECT,
		UVC_EVENT_DISCONNECT,
		UVC_EVENT_STREAMON,
		UVC_EVENT_STREAMOFF,
		UVC_EVENT_SETUP,
		UVC_EVENT_DATA,
	};
	for (size_t i = 0; i < sizeof(ev_types) / sizeof(ev_types[0]); i++) {
		struct v4l2_event_subscription sub;
		memset(&sub, 0, sizeof(sub));
		sub.type = ev_types[i];
		ioctl(uvc_fd, VIDIOC_SUBSCRIBE_EVENT, &sub);
	}

	UvcPipeline pipe{};
	pipe.vin_fd = -1;
	pipe.isp_id = -1;

	const unsigned int kUvcBufCount = 2;
	UvcMmapBuf uvc_bufs[2];
	memset(uvc_bufs, 0, sizeof(uvc_bufs));
	unsigned int uvc_nbufs = 0;
	bool streaming = false;
	uint64_t frame_cnt = 0;

	auto stop_uvc_stream = [&]() {
		if (streaming) {
			enum v4l2_buf_type t = V4L2_BUF_TYPE_VIDEO_OUTPUT;
			ioctl(uvc_fd, VIDIOC_STREAMOFF, &t);
			streaming = false;
		}
		for (unsigned int i = 0; i < uvc_nbufs; i++) {
			if (uvc_bufs[i].start && uvc_bufs[i].start != MAP_FAILED) {
				munmap(uvc_bufs[i].start, uvc_bufs[i].length);
				uvc_bufs[i].start = NULL;
			}
		}
		if (uvc_nbufs > 0) {
			struct v4l2_requestbuffers req;
			memset(&req, 0, sizeof(req));
			req.count = 0;
			req.type = V4L2_BUF_TYPE_VIDEO_OUTPUT;
			req.memory = V4L2_MEMORY_MMAP;
			ioctl(uvc_fd, VIDIOC_REQBUFS, &req);
			uvc_nbufs = 0;
		}
		uvc_pipeline_stop(&pipe);
		if (frame_cnt > 0) {
			printf("UVC: stream stopped after %llu frames\n",
			       (unsigned long long)frame_cnt);
			frame_cnt = 0;
		}
	};

	printf("UVC: listening on %s (idle until host opens webcam)\n", uvc_path);

	while (!g_stop) {
		struct pollfd pfd;
		pfd.fd = uvc_fd;
		pfd.events = POLLPRI | (streaming ? POLLOUT : 0);
		pfd.revents = 0;

		int ret = poll(&pfd, 1, 500);
		if (ret < 0) {
			if (errno == EINTR)
				continue;
			fprintf(stderr, "UVC: poll error: %s\n", strerror(errno));
			break;
		}
		if (ret == 0)
			continue;

		if (pfd.revents & POLLPRI) {
			struct v4l2_event v4l2_ev;
			memset(&v4l2_ev, 0, sizeof(v4l2_ev));
			if (ioctl(uvc_fd, VIDIOC_DQEVENT, &v4l2_ev) < 0)
				continue;

			struct uvc_event *uev = (struct uvc_event *)v4l2_ev.u.data;
			struct uvc_request_data resp;
			memset(&resp, 0, sizeof(resp));
			resp.length = -EL2HLT;
			bool send_resp = false;

			switch (v4l2_ev.type) {
			case UVC_EVENT_CONNECT:
				printf("UVC: host connected (speed=%d)\n",
				       uev->speed);
				break;

			case UVC_EVENT_DISCONNECT:
				printf("UVC: host disconnected\n");
				stop_uvc_stream();
				break;

			case UVC_EVENT_SETUP: {
				send_resp = true;
				uint8_t rtype = uev->req.bRequestType;
				uint8_t req_code = uev->req.bRequest;
				uint8_t cs = (uint8_t)(uev->req.wValue >> 8);
				uint16_t wlen = uev->req.wLength;

				if ((rtype & USB_TYPE_MASK) == USB_TYPE_CLASS &&
				    (rtype & USB_RECIP_MASK) == USB_RECIP_INTERFACE &&
				    (cs == UVC_VS_PROBE_CONTROL ||
				     cs == UVC_VS_COMMIT_CONTROL)) {
					int ctrl_len = (int)sizeof(struct uvc_streaming_control);
					if (wlen > 0 && wlen < (uint16_t)ctrl_len)
						ctrl_len = wlen;
					switch (req_code) {
					case UVC_SET_CUR:
						pending_cs = cs;
						resp.length = ctrl_len;
						break;
					case UVC_GET_CUR:
						memcpy(resp.data,
						       (cs == UVC_VS_PROBE_CONTROL) ?
						       &probe_ctrl : &commit_ctrl,
						       ctrl_len);
						resp.length = ctrl_len;
						break;
					case UVC_GET_MIN:
					case UVC_GET_MAX:
					case UVC_GET_DEF: {
						struct uvc_streaming_control tmp;
						uvc_fill_ctrl(&tmp, 0);
						memcpy(resp.data, &tmp, ctrl_len);
						resp.length = ctrl_len;
						break;
					}
					case UVC_GET_RES:
						memset(resp.data, 0, ctrl_len);
						resp.length = ctrl_len;
						break;
					case UVC_GET_LEN:
						resp.data[0] = (uint8_t)sizeof(struct uvc_streaming_control);
						resp.data[1] = 0;
						resp.length = 2;
						break;
					case UVC_GET_INFO:
						resp.data[0] = 0x03;
						resp.length = 1;
						break;
					default:
						resp.length = -EL2HLT;
						break;
					}
				}
				break;
			}

			case UVC_EVENT_DATA: {
				struct uvc_streaming_control *in =
					(struct uvc_streaming_control *)uev->data.data;
				unsigned int fidx = 0;
				if (in->bFrameIndex >= 1 &&
				    in->bFrameIndex <= g_uvc_frame_count)
					fidx = in->bFrameIndex - 1;
				struct uvc_streaming_control *dst =
					(pending_cs == UVC_VS_COMMIT_CONTROL) ?
					&commit_ctrl : &probe_ctrl;
				uvc_fill_ctrl(dst, fidx);
				if (pending_cs == UVC_VS_COMMIT_CONTROL) {
					printf("UVC: commit %ux%u MJPEG\n",
					       g_uvc_frames[fidx].width,
					       g_uvc_frames[fidx].height);
				}
				break;
			}

			case UVC_EVENT_STREAMON: {
				stop_uvc_stream();
				unsigned int fidx = 0;
				if (commit_ctrl.bFrameIndex >= 1 &&
				    commit_ctrl.bFrameIndex <= g_uvc_frame_count)
					fidx = commit_ctrl.bFrameIndex - 1;
				unsigned int w = g_uvc_frames[fidx].width;
				unsigned int h = g_uvc_frames[fidx].height;
				uint32_t max_sz = g_uvc_frames[fidx].max_frame_size;

				struct v4l2_format fmt;
				memset(&fmt, 0, sizeof(fmt));
				fmt.type = V4L2_BUF_TYPE_VIDEO_OUTPUT;
				fmt.fmt.pix.width = w;
				fmt.fmt.pix.height = h;
				fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_MJPEG;
				fmt.fmt.pix.field = V4L2_FIELD_NONE;
				fmt.fmt.pix.sizeimage = max_sz;
				if (ioctl(uvc_fd, VIDIOC_S_FMT, &fmt) < 0) {
					fprintf(stderr, "UVC: S_FMT failed: %s\n",
						strerror(errno));
					break;
				}

				struct v4l2_requestbuffers req;
				memset(&req, 0, sizeof(req));
				req.count = kUvcBufCount;
				req.type = V4L2_BUF_TYPE_VIDEO_OUTPUT;
				req.memory = V4L2_MEMORY_MMAP;
				if (ioctl(uvc_fd, VIDIOC_REQBUFS, &req) < 0 ||
				    req.count < 1) {
					fprintf(stderr, "UVC: REQBUFS failed: %s\n",
						strerror(errno));
					break;
				}
				uvc_nbufs = req.count > kUvcBufCount ?
					    kUvcBufCount : req.count;

				bool map_ok = true;
				for (unsigned int i = 0; i < uvc_nbufs; i++) {
					struct v4l2_buffer b;
					memset(&b, 0, sizeof(b));
					b.type = V4L2_BUF_TYPE_VIDEO_OUTPUT;
					b.memory = V4L2_MEMORY_MMAP;
					b.index = i;
					if (ioctl(uvc_fd, VIDIOC_QUERYBUF, &b) < 0) {
						map_ok = false;
						break;
					}
					uvc_bufs[i].length = b.length;
					uvc_bufs[i].start = mmap(NULL, b.length,
						PROT_READ | PROT_WRITE, MAP_SHARED,
						uvc_fd, b.m.offset);
					if (uvc_bufs[i].start == MAP_FAILED) {
						uvc_bufs[i].start = NULL;
						map_ok = false;
						break;
					}
				}
				if (!map_ok ||
				    !uvc_pipeline_start(&pipe, vin_dev, w, h,
							fps, quality)) {
					stop_uvc_stream();
					break;
				}

				/* Pre-queue initial MJPEG frames before STREAMON. */
				bool q_ok = true;
				for (unsigned int i = 0; i < uvc_nbufs; i++) {
					size_t len = uvc_pipeline_encode_frame(
						&pipe, (uint8_t *)uvc_bufs[i].start,
						uvc_bufs[i].length,
						(int64_t)(frame_cnt++ * (1000000LL / fps)));
					if (len == 0) {
						q_ok = false;
						break;
					}
					struct v4l2_buffer b;
					memset(&b, 0, sizeof(b));
					b.type = V4L2_BUF_TYPE_VIDEO_OUTPUT;
					b.memory = V4L2_MEMORY_MMAP;
					b.index = i;
					b.bytesused = (uint32_t)len;
					if (ioctl(uvc_fd, VIDIOC_QBUF, &b) < 0) {
						q_ok = false;
						break;
					}
				}
				if (!q_ok) {
					stop_uvc_stream();
					break;
				}

				enum v4l2_buf_type t = V4L2_BUF_TYPE_VIDEO_OUTPUT;
				if (ioctl(uvc_fd, VIDIOC_STREAMON, &t) < 0) {
					fprintf(stderr, "UVC: STREAMON failed: %s\n",
						strerror(errno));
					stop_uvc_stream();
					break;
				}
				streaming = true;
				printf("UVC: streaming live %ux%u MJPEG\n", w, h);
				break;
			}

			case UVC_EVENT_STREAMOFF:
				stop_uvc_stream();
				break;

			default:
				break;
			}

			if (send_resp)
				ioctl(uvc_fd, UVCIOC_SEND_RESPONSE, &resp);
		}

		if (streaming && (pfd.revents & POLLOUT)) {
			struct v4l2_buffer b;
			memset(&b, 0, sizeof(b));
			b.type = V4L2_BUF_TYPE_VIDEO_OUTPUT;
			b.memory = V4L2_MEMORY_MMAP;
			if (ioctl(uvc_fd, VIDIOC_DQBUF, &b) < 0) {
				if (errno != EAGAIN) {
					fprintf(stderr, "UVC: DQBUF error: %s\n",
						strerror(errno));
					stop_uvc_stream();
				}
				continue;
			}
			if (b.index >= uvc_nbufs)
				continue;

			size_t len = uvc_pipeline_encode_frame(
				&pipe, (uint8_t *)uvc_bufs[b.index].start,
				uvc_bufs[b.index].length,
				(int64_t)(frame_cnt * (1000000LL / fps)));
			if (len == 0) {
				stop_uvc_stream();
				continue;
			}
			/* Check if host sent STREAMOFF/DISCONNECT while encoding so we do
			 * not queue onto a disabled ISOC endpoint in Linux 5.4 f_uvc. */
			{
				struct pollfd pri_pfd;
				pri_pfd.fd = uvc_fd;
				pri_pfd.events = POLLPRI;
				pri_pfd.revents = 0;
				if (poll(&pri_pfd, 1, 0) > 0 &&
				    (pri_pfd.revents & POLLPRI)) {
					continue;
				}
			}
			b.bytesused = (uint32_t)len;
			if (ioctl(uvc_fd, VIDIOC_QBUF, &b) < 0) {
				fprintf(stderr, "UVC: QBUF error: %s\n",
					strerror(errno));
				stop_uvc_stream();
				continue;
			}
			frame_cnt++;
			if ((frame_cnt % 30) == 0) {
				printf("UVC: streamed %llu frames (last=%zu B)\n",
				       (unsigned long long)frame_cnt, len);
			}
		}
	}

	stop_uvc_stream();
	close(uvc_fd);
	return 0;
}

int main(int argc, char **argv)
{
	const char *device = DEFAULT_DEVICE;
	const char *output = NULL;
	const char *uvc_dev = NULL;
	int req_width = DEFAULT_WIDTH;
	int req_height = DEFAULT_HEIGHT;
	int req_fps = DEFAULT_FPS;
	int req_frames = -1;
	int warmup_frames = DEFAULT_WARMUP_H264;
	int quality = DEFAULT_JPEG_QUALITY;
	int bitrate = DEFAULT_BITRATE;
	bool quality_set = false;
	CaptureMode mode = MODE_OPENCV;

	/* Declared before any goto target so C++ jump rules permit cleanup. */
	int fd = -1;
	AWIspApi *isp_port = NULL;
	int isp_id = -1;
	bool stream_on = false;
	enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
	bool buffers_requested = false;
	unsigned int buffer_count = 0;
	struct v4l2_requestbuffers req;
	cv::Mat bgr;
	std::vector<uint8_t> raw_y;
	std::vector<uint8_t> raw_uv;
	unsigned int raw_width = 0;
	unsigned int raw_height = 0;
	bool raw_is_nv21 = false;
	int captured = 0;
	bool saved = false;
	int ret_code = 1;
	int sensor_type = -1;
	bool have_sensor_type = false;
	int vid_idx = 0;
	unsigned int nplanes = 0;

	signal(SIGINT, on_signal);
	signal(SIGTERM, on_signal);
	setvbuf(stdout, NULL, _IONBF, 0);
	setvbuf(stderr, NULL, _IONBF, 0);

	static const struct option long_opts[] = {
		{"device",  required_argument, NULL, 'd'},
		{"output",  required_argument, NULL, 'o'},
		{"width",   required_argument, NULL, 'W'},
		{"height",  required_argument, NULL, 'H'},
		{"fps",     required_argument, NULL, 'f'},
		{"frames",  required_argument, NULL, 'n'},
		{"hw-jpeg", no_argument,       NULL, 'J'},
		{"h264",    no_argument,       NULL, 'V'},
		{"uvc",     no_argument,       NULL, 'U'},
		{"uvc-dev", required_argument, NULL, 1001},
		{"warmup",  required_argument, NULL, 'w'},
		{"quality", required_argument, NULL, 'q'},
		{"bitrate", required_argument, NULL, 'b'},
		{"help",    no_argument,       NULL, 'h'},
		{NULL, 0, NULL, 0},
	};

	int opt;
	while ((opt = getopt_long(argc, argv, "d:o:W:H:f:n:JVUw:q:b:h",
				  long_opts, NULL)) != -1) {
		switch (opt) {
		case 'd': device = optarg; break;
		case 'o': output = optarg; break;
		case 'W': req_width = atoi(optarg); break;
		case 'H': req_height = atoi(optarg); break;
		case 'f': req_fps = atoi(optarg); break;
		case 'n': req_frames = atoi(optarg); break;
		case 'J': mode = MODE_HW_JPEG; break;
		case 'V': mode = MODE_HW_H264; break;
		case 'U': mode = MODE_HW_UVC; break;
		case 1001: uvc_dev = optarg; break;
		case 'w': warmup_frames = atoi(optarg); break;
		case 'q': quality = atoi(optarg); quality_set = true; break;
		case 'b': bitrate = atoi(optarg); break;
		case 'h': usage(argv[0]); return 0;
		default: usage(argv[0]); return 1;
		}
	}

	if (mode == MODE_HW_UVC) {
		int uvc_q = quality_set ? quality : 75;
		if (uvc_q < 1) uvc_q = 1;
		if (uvc_q > 100) uvc_q = 100;
		return run_uvc_gadget(device, uvc_dev, req_fps, uvc_q);
	}

	if (!output)
		output = (mode == MODE_HW_H264) ? DEFAULT_OUTPUT_H264 :
						  DEFAULT_OUTPUT_IMG;
	if (req_frames < 0)
		req_frames = (mode == MODE_HW_H264) ? DEFAULT_FRAMES_H264 :
						      DEFAULT_FRAMES_IMG;
	if (quality < 1)
		quality = 1;
	if (quality > 100)
		quality = 100;

	if (req_width <= 0 || req_height <= 0 || req_fps <= 0 ||
	    req_frames <= 0 || warmup_frames < 0 || bitrate <= 0) {
		fprintf(stderr, "invalid width/height/fps/frames/warmup/bitrate\n");
		return 1;
	}

	if (make_parent_dirs(output) < 0) {
		fprintf(stderr, "cannot create output directory for %s: %s\n",
			output, strerror(errno));
		return 1;
	}

	fd = open(device, O_RDWR | O_NONBLOCK);
	if (fd < 0) {
		fprintf(stderr, "cannot open %s: %s\n", device, strerror(errno));
		return 1;
	}

	struct v4l2_capability cap;
	memset(&cap, 0, sizeof(cap));
	if (ioctl(fd, VIDIOC_QUERYCAP, &cap) < 0) {
		fprintf(stderr, "VIDIOC_QUERYCAP failed: %s\n", strerror(errno));
		goto out;
	}
	printf("device: %s (%s, %s)\n", device, cap.driver, cap.card);
	if (!(cap.capabilities & V4L2_CAP_VIDEO_CAPTURE_MPLANE)) {
		fprintf(stderr, "%s has no mplane capture capability (0x%x)\n",
			device, cap.capabilities);
		goto out;
	}

	struct v4l2_input input;
	memset(&input, 0, sizeof(input));
	input.index = 0;
	input.type = V4L2_INPUT_TYPE_CAMERA;
	if (ioctl(fd, VIDIOC_S_INPUT, &input) < 0)
		fprintf(stderr, "warning: VIDIOC_S_INPUT failed: %s\n",
			strerror(errno));

	have_sensor_type = get_sensor_type(fd, &sensor_type);
	if (have_sensor_type)
		printf("sensor type control: %d (%s)\n", sensor_type,
		       sensor_type == V4L2_SENSOR_TYPE_RAW ? "RAW" : "YUV");

	vid_idx = parse_video_index(device);
	if (have_sensor_type && sensor_type == V4L2_SENSOR_TYPE_RAW) {
		isp_port = CreateAWIspApi();
		if (!isp_port) {
			fprintf(stderr, "CreateAWIspApi failed\n");
			goto out;
		}
		if (isp_port->ispApiInit)
			isp_port->ispApiInit();
	}

	set_fps(fd, req_fps);

	if (!set_format(fd, req_width, req_height, &g_fmt))
		goto out;

	memset(&req, 0, sizeof(req));
	req.count = BUFFER_COUNT;
	req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
	req.memory = V4L2_MEMORY_MMAP;
	if (ioctl(fd, VIDIOC_REQBUFS, &req) < 0) {
		fprintf(stderr, "VIDIOC_REQBUFS failed: %s\n", strerror(errno));
		goto out;
	}
	buffers_requested = true;
	if (req.count < 1 || req.count > BUFFER_COUNT) {
		fprintf(stderr, "unexpected buffer count %u\n", req.count);
		goto out;
	}
	buffer_count = req.count;

	memset(g_buffers, 0, sizeof(g_buffers));
	nplanes = g_fmt.fmt.pix_mp.num_planes;
	for (unsigned int i = 0; i < buffer_count; i++) {
		struct v4l2_buffer buf;
		struct v4l2_plane planes[MAX_PLANES];

		memset(&buf, 0, sizeof(buf));
		memset(planes, 0, sizeof(planes));
		buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
		buf.memory = V4L2_MEMORY_MMAP;
		buf.index = i;
		buf.length = nplanes;
		buf.m.planes = planes;
		if (ioctl(fd, VIDIOC_QUERYBUF, &buf) < 0) {
			fprintf(stderr, "VIDIOC_QUERYBUF(%u) failed: %s\n", i,
				strerror(errno));
			goto out;
		}
		g_buffers[i].nplanes = nplanes;
		for (unsigned int p = 0; p < nplanes; p++) {
			g_buffers[i].length[p] = planes[p].length;
			g_buffers[i].start[p] = mmap(NULL, planes[p].length,
				PROT_READ | PROT_WRITE, MAP_SHARED, fd,
				planes[p].m.mem_offset);
			if (g_buffers[i].start[p] == MAP_FAILED) {
				fprintf(stderr, "mmap buffer %u plane %u failed: %s\n",
					i, p, strerror(errno));
				g_buffers[i].start[p] = NULL;
				goto out;
			}
		}
	}

	if (!queue_all_buffers(fd, buffer_count, nplanes))
		goto out;

	if (ioctl(fd, VIDIOC_STREAMON, &type) < 0) {
		fprintf(stderr, "VIDIOC_STREAMON failed: %s\n", strerror(errno));
		goto out;
	}
	stream_on = true;

	if (isp_port) {
		isp_id = isp_port->ispGetIspId(vid_idx);
		printf("ispGetIspId(%d) = %d\n", vid_idx, isp_id);
		if (isp_id >= 0) {
			int ret = isp_port->ispStart(isp_id);
			if (ret < 0) {
				fprintf(stderr, "ispStart(%d) failed: %d\n",
					isp_id, ret);
				isp_id = -1;
			}
		} else {
			fprintf(stderr, "warning: no ISP bound to video%d\n",
				vid_idx);
		}
	}

	if (mode == MODE_HW_H264) {
		saved = encode_hw_h264_stream(fd, warmup_frames, req_frames,
					      req_fps, bitrate, output,
					      &captured);
		goto out;
	}

	for (int n = 0; n < req_frames && !g_stop; n++) {
		bool is_last = ((n + 1) == req_frames);
		unsigned int idx = 0;
		Nv12View view;
		if (!dequeue_v4l2_frame(fd, &idx, &view, is_last)) {
			if (g_stop)
				break;
			continue;
		}
		if (is_last) {
			if (mode == MODE_OPENCV) {
				nv12_to_bgr(view, bgr);
			} else if (mode == MODE_HW_JPEG) {
				raw_width = view.width;
				raw_height = view.height;
				raw_is_nv21 = view.is_nv21;
				raw_y.resize((size_t)raw_width * raw_height);
				raw_uv.resize((size_t)raw_width * (raw_height / 2));
				for (unsigned int r = 0; r < raw_height; r++) {
					memcpy(raw_y.data() + (size_t)r * raw_width,
					       view.y + (size_t)r * view.y_stride,
					       raw_width);
				}
				for (unsigned int r = 0; r < raw_height / 2; r++) {
					memcpy(raw_uv.data() + (size_t)r * raw_width,
					       view.uv + (size_t)r * view.uv_stride,
					       raw_width);
				}
			}
		}
		requeue_buffer(fd, idx, nplanes);
		captured++;
		if (is_last || (n % 5) == 4)
			printf("captured frame %d/%d\n", n + 1, req_frames);
	}

	/* Tear down VIN/ISP/V4L2 before encoding to maximize free DRAM/ION. */
	if (stream_on) {
		ioctl(fd, VIDIOC_STREAMOFF, &type);
		stream_on = false;
	}
	if (isp_port && isp_id >= 0) {
		isp_port->ispStop(isp_id);
		isp_id = -1;
	}
	if (isp_port) {
		if (isp_port->ispApiUnInit)
			isp_port->ispApiUnInit();
		DestroyAWIspApi(isp_port);
		isp_port = NULL;
	}
	for (unsigned int i = 0; i < buffer_count; i++) {
		for (unsigned int p = 0; p < MAX_PLANES; p++) {
			if (g_buffers[i].start[p] &&
			    g_buffers[i].start[p] != MAP_FAILED) {
				munmap(g_buffers[i].start[p],
				       g_buffers[i].length[p]);
				g_buffers[i].start[p] = NULL;
			}
		}
	}
	if (buffers_requested && fd >= 0) {
		memset(&req, 0, sizeof(req));
		req.count = 0;
		req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
		req.memory = V4L2_MEMORY_MMAP;
		ioctl(fd, VIDIOC_REQBUFS, &req);
		buffers_requested = false;
	}

	if (mode == MODE_HW_JPEG) {
		if (!raw_y.empty() && !raw_uv.empty()) {
			saved = encode_hw_jpeg(raw_y.data(), raw_uv.data(),
					       raw_width, raw_height,
					       raw_is_nv21, quality, output);
		} else {
			fprintf(stderr, "no frame captured\n");
		}
	} else {
		if (!bgr.empty()) {
			std::vector<int> params;
			if (strstr(output, ".jpg") || strstr(output, ".jpeg")) {
				params.push_back(cv::IMWRITE_JPEG_QUALITY);
				params.push_back(quality);
			}
			int64_t t0 = now_us();
			if (cv::imwrite(output, bgr, params)) {
				int64_t t1 = now_us();
				printf("saved %s (%dx%d, %.2f ms)\n", output,
				       bgr.cols, bgr.rows, (t1 - t0) / 1000.0);
				saved = true;
			} else {
				fprintf(stderr, "cv::imwrite(%s) failed\n", output);
			}
		} else {
			fprintf(stderr, "no frame captured\n");
		}
	}

out:
	if (stream_on) {
		ioctl(fd, VIDIOC_STREAMOFF, &type);
		stream_on = false;
	}
	if (isp_port && isp_id >= 0) {
		isp_port->ispStop(isp_id);
		isp_id = -1;
	}
	if (isp_port) {
		if (isp_port->ispApiUnInit)
			isp_port->ispApiUnInit();
		DestroyAWIspApi(isp_port);
		isp_port = NULL;
	}
	if (buffers_requested && fd >= 0) {
		memset(&req, 0, sizeof(req));
		req.count = 0;
		req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
		req.memory = V4L2_MEMORY_MMAP;
		ioctl(fd, VIDIOC_REQBUFS, &req);
	}
	for (unsigned int i = 0; i < buffer_count; i++) {
		for (unsigned int p = 0; p < MAX_PLANES; p++) {
			if (g_buffers[i].start[p] &&
			    g_buffers[i].start[p] != MAP_FAILED) {
				munmap(g_buffers[i].start[p],
				       g_buffers[i].length[p]);
				g_buffers[i].start[p] = NULL;
			}
		}
	}
	if (fd >= 0)
		close(fd);
	printf("captured %d frame(s)\n", captured);
	if (saved)
		ret_code = 0;
	return ret_code;
}
