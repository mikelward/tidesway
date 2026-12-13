/*
 * Capture sessions and `no_screen_share` output capture filtering.
 *
 * - Tracks ext-image-copy-capture sessions for tidewm's `capture` IPC event
 *   (include/sway/tide/capture.h).
 * - Implements `ext_output_image_capture_source_manager_v1` so output
 *   captures black out mapped layer surfaces (and their popups) whose
 *   namespace is listed by `no_screen_share` (tide SPEC §12). When no
 *   matching layer surface is mapped on the captured output, the committed
 *   output buffer is copied directly with no extra render pass.
 */
#include <drm_fourcc.h>
#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wlr/interfaces/wlr_ext_image_capture_source_v1.h>
#include <wlr/render/allocator.h>
#include <wlr/render/drm_format_set.h>
#include <wlr/render/pass.h>
#include <wlr/render/swapchain.h>
#include <wlr/render/wlr_renderer.h>
#include <wlr/render/wlr_texture.h>
#include <wlr/types/wlr_buffer.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_ext_image_capture_source_v1.h>
#include <wlr/types/wlr_layer_shell_v1.h>
#include <wlr/types/wlr_output.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_xcursor_manager.h>
#include <wlr/util/box.h>
#include <wlr/util/transform.h>
#include "ext-image-capture-source-v1-protocol.h"
#include "list.h"
#include "log.h"
#include "sway/commands.h"
#include "sway/config.h"
#include "sway/input/cursor.h"
#include "sway/input/input-manager.h"
#include "sway/input/seat.h"
#include "sway/ipc-server.h"
#include "sway/layers.h"
#include "sway/output.h"
#include "sway/scene_descriptor.h"
#include "sway/server.h"
#include "sway/tide/capture.h"
#include "sway/tide/x11scale.h"
#include "sway/tree/container.h"
#include "sway/tree/root.h"
#include "sway/tree/view.h"

struct session {
	struct wl_listener destroy;
	size_t con_id; // the captured window's, or 0 for an output
};

struct tide_output_source;

struct tide_cursor_source {
	struct wlr_ext_image_capture_source_v1_cursor cursor;
	struct tide_output_source *output_source;
	struct wlr_seat *seat;
	struct wl_list link; // tide_output_source.cursors
	struct wl_listener seat_destroy;
	struct wl_listener output_commit;
	struct wl_listener layout_change;
	struct wlr_surface *tracked_surface;
	struct wl_listener surface_commit;
	struct wl_listener surface_destroy;
	struct wl_event_source *idle_frame;
	struct wl_event_source *anim_timer;
	bool anim_armed;
	int start_count;
	bool destroying;
	struct wlr_swapchain *swapchain;
};

struct tide_output_source {
	struct wlr_ext_image_capture_source_v1 base;
	struct wlr_output *output;
	struct wl_list link; // output_sources
	struct wl_list cursors; // tide_cursor_source.link
	struct wl_listener output_commit;
	struct wl_listener output_destroy;
	int start_count;
	bool software_cursors_locked;
	bool destroying;
	struct wlr_swapchain *mask_swapchain;
	const struct wlr_output_state *committed_state;
	struct timespec committed_when;
	bool prev_masked;
};

static struct wl_listener new_session;
static struct wl_global *output_manager_global;
static struct wl_list output_sources = { &output_sources, &output_sources };

static const struct wlr_ext_image_capture_source_v1_interface output_source_impl;

/* --- Config command: no_screen_share NAMESPACE --- */

struct cmd_results *cmd_no_screen_share(int argc, char **argv) {
	struct cmd_results *error = checkarg(argc, "no_screen_share", EXPECTED_EQUAL_TO, 1);
	if (error) {
		return error;
	}
	if (!argv[0][0]) {
		return cmd_results_new(CMD_INVALID,
			"no_screen_share takes a layer-shell namespace");
	}
	for (int i = 0; i < config->tide_no_screen_share->length; i++) {
		if (strcmp(config->tide_no_screen_share->items[i], argv[0]) == 0) {
			return cmd_results_new(CMD_SUCCESS, NULL);
		}
	}
	char *copy = strdup(argv[0]);
	if (!copy) {
		return cmd_results_new(CMD_FAILURE, "Out of memory");
	}
	list_add(config->tide_no_screen_share, copy);
	return cmd_results_new(CMD_SUCCESS, NULL);
}

static bool namespace_hidden(const char *ns) {
	if (!ns || !config || !config->tide_no_screen_share) {
		return false;
	}
	for (int i = 0; i < config->tide_no_screen_share->length; i++) {
		if (strcmp(config->tide_no_screen_share->items[i], ns) == 0) {
			return true;
		}
	}
	return false;
}

/* --- Collecting hidden layer-surface boxes in output buffer pixels --- */

struct box_collector {
	struct sway_output *sway_output;
	struct wlr_output *wlr_output;
	int eff_w, eff_h;
	int trans_w, trans_h;
	int buf_w, buf_h;
	struct wlr_box *boxes;
	size_t len;
	size_t cap;
	bool failed;
};

