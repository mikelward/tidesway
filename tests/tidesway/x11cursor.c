/*
 * Test helper for X11 cursor sizing at fractional scale (test_tide_x11.py).
 *
 * Modes:
 *   x11cursor window SIZE [HOTSPOT]
 *       Opens a blue X11 window whose cursor is a solid red SIZE x SIZE
 *       square with hotspot (HOTSPOT, HOTSPOT) (default 0, 0), prints
 *       "ready" once mapped and flushed, then waits until stdin closes.
 *   x11cursor painted [OUTPUT_INDEX]
 *       Captures one output frame with PAINT_CURSORS and prints the
 *       bounding box of red cursor pixels as "W H MIN_X MIN_Y", or "none".
 *   x11cursor session [OUTPUT_INDEX]
 *       Opens a pointer cursor capture session on the output and prints
 *       "WIDTHxHEIGHT hotspot=HX,HY" once entered and constrained.
 */
#define _GNU_SOURCE
#include <poll.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>
#include <xcb/xcb.h>

#include "ext-image-capture-source-v1-client-protocol.h"
#include "ext-image-copy-capture-v1-client-protocol.h"

static void die(const char *msg) {
	fprintf(stderr, "x11cursor: %s\n", msg);
	exit(1);
}

static void wait_for_wm(xcb_connection_t *conn, xcb_window_t root) {
	static const char name[] = "_NET_SUPPORTING_WM_CHECK";
	uint32_t mask = XCB_EVENT_MASK_PROPERTY_CHANGE;
	xcb_intern_atom_reply_t *atom = xcb_intern_atom_reply(conn,
		xcb_intern_atom(conn, 0, sizeof(name) - 1, name), NULL);
	if (!atom) {
		die("can't intern _NET_SUPPORTING_WM_CHECK");
	}
	xcb_change_window_attributes(conn, root, XCB_CW_EVENT_MASK, &mask);
	for (;;) {
		xcb_get_property_reply_t *prop = xcb_get_property_reply(conn,
			xcb_get_property(conn, 0, root, atom->atom, XCB_ATOM_WINDOW, 0, 1), NULL);
		bool there = prop && xcb_get_property_value_length(prop) > 0;
		free(prop);
		if (there) {
			break;
		}
		xcb_generic_event_t *ev = xcb_wait_for_event(conn);
		if (!ev) {
			die("X server closed before WM started");
		}
		free(ev);
	}
	free(atom);
	mask = 0;
	xcb_change_window_attributes(conn, root, XCB_CW_EVENT_MASK, &mask);
}

static xcb_cursor_t create_red_cursor(xcb_connection_t *conn, xcb_window_t root,
		int size, int hotspot) {
	xcb_pixmap_t src = xcb_generate_id(conn);
	xcb_pixmap_t mask = xcb_generate_id(conn);
	xcb_create_pixmap(conn, 1, src, root, (uint16_t)size, (uint16_t)size);
	xcb_create_pixmap(conn, 1, mask, root, (uint16_t)size, (uint16_t)size);

	xcb_gcontext_t gc = xcb_generate_id(conn);
	uint32_t gc_vals[] = { 1 };
	xcb_create_gc(conn, gc, src, XCB_GC_FOREGROUND, gc_vals);
	xcb_rectangle_t rect = { 0, 0, (uint16_t)size, (uint16_t)size };
	xcb_poly_fill_rectangle(conn, src, gc, 1, &rect);
	xcb_poly_fill_rectangle(conn, mask, gc, 1, &rect);

	xcb_cursor_t cursor = xcb_generate_id(conn);
	xcb_create_cursor(conn, cursor, src, mask,
		0xffff, 0, 0,
		0, 0, 0,
		(uint16_t)hotspot, (uint16_t)hotspot);
	xcb_free_gc(conn, gc);
	xcb_free_pixmap(conn, src);
	xcb_free_pixmap(conn, mask);
	return cursor;
}

