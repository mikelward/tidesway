/*
 * tide's layouts in sway, ported from tidewm's layout.h and dwl's tile()
 * and monocle(), to the pixel. A workspace is one of tidewm's parts: it
 * keeps its own layouts, mfact and nmaster, and each layout its own mfact
 * and nmaster. Its tiled windows, in tree order, are tidewm's clients in
 * stack order: the masters first, then the stack.
 *
 * Geometry is tide's (hypr/tide/geometry.lua): boxes on whole pixels,
 * neighbors sharing an edge, covering the window area with no gap and no
 * overlap. A window's size hints can make it taller or shorter than its
 * box, and then the rows after it in its column start at its bottom.
 *
 * tidewm's floating layout places nothing: each tile stays where it was,
 * as dwl's does, and a new one opens in the middle, at its own size.
 */
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wlr/util/box.h>
#include "list.h"
#include "log.h"
#include "sway/config.h"
#include "sway/ipc-server.h"
#include "sway/output.h"
#include "sway/tide/layout.h"
#include "sway/tree/arrange.h"
#include "sway/tree/container.h"
#include "sway/tree/root.h"
#include "sway/tree/view.h"
#include "sway/tree/workspace.h"

#define TIDE_MIN(a, b) ((a) < (b) ? (a) : (b))
#define TIDE_MAX(a, b) ((a) > (b) ? (a) : (b))

static const char *const names[TIDE_LAYOUTS] = {
	[TIDE_TILE] = "tile",
	[TIDE_THREECOL] = "threecol",
	[TIDE_TWOCOL] = "twocol",
	[TIDE_MONOCLE] = "monocle",
	[TIDE_FLOATING] = "floating",
};

// config.def.h's layouts' symbols in tidewm
static const char *const symbols[TIDE_LAYOUTS] = {
	[TIDE_TILE] = "[]=",
	[TIDE_THREECOL] = "|M|",
	[TIDE_TWOCOL] = "||=",
	[TIDE_MONOCLE] = "[M]",
	[TIDE_FLOATING] = "><>",
};

// tidewm's config.h: a lone window is 80% wide from 2.1, 60% from 3.2
static const struct tide_single_rule single_window[] = {
	{ 2.1, 0.8 },
	{ 3.2, 0.6 },
};

// tidewm's monitor rule, and the layouts' own defaults (lt_defaults)
#define RULE_MFACT 0.55f
#define RULE_NMASTER 1

void tide_config_defaults(struct tide_config *tc) {
	memset(tc, 0, sizeof(*tc));
	tc->first_layout[0] = tc->first_layout[1] = TIDE_NONE;
	tc->new_window = -1;
	tc->resize_grab = -1;
}

const char *tide_layout_name(enum tide_layout lt) {
	return lt >= 0 && lt < TIDE_LAYOUTS ? names[lt] : NULL;
}

/* lt's mfact and nmaster before they're changed: the config file's
 * layout_defaults, then tide's, then the monitor rule's */
static void mode_defaults(enum tide_layout lt, float *mfact, int *nmaster) {
	*mfact = RULE_MFACT;
	*nmaster = RULE_NMASTER;
	if (lt == TIDE_THREECOL) {
		*mfact = 0.5f;
		*nmaster = 1;
	} else if (lt == TIDE_TWOCOL) {
		*mfact = 0.72f;
		*nmaster = 2;
	}
	if (lt < 0 || lt >= TIDE_MODES || !config) {
		return;
	}
	if (config->tide.layout_defaults[lt].has_mfact) {
		*mfact = config->tide.layout_defaults[lt].mfact;
	}
	if (config->tide.layout_defaults[lt].has_nmaster) {
		*nmaster = config->tide.layout_defaults[lt].nmaster;
	}
}

// Where an ultrawide monitor begins: ultrawide_aspect, else tide's 2.1
static double ultrawide(void) {
	return config && config->tide.ultrawide_aspect > 0 ?
		config->tide.ultrawide_aspect : 2.1;
}

/* The layout a new workspace starts in: default_layout for its output's
 * aspect, else threecol on an ultrawide and tile otherwise */
static enum tide_layout first_layout(struct sway_output *output) {
	int wide = output && output->height > 0 &&
		output->width >= ultrawide() * output->height;
	enum tide_layout lt = wide ? TIDE_THREECOL : TIDE_TILE;
	if (config && config->tide.first_layout[wide] != TIDE_NONE) {
		lt = config->tide.first_layout[wide];
	}
	return lt;
}

static void defaults_for(struct tide_workspace *t, struct sway_output *output) {
	enum tide_layout lt = first_layout(output);
	memset(t->modes, 0, sizeof(t->modes));
	t->lt[0] = lt;
	// Toggling first goes to floating, as tidewm's second layout is
	t->lt[1] = lt == TIDE_FLOATING ? TIDE_TILE : TIDE_FLOATING;
	t->sellt = 0;
	t->single = 0;
	t->col_n = 0;
	mode_defaults(lt, &t->mfact, &t->nmaster);
}

void tide_workspace_init(struct sway_workspace *ws) {
	struct tide_workspace *t = &ws->tide;
	memset(t, 0, sizeof(*t));
	defaults_for(t, NULL);
	if (ws->output && ws->output->width > 0 && ws->output->height > 0) {
		defaults_for(t, ws->output);
		t->settled = true;
	}
}