static void collect_buffer_box(struct wlr_scene_buffer *buffer, int sx, int sy, void *data) {
	struct box_collector *c = data;
	if (c->failed) {
		return;
	}
	int lw = buffer->dst_width > 0 ? buffer->dst_width
		: (buffer->buffer ? buffer->buffer->width : 0);
	int lh = buffer->dst_height > 0 ? buffer->dst_height
		: (buffer->buffer ? buffer->buffer->height : 0);
	if (lw <= 0 || lh <= 0) {
		return;
	}
	struct wlr_box logical = {
		.x = sx - c->sway_output->scene_output->x,
		.y = sy - c->sway_output->scene_output->y,
		.width = lw,
		.height = lh,
	};
	struct wlr_box eff_bounds = { 0, 0, c->eff_w, c->eff_h };
	struct wlr_box clipped;
	if (!wlr_box_intersection(&clipped, &logical, &eff_bounds)) {
		return;
	}
	float scale = c->wlr_output->scale > 0 ? c->wlr_output->scale : 1.0f;
	int x1 = (int)floor(clipped.x * scale);
	int y1 = (int)floor(clipped.y * scale);
	int x2 = (int)ceil((clipped.x + clipped.width) * scale);
	int y2 = (int)ceil((clipped.y + clipped.height) * scale);
	struct wlr_box scaled = {
		.x = x1,
		.y = y1,
		.width = x2 - x1,
		.height = y2 - y1,
	};
	struct wlr_box phys;
	wlr_box_transform(&phys, &scaled,
		wlr_output_transform_invert(c->wlr_output->transform),
		c->trans_w, c->trans_h);
	struct wlr_box buf_bounds = { 0, 0, c->buf_w, c->buf_h };
	struct wlr_box final_box;
	if (!wlr_box_intersection(&final_box, &phys, &buf_bounds)) {
		return;
	}
	if (c->len == c->cap) {
		size_t next = c->cap ? c->cap * 2 : 8;
		struct wlr_box *more = realloc(c->boxes, next * sizeof(*more));
		if (!more) {
			sway_log(SWAY_ERROR, "tide: out of memory collecting no_screen_share boxes");
			c->failed = true;
			return;
		}
		c->boxes = more;
		c->cap = next;
	}
	c->boxes[c->len++] = final_box;
}

static bool collect_hidden_boxes(struct sway_output *sway_output,
		struct wlr_output *wlr_output, int buf_w, int buf_h,
		struct wlr_box **out_boxes, size_t *out_len) {
	*out_boxes = NULL;
	*out_len = 0;
	if (!sway_output || !sway_output->scene_output || !root || !root->outputs
			|| !config || !config->tide_no_screen_share
			|| config->tide_no_screen_share->length == 0) {
		return true;
	}
	struct box_collector c = {
		.sway_output = sway_output,
		.wlr_output = wlr_output,
		.buf_w = buf_w,
		.buf_h = buf_h,
	};
	wlr_output_effective_resolution(wlr_output, &c.eff_w, &c.eff_h);
	wlr_output_transformed_resolution(wlr_output, &c.trans_w, &c.trans_h);
	for (int o = 0; o < root->outputs->length && !c.failed; o++) {
		struct sway_output *so = root->outputs->items[o];
		if (!so) {
			continue;
		}
		struct wlr_scene_tree *trees[] = {
			so->layers.shell_overlay,
			so->layers.shell_top,
			so->layers.shell_bottom,
			so->layers.shell_background,
		};
		for (size_t i = 0; i < sizeof(trees) / sizeof(trees[0]) && !c.failed; i++) {
			if (!trees[i]) {
				continue;
			}
			struct wlr_scene_node *node;
			wl_list_for_each(node, &trees[i]->children, link) {
				struct sway_layer_surface *layer = scene_descriptor_try_get(node,
					SWAY_SCENE_DESC_LAYER_SHELL);
				if (!layer || !layer->mapped || !layer->layer_surface
						|| !layer->layer_surface->surface->mapped) {
					continue;
				}
				if (!namespace_hidden(layer->layer_surface->namespace)) {
					continue;
				}
				wlr_scene_node_for_each_buffer(&layer->tree->node, collect_buffer_box, &c);
				if (!c.failed && layer->popups) {
					wlr_scene_node_for_each_buffer(&layer->popups->node, collect_buffer_box, &c);
				}
				if (c.failed) {
					break;
				}
			}
		}
	}
	if (c.failed) {
		free(c.boxes);
		return false;
	}
	*out_boxes = c.boxes;
	*out_len = c.len;
	return true;
}

static bool output_has_hidden_layers(struct sway_output *sway_output) {
	if (!sway_output || !sway_output->wlr_output) {
		return false;
	}
	struct wlr_box *boxes = NULL;
	size_t nboxes = 0;
	if (!collect_hidden_boxes(sway_output, sway_output->wlr_output,
			sway_output->wlr_output->width, sway_output->wlr_output->height,
			&boxes, &nboxes)) {
		return true;
	}
	free(boxes);
	return nboxes > 0;
}

/* --- Cursor capture source for an output + seat --- */

struct cursor_snapshot {
	bool entered;
	int32_t x, y;
	int32_t hotspot_x, hotspot_y;
	uint32_t width, height;
	uint32_t anim_delay_ms;
	struct wlr_surface *surface;
	struct wlr_xcursor_image *xcursor_image;
};

static bool set_fallback_shm_format(struct wlr_ext_image_capture_source_v1 *source,
		uint32_t fmt) {
	if (source->shm_formats_len == 1 && source->shm_formats[0] == fmt) {
		return true;
	}
	uint32_t *formats = malloc(sizeof(*formats));
	if (!formats) {
		return false;
	}
	formats[0] = fmt;
	free(source->shm_formats);
	source->shm_formats = formats;
	source->shm_formats_len = 1;
	return true;
}

static struct sway_seat *sway_seat_from_wlr(struct wlr_seat *wlr_seat) {
	if (!server.input || !wlr_seat) {
		return NULL;
	}
	struct sway_seat *seat;
	wl_list_for_each(seat, &server.input->seats, link) {
		if (seat->wlr_seat == wlr_seat) {
			return seat;
		}
	}
	return NULL;
}