static int run_window(int size, int hotspot) {
	if (size <= 0 || size > 64) {
		die("cursor size must be 1..64");
	}
	int screen_num = 0;
	xcb_connection_t *conn = xcb_connect(NULL, &screen_num);
	if (!conn || xcb_connection_has_error(conn)) {
		die("xcb_connect failed");
	}
	const xcb_setup_t *setup = xcb_get_setup(conn);
	xcb_screen_iterator_t iter = xcb_setup_roots_iterator(setup);
	for (int i = 0; i < screen_num; i++) {
		xcb_screen_next(&iter);
	}
	xcb_screen_t *screen = iter.data;
	wait_for_wm(conn, screen->root);

	xcb_cursor_t cursor = create_red_cursor(conn, screen->root, size, hotspot);

	xcb_window_t win = xcb_generate_id(conn);
	uint32_t mask_bits = XCB_CW_BACK_PIXEL | XCB_CW_EVENT_MASK | XCB_CW_CURSOR;
	uint32_t vals[] = {
		0x336699,
		XCB_EVENT_MASK_STRUCTURE_NOTIFY | XCB_EVENT_MASK_EXPOSURE
			| XCB_EVENT_MASK_BUTTON_PRESS,
		cursor,
	};
	xcb_create_window(conn, XCB_COPY_FROM_PARENT, win, screen->root,
		0, 0, 400, 300, 0, XCB_WINDOW_CLASS_INPUT_OUTPUT,
		screen->root_visual, mask_bits, vals);

	xcb_change_property(conn, XCB_PROP_MODE_REPLACE, win,
		XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 8,
		sizeof("x11cursor\0x11cursor"), "x11cursor\0x11cursor");
	xcb_change_property(conn, XCB_PROP_MODE_REPLACE, win,
		XCB_ATOM_WM_NAME, XCB_ATOM_STRING, 8, 9, "x11cursor");

	xcb_map_window(conn, win);
	xcb_flush(conn);

	struct pollfd fds[2] = {
		{ .fd = xcb_get_file_descriptor(conn), .events = POLLIN },
		{ .fd = STDIN_FILENO, .events = POLLIN },
	};
	bool ready = false;
	for (;;) {
		xcb_generic_event_t *ev;
		while ((ev = xcb_poll_for_event(conn)) != NULL) {
			uint8_t type = ev->response_type & ~0x80;
			if (type == XCB_MAP_NOTIFY && !ready) {
				ready = true;
				printf("ready\n");
				fflush(stdout);
			} else if (type == XCB_CONFIGURE_NOTIFY) {
				xcb_configure_notify_event_t *ce = (void *)ev;
				printf("size %u %u\n", ce->width, ce->height);
				fflush(stdout);
			} else if (type == XCB_BUTTON_PRESS) {
				printf("click\n");
				fflush(stdout);
			} else if (type == XCB_EXPOSE) {
				xcb_clear_area(conn, 0, win, 0, 0, 0, 0);
				xcb_flush(conn);
			}
			free(ev);
		}
		if (xcb_connection_has_error(conn)) {
			break;
		}
		if (poll(fds, 2, -1) <= 0) {
			break;
		}
		if (fds[1].revents & (POLLIN | POLLHUP)) {
			char buf[64];
			ssize_t n = read(STDIN_FILENO, buf, sizeof(buf) - 1);
			if (n <= 0) {
				break;
			}
			buf[n] = '\0';
			int new_size = 0, new_hot = 0;
			if (sscanf(buf, "cursor %d %d", &new_size, &new_hot) == 2
					&& new_size > 0 && new_size <= 64) {
				xcb_cursor_t next = create_red_cursor(conn, screen->root,
					new_size, new_hot);
				uint32_t cval[] = { next };
				xcb_change_window_attributes(conn, win, XCB_CW_CURSOR, cval);
				xcb_free_cursor(conn, cursor);
				cursor = next;
				xcb_flush(conn);
				printf("cursor %d %d\n", new_size, new_hot);
				fflush(stdout);
			}
		}
	}
	xcb_disconnect(conn);
	return 0;
}