/* ws's layouts, chosen by its output's aspect once it has one, as tidewm
 * waits for a monitor's geometry */
static struct tide_workspace *settled(struct sway_workspace *ws) {
	struct tide_workspace *t = &ws->tide;
	if (!t->settled && ws->output && ws->output->width > 0
			&& ws->output->height > 0) {
		defaults_for(t, ws->output);
		t->settled = true;
	}
	return t;
}

enum tide_layout tide_workspace_layout(struct sway_workspace *ws) {
	if (!ws) {
		return TIDE_NONE;
	}
	struct tide_workspace *t = settled(ws);
	return t->off ? TIDE_NONE : t->lt[t->sellt];
}

bool tide_placed_by_hand(struct sway_container *con) {
	struct sway_workspace *ws = con->pending.workspace;
	return con->view && ws && !container_is_floating_or_child(con)
		&& tide_workspace_layout(ws) == TIDE_FLOATING;
}

// Whether con is a tile tide lays out: not fullscreen, nor minimized
static bool tiles(struct sway_container *con) {
	return con->pending.fullscreen_mode == FULLSCREEN_NONE
		&& !(con->view && con->view->tide.minimized);
}

/* ws's tiled windows in tree order, into out. Split containers, sway's
 * own, are passed through, but a fullscreen one, which is no more a tile
 * than a fullscreen window is: sway arranges it, and what's in it. */
static void collect(list_t *children, list_t *out) {
	for (int i = 0; i < children->length; i++) {
		struct sway_container *child = children->items[i];
		if (child->view) {
			if (tiles(child)) {
				list_add(out, child);
			}
		} else if (child->pending.fullscreen_mode == FULLSCREEN_NONE) {
			collect(child->pending.children, out);
		}
	}
}

void tide_layout_symbol(struct sway_workspace *ws, char *buf, int size) {
	enum tide_layout lt = tide_workspace_layout(ws);
	if (lt == TIDE_NONE) {
		snprintf(buf, size, "%s", "");
		return;
	}
	if (lt == TIDE_MONOCLE) {
		// monocle counts its windows, as dwl's monocle() does
		list_t *leaves = create_list();
		collect(ws->tiling, leaves);
		int n = leaves->length;
		list_free(leaves);
		if (n) {
			snprintf(buf, size, "[%d]", n);
			return;
		}
	}
	snprintf(buf, size, "%s", symbols[lt]);
}

/* Cuts [start, start + len) into n pieces weighted by w, into pos and
 * size. Each edge is rounded, not each size, so the pieces meet and add up
 * to len. */
static void spans(int start, int len, const double *w, int n, int *pos, int *size) {
	double total = 0, acc = 0;
	int prev = start;
	for (int i = 0; i < n; i++) {
		total += w[i];
	}
	for (int i = 0; i < n; i++) {
		acc += w[i];
		int edge = (int)floor(start + len * acc / total + 0.5);
		pos[i] = prev;
		size[i] = edge - prev;
		prev = edge;
	}
}

// n columns, at most 16, across area, weighted by w, into out
static void columns(struct wlr_box area, const double *w, int n, struct wlr_box *out) {
	int pos[16], size[16];
	spans(area.x, area.width, w, n, pos, size);
	for (int i = 0; i < n; i++) {
		out[i] = (struct wlr_box){ pos[i], area.y, size[i], area.height };
	}
}

// n equal rows down area, into out
static void rows(struct wlr_box area, int n, struct wlr_box *out) {
	int prev = area.y;
	for (int i = 0; i < n; i++) {
		int edge = (int)floor(area.y + area.height * (i + 1) / (double)n + 0.5);
		out[i] = (struct wlr_box){ area.x, prev, area.width, edge - prev };
		prev = edge;
	}
}

static bool same_column(const struct wlr_box *a, const struct wlr_box *b) {
	return a->x == b->x && a->width == b->width;
}

/* Gives con box, as dwl's resize() does: at least 1 pixel, and its content
 * within its size hints, its borders and title bar added to them, as
 * dwl's applybounds() adds its border. Returns the height it took. */
static int resize(struct sway_container *con, struct wlr_box box) {
	double min_w, max_w, min_h, max_h;
	view_get_constraints(con->view, &min_w, &max_w, &min_h, &max_h);
	con->pending.x = box.x;
	con->pending.y = box.y;
	con->pending.width = TIDE_MAX(1, box.width);
	con->pending.height = TIDE_MAX(1, box.height);
	// The content's size in the box tells what its decorations take
	arrange_container(con);
	int deco_w = (int)(con->pending.width - con->pending.content_width);
	int deco_h = (int)(con->pending.height - con->pending.content_height);
	int width = (int)con->pending.width - deco_w;
	int height = (int)con->pending.height - deco_h;
	if (min_w > width && min_w < INT_MAX) {
		width = (int)min_w;
	}
	if (min_h > height && min_h < INT_MAX) {
		height = (int)min_h;
	}
	if (max_w > 0 && max_w < width) {
		width = (int)max_w;
	}
	if (max_h > 0 && max_h < height) {
		height = (int)max_h;
	}
	width = TIDE_MAX(1, width + deco_w);
	height = TIDE_MAX(1, height + deco_h);
	if (width != con->pending.width || height != con->pending.height) {
		con->pending.width = width;
		con->pending.height = height;
		arrange_container(con);
	}
	return height;
}