static struct cursor_snapshot snapshot_seat_cursor(struct tide_cursor_source *csrc) {
	struct cursor_snapshot snap = {0};
	struct wlr_output *output = csrc->output_source->output;
	struct sway_seat *seat = sway_seat_from_wlr(csrc->seat);
	if (!seat || !seat->cursor || !seat->cursor->cursor || seat->cursor->hidden
			|| !(csrc->seat->capabilities & WL_SEAT_CAPABILITY_POINTER)
			|| !wlr_output_layout_get(root->output_layout, output)) {
		return snap;
	}

	struct sway_cursor *sc = seat->cursor;
	float scale = output->scale > 0 ? output->scale : 1.0f;
	if (sc->image_surface) {
		if (!wlr_surface_get_texture(sc->image_surface)
				|| sc->image_surface->current.width <= 0
				|| sc->image_surface->current.height <= 0) {
			return snap;
		}
		bool x11_unscaled = tide_x11_is_unscaled_surface(sc->image_surface);
		float surface_scale = x11_unscaled ? 1.0f : scale;
		int32_t dx = x11_unscaled ? 0 : sc->image_surface->current.dx;
		int32_t dy = x11_unscaled ? 0 : sc->image_surface->current.dy;
		snap.surface = sc->image_surface;
		snap.width = (uint32_t)ceil(sc->image_surface->current.width * surface_scale);
		snap.height = (uint32_t)ceil(sc->image_surface->current.height * surface_scale);
		snap.hotspot_x = (int32_t)round((sc->hotspot_x - dx) * surface_scale);
		snap.hotspot_y = (int32_t)round((sc->hotspot_y - dy) * surface_scale);
	} else if (sc->image && sc->xcursor_manager) {
		wlr_xcursor_manager_load(sc->xcursor_manager, scale);
		struct wlr_xcursor *xc = wlr_xcursor_manager_get_xcursor(
			sc->xcursor_manager, sc->image, scale);
		if (!xc || xc->image_count == 0) {
			return snap;
		}
		int frame = 0;
		if (xc->image_count > 1 && xc->total_delay > 0) {
			struct timespec now;
			clock_gettime(CLOCK_MONOTONIC, &now);
			uint32_t now_msec = (uint32_t)(
				(uint64_t)now.tv_sec * 1000 + (uint64_t)now.tv_nsec / 1000000);
			frame = wlr_xcursor_frame(xc, now_msec);
			if (frame < 0 || (unsigned int)frame >= xc->image_count) {
				frame = 0;
			}
		}
		struct wlr_xcursor_image *img = xc->images[frame];
		if (!img || !img->buffer || img->width == 0 || img->height == 0) {
			return snap;
		}
		snap.xcursor_image = img;
		snap.width = img->width;
		snap.height = img->height;
		snap.hotspot_x = (int32_t)img->hotspot_x;
		snap.hotspot_y = (int32_t)img->hotspot_y;
		if (xc->image_count > 1 && xc->total_delay > 0 && img->delay > 0) {
			snap.anim_delay_ms = img->delay;
		}
	} else {
		return snap;
	}

	double ox = sc->cursor->x;
	double oy = sc->cursor->y;
	wlr_output_layout_output_coords(root->output_layout, output, &ox, &oy);
	snap.x = (int32_t)floor(ox * scale);
	snap.y = (int32_t)floor(oy * scale);

	int trans_w = 0, trans_h = 0;
	wlr_output_transformed_resolution(output, &trans_w, &trans_h);
	if (snap.x - snap.hotspot_x < trans_w
			&& snap.x - snap.hotspot_x + (int32_t)snap.width > 0
			&& snap.y - snap.hotspot_y < trans_h
			&& snap.y - snap.hotspot_y + (int32_t)snap.height > 0) {
		snap.entered = true;
	}
	return snap;
}

static void cursor_emit_frame(struct tide_cursor_source *csrc) {
	if (!csrc->cursor.entered || csrc->cursor.base.width == 0
			|| csrc->cursor.base.height == 0) {
		return;
	}
	pixman_region32_t full;
	pixman_region32_init_rect(&full, 0, 0,
		(int)csrc->cursor.base.width, (int)csrc->cursor.base.height);
	struct wlr_ext_image_capture_source_v1_frame_event event = { .damage = &full };
	wl_signal_emit_mutable(&csrc->cursor.base.events.frame, &event);
	pixman_region32_fini(&full);
}

static void cursor_detach_surface(struct tide_cursor_source *csrc) {
	if (!csrc->tracked_surface) {
		return;
	}
	wl_list_remove(&csrc->surface_commit.link);
	wl_list_remove(&csrc->surface_destroy.link);
	csrc->tracked_surface = NULL;
}

static void cursor_source_update(struct tide_cursor_source *csrc, bool emit_frame);

static int cursor_handle_anim_timer(void *data) {
	struct tide_cursor_source *csrc = data;
	csrc->anim_armed = false;
	cursor_source_update(csrc, true);
	return 0;
}

static void cursor_update_anim_timer(struct tide_cursor_source *csrc, uint32_t delay_ms) {
	if (delay_ms > 0 && csrc->start_count > 0 && !csrc->destroying) {
		if (!csrc->anim_timer) {
			csrc->anim_timer = wl_event_loop_add_timer(
				server.wl_event_loop, cursor_handle_anim_timer, csrc);
		}
		if (csrc->anim_timer && !csrc->anim_armed) {
			int ms = delay_ms > 60000 ? 60000 : (int)delay_ms;
			if (wl_event_source_timer_update(csrc->anim_timer, ms) == 0) {
				csrc->anim_armed = true;
			}
		}
	} else if (csrc->anim_timer && csrc->anim_armed) {
		wl_event_source_timer_update(csrc->anim_timer, 0);
		csrc->anim_armed = false;
	}
}

static void cursor_handle_surface_commit(struct wl_listener *listener, void *data) {
	struct tide_cursor_source *csrc = wl_container_of(listener, csrc, surface_commit);
	cursor_source_update(csrc, true);
}

