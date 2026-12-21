extends CheckButton

func _ready() -> void:
	toggled.connect(_on_check_btn_changed)
	set_pressed(Global.zip_world_save)

func _on_check_btn_changed(check_val: bool) -> void:
	$Name.text = "Compress world save: " + str("True" if check_val else "False")
	Global.zip_world_save = check_val