/* Gives the n windows the boxes, in order. As dwl's tile() goes on from
 * each window's real height, the rows after a window in its column start
 * at its bottom, and share what's left of the column evenly. */
static void place(list_t *leaves, struct wlr_box *boxes, int n) {
	for (int i = 0; i < n; i++) {
		int height = resize(leaves->items[i], boxes[i]);
		if (height == boxes[i].height) {
			continue;
		}
		// The later rows in this column, and where it ends
		int end = boxes[i].y + boxes[i].height, bottom = end, count = 0;
		for (int j = i + 1; j < n; j++) {
			if (same_column(&boxes[j], &boxes[i]) && boxes[j].y >= end) {
				count++;
				bottom = boxes[j].y + boxes[j].height;
			}
		}
		int top = boxes[i].y + height;
		int left = TIDE_MAX(bottom - top, 0);
		// Each is checked before it's moved, so the later ones still are
		for (int j = i + 1, k = 0; j < n && k < count; j++) {
			if (!same_column(&boxes[j], &boxes[i]) || boxes[j].y < end) {
				continue;
			}
			boxes[j].y = top + (int)floor(left * k / (double)count + 0.5);
			boxes[j].height = top + (int)floor(left * (k + 1) / (double)count + 0.5)
				- boxes[j].y;
			k++;
		}
	}
}

/* The lone window's width, as a fraction: the workspace's own, else the
 * single_window rule the window area's aspect reaches with the largest
 * min_aspect, else the whole width */
static double single_width(struct tide_workspace *t, struct wlr_box area) {
	const struct tide_single_rule *r = single_window;
	int n = sizeof(single_window) / sizeof(single_window[0]);
	if (config && config->tide.nsingles) {
		r = config->tide.singles;
		n = config->tide.nsingles;
	}
	double aspect = area.height > 0 ? area.width / (double)area.height : 0;
	double best = -1, width = 1;
	if (t->single > 0) {
		return TIDE_MAX(0.1, TIDE_MIN(t->single, 1));
	}
	for (int i = 0; i < n; i++) {
		if (aspect >= r[i].min_aspect && r[i].min_aspect > best) {
			best = r[i].min_aspect;
			width = r[i].width;
		}
	}
	return TIDE_MAX(0.1, TIDE_MIN(width, 1));
}

// The lone window's box: centered at its width
static struct wlr_box single_box(struct tide_workspace *t, struct wlr_box area) {
	double f = single_width(t, area), side = (1 - f) / 2;
	if (f >= 1) {
		return area;
	}
	struct wlr_box cols[3];
	columns(area, (double[]){ side, f, side }, 3, cols);
	return cols[1];
}

// dwl's tile(), with its rounding
static void tile(struct tide_workspace *t, struct wlr_box area, list_t *leaves) {
	int n = leaves->length, mw, my = 0, ty = 0;
	if (n > t->nmaster) {
		mw = t->nmaster ? (int)roundf(area.width * t->mfact) : 0;
	} else {
		mw = area.width;
	}
	for (int i = 0; i < n; i++) {
		struct sway_container *con = leaves->items[i];
		if (i < t->nmaster) {
			my += resize(con, (struct wlr_box){ area.x, area.y + my, mw,
				(area.height - my) / (TIDE_MIN(n, t->nmaster) - i) });
		} else {
			ty += resize(con, (struct wlr_box){ area.x + mw, area.y + ty,
				area.width - mw, (area.height - ty) / (n - i) });
		}
	}
}

/* Column weights for multi-column layouts (threecol with 2+ stack windows,
 * twocol with 2+ columns), into w[0..k-1] summing to 1. Returns k, or 0 for
 * single-column or plain 2-column mfact layouts. */
static int col_weights(struct tide_workspace *t, enum tide_layout lt, int n, double w[16]) {
	if (lt == TIDE_THREECOL) {
		int nm = TIDE_MIN(TIDE_MAX(t->nmaster, 1), n);
		if (n - nm < 2) {
			return 0;
		}
		if (t->col_n == 3) {
			memcpy(w, t->col_w, 3 * sizeof(w[0]));
			return 3;
		}
		w[0] = (1.0 - t->mfact) / 2.0;
		w[1] = t->mfact;
		w[2] = (1.0 - t->mfact) / 2.0;
		return 3;
	}
	if (lt == TIDE_TWOCOL) {
		int nm = TIDE_MIN(TIDE_MAX(t->nmaster, 1), TIDE_MIN(n, 15));
		int k = nm == n ? nm : nm + 1;
		if (k < 2) {
			return 0;
		}
		if (t->col_n == k) {
			memcpy(w, t->col_w, (size_t)k * sizeof(w[0]));
			return k;
		}
		if (nm == n) {
			for (int i = 0; i < nm; i++) {
				w[i] = 1.0 / nm;
			}
		} else {
			for (int i = 0; i < nm; i++) {
				w[i] = t->mfact / nm;
			}
			w[nm] = 1.0 - t->mfact;
		}
		return k;
	}
	return 0;
}

/* The master centered, with a stack either side. With one stack window
 * it's the master and one column. Stack windows go right, left, right...,
 * so adding one never moves another to the other side. */