static void cursor_handle_surface_destroy(struct wl_listener *listener, void *data) {
	struct tide_cursor_source *csrc = wl_container_of(listener, csrc, surface_destroy);
	cursor_detach_surface(csrc);
}

static void cursor_track_surface(struct tide_cursor_source *csrc,
		struct wlr_surface *surface) {
	if (csrc->tracked_surface == surface) {
		return;
	}
	cursor_detach_surface(csrc);
	if (surface && csrc->start_count > 0) {
		csrc->tracked_surface = surface;
		csrc->surface_commit.notify = cursor_handle_surface_commit;
		wl_signal_add(&surface->events.commit, &csrc->surface_commit);
		csrc->surface_destroy.notify = cursor_handle_surface_destroy;
		wl_signal_add(&surface->events.destroy, &csrc->surface_destroy);
	}
}

static void cursor_source_update(struct tide_cursor_source *csrc, bool emit_frame) {
	struct sway_seat *seat = sway_seat_from_wlr(csrc->seat);
	struct wlr_surface *cur_surface = (seat && seat->cursor)
		? seat->cursor->image_surface : NULL;
	cursor_track_surface(csrc, cur_surface);

	struct cursor_snapshot snap = snapshot_seat_cursor(csrc);
	bool entered = snap.entered;
	int32_t x = entered ? snap.x : 0;
	int32_t y = entered ? snap.y : 0;
	int32_t hx = entered ? snap.hotspot_x : 0;
	int32_t hy = entered ? snap.hotspot_y : 0;
	uint32_t w = entered ? snap.width : 0;
	uint32_t h = entered ? snap.height : 0;

	cursor_update_anim_timer(csrc, entered ? snap.anim_delay_ms : 0);

	bool constraints_changed = false;
	if (entered && (csrc->cursor.base.width != w || csrc->cursor.base.height != h
			|| csrc->cursor.base.shm_formats_len == 0)) {
		csrc->cursor.base.width = w;
		csrc->cursor.base.height = h;
		set_fallback_shm_format(&csrc->cursor.base, DRM_FORMAT_ARGB8888);
		constraints_changed = true;
	}

	bool newly_entered = entered && !csrc->cursor.entered;
	bool pos_changed = csrc->cursor.entered != entered
		|| csrc->cursor.x != x || csrc->cursor.y != y
		|| csrc->cursor.hotspot.x != hx || csrc->cursor.hotspot.y != hy;
	csrc->cursor.entered = entered;
	csrc->cursor.x = x;
	csrc->cursor.y = y;
	csrc->cursor.hotspot.x = hx;
	csrc->cursor.hotspot.y = hy;

	if (constraints_changed) {
		wl_signal_emit_mutable(&csrc->cursor.base.events.constraints_update, NULL);
	}
	if (pos_changed) {
		wl_signal_emit_mutable(&csrc->cursor.events.update, NULL);
	}
	if (entered && (emit_frame || constraints_changed || newly_entered)) {
		cursor_emit_frame(csrc);
	}
}

void tide_capture_cursor_notify(struct sway_seat *seat, bool image_changed) {
	if (!seat || !seat->wlr_seat) {
		return;
	}
	if (!image_changed && seat->cursor && tide_x11_cursor_moved(seat->cursor)) {
		image_changed = true;
	}
	struct tide_output_source *osrc;
	wl_list_for_each(osrc, &output_sources, link) {
		struct tide_cursor_source *csrc, *tmp;
		wl_list_for_each_safe(csrc, tmp, &osrc->cursors, link) {
			if (csrc->seat == seat->wlr_seat && csrc->start_count > 0) {
				cursor_source_update(csrc, image_changed);
			}
		}
	}
}

static void cursor_handle_idle_frame(void *data) {
	struct tide_cursor_source *csrc = data;
	csrc->idle_frame = NULL;
	cursor_source_update(csrc, true);
}

static void cursor_handle_layout_change(struct wl_listener *listener, void *data) {
	struct tide_cursor_source *csrc = wl_container_of(listener, csrc, layout_change);
	cursor_source_update(csrc, false);
}

static void cursor_handle_output_commit(struct wl_listener *listener, void *data) {
	struct tide_cursor_source *csrc = wl_container_of(listener, csrc, output_commit);
	const struct wlr_output_event_commit *event = data;
	uint32_t layout_flags = WLR_OUTPUT_STATE_MODE | WLR_OUTPUT_STATE_SCALE
		| WLR_OUTPUT_STATE_TRANSFORM | WLR_OUTPUT_STATE_ENABLED;
	if (event->state->committed & layout_flags) {
		cursor_source_update(csrc, true);
	}
}

static void cursor_source_start(struct wlr_ext_image_capture_source_v1 *base,
		bool with_cursors) {
	struct wlr_ext_image_capture_source_v1_cursor *cursor =
		wl_container_of(base, cursor, base);
	struct tide_cursor_source *csrc = wl_container_of(cursor, csrc, cursor);
	if (csrc->start_count == 0) {
		csrc->output_commit.notify = cursor_handle_output_commit;
		wl_signal_add(&csrc->output_source->output->events.commit, &csrc->output_commit);
		wl_list_init(&csrc->layout_change.link);
		if (root && root->output_layout) {
			csrc->layout_change.notify = cursor_handle_layout_change;
			wl_signal_add(&root->output_layout->events.change, &csrc->layout_change);
		}
	}
	csrc->start_count++;
	cursor_source_update(csrc, false);
}

