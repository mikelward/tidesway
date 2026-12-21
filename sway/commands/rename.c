#include <ctype.h>
#include <string.h>
#include <strings.h>
#include <wlr/types/wlr_ext_workspace_v1.h>
#include "log.h"
#include "stringop.h"
#include "sway/commands.h"
#include "sway/config.h"
#include "sway/ipc-server.h"
#include "sway/output.h"
#include "sway/desktop/launcher.h"
#include "sway/tide/focus.h"
#include "sway/tide/keepopen.h"
#include "sway/tide/workspace.h"
#include "sway/tree/container.h"
#include "sway/tree/workspace.h"
#include "sway/tree/root.h"

static const char expected_syntax[] =
	"Expected 'rename workspace <old_name> to <new_name>' or "
	"'rename workspace to <new_name>'";

struct cmd_results *cmd_rename(int argc, char **argv) {
	struct cmd_results *error = NULL;
	if ((error = checkarg(argc, "rename", EXPECTED_AT_LEAST, 3))) {
		return error;
	}
	if (!root->outputs->length) {
		return cmd_results_new(CMD_INVALID,
				"Can't run this command while there's no outputs connected.");
	}
	if (strcasecmp(argv[0], "workspace") != 0) {
		return cmd_results_new(CMD_INVALID, "%s", expected_syntax);
	}

	int argn = 1;
	struct sway_workspace *workspace = NULL;

	if (strcasecmp(argv[1], "to") == 0) {
		// 'rename workspace to new_name'
		workspace = config->handler_context.workspace;
	} else {
		// 'rename workspace old_name to new_name' (or 'number x to new_name')
		int end = argn;
		while (end < argc && strcasecmp(argv[end], "to") != 0) {
			++end;
		}
		if (end >= argc) {
			return cmd_results_new(CMD_INVALID, "%s", expected_syntax);
		}
		char *old_name = NULL;
		if ((error = tide_ws_quoted_name(end - argn, argv + argn, &old_name))) {
			return error;
		}
		bool was_quoted = old_name != NULL;
		if (!old_name) {
			old_name = join_args(argv + argn, end - argn);
			if (!old_name) {
				return cmd_results_new(CMD_FAILURE,
						"Out of memory reading a workspace name");
			}
		}
		workspace = tide_ws_find(old_name);
		if (!workspace && !was_quoted && end - argn >= 2 &&
				strcasecmp(argv[argn], "number") == 0 &&
				isdigit((unsigned char)argv[argn + 1][0])) {
			workspace = workspace_by_number(argv[argn + 1]);
		}
		free(old_name);
		argn = end;
	}

	if (!workspace) {
		return cmd_results_new(CMD_INVALID,
				"There is no workspace with that name");
	}

	++argn; // move past "to"

	if (argn >= argc) {
		return cmd_results_new(CMD_INVALID, "%s", expected_syntax);
	}

	char *new_name = NULL;
	if ((error = tide_ws_quoted_name(argc - argn, argv + argn, &new_name))) {
		return error;
	}
	if (!new_name) {
		new_name = join_args(argv + argn, argc - argn);
		if (!new_name) {
			return cmd_results_new(CMD_FAILURE,
					"Out of memory reading a workspace name");
		}
	}
	if (!*new_name) {
		free(new_name);
		return cmd_results_new(CMD_INVALID, "Invalid workspace name");
	}
	struct sway_workspace *tmp_workspace = tide_ws_find(new_name);
	if (tmp_workspace) {
		bool same = tmp_workspace == workspace ||
			(tmp_workspace->tide_group && tmp_workspace->tide_group == workspace->tide_group);
		if (same) {
			if (strcmp(workspace->name, new_name) == 0) {
				free(new_name);
				return cmd_results_new(CMD_SUCCESS, NULL);
			}
			// tide: allow case-only renames of the same workspace
		} else {
			free(new_name);
			return cmd_results_new(CMD_INVALID, "Workspace already exists");
		}
	}

	sway_log(SWAY_DEBUG, "renaming workspace '%s' to '%s'", workspace->name, new_name);

	char *old_name = workspace->name;
	tide_keep_open_renamed(old_name, new_name); // tide: kept open still
	workspace->name = new_name;

	wlr_ext_workspace_handle_v1_set_name(workspace->ext_workspace, workspace->name);

	output_sort_workspaces(workspace->output);
	tide_ws_renamed(workspace, old_name); // tide: every part of it, and back_and_forth
	free(old_name);
	ipc_event_workspace(NULL, workspace, "rename");
	tide_focus_renamed(workspace); // tide: a grant made on it follows it

	return cmd_results_new(CMD_SUCCESS, NULL);
}