static void threecol(struct tide_workspace *t, struct wlr_box area, list_t *leaves) {
	int n = leaves->length;
	struct wlr_box *boxes = calloc(n, sizeof(*boxes)), cols[3];
	if (!boxes) {
		sway_log(SWAY_ERROR, "tide: can't allocate %d boxes", n);
		return;
	}
	double two[2] = { t->mfact, 1 - t->mfact };
	double three[16];
	int nm = TIDE_MIN(TIDE_MAX(t->nmaster, 1), n), s = n - nm;
	if (s == 0) {
		rows(area, n, boxes);
	} else if (s == 1) {
		columns(area, two, 2, cols);
		rows(cols[0], nm, boxes);
		boxes[nm] = cols[1];
	} else {
		col_weights(t, TIDE_THREECOL, n, three);
		columns(area, three, 3, cols);
		int nright = (s + 1) / 2, r = 0, l = 0;
		struct wlr_box *right = calloc(nright, sizeof(*right));
		struct wlr_box *left = calloc(s - nright, sizeof(*left));
		if (!right || !left) {
			sway_log(SWAY_ERROR, "tide: can't allocate %d boxes", s);
			free(right);
			free(left);
			free(boxes);
			return;
		}
		rows(cols[2], nright, right);
		rows(cols[0], s - nright, left);
		rows(cols[1], nm, boxes);
		for (int k = 0; k < s; k++) {
			boxes[nm + k] = k % 2 == 0 ? right[r++] : left[l++];
		}
		free(right);
		free(left);
	}
	place(leaves, boxes, n);
	free(boxes);
}

/* The masters as full-height columns side by side, sharing mfact of the
 * width, and the rest stacked on the right. With no stack the masters
 * share the whole width. */
static void twocol(struct tide_workspace *t, struct wlr_box area, list_t *leaves) {
	int n = leaves->length;
	struct wlr_box *boxes = calloc(n, sizeof(*boxes)), cols[16];
	double w[16];
	if (!boxes) {
		sway_log(SWAY_ERROR, "tide: can't allocate %d boxes", n);
		return;
	}
	// At most 15 master columns, which fit columns()' arrays
	int nm = TIDE_MIN(TIDE_MAX(t->nmaster, 1), TIDE_MIN(n, 15));
	int k = col_weights(t, TIDE_TWOCOL, n, w);
	if (k < 2) {
		w[0] = 1.0;
		k = 1;
	}
	columns(area, w, k, cols);
	for (int i = 0; i < nm; i++) {
		boxes[i] = cols[i];
	}
	if (nm < n) {
		rows(cols[nm], n - nm, boxes + nm);
	}
	place(leaves, boxes, n);
	free(boxes);
}

/* The floating layout's: each window stays where it is, kept on area
 * if it's off it, at the size its hints allow; a new one, with no place
 * yet, opens in the middle at its own size, at most 4/5 of the area's, as
 * a window floating as it opens does in tidewm */
static void by_hand(struct wlr_box area, list_t *leaves) {
	for (int i = 0; i < leaves->length; i++) {
		struct sway_container *con = leaves->items[i];
		struct wlr_box box = { (int)con->pending.x, (int)con->pending.y,
			(int)con->pending.width, (int)con->pending.height }, both;
		if (box.width <= 0 || box.height <= 0) {
			box.width = con->view->natural_width > 0 ?
				con->view->natural_width : area.width;
			box.height = con->view->natural_height > 0 ?
				con->view->natural_height : area.height;
			box.width = TIDE_MIN(box.width, area.width * 4 / 5);
			box.height = TIDE_MIN(box.height, area.height * 4 / 5);
			box.x = area.x + (area.width - box.width) / 2;
			box.y = area.y + (area.height - box.height) / 2;
		} else if (!wlr_box_intersection(&both, &box, &area)) {
			box.x = TIDE_MAX(area.x, TIDE_MIN(box.x, area.x + area.width - box.width));
			box.y = TIDE_MAX(area.y, TIDE_MIN(box.y, area.y + area.height - box.height));
		}
		resize(con, box);
	}
}

/* Split containers take the whole area, so their windows place by it; a
 * fullscreen one, across every output, keeps the output's or the root's,
 * as a fullscreen window does */
static void cover(list_t *children, struct wlr_box area) {
	for (int i = 0; i < children->length; i++) {
		struct sway_container *child = children->items[i];
		if (child->view || child->pending.fullscreen_mode != FULLSCREEN_NONE) {
			continue;
		}
		child->pending.x = area.x;
		child->pending.y = area.y;
		child->pending.width = area.width;
		child->pending.height = area.height;
		node_set_dirty(&child->node);
		cover(child->pending.children, area);
	}
}

bool tide_arrange_workspace(struct sway_workspace *ws) {
	enum tide_layout lt = tide_workspace_layout(ws);
	if (lt == TIDE_NONE) {
		return false;
	}
	struct tide_workspace *t = &ws->tide;
	struct wlr_box area;
	workspace_get_box(ws, &area);
	cover(ws->tiling, area);
	list_t *leaves = create_list();
	collect(ws->tiling, leaves);
	if (lt == TIDE_FLOATING) {
		by_hand(area, leaves);
	} else if (leaves->length == 1) {
		// A lone window has the single-window width, in any layout
		struct wlr_box box = single_box(t, area);
		place(leaves, &box, 1);
	} else if (leaves->length) {
		switch (lt) {
		case TIDE_TILE:
			tile(t, area, leaves);
			break;
		case TIDE_THREECOL:
			threecol(t, area, leaves);
			break;
		case TIDE_TWOCOL:
			twocol(t, area, leaves);
			break;
		case TIDE_MONOCLE:
			for (int i = 0; i < leaves->length; i++) {
				resize(leaves->items[i], area);
			}
			break;
		case TIDE_FLOATING:
		case TIDE_NONE:
		case TIDE_LAYOUTS:
			break;
		}
	}
	list_free(leaves);
	return true;
}