/* --- Wayland capture modes --- */

struct wl_out_entry {
	struct wl_output *output;
	char name[64];
};
static struct wl_out_entry outputs[8];
static int noutputs;
static struct wl_seat *seat;
static struct wl_shm *shm;
static struct ext_output_image_capture_source_manager_v1 *output_sources;
static struct ext_image_copy_capture_manager_v1 *copy_capture;

static void output_geometry(void *data, struct wl_output *o, int32_t x, int32_t y,
		int32_t pw, int32_t ph, int32_t sub, const char *make, const char *model,
		int32_t transform) {
}

static void output_mode(void *data, struct wl_output *o, uint32_t flags,
		int32_t w, int32_t h, int32_t refresh) {
}

static void output_done(void *data, struct wl_output *o) {
}

static void output_scale(void *data, struct wl_output *o, int32_t factor) {
}

static void output_name(void *data, struct wl_output *o, const char *name) {
	struct wl_out_entry *e = data;
	snprintf(e->name, sizeof(e->name), "%s", name);
}

static void output_description(void *data, struct wl_output *o, const char *desc) {
}

static const struct wl_output_listener output_listener = {
	.geometry = output_geometry,
	.mode = output_mode,
	.done = output_done,
	.scale = output_scale,
	.name = output_name,
	.description = output_description,
};

static void registry_global(void *data, struct wl_registry *registry,
		uint32_t name, const char *interface, uint32_t version) {
	if (!strcmp(interface, wl_output_interface.name) && noutputs < 8) {
		uint32_t ver = version < 4 ? version : 4;
		struct wl_out_entry *e = &outputs[noutputs++];
		e->output = wl_registry_bind(registry, name, &wl_output_interface, ver);
		wl_output_add_listener(e->output, &output_listener, e);
	} else if (!strcmp(interface, wl_seat_interface.name) && !seat) {
		seat = wl_registry_bind(registry, name, &wl_seat_interface, 1);
	} else if (!strcmp(interface, wl_shm_interface.name)) {
		shm = wl_registry_bind(registry, name, &wl_shm_interface, 1);
	} else if (!strcmp(interface, ext_output_image_capture_source_manager_v1_interface.name)) {
		output_sources = wl_registry_bind(registry, name,
			&ext_output_image_capture_source_manager_v1_interface, 1);
	} else if (!strcmp(interface, ext_image_copy_capture_manager_v1_interface.name)) {
		copy_capture = wl_registry_bind(registry, name,
			&ext_image_copy_capture_manager_v1_interface, 1);
	}
}

static void registry_global_remove(void *data, struct wl_registry *registry, uint32_t name) {
}

static const struct wl_registry_listener registry_listener = {
	.global = registry_global,
	.global_remove = registry_global_remove,
};

static uint32_t cap_w, cap_h;
static int cap_fmt = -1;
static bool cap_constrained, cap_done, cap_failed, cap_stopped;
static uint32_t cap_fail_reason;
static bool cur_entered;
static int32_t cur_hx, cur_hy;

static void sess_size(void *data, struct ext_image_copy_capture_session_v1 *s,
		uint32_t w, uint32_t h) {
	cap_w = w;
	cap_h = h;
}

static void sess_shm(void *data, struct ext_image_copy_capture_session_v1 *s, uint32_t fmt) {
	if (fmt == WL_SHM_FORMAT_XRGB8888 || fmt == WL_SHM_FORMAT_ARGB8888) {
		if (cap_fmt < 0 || fmt == WL_SHM_FORMAT_XRGB8888) {
			cap_fmt = (int)fmt;
		}
	}
}

static void sess_dmabuf_dev(void *data, struct ext_image_copy_capture_session_v1 *s,
		struct wl_array *dev) {
}

static void sess_dmabuf_fmt(void *data, struct ext_image_copy_capture_session_v1 *s,
		uint32_t fmt, struct wl_array *mods) {
}