static void cursor_source_stop(struct wlr_ext_image_capture_source_v1 *base) {
	struct wlr_ext_image_capture_source_v1_cursor *cursor =
		wl_container_of(base, cursor, base);
	struct tide_cursor_source *csrc = wl_container_of(cursor, csrc, cursor);
	if (csrc->destroying) {
		return;
	}
	if (csrc->start_count > 0) {
		csrc->start_count--;
	}
	if (csrc->start_count == 0) {
		wl_list_remove(&csrc->output_commit.link);
		wl_list_remove(&csrc->layout_change.link);
		cursor_detach_surface(csrc);
		if (csrc->idle_frame) {
			wl_event_source_remove(csrc->idle_frame);
			csrc->idle_frame = NULL;
		}
		if (csrc->anim_timer) {
			wl_event_source_remove(csrc->anim_timer);
			csrc->anim_timer = NULL;
			csrc->anim_armed = false;
		}
		wlr_swapchain_destroy(csrc->swapchain);
		csrc->swapchain = NULL;
	}
}

static void cursor_source_request_frame(struct wlr_ext_image_capture_source_v1 *base,
		bool schedule_frame) {
	struct wlr_ext_image_capture_source_v1_cursor *cursor =
		wl_container_of(base, cursor, base);
	struct tide_cursor_source *csrc = wl_container_of(cursor, csrc, cursor);
	if (schedule_frame && csrc->cursor.entered && !csrc->idle_frame) {
		csrc->idle_frame = wl_event_loop_add_idle(
			server.wl_event_loop, cursor_handle_idle_frame, csrc);
	}
}

static void cursor_source_copy_frame(struct wlr_ext_image_capture_source_v1 *base,
		struct wlr_ext_image_copy_capture_frame_v1 *dst_frame,
		struct wlr_ext_image_capture_source_v1_frame_event *frame_event) {
	struct wlr_ext_image_capture_source_v1_cursor *cursor =
		wl_container_of(base, cursor, base);
	struct tide_cursor_source *csrc = wl_container_of(cursor, csrc, cursor);
	struct wlr_output *output = csrc->output_source->output;
	struct cursor_snapshot snap = snapshot_seat_cursor(csrc);
	if (!snap.entered || snap.width == 0 || snap.height == 0) {
		wlr_ext_image_copy_capture_frame_v1_fail(dst_frame,
			EXT_IMAGE_COPY_CAPTURE_FRAME_V1_FAILURE_REASON_UNKNOWN);
		return;
	}

	struct wlr_texture *tex = NULL;
	bool own_tex = false;
	struct wlr_fbox src_box = {0};
	enum wl_output_transform transform = WL_OUTPUT_TRANSFORM_NORMAL;
	if (snap.surface) {
		tex = wlr_surface_get_texture(snap.surface);
		wlr_surface_get_buffer_source_box(snap.surface, &src_box);
		transform = wlr_output_transform_invert(snap.surface->current.transform);
	} else if (snap.xcursor_image) {
		tex = wlr_texture_from_pixels(server.renderer, DRM_FORMAT_ARGB8888,
			snap.xcursor_image->width * 4, snap.xcursor_image->width,
			snap.xcursor_image->height, snap.xcursor_image->buffer);
		own_tex = true;
	}
	if (!tex) {
		wlr_ext_image_copy_capture_frame_v1_fail(dst_frame,
			EXT_IMAGE_COPY_CAPTURE_FRAME_V1_FAILURE_REASON_UNKNOWN);
		return;
	}

	struct wlr_drm_format fmt = {
		.format = DRM_FORMAT_ARGB8888,
	};
	if (output->swapchain) {
		fmt = output->swapchain->format;
		fmt.format = DRM_FORMAT_ARGB8888;
	}
	if (!csrc->swapchain || !csrc->swapchain->allocator
			|| csrc->swapchain->width != (int)snap.width
			|| csrc->swapchain->height != (int)snap.height) {
		wlr_swapchain_destroy(csrc->swapchain);
		csrc->swapchain = wlr_swapchain_create(server.allocator,
			(int)snap.width, (int)snap.height, &fmt);
	}
	struct wlr_buffer *buf = csrc->swapchain ? wlr_swapchain_acquire(csrc->swapchain) : NULL;
	if (!buf) {
		if (own_tex) {
			wlr_texture_destroy(tex);
		}
		wlr_ext_image_copy_capture_frame_v1_fail(dst_frame,
			EXT_IMAGE_COPY_CAPTURE_FRAME_V1_FAILURE_REASON_UNKNOWN);
		return;
	}
	struct wlr_render_pass *pass = wlr_renderer_begin_buffer_pass(server.renderer, buf, NULL);
	bool ok = false;
	if (pass) {
		wlr_render_pass_add_rect(pass, &(struct wlr_render_rect_options){
			.box = { 0, 0, (int)snap.width, (int)snap.height },
			.color = { 0, 0, 0, 0 },
			.blend_mode = WLR_RENDER_BLEND_MODE_NONE,
		});
		wlr_render_pass_add_texture(pass, &(struct wlr_render_texture_options){
			.texture = tex,
			.src_box = src_box,
			.dst_box = { 0, 0, (int)snap.width, (int)snap.height },
			.transform = transform,
			.blend_mode = WLR_RENDER_BLEND_MODE_NONE,
		});
		ok = wlr_render_pass_submit(pass);
	}
	if (own_tex) {
		wlr_texture_destroy(tex);
	}
	if (ok) {
		ok = wlr_ext_image_copy_capture_frame_v1_copy_buffer(dst_frame, buf, server.renderer);
	}
	wlr_buffer_unlock(buf);
	if (ok) {
		struct timespec now;
		clock_gettime(CLOCK_MONOTONIC, &now);
		wlr_ext_image_copy_capture_frame_v1_ready(dst_frame, WL_OUTPUT_TRANSFORM_NORMAL, &now);
	} else {
		wlr_ext_image_copy_capture_frame_v1_fail(dst_frame,
			EXT_IMAGE_COPY_CAPTURE_FRAME_V1_FAILURE_REASON_UNKNOWN);
	}
}

