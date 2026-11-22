extends Control

var _frame = 0
var _mode = 0
var _viewport_texture
var _failed = false
var _requested_size = Vector2()


func _ready():
	_mode = ProjectSettings.get_setting("rendering/quality/d3d7/oversize_mode")
	# Stay within the monitor tracking limit on smaller desktops.
	_requested_size = Vector2(2600, 1400)
	var available = OS.get_screen_size(OS.current_screen) - Vector2(64, 64)
	_requested_size.x = min(_requested_size.x, available.x)
	_requested_size.y = min(_requested_size.y, available.y)
	_viewport_texture = $Viewport.get_texture()
	$TextureRect.texture = _viewport_texture


func _check(condition, description):
	if not condition and not _failed:
		_failed = true
		push_error("RESOLUTION FAIL: " + description)
		get_tree().quit(1)


func _process(_delta):
	if _failed:
		return
	_frame += 1
	match _frame:
		1:
			OS.window_fullscreen = false
			OS.window_maximized = false
			OS.window_size = _requested_size
		3:
			if _mode == 0:
				_check(OS.window_size.x <= 2048 and OS.window_size.y <= 2048, "restricted programmatic resize")
			else:
				_check(OS.window_size == _requested_size, "unrestricted programmatic resize")
			OS.window_maximized = true
		5:
			if _mode == 0:
				_check(OS.window_size.x <= 2048 and OS.window_size.y <= 2048, "restricted maximize: " + str(OS.window_size) + " outer=" + str(OS.get_real_window_size()))
			OS.window_fullscreen = true
		8:
			_check(OS.window_size == OS.get_screen_size(OS.current_screen), "fullscreen size remains the monitor size")
			_check($Viewport.size == Vector2(4608, 288), "large viewport retains logical dimensions")
			_check(_viewport_texture.get_size() == Vector2(4608, 288), "large texture retains logical dimensions")
			OS.window_fullscreen = false
			OS.window_maximized = false
			OS.window_size = Vector2(640, 400)
			$Viewport.size = Vector2(4096, 512)
		10:
			OS.window_minimized = true
		11:
			OS.window_minimized = false
		12:
			_check($Viewport.get_texture() == _viewport_texture, "stable viewport texture after resize")
			_check(_viewport_texture.get_size() == Vector2(4096, 512), "resized logical dimensions")
			$Viewport/Blue.color = Color(0, 1, 0, 1)
		14:
			_check(OS.window_size == Vector2(640, 400), "window size survives minimize/restore")
		25:
			var image = _viewport_texture.get_data()
			_check(image != null and image.get_size() == Vector2(4096, 512), "scaled target readback retains logical size")
			if image != null:
				image.lock()
				_check(image.get_pixel(1024, 100).r > 0.9, "scaled viewport left half remains red")
				_check(image.get_pixel(3072, 100).g > 0.9, "scaled viewport right half updates to green")
				image.unlock()
			print("RESOLUTION PASS mode=", _mode, " frames=", _frame)
			get_tree().quit()