bool tide_arrange_container(struct sway_container *con) {
	struct sway_workspace *ws = con->pending.workspace;
	/* A fullscreen container, and what's in it, keeps sway's arrangement:
	 * arrange_workspace arranges it with arrange_container, so sending it
	 * back there would never end */
	if (con->view || !ws || container_is_floating_or_child(con)
			|| container_is_fullscreen_or_child(con)
			|| tide_workspace_layout(ws) == TIDE_NONE) {
		return false;
	}
	arrange_workspace(ws);
	return true;
}

/* tide_flatten's: ws's windows in tree order, into out, with a fullscreen
 * split container whole, as one: dissolved, it would take its fullscreen
 * with it, and the workspace would show its tiles instead */
static void units(list_t *children, list_t *out) {
	for (int i = 0; i < children->length; i++) {
		struct sway_container *child = children->items[i];
		if (child->view || child->pending.fullscreen_mode != FULLSCREEN_NONE) {
			list_add(out, child);
		} else {
			units(child->pending.children, out);
		}
	}
}

/* Makes ws's tiled windows its direct children, in tree order, so tide's
 * order is the tiling list's, dropping sway's split containers. A tide
 * layout needs no splits: they come from sway's commands, as a move up
 * on a row, which tide lays out by their windows' order. A fullscreen
 * split stays, till it's fullscreen no more. */
void tide_flatten(struct sway_workspace *ws) {
	bool nested = false;
	for (int i = 0; i < ws->tiling->length; i++) {
		struct sway_container *child = ws->tiling->items[i];
		nested |= !child->view && child->pending.fullscreen_mode == FULLSCREEN_NONE;
	}
	if (!nested) {
		return;
	}
	list_t *leaves = create_list(), *splits = create_list();
	units(ws->tiling, leaves);
	// container_detach() lets go of a global fullscreen, which stays
	struct sway_container *global = root->fullscreen_global;
	for (int i = 0; i < leaves->length; i++) {
		struct sway_container *leaf = leaves->items[i];
		struct sway_container *parent = leaf->pending.parent;
		container_detach(leaf);
		// Its split containers, emptied, innermost first
		while (parent && !parent->pending.children->length) {
			struct sway_container *up = parent->pending.parent;
			list_add(splits, parent);
			container_detach(parent);
			parent = up;
		}
	}
	for (int i = 0; i < splits->length; i++) {
		container_begin_destroy(splits->items[i]);
	}
	for (int i = 0; i < leaves->length; i++) {
		workspace_insert_tiling_direct(ws, leaves->items[i], i);
		if (leaves->items[i] == global) {
			root->fullscreen_global = global;
		}
	}
	list_free(leaves);
	list_free(splits);
}

/* How many of ws's tiled windows come first as masters, as its layout
 * arranges them: monocle's first counting as one, threecol's at least
 * one, twocol's one to 15 */
static int masters(struct sway_workspace *ws) {
	struct tide_workspace *t = &ws->tide;
	switch (tide_workspace_layout(ws)) {
	case TIDE_MONOCLE:
		return 1;
	case TIDE_THREECOL:
		return TIDE_MAX(t->nmaster, 1);
	case TIDE_TWOCOL:
		return TIDE_MIN(TIDE_MAX(t->nmaster, 1), 15);
	case TIDE_FLOATING:
		return 0;
	default:
		return t->nmaster;
	}
}

struct sway_container *tide_add_new(struct sway_workspace *ws,
		struct sway_container *con, struct sway_container *focused) {
	if (tide_workspace_layout(ws) == TIDE_NONE) {
		return NULL;
	}
	int rule = config->tide.new_window >= 0 ? config->tide.new_window : TIDE_NEW_END;
	if (con->pending.workspace) {
		container_detach(con);
	}
	// The window itself goes in, a direct child, so the tree stays flat
	tide_flatten(ws);
	list_t *tiling = ws->tiling;
	int to = tiling->length;
	if (rule == TIDE_NEW_MASTER) {
		to = 0;
	} else if (rule == TIDE_NEW_TOP) {
		// Before the stack's first window, or with no stack, last
		int want = masters(ws), seen = 0;
		for (int i = 0; i < tiling->length; i++) {
			if (!tiles(tiling->items[i])) {
				continue;
			}
			if (seen++ == want) {
				to = i;
				break;
			}
		}
	} else if (rule == TIDE_NEW_NEXT && focused && focused != con) {
		int f = list_find(tiling, focused);
		if (f >= 0) {
			to = f + 1;
		}
	}
	workspace_insert_tiling_direct(ws, con, to);
	// A split container moved in gives its windows that place, in order
	tide_flatten(ws);
	if (con->node.destroying) {
		/* Gone with the split, con leaves the workspace to no caller that
		 * arranges it by con's, as floating disable does */
		arrange_workspace(ws);
	}
	return con;
}

void tide_normalize(struct sway_workspace *ws) {
	/* A tide layout keeps its windows direct children of the workspace,
	 * with no tabs or stacks around them: sway's split containers go, and
	 * a tabbed or stacked workspace is a row, as sway's layouts again */
	tide_flatten(ws);
	if (ws->layout == L_TABBED || ws->layout == L_STACKED) {
		ws->layout = ws->prev_split_layout != L_NONE ? ws->prev_split_layout : L_HORIZ;
	}
}