static const struct wlr_ext_image_capture_source_v1_interface cursor_source_impl = {
	.start = cursor_source_start,
	.stop = cursor_source_stop,
	.request_frame = cursor_source_request_frame,
	.copy_frame = cursor_source_copy_frame,
};

static void cursor_source_destroy(struct tide_cursor_source *csrc) {
	csrc->destroying = true;
	wlr_ext_image_capture_source_v1_cursor_finish(&csrc->cursor);
	wl_list_remove(&csrc->link);
	wl_list_remove(&csrc->seat_destroy.link);
	cursor_detach_surface(csrc);
	if (csrc->idle_frame) {
		wl_event_source_remove(csrc->idle_frame);
		csrc->idle_frame = NULL;
	}
	if (csrc->anim_timer) {
		wl_event_source_remove(csrc->anim_timer);
		csrc->anim_timer = NULL;
	}
	if (csrc->start_count > 0) {
		wl_list_remove(&csrc->output_commit.link);
		wl_list_remove(&csrc->layout_change.link);
		csrc->start_count = 0;
	}
	wlr_swapchain_destroy(csrc->swapchain);
	free(csrc);
}

static void cursor_handle_seat_destroy(struct wl_listener *listener, void *data) {
	struct tide_cursor_source *csrc = wl_container_of(listener, csrc, seat_destroy);
	cursor_source_destroy(csrc);
}

/* --- Output capture source with no_screen_share masking --- */

static void output_source_update_constraints(struct tide_output_source *osrc, bool emit) {
	struct wlr_output *output = osrc->output;
	uint32_t prev_w = osrc->base.width;
	uint32_t prev_h = osrc->base.height;
	size_t prev_shm = osrc->base.shm_formats_len;

	if (output->swapchain) {
		wlr_ext_image_capture_source_v1_set_constraints_from_swapchain(
			&osrc->base, output->swapchain, server.renderer);
	} else {
		osrc->base.width = (uint32_t)output->width;
		osrc->base.height = (uint32_t)output->height;
		set_fallback_shm_format(&osrc->base, DRM_FORMAT_XRGB8888);
	}

	if (emit && (osrc->base.width != prev_w || osrc->base.height != prev_h
			|| osrc->base.shm_formats_len != prev_shm)) {
		wl_signal_emit_mutable(&osrc->base.events.constraints_update, NULL);
	}
}

static void handle_output_commit(struct wl_listener *listener, void *data) {
	struct tide_output_source *osrc = wl_container_of(listener, osrc, output_commit);
	struct wlr_output_event_commit *event = data;
	if (!(event->state->committed & WLR_OUTPUT_STATE_BUFFER) || !event->state->buffer) {
		return;
	}

	output_source_update_constraints(osrc, true);

	osrc->committed_state = event->state;
	osrc->committed_when = event->when;

	struct sway_output *sway_output = osrc->output->data;
	bool masked = output_has_hidden_layers(sway_output);
	pixman_region32_t full;
	const pixman_region32_t *damage;
	bool own_damage = false;
	if (!masked && !osrc->prev_masked
			&& (event->state->committed & WLR_OUTPUT_STATE_DAMAGE)) {
		damage = &event->state->damage;
	} else {
		pixman_region32_init_rect(&full, 0, 0,
			event->state->buffer->width, event->state->buffer->height);
		damage = &full;
		own_damage = true;
	}
	osrc->prev_masked = masked;

	struct wlr_ext_image_capture_source_v1_frame_event frame_event = {
		.damage = damage,
	};
	wl_signal_emit_mutable(&osrc->base.events.frame, &frame_event);
	if (own_damage) {
		pixman_region32_fini(&full);
	}
	osrc->committed_state = NULL;
}

static void output_source_start(struct wlr_ext_image_capture_source_v1 *base,
		bool with_cursors) {
	struct tide_output_source *osrc = wl_container_of(base, osrc, base);
	if (osrc->start_count == 0) {
		wlr_output_lock_attach_render(osrc->output, true);
		osrc->output_commit.notify = handle_output_commit;
		wl_signal_add(&osrc->output->events.commit, &osrc->output_commit);
	}
	if (with_cursors && !osrc->software_cursors_locked) {
		wlr_output_lock_software_cursors(osrc->output, true);
		osrc->software_cursors_locked = true;
	}
	osrc->start_count++;
	output_source_update_constraints(osrc, false);
}

static void output_source_stop(struct wlr_ext_image_capture_source_v1 *base) {
	struct tide_output_source *osrc = wl_container_of(base, osrc, base);
	if (osrc->start_count > 0) {
		osrc->start_count--;
	}
	if (osrc->start_count == 0) {
		wl_list_remove(&osrc->output_commit.link);
		if (!osrc->destroying) {
			wlr_output_lock_attach_render(osrc->output, false);
			if (osrc->software_cursors_locked) {
				wlr_output_lock_software_cursors(osrc->output, false);
			}
		}
		osrc->software_cursors_locked = false;
		wlr_swapchain_destroy(osrc->mask_swapchain);
		osrc->mask_swapchain = NULL;
		osrc->prev_masked = false;
	}
}

static void output_source_request_frame(struct wlr_ext_image_capture_source_v1 *base,
		bool schedule_frame) {
	struct tide_output_source *osrc = wl_container_of(base, osrc, base);
	if (schedule_frame) {
		wlr_output_schedule_frame(osrc->output);
	}
}