static void sess_done(void *data, struct ext_image_copy_capture_session_v1 *s) {
	cap_constrained = true;
}

static void sess_stopped(void *data, struct ext_image_copy_capture_session_v1 *s) {
	cap_stopped = true;
	cap_failed = true;
	cap_done = true;
}

static const struct ext_image_copy_capture_session_v1_listener sess_listener = {
	.buffer_size = sess_size,
	.shm_format = sess_shm,
	.dmabuf_device = sess_dmabuf_dev,
	.dmabuf_format = sess_dmabuf_fmt,
	.done = sess_done,
	.stopped = sess_stopped,
};

static void frame_transform(void *data, struct ext_image_copy_capture_frame_v1 *f, uint32_t t) {
}

static void frame_damage(void *data, struct ext_image_copy_capture_frame_v1 *f,
		int32_t x, int32_t y, int32_t w, int32_t h) {
}

static void frame_time(void *data, struct ext_image_copy_capture_frame_v1 *f,
		uint32_t sec_hi, uint32_t sec_lo, uint32_t nsec) {
}

static void frame_ready(void *data, struct ext_image_copy_capture_frame_v1 *f) {
	cap_done = true;
}

static void frame_failed(void *data, struct ext_image_copy_capture_frame_v1 *f, uint32_t reason) {
	cap_fail_reason = reason;
	cap_failed = true;
	cap_done = true;
}

static const struct ext_image_copy_capture_frame_v1_listener frame_listener = {
	.transform = frame_transform,
	.damage = frame_damage,
	.presentation_time = frame_time,
	.ready = frame_ready,
	.failed = frame_failed,
};

static void cur_enter(void *data, struct ext_image_copy_capture_cursor_session_v1 *cs) {
	cur_entered = true;
}

static void cur_leave(void *data, struct ext_image_copy_capture_cursor_session_v1 *cs) {
	cur_entered = false;
}

static void cur_position(void *data, struct ext_image_copy_capture_cursor_session_v1 *cs,
		int32_t x, int32_t y) {
}

static void cur_hotspot(void *data, struct ext_image_copy_capture_cursor_session_v1 *cs,
		int32_t x, int32_t y) {
	cur_hx = x;
	cur_hy = y;
}

static const struct ext_image_copy_capture_cursor_session_v1_listener cur_listener = {
	.enter = cur_enter,
	.leave = cur_leave,
	.position = cur_position,
	.hotspot = cur_hotspot,
};

static struct wl_output *find_output(struct wl_display *display, const char *name) {
	wl_display_roundtrip(display);
	if (!name || !name[0]) {
		return noutputs > 0 ? outputs[0].output : NULL;
	}
	for (int i = 0; i < noutputs; i++) {
		if (!strcmp(outputs[i].name, name)) {
			return outputs[i].output;
		}
	}
	return NULL;
}

static struct wl_display *connect_wl(const char *out_name, struct wl_output **out) {
	struct wl_display *display = wl_display_connect(NULL);
	if (!display) {
		die("wl_display_connect failed");
	}
	struct wl_registry *reg = wl_display_get_registry(display);
	wl_registry_add_listener(reg, &registry_listener, NULL);
	wl_display_roundtrip(display);
	*out = find_output(display, out_name);
	if (!*out || !seat || !shm || !output_sources || !copy_capture) {
		die("missing Wayland globals or output");
	}
	return display;
}

