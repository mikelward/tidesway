# A test window with a subsurface, for tests/tidesway/test_tide_look.py:
# tidewm's test client, which the other tests use, has none. It sets its
# opacity over alpha-modifier-v1, which only it needs.
alpha_modifier_xml = wl_protocol_dir / 'staging/alpha-modifier/alpha-modifier-v1.xml'
alpha_modifier_src = [
	custom_target(
		'test_alpha_modifier_c',
		input: alpha_modifier_xml,
		output: 'alpha-modifier-v1-protocol.c',
		command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
	),
	custom_target(
		'test_alpha_modifier_client_h',
		input: alpha_modifier_xml,
		output: 'alpha-modifier-v1-client-protocol.h',
		command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
	),
]

executable(
	'subsurface',
	['subsurface.c'] + wl_protos_src + alpha_modifier_src,
	dependencies: [wayland_client],
	install: false,
)

if wlroots_features['xwayland']
	copy_capture_xml = wl_protocol_dir / 'staging/ext-image-copy-capture/ext-image-copy-capture-v1.xml'
	copy_capture_src = [
		custom_target(
			'test_copy_capture_c',
			input: copy_capture_xml,
			output: 'ext-image-copy-capture-v1-protocol.c',
			command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
		),
		custom_target(
			'test_copy_capture_client_h',
			input: copy_capture_xml,
			output: 'ext-image-copy-capture-v1-client-protocol.h',
			command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
		),
	]

	executable(
		'x11cursor',
		['x11cursor.c'] + wl_protos_src + copy_capture_src,
		dependencies: [wayland_client, xcb],
		install: false,
	)
endif