void tide_leave(struct sway_workspace *ws) {
	if (tide_workspace_layout(ws) == TIDE_NONE) {
		return;
	}
	ws->tide.off = true;
	// sway's layout command arranges only a layout that changes
	arrange_workspace(ws);
	ipc_event_layout(ws);
}

/* Keeps old's mfact, nmaster and column weights, and takes those lt had,
 * or its defaults: each layout keeps its own */
static void lt_switch(struct tide_workspace *t, enum tide_layout old, enum tide_layout lt) {
	if (old == lt) {
		return;
	}
	if (old != TIDE_NONE) {
		t->modes[old].set = true;
		t->modes[old].mfact = t->mfact;
		t->modes[old].nmaster = t->nmaster;
		t->modes[old].col_n = t->col_n;
		memcpy(t->modes[old].col_w, t->col_w, sizeof(t->col_w));
	}
	if (t->modes[lt].set) {
		t->mfact = t->modes[lt].mfact;
		t->nmaster = t->modes[lt].nmaster;
		t->col_n = t->modes[lt].col_n;
		memcpy(t->col_w, t->modes[lt].col_w, sizeof(t->col_w));
		return;
	}
	mode_defaults(lt, &t->mfact, &t->nmaster);
	t->col_n = 0;
}

void tide_set_layout(struct sway_workspace *ws, enum tide_layout lt) {
	struct tide_workspace *t = settled(ws);
	enum tide_layout old = t->lt[t->sellt];
	t->settled = true;
	t->off = false;
	tide_normalize(ws);
	if (lt == TIDE_NONE || lt != t->lt[t->sellt]) {
		t->sellt ^= 1;
	}
	if (lt != TIDE_NONE) {
		t->lt[t->sellt] = lt;
	}
	if (t->lt[t->sellt] == TIDE_NONE) {
		// Nothing to toggle back to
		t->sellt ^= 1;
	}
	lt_switch(t, old, t->lt[t->sellt]);
	arrange_workspace(ws);
	ipc_event_layout(ws);
}

enum tide_layout tide_cycle(struct sway_workspace *ws, int step) {
	static const enum tide_layout tides[] = { TIDE_TILE, TIDE_THREECOL, TIDE_TWOCOL };
	const enum tide_layout *cycle = tides;
	int n = sizeof(tides) / sizeof(tides[0]);
	if (config->tide.ncycle) {
		cycle = config->tide.cycle;
		n = config->tide.ncycle;
	}
	struct tide_workspace *t = settled(ws);
	enum tide_layout from = t->off ? TIDE_NONE : t->lt[t->sellt];
	if (from == TIDE_MONOCLE) {
		// From monocle, it goes from the layout before, as tide's does
		from = t->lt[t->sellt ^ 1];
	}
	int at = n;
	for (int i = 0; i < n && at == n; i++) {
		if (from == cycle[i]) {
			at = i;
		}
	}
	if (at == n) {
		return cycle[step > 0 ? 0 : n - 1];
	}
	return cycle[(at + n + (step % n + n)) % n];
}

struct sway_container *tide_zoom(struct sway_container *con) {
	struct sway_workspace *ws = con->pending.workspace;
	// Nor in the floating layout, as in tidewm, which has no master
	if (!con->view || !ws || container_is_floating_or_child(con) || !tiles(con)
			|| container_is_fullscreen_or_child(con) // a fullscreen split's
			|| tide_workspace_layout(ws) == TIDE_NONE
			|| tide_workspace_layout(ws) == TIDE_FLOATING) {
		return NULL;
	}
	tide_flatten(ws);
	// The first tiled window that isn't con, con going NULL if it's passed
	struct sway_container *sel = con, *c = NULL;
	for (int i = 0; i < ws->tiling->length; i++) {
		struct sway_container *t = ws->tiling->items[i];
		if (!tiles(t)) {
			continue;
		}
		if (t != sel) {
			c = t;
			break;
		}
		sel = NULL;
	}
	if (!c) {
		return NULL; // con is the only tiled window
	}
	if (!sel) {
		sel = c;
	}
	int at = list_find(ws->tiling, sel);
	if (at < 0) {
		return NULL;
	}
	list_del(ws->tiling, at);
	list_insert(ws->tiling, 0, sel);
	node_set_dirty(&ws->node);
	arrange_workspace(ws);
	return sel;
}

const char *tide_movestack(struct sway_container *con, int step) {
	struct sway_workspace *ws = con->pending.workspace;
	if (!ws || tide_workspace_layout(ws) == TIDE_NONE) {
		return "sway's layouts have no stack";
	}
	if (tide_workspace_layout(ws) == TIDE_FLOATING) {
		return "The floating layout has no stack";
	}
	if (!con->view || container_is_floating_or_child(con) || !tiles(con)) {
		return "A floating or fullscreen window isn't in the stack";
	}
	tide_flatten(ws);
	list_t *tiling = ws->tiling;
	int at = list_find(tiling, con), first = -1, last = -1, found = -1;
	bool passed = false;
	for (int i = 0; i < tiling->length; i++) {
		if (!tiles(tiling->items[i])) {
			continue;
		}
		if (i == at) {
			passed = true;
		} else if (step > 0 && passed && found < 0) {
			found = i;
		} else if (step < 0 && !passed) {
			found = i;
		}
		first = first < 0 ? i : first;
		last = i;
	}
	if (at < 0 || first == last) {
		return NULL;
	}
	if (found >= 0) {
		list_swap(tiling, at, found);
	} else if (step > 0) {
		// From the end, round to the top
		list_del(tiling, at);
		list_insert(tiling, first, con);
	} else {
		list_del(tiling, at);
		list_insert(tiling, last, con);
	}
	node_set_dirty(&ws->node);
	arrange_workspace(ws);
	return NULL;
}