static bool copy_masked_buffer(struct tide_output_source *osrc,
		struct wlr_ext_image_copy_capture_frame_v1 *dst_frame,
		struct wlr_buffer *src_buf, const struct wlr_box *boxes, size_t nboxes) {
	struct wlr_output *output = osrc->output;
	if (!output->swapchain) {
		sway_log(SWAY_ERROR, "tide: no output swapchain for no_screen_share");
		return false;
	}
	const struct wlr_drm_format *fmt = &output->swapchain->format;

	if (!osrc->mask_swapchain
			|| !osrc->mask_swapchain->allocator
			|| osrc->mask_swapchain->width != src_buf->width
			|| osrc->mask_swapchain->height != src_buf->height
			|| osrc->mask_swapchain->format.format != fmt->format) {
		wlr_swapchain_destroy(osrc->mask_swapchain);
		osrc->mask_swapchain = wlr_swapchain_create(server.allocator,
			src_buf->width, src_buf->height, fmt);
		if (!osrc->mask_swapchain) {
			sway_log(SWAY_ERROR, "tide: failed to allocate no_screen_share swapchain");
			return false;
		}
	}

	struct wlr_buffer *masked = wlr_swapchain_acquire(osrc->mask_swapchain);
	if (!masked) {
		sway_log(SWAY_ERROR, "tide: failed to acquire no_screen_share buffer");
		return false;
	}
	struct wlr_texture *tex = wlr_texture_from_buffer(server.renderer, src_buf);
	if (!tex) {
		sway_log(SWAY_ERROR, "tide: failed to import output buffer for no_screen_share");
		wlr_buffer_unlock(masked);
		return false;
	}
	struct wlr_render_pass *pass =
		wlr_renderer_begin_buffer_pass(server.renderer, masked, NULL);
	bool ok = false;
	if (pass) {
		wlr_render_pass_add_texture(pass, &(struct wlr_render_texture_options){
			.texture = tex,
			.dst_box = { 0, 0, src_buf->width, src_buf->height },
			.blend_mode = WLR_RENDER_BLEND_MODE_NONE,
		});
		for (size_t i = 0; i < nboxes; i++) {
			wlr_render_pass_add_rect(pass, &(struct wlr_render_rect_options){
				.box = boxes[i],
				.color = { 0, 0, 0, 1 },
				.blend_mode = WLR_RENDER_BLEND_MODE_NONE,
			});
		}
		ok = wlr_render_pass_submit(pass);
	}
	wlr_texture_destroy(tex);
	if (ok) {
		ok = wlr_ext_image_copy_capture_frame_v1_copy_buffer(
			dst_frame, masked, server.renderer);
	}
	wlr_buffer_unlock(masked);
	return ok;
}

static void output_source_copy_frame(struct wlr_ext_image_capture_source_v1 *base,
		struct wlr_ext_image_copy_capture_frame_v1 *dst_frame,
		struct wlr_ext_image_capture_source_v1_frame_event *frame_event) {
	struct tide_output_source *osrc = wl_container_of(base, osrc, base);
	if (!osrc->committed_state || !osrc->committed_state->buffer) {
		wlr_ext_image_copy_capture_frame_v1_fail(dst_frame,
			EXT_IMAGE_COPY_CAPTURE_FRAME_V1_FAILURE_REASON_UNKNOWN);
		return;
	}
	struct wlr_buffer *src_buf = osrc->committed_state->buffer;
	struct sway_output *sway_output = osrc->output->data;
	struct wlr_box *boxes = NULL;
	size_t nboxes = 0;
	if (!collect_hidden_boxes(sway_output, osrc->output,
			src_buf->width, src_buf->height, &boxes, &nboxes)) {
		wlr_ext_image_copy_capture_frame_v1_fail(dst_frame,
			EXT_IMAGE_COPY_CAPTURE_FRAME_V1_FAILURE_REASON_UNKNOWN);
		return;
	}

	bool ok;
	if (nboxes == 0) {
		ok = wlr_ext_image_copy_capture_frame_v1_copy_buffer(
			dst_frame, src_buf, server.renderer);
	} else {
		ok = copy_masked_buffer(osrc, dst_frame, src_buf, boxes, nboxes);
	}
	free(boxes);

	if (ok) {
		wlr_ext_image_copy_capture_frame_v1_ready(dst_frame,
			osrc->output->transform, &osrc->committed_when);
	} else {
		wlr_ext_image_copy_capture_frame_v1_fail(dst_frame,
			EXT_IMAGE_COPY_CAPTURE_FRAME_V1_FAILURE_REASON_UNKNOWN);
	}
}

static struct wlr_ext_image_capture_source_v1_cursor *output_source_get_pointer_cursor(
		struct wlr_ext_image_capture_source_v1 *base, struct wlr_seat *seat) {
	struct tide_output_source *osrc = wl_container_of(base, osrc, base);
	struct tide_cursor_source *csrc;
	wl_list_for_each(csrc, &osrc->cursors, link) {
		if (csrc->seat == seat) {
			return &csrc->cursor;
		}
	}
	csrc = calloc(1, sizeof(*csrc));
	if (!csrc) {
		sway_log(SWAY_ERROR, "tide: out of memory creating cursor capture source");
		return NULL;
	}
	wlr_ext_image_capture_source_v1_cursor_init(&csrc->cursor, &cursor_source_impl);
	csrc->output_source = osrc;
	csrc->seat = seat;
	wl_list_insert(&osrc->cursors, &csrc->link);
	csrc->seat_destroy.notify = cursor_handle_seat_destroy;
	wl_signal_add(&seat->events.destroy, &csrc->seat_destroy);
	return &csrc->cursor;
}

static const struct wlr_ext_image_capture_source_v1_interface output_source_impl = {
	.start = output_source_start,
	.stop = output_source_stop,
	.request_frame = output_source_request_frame,
	.copy_frame = output_source_copy_frame,
	.get_pointer_cursor = output_source_get_pointer_cursor,
};