static int run_painted(const char *out_name) {
	struct wl_output *target = NULL;
	struct wl_display *display = connect_wl(out_name, &target);
	struct ext_image_capture_source_v1 *source =
		ext_output_image_capture_source_manager_v1_create_source(
			output_sources, target);
	struct ext_image_copy_capture_session_v1 *session =
		ext_image_copy_capture_manager_v1_create_session(
			copy_capture, source,
			EXT_IMAGE_COPY_CAPTURE_MANAGER_V1_OPTIONS_PAINT_CURSORS);
	ext_image_copy_capture_session_v1_add_listener(session, &sess_listener, NULL);
	while (!cap_constrained && !cap_failed && wl_display_dispatch(display) != -1) {
	}
	if (cap_failed || cap_w == 0 || cap_h == 0 || cap_fmt < 0) {
		die("no capture constraints");
	}

	size_t stride = (size_t)cap_w * 4;
	size_t size = stride * cap_h;
	int fd = memfd_create("x11cursor-cap", MFD_CLOEXEC);
	if (fd < 0 || ftruncate(fd, (off_t)size) < 0) {
		die("memfd failed");
	}
	uint32_t *px = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (px == MAP_FAILED) {
		die("mmap failed");
	}
	struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, (int32_t)size);
	struct wl_buffer *buf = wl_shm_pool_create_buffer(pool, 0,
		(int32_t)cap_w, (int32_t)cap_h, (int32_t)stride, (uint32_t)cap_fmt);
	wl_shm_pool_destroy(pool);
	close(fd);

	struct ext_image_copy_capture_frame_v1 *frame =
		ext_image_copy_capture_session_v1_create_frame(session);
	ext_image_copy_capture_frame_v1_add_listener(frame, &frame_listener, NULL);
	ext_image_copy_capture_frame_v1_attach_buffer(frame, buf);
	ext_image_copy_capture_frame_v1_damage_buffer(frame, 0, 0, (int32_t)cap_w, (int32_t)cap_h);
	ext_image_copy_capture_frame_v1_capture(frame);

	while (!cap_done && wl_display_dispatch(display) != -1) {
	}
	if (cap_failed) {
		die("capture failed");
	}

	int min_x = (int)cap_w, min_y = (int)cap_h, max_x = -1, max_y = -1;
	for (uint32_t y = 0; y < cap_h; y++) {
		for (uint32_t x = 0; x < cap_w; x++) {
			uint32_t p = px[y * cap_w + x];
			uint8_t r = (p >> 16) & 0xff;
			uint8_t g = (p >> 8) & 0xff;
			uint8_t b = p & 0xff;
			if (r > 200 && g < 50 && b < 50) {
				if ((int)x < min_x) min_x = (int)x;
				if ((int)y < min_y) min_y = (int)y;
				if ((int)x > max_x) max_x = (int)x;
				if ((int)y > max_y) max_y = (int)y;
			}
		}
	}
	if (max_x < 0) {
		printf("none\n");
	} else {
		printf("%d %d %d %d\n", max_x - min_x + 1, max_y - min_y + 1, min_x, min_y);
	}
	fflush(stdout);

	munmap(px, size);
	wl_buffer_destroy(buf);
	ext_image_copy_capture_frame_v1_destroy(frame);
	ext_image_copy_capture_session_v1_destroy(session);
	ext_image_capture_source_v1_destroy(source);
	wl_display_disconnect(display);
	return 0;
}