static bool same_defaults(struct tide_config *a, struct tide_config *b) {
	for (int i = 0; i < TIDE_MODES; i++) {
		if (a->layout_defaults[i].has_mfact != b->layout_defaults[i].has_mfact
				|| a->layout_defaults[i].has_nmaster != b->layout_defaults[i].has_nmaster
				|| (a->layout_defaults[i].has_mfact
					&& a->layout_defaults[i].mfact != b->layout_defaults[i].mfact)
				|| (a->layout_defaults[i].has_nmaster
					&& a->layout_defaults[i].nmaster != b->layout_defaults[i].nmaster)) {
			return false;
		}
	}
	return true;
}

static void reset_modes(struct sway_workspace *ws, void *data) {
	struct tide_workspace *t = &ws->tide;
	memset(t->modes, 0, sizeof(t->modes));
	t->col_n = 0;
	mode_defaults(t->lt[t->sellt], &t->mfact, &t->nmaster);
}

void tide_config_reloaded(struct sway_config *old, struct sway_config *new) {
	if (!same_defaults(&old->tide, &new->tide)) {
		root_for_each_workspace(reset_modes, NULL);
	}
}

int tide_edges(struct sway_workspace *ws, struct tide_edge out[16]) {
	enum tide_layout lt = tide_workspace_layout(ws);
	if (lt == TIDE_NONE || lt == TIDE_FLOATING) {
		return 0;
	}
	struct tide_workspace *t = &ws->tide;
	struct wlr_box area, cols[16];
	double w[16];
	workspace_get_box(ws, &area);
	list_t *leaves = create_list();
	collect(ws->tiling, leaves);
	int n = leaves->length;
	list_free(leaves);
	if (n == 0) {
		return 0;
	}
	if (n == 1) {
		struct wlr_box box = single_box(t, area);
		if (box.width >= area.width) {
			return 0;
		}
		out[0] = (struct tide_edge){ .x = box.x, .kind = TIDE_EDGE_LONE, .right = false };
		out[1] = (struct tide_edge){ .x = box.x + box.width, .kind = TIDE_EDGE_LONE, .right = true };
		return 2;
	}
	if (lt == TIDE_TILE) {
		if (t->nmaster <= 0 || n <= t->nmaster) {
			return 0;
		}
		// As tile() rounds the masters' width
		out[0] = (struct tide_edge){
			.x = area.x + (int)roundf((float)area.width * t->mfact),
			.kind = TIDE_EDGE_SPLIT,
		};
		return 1;
	}
	if (lt == TIDE_THREECOL) {
		int nm = TIDE_MIN(TIDE_MAX(t->nmaster, 1), n);
		if (n - nm == 0) {
			return 0;
		}
		if (n - nm == 1) {
			columns(area, (double[]){ t->mfact, 1 - t->mfact }, 2, cols);
			out[0] = (struct tide_edge){ .x = cols[1].x, .kind = TIDE_EDGE_SPLIT };
			return 1;
		}
		int k = col_weights(t, TIDE_THREECOL, n, w);
		columns(area, w, k, cols);
		for (int i = 0; i < k - 1; i++) {
			out[i] = (struct tide_edge){
				.x = cols[i + 1].x,
				.kind = TIDE_EDGE_COL,
				.col = i,
				.ncols = k,
			};
		}
		return k - 1;
	}
	if (lt == TIDE_TWOCOL) {
		int k = col_weights(t, TIDE_TWOCOL, n, w);
		if (k < 2) {
			return 0;
		}
		columns(area, w, k, cols);
		for (int i = 0; i < k - 1; i++) {
			out[i] = (struct tide_edge){
				.x = cols[i + 1].x,
				.kind = TIDE_EDGE_COL,
				.col = i,
				.ncols = k,
			};
		}
		return k - 1;
	}
	return 0;
}