static void output_source_destroy(struct tide_output_source *osrc) {
	osrc->destroying = true;
	struct tide_cursor_source *csrc, *tmp;
	wl_list_for_each_safe(csrc, tmp, &osrc->cursors, link) {
		cursor_source_destroy(csrc);
	}
	wlr_ext_image_capture_source_v1_finish(&osrc->base);
	if (osrc->start_count > 0) {
		wl_list_remove(&osrc->output_commit.link);
		osrc->start_count = 0;
	}
	wl_list_remove(&osrc->output_destroy.link);
	wl_list_remove(&osrc->link);
	wlr_swapchain_destroy(osrc->mask_swapchain);
	free(osrc);
}

static void handle_output_destroy(struct wl_listener *listener, void *data) {
	struct tide_output_source *osrc = wl_container_of(listener, osrc, output_destroy);
	output_source_destroy(osrc);
}

static struct tide_output_source *get_or_create_output_source(struct wlr_output *output) {
	struct tide_output_source *osrc;
	wl_list_for_each(osrc, &output_sources, link) {
		if (osrc->output == output) {
			return osrc;
		}
	}
	osrc = calloc(1, sizeof(*osrc));
	if (!osrc) {
		sway_log(SWAY_ERROR, "tide: out of memory creating output capture source");
		return NULL;
	}
	wlr_ext_image_capture_source_v1_init(&osrc->base, &output_source_impl);
	osrc->output = output;
	wl_list_init(&osrc->cursors);
	wl_list_insert(&output_sources, &osrc->link);
	osrc->output_destroy.notify = handle_output_destroy;
	wl_signal_add(&output->events.destroy, &osrc->output_destroy);
	return osrc;
}

static void inert_source_destroy(struct wl_client *client, struct wl_resource *resource) {
	wl_resource_destroy(resource);
}

static const struct ext_image_capture_source_v1_interface inert_source_impl = {
	.destroy = inert_source_destroy,
};

static void manager_create_source(struct wl_client *client,
		struct wl_resource *manager_resource, uint32_t new_id,
		struct wl_resource *output_resource) {
	struct wlr_output *output = wlr_output_from_resource(output_resource);
	if (!output) {
		struct wl_resource *res = wl_resource_create(client,
			&ext_image_capture_source_v1_interface, 1, new_id);
		if (!res) {
			wl_client_post_no_memory(client);
			return;
		}
		wl_resource_set_implementation(res, &inert_source_impl, NULL, NULL);
		return;
	}
	struct tide_output_source *osrc = get_or_create_output_source(output);
	if (!osrc) {
		wl_client_post_no_memory(client);
		return;
	}
	wlr_ext_image_capture_source_v1_create_resource(&osrc->base, client, new_id);
}

static void manager_destroy(struct wl_client *client, struct wl_resource *resource) {
	wl_resource_destroy(resource);
}

static const struct ext_output_image_capture_source_manager_v1_interface manager_impl = {
	.create_source = manager_create_source,
	.destroy = manager_destroy,
};

static void manager_bind(struct wl_client *client, void *data,
		uint32_t version, uint32_t id) {
	struct wl_resource *res = wl_resource_create(client,
		&ext_output_image_capture_source_manager_v1_interface, version, id);
	if (!res) {
		wl_client_post_no_memory(client);
		return;
	}
	wl_resource_set_implementation(res, &manager_impl, NULL, NULL);
}

bool tide_capture_output_manager_create(struct wl_display *display) {
	output_manager_global = wl_global_create(display,
		&ext_output_image_capture_source_manager_v1_interface, 1,
		NULL, manager_bind);
	return output_manager_global != NULL;
}

/* --- IPC capture events --- */

static void handle_destroy(struct wl_listener *listener, void *data) {
	struct session *s = wl_container_of(listener, s, destroy);
	wl_list_remove(&s->destroy.link);
	ipc_event_capture("stop", s->con_id);
	free(s);
}

struct find {
	struct wlr_ext_image_capture_source_v1 *source;
	size_t con_id;
};

static void find_window(struct sway_container *con, void *data) {
	struct find *f = data;
	if (con->view && con->view->image_capture_source
			&& con->view->image_capture_source == f->source) {
		f->con_id = con->node.id;
	}
}

static void handle_new_session(struct wl_listener *listener, void *data) {
	struct wlr_ext_image_copy_capture_session_v1 *session = data;
	// A window's source is the one its capture request made for it
	struct find f = { session->source, 0 };
	root_for_each_container(find_window, &f);
	/* Otherwise it's an output's, not a cursor's */
	if (!f.con_id && session->source->impl != &output_source_impl) {
		return;
	}
	struct session *s = calloc(1, sizeof(*s));
	if (!s) {
		sway_log(SWAY_ERROR, "tide: no memory to follow a capture session");
		return;
	}
	s->con_id = f.con_id;
	s->destroy.notify = handle_destroy;
	wl_signal_add(&session->events.destroy, &s->destroy);
	ipc_event_capture("start", s->con_id);
}

void tide_capture_init(struct wlr_ext_image_copy_capture_manager_v1 *manager) {
	new_session.notify = handle_new_session;
	wl_signal_add(&manager->events.new_session, &new_session);
}

void tide_capture_fini(void) {
	struct tide_output_source *osrc, *tmp;
	wl_list_for_each_safe(osrc, tmp, &output_sources, link) {
		output_source_destroy(osrc);
	}
	if (output_manager_global) {
		wl_global_destroy(output_manager_global);
		output_manager_global = NULL;
	}
	if (new_session.notify) {
		wl_list_remove(&new_session.link);
		new_session.notify = NULL;
	}
}