static int run_session(const char *out_name, bool wait_red, uint32_t want_w) {
	struct wl_output *target = NULL;
	struct wl_display *display = connect_wl(out_name, &target);
	struct wl_pointer *pointer = wl_seat_get_pointer(seat);
	struct ext_image_capture_source_v1 *source =
		ext_output_image_capture_source_manager_v1_create_source(
			output_sources, target);
	struct ext_image_copy_capture_cursor_session_v1 *cs =
		ext_image_copy_capture_manager_v1_create_pointer_cursor_session(
			copy_capture, source, pointer);
	ext_image_copy_capture_cursor_session_v1_add_listener(cs, &cur_listener, NULL);
	struct ext_image_copy_capture_session_v1 *session =
		ext_image_copy_capture_cursor_session_v1_get_capture_session(cs);
	ext_image_copy_capture_session_v1_add_listener(session, &sess_listener, NULL);

	while ((!cap_constrained || !cur_entered) && !cap_stopped
			&& wl_display_dispatch(display) != -1) {
	}
	if (cap_stopped) {
		die("cursor session stopped");
	}

	if (wait_red) {
		for (;;) {
			if (cap_w == 0 || cap_h == 0 || cap_fmt < 0) {
				if (wl_display_dispatch(display) == -1 || cap_stopped) {
					die("cursor session stopped");
				}
				continue;
			}
			uint32_t w = cap_w, h = cap_h;
			size_t stride = (size_t)w * 4;
			size_t size = stride * h;
			int fd = memfd_create("x11cursor-cur", MFD_CLOEXEC);
			if (fd < 0 || ftruncate(fd, (off_t)size) < 0) {
				die("memfd failed");
			}
			uint32_t *px = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
			if (px == MAP_FAILED) {
				die("mmap failed");
			}
			struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, (int32_t)size);
			struct wl_buffer *buf = wl_shm_pool_create_buffer(pool, 0,
				(int32_t)w, (int32_t)h, (int32_t)stride, (uint32_t)cap_fmt);
			wl_shm_pool_destroy(pool);
			close(fd);

			cap_done = false;
			cap_failed = false;
			cap_fail_reason = 0;
			struct ext_image_copy_capture_frame_v1 *frame =
				ext_image_copy_capture_session_v1_create_frame(session);
			ext_image_copy_capture_frame_v1_add_listener(frame, &frame_listener, NULL);
			ext_image_copy_capture_frame_v1_attach_buffer(frame, buf);
			ext_image_copy_capture_frame_v1_damage_buffer(frame, 0, 0, (int32_t)w, (int32_t)h);
			ext_image_copy_capture_frame_v1_capture(frame);

			while (!cap_done && wl_display_dispatch(display) != -1) {
			}

			bool has_red = false;
			if (!cap_failed) {
				for (uint32_t i = 0; i < w * h; i++) {
					uint32_t p = px[i];
					uint8_t r = (p >> 16) & 0xff;
					uint8_t g = (p >> 8) & 0xff;
					uint8_t b = p & 0xff;
					if (r > 200 && g < 50 && b < 50) {
						has_red = true;
						break;
					}
				}
			}

			munmap(px, size);
			wl_buffer_destroy(buf);
			ext_image_copy_capture_frame_v1_destroy(frame);

			if (cap_stopped) {
				die("cursor session stopped");
			}
			if (cap_failed) {
				if (cap_fail_reason ==
						EXT_IMAGE_COPY_CAPTURE_FRAME_V1_FAILURE_REASON_BUFFER_CONSTRAINTS) {
					continue;
				}
				die("cursor frame capture failed");
			}
			if (has_red && (want_w == 0 || w == want_w)) {
				break;
			}
		}
	}

	printf("%ux%u hotspot=%d,%d\n", cap_w, cap_h, cur_hx, cur_hy);
	fflush(stdout);

	ext_image_copy_capture_session_v1_destroy(session);
	ext_image_copy_capture_cursor_session_v1_destroy(cs);
	ext_image_capture_source_v1_destroy(source);
	wl_pointer_destroy(pointer);
	wl_display_disconnect(display);
	return 0;
}

int main(int argc, char **argv) {
	if (argc < 2) {
		die("usage: x11cursor window SIZE [HOTSPOT] | painted [OUT] | session [OUT [WANT_W]] | session-any [OUT]");
	}
	if (!strcmp(argv[1], "window")) {
		int size = argc > 2 ? atoi(argv[2]) : 16;
		int hotspot = argc > 3 ? atoi(argv[3]) : 0;
		return run_window(size, hotspot);
	}
	if (!strcmp(argv[1], "painted")) {
		return run_painted(argc > 2 ? argv[2] : NULL);
	}
	if (!strcmp(argv[1], "session")) {
		const char *out = argc > 2 ? argv[2] : NULL;
		uint32_t want_w = argc > 3 ? (uint32_t)atoi(argv[3]) : 0;
		return run_session(out, true, want_w);
	}
	if (!strcmp(argv[1], "session-any")) {
		return run_session(argc > 2 ? argv[2] : NULL, false, 0);
	}
	die("unknown mode");
	return 1;
}