bool tide_follow(struct sway_workspace *ws, const struct tide_edge *edge, double x) {
	struct tide_workspace *t = &ws->tide;
	struct wlr_box area;
	workspace_get_box(ws, &area);
	if (area.width <= 0) {
		return false;
	}
	if (edge->kind == TIDE_EDGE_LONE) {
		double v = 2 * (x - (area.x + area.width / 2.0)) / area.width;
		if (!edge->right) {
			v = -v;
		}
		v = TIDE_MAX(0.1, TIDE_MIN(v, 1));
		if (v == t->single) {
			return false;
		}
		t->single = v;
		return true;
	}
	if (edge->kind == TIDE_EDGE_COL) {
		enum tide_layout lt = tide_workspace_layout(ws);
		list_t *leaves = create_list();
		collect(ws->tiling, leaves);
		int n = leaves->length;
		list_free(leaves);
		double w[16];
		int k = col_weights(t, lt, n, w);
		int c = edge->col;
		if (k != edge->ncols || c < 0 || c + 1 >= k) {
			return false;
		}
		double prefix = 0;
		for (int i = 0; i < c; i++) {
			prefix += w[i];
		}
		double pair = w[c] + w[c + 1];
		/* Valid mfact in [0.1, 0.9] can give columns as narrow as
		 * 0.1 / (k - 1); half that keeps every edge movable without jumping. */
		double min_w = k == 2 ? 0.1 : 0.05 / (k - 1);
		if (min_w > pair / 2.0) {
			min_w = pair / 2.0;
		}
		double v = (x - area.x) / (double)area.width;
		double left_w = TIDE_MAX(min_w, TIDE_MIN(v - prefix, pair - min_w));
		if (left_w == w[c] && t->col_n == k) {
			return false;
		}
		w[c] = left_w;
		w[c + 1] = pair - left_w;
		memcpy(t->col_w, w, (size_t)k * sizeof(w[0]));
		t->col_n = k;
		if (lt == TIDE_THREECOL) {
			t->mfact = (float)TIDE_MAX(0.1, TIDE_MIN(w[1], 0.9));
		} else if (lt == TIDE_TWOCOL) {
			int nm = TIDE_MIN(TIDE_MAX(t->nmaster, 1), TIDE_MIN(n, 15));
			if (nm < n) {
				double sum = 0;
				for (int i = 0; i < nm; i++) {
					sum += w[i];
				}
				t->mfact = (float)TIDE_MAX(0.1, TIDE_MIN(sum, 0.9));
			}
		}
		return true;
	}
	double v = (x - area.x) / area.width;
	float f = (float)TIDE_MAX(0.1, TIDE_MIN(v, 0.9));
	if (f == t->mfact && t->col_n == 0) {
		return false;
	}
	t->mfact = f;
	t->col_n = 0;
	return true;
}

const char *tide_resize(struct sway_container *con, bool horizontal, double amount,
		bool pixels) {
	struct sway_workspace *ws = con->pending.workspace;
	struct tide_workspace *t = &ws->tide;
	if (tide_workspace_layout(ws) == TIDE_FLOATING) {
		return "The floating layout has no master area";
	}
	if (!workspace_is_visible(ws)) {
		return "The window's workspace isn't shown";
	}
	if (!horizontal) {
		return "A tile's height is its stack's equal share";
	}
	list_t *leaves = create_list();
	collect(ws->tiling, leaves);
	int at = list_find(leaves, con), n = leaves->length;
	list_free(leaves);
	if (at < 0 || n < 2 || tide_workspace_layout(ws) == TIDE_MONOCLE) {
		return "This tile has no master/stack edge to move";
	}
	struct wlr_box area;
	workspace_get_box(ws, &area);
	double delta = pixels ? amount / (area.width > 0 ? area.width : 1) : amount / 100.0;
	// After an independent column drag, adjust the targeted window's own
	// column weight so grow/shrink moves it in the requested direction.
	if (t->col_n > 0) {
		enum tide_layout lt = tide_workspace_layout(ws);
		double w[16];
		int k = col_weights(t, lt, n, w);
		if (k >= 2 && t->col_n == k) {
			int nm = TIDE_MIN(TIDE_MAX(t->nmaster, 1),
				lt == TIDE_TWOCOL ? TIDE_MIN(n, 15) : n);
			int col = lt == TIDE_TWOCOL ? (at < nm ? at : nm)
				: (at < nm ? 1 : ((at - nm) % 2 == 0 ? 2 : 0));
			double min_w = k == 2 ? 0.1 : 0.05 / (double)(k - 1);
			double max_w = 1.0 - (double)(k - 1) * min_w;
			double target = TIDE_MAX(min_w, TIDE_MIN(max_w, w[col] + delta));
			if (fabs(target - w[col]) < 1e-9) {
				return "The tile can't go further";
			}
			double other = 1.0 - w[col];
			double other_new = 1.0 - target;
			if (other_new < other) {
				double slack = other - (double)(k - 1) * min_w;
				for (int i = 0; i < k; i++) {
					if (i != col) {
						w[i] = min_w + (w[i] - min_w)
							* ((other_new - (double)(k - 1) * min_w) / slack);
					}
				}
			} else {
				for (int i = 0; i < k; i++) {
					if (i != col) {
						w[i] *= other_new / other;
					}
				}
			}
			w[col] = target;
			for (int i = 0; i < k; i++) {
				t->col_w[i] = w[i];
			}
			if (lt == TIDE_THREECOL) {
				t->mfact = (float)TIDE_MAX(0.1, TIDE_MIN(0.9, w[1]));
			} else if (lt == TIDE_TWOCOL && nm < n) {
				double sum = 0;
				for (int i = 0; i < nm; i++) {
					sum += w[i];
				}
				t->mfact = (float)TIDE_MAX(0.1, TIDE_MIN(0.9, sum));
			}
			arrange_workspace(ws);
			return NULL;
		}
	}
	// A master's grows the masters' column; a stack window's, the stack's
	double f = t->mfact + (at < masters(ws) ? delta : -delta);
	float clamped = (float)TIDE_MAX(0.1, TIDE_MIN(f, 0.9));
	if (clamped == t->mfact) {
		return "The tile can't go further";
	}
	t->mfact = clamped;
	t->col_n = 0;
	arrange_workspace(ws);
	return NULL;
}
